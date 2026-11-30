#include "port/stage_solids.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace port::stage_solids {
namespace {
void Validate(Vector v) {
    for (float x : v) if (!std::isfinite(x) || std::abs(x)>100000)
        throw std::invalid_argument("Solid coordinates must be finite and within 100000 units");
}
Vector Add(Vector a, Vector b) { for(unsigned i=0;i<3;++i) a[i]+=b[i]; return a; }
Vector Sub(Vector a, Vector b) { for(unsigned i=0;i<3;++i) a[i]-=b[i]; return a; }
Vector Mix(Vector a, Vector b, double t) {
    for(unsigned i=0;i<3;++i) a[i]=static_cast<float>(a[i]+(static_cast<double>(b[i])-a[i])*t);
    return a;
}
void Validate(Interval interval) {
    if(!std::isfinite(interval.begin) || !std::isfinite(interval.end) ||
       interval.begin<0 || interval.end>1 || interval.begin>interval.end)
        throw std::invalid_argument("Solid query interval must be ordered within [0,1]");
}
float Time(Interval interval, float fraction) {
    return interval.begin+(interval.end-interval.begin)*fraction;
}
Id NextId() {
    static std::atomic<Id> next{1};
    Id value=next.load(std::memory_order_relaxed);
    do {
        if(value==(std::numeric_limits<Id>::max)()) throw std::overflow_error("Solid identity exhausted");
    } while(!next.compare_exchange_weak(value,value+1,std::memory_order_relaxed));
    return value;
}
}

Id World::Insert(Vector position, Vector half_extent) {
    Validate(position); Validate(half_extent);
    for(float x : half_extent) if(x<.1f || x>1024)
        throw std::invalid_argument("Solid half extents must be in [0.1,1024]");
    for(auto& slot : bodies_) if(!slot) {
        const Id id=NextId(); slot=Body{id,position,position,half_extent}; return id;
    }
    throw std::length_error("Solid capacity exhausted");
}
bool World::Erase(Id id) noexcept {
    for(auto& slot : bodies_) if(slot && slot->id==id) { slot.reset(); return true; }
    return false;
}
const Body* World::Find(Id id) const noexcept {
    for(const auto& slot : bodies_) if(slot && slot->id==id) return &*slot;
    return nullptr;
}
void World::Publish(const std::vector<Update>& updates) {
    if(updates.size()>capacity) throw std::invalid_argument("Too many solid updates");
    for(std::size_t i=0;i<updates.size();++i) {
        Validate(updates[i].position);
        if(!Find(updates[i].id)) throw std::invalid_argument("Unknown solid identity");
        for(std::size_t j=0;j<i;++j) if(updates[i].id==updates[j].id)
            throw std::invalid_argument("Duplicate solid update");
    }
    for(auto& slot : bodies_) if(slot) {
        slot->previous=slot->current;
        for(const auto& update : updates) if(update.id==slot->id) slot->current=update.position;
    }
}
std::optional<Vector> World::Anchor(Id id, Vector local, bool previous) const {
    Validate(local);
    const auto* body=Find(id);
    if(!body) return std::nullopt;
    return Add(previous?body->previous:body->current,local);
}
std::optional<Contact> World::Support(Vector start, Vector end, Interval interval) const {
    Validate(start); Validate(end); Validate(interval);
    std::optional<Contact> result;
    double nearest=1;
    for(const auto& slot : bodies_) if(slot) {
        const auto& b=*slot;
        const auto p=Sub(start,Mix(b.previous,b.current,interval.begin));
        const auto q=Sub(end,Mix(b.previous,b.current,interval.end));
        const double dy=static_cast<double>(q[1])-p[1];
        if(dy>=0 || p[1]<b.half_extent[1]) continue;
        const double t=(b.half_extent[1]-static_cast<double>(p[1]))/dy;
        if(t<0 || t>nearest) continue;
        const auto local=Mix(p,q,t);
        if(std::abs(local[0])>b.half_extent[0] || std::abs(local[2])>b.half_extent[2]) continue;
        if(!result || t<nearest || (t==nearest && b.id<result->id)) {
            nearest=t;
            result=Contact{b.id,static_cast<float>(t),Mix(start,end,t),local,Time(interval,static_cast<float>(t))};
        }
    }
    return result;
}
std::optional<Impact> World::Sweep(Vector center, Vector delta, float radius, Interval interval) const {
    Validate(center); Validate(delta); Validate(Add(center,delta)); Validate(interval);
    // Keep radius validation identical even when the world is empty.
    (void)stage_body::Sweep(center,delta,radius,collision_math::Triangle{});
    std::optional<Impact> result;
    for(const auto& slot : bodies_) if(slot) {
        const auto& b=*slot;
        const auto from=Mix(b.previous,b.current,interval.begin);
        const auto to=Mix(b.previous,b.current,interval.end);
        const auto local=Sub(center,from);
        const auto relative=Sub(delta,Sub(to,from));
        if(std::abs(local[0])<=b.half_extent[0] && std::abs(local[1])<=b.half_extent[1] &&
           std::abs(local[2])<=b.half_extent[2]) {
            unsigned axis=0;
            for(unsigned i=1;i<3;++i)
                if(b.half_extent[i]-std::abs(local[i])<b.half_extent[axis]-std::abs(local[axis])) axis=i;
            Vector normal{};
            normal[axis]=local[axis]>0?1.f:local[axis]<0?-1.f:relative[axis]>0?-1.f:1.f;
            const stage_body::Hit hit{0,normal,b.half_extent[axis]-std::abs(local[axis])+radius};
            if(!result || result->hit.fraction>0 || hit.penetration>result->hit.penetration ||
               (hit.penetration==result->hit.penetration && b.id<result->id))
                result=Impact{b.id,hit,interval.begin};
            continue;
        }
        std::array<Vector,8> v{};
        for(unsigned i=0;i<8;++i) for(unsigned axis=0;axis<3;++axis)
            v[i][axis]=(i&(1u<<axis))?b.half_extent[axis]:-b.half_extent[axis];
        constexpr unsigned faces[12][3]={{0,2,3},{0,3,1},{4,5,7},{4,7,6},
            {0,4,6},{0,6,2},{1,3,7},{1,7,5},{0,1,5},{0,5,4},{2,6,7},{2,7,3}};
        for(const auto& face : faces) {
            const auto hit=stage_body::Sweep(local,relative,radius,{{v[face[0]],v[face[1]],v[face[2]]}});
            if(hit && (!result || hit->fraction<result->hit.fraction ||
                (hit->fraction==result->hit.fraction && (hit->penetration>result->hit.penetration ||
                 (hit->penetration==result->hit.penetration && b.id<result->id)))))
                result=Impact{b.id,*hit,Time(interval,hit->fraction)};
        }
    }
    return result;
}
std::optional<Impact> World::SweepAll(Vector center, Vector delta, float radius, Interval interval,
                                     const stage_ground::Ground* terrain) const {
    auto impact=Sweep(center,delta,radius,interval);
    if(terrain) {
        const auto end=Add(center,delta);
        const auto candidates=terrain->Candidates((std::min)(center[0],end[0])-radius,
            (std::min)(center[2],end[2])-radius,(std::max)(center[0],end[0])+radius,
            (std::max)(center[2],end[2])+radius);
        for(const auto id : candidates) {
            const auto surface=terrain->Describe(id);
            if(!stage_surface::AcceptBody(surface.attribute)) continue;
            const auto& polygon=terrain->Resource().polygons[id];
            collision_math::Triangle triangle{};
            for(unsigned i=0;i<3;++i) triangle[i]=terrain->Resource().positions[polygon.indices[i]];
            // Same geometric support rule as the static body solver. Foot
            // support, including moving tops, is owned by the integrator.
            double u[3],v[3];
            for(unsigned i=0;i<3;++i) { u[i]=static_cast<double>(triangle[1][i])-triangle[0][i];
                                      v[i]=static_cast<double>(triangle[2][i])-triangle[0][i]; }
            const double nx=u[1]*v[2]-u[2]*v[1],ny=u[2]*v[0]-u[0]*v[2],nz=u[0]*v[1]-u[1]*v[0];
            if(ny>0 && 3*ny*ny>=nx*nx+nz*nz) continue;
            const auto hit=stage_body::Sweep(center,delta,radius,triangle);
            if(hit && (!impact || hit->fraction<impact->hit.fraction ||
                (hit->fraction==impact->hit.fraction && hit->penetration>=impact->hit.penetration)))
                impact=Impact{0,*hit,Time(interval,hit->fraction)};
        }
    }
    return impact;
}
std::optional<Impact> World::Overlap(Vector center, float radius, float time,
                                    const stage_ground::Ground* terrain) const {
    auto hit=SweepAll(center,{},radius,{time,time},terrain);
    if(hit && hit->hit.penetration<=.001f) hit.reset();
    return hit;
}
Motion World::Move(Vector center, Vector delta, float radius, Interval interval,
                   const stage_ground::Ground* terrain, Response response) const {
    Motion result; result.center=center;
    Vector remaining=delta;
    float time=interval.begin;
    Validate(interval);
    for(unsigned iteration=0;iteration<result.path.size();++iteration) {
        auto impact=SweepAll(result.center,remaining,radius,{time,interval.end},terrain);
        if(!impact) {
            result.center=Add(result.center,remaining);
            result.path[result.count++]={result.center,interval.end,0,{}};
            return result;
        }
        ++result.contacts;
        const auto& hit=impact->hit;
        const auto* body=Find(impact->id);
        if(hit.penetration>0) {
            for(unsigned axis=0;axis<3;++axis)
                result.center[axis]+=hit.normal[axis]*(hit.penetration+.001f);
        } else {
            for(unsigned axis=0;axis<3;++axis) {
                result.center[axis]+=remaining[axis]*hit.fraction;
                remaining[axis]*=1-hit.fraction;
            }
            time=impact->time;
        }
        // Springs discard their remaining requested impulse on first contact,
        // but time continues: a moving wall must still push the stopped body.
        if(response==Response::Stop) {
            remaining={};
            response=Response::Slide; // Subsequent motion comes from object pushes.
        }
        // Project remaining movement relative to the contacted object's
        // remaining translation, retaining its push along the contact normal.
        double into=0;
        for(unsigned axis=0;axis<3;++axis) {
            const double carry=body ? (body->current[axis]-body->previous[axis])*(interval.end-time) : 0;
            into+=(remaining[axis]-carry)*hit.normal[axis];
        }
        if(into<0) for(unsigned axis=0;axis<3;++axis)
            remaining[axis]-=static_cast<float>(into*hit.normal[axis]);
        result.path[result.count++]={result.center,time,impact->id,hit.normal};
    }
    // Do not apply unchecked remaining movement after the bounded work cap.
    result.limited=true;
    return result;
}
} // namespace port::stage_solids
