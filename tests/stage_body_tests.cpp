#include "port/stage_body.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
using namespace port::stage_body;
int checks = 0;
void Check(bool value, const char* detail) { ++checks; if (!value) throw std::runtime_error(detail); }
bool Near(float a, float b, float tolerance = .0001f) { return std::abs(a-b) < tolerance; }
bool Near(Vector a, Vector b, float tolerance = .0001f) {
    return Near(a[0],b[0],tolerance) && Near(a[1],b[1],tolerance) && Near(a[2],b[2],tolerance);
}
template <class F> void Reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid body query accepted");
}
void Add(port::collision::Resource& r, Triangle t) {
    port::collision::Polygon p;
    p.neighbors.fill(0xffff);
    for (unsigned i = 0; i < 3; ++i) { p.indices[i] = static_cast<std::uint16_t>(r.positions.size()); r.positions.push_back(t[i]); }
    r.polygons.push_back(p);
    r.header.position_count = static_cast<std::uint16_t>(r.positions.size());
    r.header.polygon_count = static_cast<std::uint16_t>(r.polygons.size());
}
void Wall(port::collision::Resource& r, float x) {
    Add(r, {{{x,-100,-100},{x,100,-100},{x,100,100}}});
    Add(r, {{{x,-100,-100},{x,100,100},{x,-100,100}}});
}
void SurfaceFlags() {
    for (const std::uint32_t flag : {0u,2u,0x8000u,0x8002u,0x80000000u,0xffff7fffu}) {
        port::collision::Resource walls;
        Wall(walls,0);
        for (auto& p : walls.polygons) p.attribute=flag;
        const port::stage_ground::Ground ground(std::move(walls));
        const auto motion=Move(ground,{-5,0,0},{10,0,0},1);
        const bool excluded=flag==0x8000 || flag==0x8002;
        Check(excluded ? Near(motion.center,{5,0,0}) && !motion.contacts :
                         motion.wall && Near(motion.center[0],-1.01f),
              "Only body-exclusion flag disables a wall; 0x2 remains blocking");
        port::collision::Resource roof;
        Add(roof,{{{-100,0,-100},{100,0,-100},{100,0,100}}});
        for (auto& p : roof.polygons) p.attribute=flag;
        const port::stage_ground::Ground ceiling(std::move(roof));
        const auto rising=Move(ceiling,{0,-5,0},{0,10,0},1);
        Check(excluded ? Near(rising.center,{0,5,0}) && !rising.contacts :
                         rising.ceiling && Near(rising.center[1],-1.01f),
              "Body ceiling filtering differs intentionally from static foot support");
        const auto embedded=Move(ground,{-.5f,0,0},{0,0,0},1);
        Check(excluded ? Near(embedded.center,{-.5f,0,0}) && !embedded.contacts : embedded.contacts>0,
              "Excluded walls do not cause static depenetration");
    }
}

void Primitives() {
    const Triangle wall{{{0,0,0},{0,4,0},{0,0,4}}};
    auto h = Sweep({-5,1,1},{10,0,0},1,wall);
    Check(h && Near(h->fraction,.4f) && Near(h->normal,{-1,0,0}) && h->penetration == 0, "Face time and normal");
    auto reverse = wall; std::swap(reverse[1],reverse[2]);
    h = Sweep({5,1,1},{-10,0,0},1,reverse);
    Check(h && Near(h->fraction,.4f) && Near(h->normal,{1,0,0}), "Both sides and windings block");
    h = Sweep({-5,2,-.6f},{10,0,0},1,wall);
    Check(h && Near(h->fraction,.42f) && Near(h->normal,{-.8f,0,-.6f}), "Edge cylinder contact outside face");
    h = Sweep({-5,-.6f,-.6f},{10,0,0},1,wall);
    const float vx = std::sqrt(.28f);
    Check(h && Near(h->fraction,(5-vx)/10) && Near(h->normal,{-vx,-.6f,-.6f}), "Vertex outside edge cylinders");
    Check(!Sweep({-5,-2,-2},{10,0,0},1,wall), "Triangle bounds alone cannot cause collision");
    h = Sweep({-2,1,1},{1,0,0},1,wall);
    Check(h && h->fraction == 1, "Endpoint contact is inclusive");
    Check(!Sweep({-1,1,1},{-1,0,0},1,wall) && !Sweep({-1,1,1},{0,.1f,0},1,wall), "Away and tangent movement stay free");
    h = Sweep({-1,1,1},{1,0,0},1,wall);
    Check(h && h->fraction == 0, "Touching inward motion blocks at time zero");
    h = Sweep({-.25f,1,1},{0,0,0},1,wall);
    Check(h && Near(h->penetration,.75f) && Near(h->normal,{-1,0,0}), "Static penetration normal");
    h = Sweep({0,1,1},{1,0,0},1,wall);
    Check(h && h->penetration == 1 && Near(h->normal,{-1,0,0}), "Plane overlap finite escape");
    Check(!Sweep({-1,1,1},{0,0,0},1,wall), "Resting contact needs no depenetration");
    const Triangle point{{{0,0,0},{0,0,0},{0,0,0}}};
    h = Sweep({-5,0,0},{10,0,0},1,point);
    Check(h && Near(h->fraction,.4f), "Degenerate point contact");
    const Triangle edge{{{0,0,0},{0,4,0},{0,4,0}}};
    h = Sweep({-5,2,0},{10,0,0},1,edge);
    Check(h && Near(h->fraction,.4f), "Degenerate edge contact");
    h = Sweep({-5000,1,1},{10000,0,0},1,wall);
    Check(h && Near(h->fraction,.4999f,.000001f), "Fast movement cannot tunnel through zero-thickness wall");
    auto translated = wall;
    for (auto& v : translated) for (float& axis : v) axis += 100000;
    h = Sweep({99995,100001,100001},{10,0,0},1,translated);
    Check(h && Near(h->fraction,.4f), "Large translation preserves collision time");
    for (float radius : {-1.f,0.f,.01f,1025.f,std::numeric_limits<float>::quiet_NaN()})
        Reject([&]{ Sweep({},{},radius,wall); });
    Reject([&]{ Sweep({0,std::numeric_limits<float>::infinity(),0},{},1,wall); });
    Reject([&]{ Sweep({},{1000001,0,0},1,wall); });
    auto bad = wall; bad[2][2] = std::numeric_limits<float>::quiet_NaN();
    Reject([&]{ Sweep({},{},1,bad); });
}
void Response() {
    port::collision::Resource r;
    Wall(r,5); Wall(r,15);
    const port::stage_ground::Ground ground(r);
    auto m = Move(ground,{0,4,0},{20,0,0},1);
    Check(Near(m.center,{3.99f,4,0},.001f) && m.wall && !m.ceiling && !m.limited, "Stop at nearest wall with separation");
    Check(Near(m.wall_normal,{1,0,0},.0001f), "The first wall contact reports its triangle's unit winding normal");
    Check(Near(Move(ground,{0,4,0},{1,0,0},1).wall_normal,{0,0,0}), "No wall contact reports a zero wall normal");
    m = Move(ground,{0,4,0},{10,0,10},1);
    Check(Near(m.center[0],3.99293f,.001f) && Near(m.center[2],10,.001f) && !m.limited, "Slide preserves free component");
    const auto away = Move(ground,m.center,{-3,0,0},1);
    Check(away.contacts == 0 && Near(away.center[0],m.center[0]-3), "No sticky wall on retreat");
    m = Move(ground,{4.5f,4,0},{0,0,3},1);
    Check(Near(m.center,{3.99f,4,3},.001f) && !m.limited, "Recover overlap before moving");
    m = Move(ground,{0,4,0},{10,0,10},1,false);
    Check(Near(m.center[0],3.99293f,.001f) && Near(m.center[2],3.99293f,.001f), "Stop mode removes all remaining motion");
    Add(r, {{{-100,-100,5},{100,-100,5},{100,100,5}}});
    Add(r, {{{-100,-100,5},{100,100,5},{-100,100,5}}});
    m = Move(port::stage_ground::Ground(r),{0,4,0},{10,0,10},1);
    Check(m.center[0] <= 4 && m.center[2] <= 4 && m.center[0] > 3.9f && m.center[2] > 3.9f &&
          m.contacts >= 2 && !m.limited, "Corner respects both walls");
    port::collision::Resource ceiling;
    Add(ceiling, {{{-100,10,-100},{100,10,-100},{100,10,100}}});
    Add(ceiling, {{{-100,10,-100},{100,10,100},{-100,10,100}}});
    m = Move(port::stage_ground::Ground(ceiling),{0,4,0},{0,20,0},1,false);
    Check(Near(m.center,{0,8.99f,0},.001f) && m.ceiling && !m.wall, "Ceiling stops upward movement");
    for (auto& p : ceiling.polygons) std::swap(p.indices[1],p.indices[2]);
    m = Move(port::stage_ground::Ground(ceiling),{0,4,0},{0,20,0},1);
    Check(m.contacts == 0 && Near(m.center,{0,24,0}), "One-sided decks remain owned by feet");
    port::collision::Resource tight;
    Wall(tight,0); Wall(tight,1);
    m = Move(port::stage_ground::Ground(tight),{.5f,0,0},{0,0,100},1);
    Check(m.limited && m.contacts > 0 && m.contacts <= 8 && Near(m.center,{.5f,0,0}),
          "Impossible gap cannot push through its other wall or apply unchecked travel");
    Check(Move(port::stage_ground::Ground({}),{0,0,0},{3,4,5},1).center == Vector{3,4,5}, "Empty geometry preserves travel");
    // Independent analytic plane distances across multiple BVH leaves.
    port::collision::Resource many;
    for (int wall = 24; wall >= 0; --wall) Wall(many,static_cast<float>(wall*10));
    const port::stage_ground::Ground indexed(many);
    for (int slot = 0; slot < 24; ++slot) for (float sign : {-1.f,1.f}) for (float radius : {.5f,1.f,2.f}) {
        const auto actual = Move(indexed,{slot*10+5.f,0,0},{sign*500,0,0},radius);
        const auto expected = sign > 0 ? slot*10+10-radius-.01f : slot*10+radius+.01f;
        Check(Near(actual.center[0],expected,.001f) && actual.wall && !actual.limited, "Indexed sweep differs from analytic nearest wall");
    }
}
void OriginalGeometry(const std::filesystem::path& path) {
    const auto decoded = port::collision::ReadFile(path);
    if (!decoded.ok) throw std::runtime_error(decoded.error);
    unsigned tested = 0;
    for (const auto& polygon : decoded.resource.polygons) {
        Triangle t;
        for (unsigned i = 0; i < 3; ++i) t[i] = decoded.resource.positions[polygon.indices[i]];
        double u[3],v[3],n[3];
        for (unsigned i = 0; i < 3; ++i) { u[i] = t[1][i]-t[0][i]; v[i] = t[2][i]-t[0][i]; }
        n[0]=u[1]*v[2]-u[2]*v[1]; n[1]=u[2]*v[0]-u[0]*v[2]; n[2]=u[0]*v[1]-u[1]*v[0];
        const auto area = std::sqrt(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
        if (area < 1 || (n[1]>0 && 3*n[1]*n[1]>=n[0]*n[0]+n[2]*n[2])) continue;
        for (float side : {-1.f,1.f}) {
            Vector center{},delta{};
            for (unsigned i = 0; i < 3; ++i) {
                const double normal = side*n[i]/area;
                center[i] = static_cast<float>((static_cast<double>(t[0][i])+t[1][i]+t[2][i])/3 + normal*8);
                delta[i] = static_cast<float>(-normal*8);
            }
            const auto hit = Sweep(center,delta,4,t);
            Check(hit && Near(hit->fraction,.5f,.001f) && hit->penetration == 0,
                  "Original triangle face sweep differs from analytic four-unit contact distance");
            ++tested;
        }
    }
    Check(tested > 0, "Original geometry check requires non-walkable triangles");
    std::cout << "Original blocker face sweeps: " << tested << "\n";
}
}
int wmain(int argc, wchar_t** argv) {
    try {
        Primitives(); Response(); SurfaceFlags();
        if (argc == 3 && std::wstring(argv[1]) == L"--check-real") OriginalGeometry(argv[2]);
        else if (argc != 1) throw std::runtime_error("Usage: stage_body_tests [--check-real collision.cl]");
        std::cout << "Stage body: " << checks << " checks passed\n"; return 0;
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
