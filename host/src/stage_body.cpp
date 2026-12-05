#include "port/stage_body.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace port::stage_body {
namespace {
struct D {
    double x, y, z;
    D operator+(D b) const { return {x+b.x,y+b.y,z+b.z}; }
    D operator-(D b) const { return {x-b.x,y-b.y,z-b.z}; }
    D operator*(double s) const { return {x*s,y*s,z*s}; }
};
D Wide(const Vector& v) { return {v[0],v[1],v[2]}; }
Vector Narrow(D v) { return {static_cast<float>(v.x),static_cast<float>(v.y),static_cast<float>(v.z)}; }
double Dot(D a, D b) { return a.x*b.x+a.y*b.y+a.z*b.z; }
D Cross(D a, D b) { return {a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x}; }
double Length(D a) { return std::sqrt(Dot(a,a)); }
constexpr double skin = .01, epsilon = 1.e-9;

void Validate(const Vector& v) {
    for (float value : v)
        if (!std::isfinite(value) || std::abs(value) > 1.e6f)
            throw std::invalid_argument("Body sweep components must be finite and within one million stage units");
}

D ClosestEdge(D p, D a, D b) {
    const auto e = b-a;
    const auto l = Dot(e,e);
    return a + e * (l > epsilon ? std::clamp(Dot(p-a,e)/l,0.0,1.0) : 0);
}
bool Inside(D p, D a, D b, D c, D n) {
    return Dot(Cross(b-a,p-a),n) >= -epsilon && Dot(Cross(c-b,p-b),n) >= -epsilon &&
           Dot(Cross(a-c,p-c),n) >= -epsilon;
}
D Closest(D p, D a, D b, D c, D n, double area) {
    if (area > epsilon) {
        const auto projected = p - n * Dot(p-a,n);
        if (Inside(projected,a,b,c,n)) return projected;
    }
    D best = ClosestEdge(p,a,b);
    for (const auto candidate : {ClosestEdge(p,b,c),ClosestEdge(p,c,a)})
        if (Dot(candidate-p,candidate-p) < Dot(best-p,best-p)) best = candidate;
    return best;
}

// First entering root for distance from a line or point. Tangencies are not
// blockers: they have no inward component to remove.
std::optional<double> Root(D relative, D velocity, double radius) {
    const double aa = Dot(velocity,velocity), bb = Dot(relative,velocity);
    if (aa <= epsilon || bb >= 0) return std::nullopt;
    const double cc = Dot(relative,relative) - radius*radius;
    const double disc = bb*bb-aa*cc;
    if (disc <= 0) return std::nullopt;
    // This form avoids subtracting nearly equal numbers near contact.
    const double t = cc / (-bb + std::sqrt(disc));
    if (t < -epsilon || t > 1) return std::nullopt;
    return (std::max)(0.0,t);
}

std::optional<Hit> SweepUnchecked(D p, D v, double radius, D a, D b, D c) {
    const auto cross = Cross(b-a,c-a);
    const double area = Length(cross);
    const auto n = area > epsilon ? cross * (1/area) : D{};
    const auto nearest = Closest(p,a,b,c,n,area);
    const double distance = Length(p-nearest);
    if (distance < radius - epsilon) {
        // Recover existing overlap before movement. At the exact plane use the
        // opposite incoming direction, or geometric winding for a static start.
        const auto normal = distance > epsilon ? (p-nearest)*(1/distance) :
            area > epsilon ? n*(Dot(v,n)>0 ? -1.0 : 1.0) :
            Length(v)>epsilon ? v*(-1/Length(v)) : D{0,1,0};
        return Hit{0,Narrow(normal),static_cast<float>(radius-distance)};
    }
    std::optional<Hit> result;
    double best = 1;
    const auto accept = [&](double t, D normal) {
        if (t < -epsilon || t > best || Dot(v,normal) >= -epsilon) return;
        best = (std::max)(0.0,t);
        result = Hit{static_cast<float>(best),Narrow(normal),0};
    };
    if (area > epsilon) {
        const double dist = Dot(p-a,n), rate = Dot(v,n);
        for (double side : {-1.0,1.0}) {
            if (side*rate >= -epsilon) continue;
            const double t = (side*radius-dist)/rate;
            if (t < -epsilon || t > best) continue;
            const auto contact = p + v*(std::max)(0.0,t) - n*(side*radius);
            if (Inside(contact,a,b,c,n)) accept(t,n*side);
        }
    }
    const D points[] = {a,b,c};
    for (unsigned i = 0; i < 3; ++i) {
        const D edge = points[(i+1)%3]-points[i], rel = p-points[i];
        const double length2 = Dot(edge,edge);
        if (length2 > epsilon) {
            const auto perpendicular = rel-edge*(Dot(rel,edge)/length2);
            const auto velocity = v-edge*(Dot(v,edge)/length2);
            if (const auto t = Root(perpendicular,velocity,radius)) {
                const double along = Dot(rel+v*(*t),edge)/length2;
                if (along >= 0 && along <= 1) {
                    const auto offset = perpendicular+velocity*(*t);
                    accept(*t,offset*(1/Length(offset)));
                }
            }
        }
        if (const auto t = Root(rel,v,radius)) {
            const auto offset = rel+v*(*t);
            accept(*t,offset*(1/Length(offset)));
        }
    }
    return result;
}
} // namespace

std::optional<Hit> Sweep(const Vector& center, const Vector& delta, float radius, const Triangle& triangle) {
    Validate(center); Validate(delta);
    for (const auto& vertex : triangle) Validate(vertex);
    if (!std::isfinite(radius) || radius < .1f || radius > 1024)
        throw std::invalid_argument("Body radius must be between 0.1 and 1024 stage units");
    return SweepUnchecked(Wide(center),Wide(delta),radius,Wide(triangle[0]),Wide(triangle[1]),Wide(triangle[2]));
}

Motion Move(const stage_ground::Ground& ground, const Vector& center, const Vector& delta, float radius, bool slide) {
    // Validate even an empty resource or stationary query.
    (void)Sweep(center,delta,radius,Triangle{});
    D p = Wide(center), remaining = Wide(delta);
    Validate(Narrow(p+remaining));
    Motion result;
    for (unsigned pass = 0; pass < 8; ++pass) {
        const auto end = p+remaining;
        const auto candidates = ground.Candidates(static_cast<float>((std::min)(p.x,end.x)-radius-skin),
            static_cast<float>((std::min)(p.z,end.z)-radius-skin),
            static_cast<float>((std::max)(p.x,end.x)+radius+skin),
            static_cast<float>((std::max)(p.z,end.z)+radius+skin));
        std::optional<Hit> nearest;
        D nearestFace{};
        std::array<D,8> overlapNormals{};
        unsigned overlapCount = 0;
        bool trapped = false;
        for (const auto id : candidates) {
            if (!stage_surface::AcceptBody(ground.Resource().polygons[id].attribute)) continue;
            const auto& ids = ground.Resource().polygons[id].indices;
            const D a = Wide(ground.Resource().positions[ids[0]]), b = Wide(ground.Resource().positions[ids[1]]),
                    c = Wide(ground.Resource().positions[ids[2]]);
            const auto n = Cross(b-a,c-a);
            // Same geometric 60-degree support rule as Ground::Probe.
            if (n.y > 0 && 3*n.y*n.y >= n.x*n.x+n.z*n.z) continue;
            // One-sided (fn_800E59D0 facing test): a centre behind the plane does not collide.
            if (ground.OneSidedBodies() && Dot(p-a,n) < 0) continue;
            const auto hit = SweepUnchecked(p,remaining,radius,a,b,c);
            if (hit && hit->penetration > 0) {
                const auto normal = Wide(hit->normal);
                bool duplicate = false;
                for (unsigned i = 0; i < overlapCount; ++i) {
                    const auto alignment = Dot(normal,overlapNormals[i]);
                    duplicate |= alignment > .99999;
                    trapped |= alignment < -.99999;
                }
                if (!duplicate) {
                    if (overlapCount == overlapNormals.size()) trapped = true;
                    else overlapNormals[overlapCount++] = normal;
                }
            }
            if (hit && (!nearest || hit->fraction < nearest->fraction ||
                (hit->fraction == nearest->fraction && hit->penetration > nearest->penetration))) {
                nearest = hit;
                nearestFace = n*(1/(std::max)(Length(n),epsilon));
            }
        }
        if (trapped) {
            // Opposed penetrations have no separating translation. Do not push
            // through the other face to escape a gap smaller than the body.
            ++result.contacts;
            result.limited = true;
            result.center = Narrow(p);
            return result;
        }
        if (!nearest) {
            p = end; result.center = Narrow(p);
            result.path[result.path_count++] = {result.center,false,false};
            return result;
        }
        ++result.contacts;
        const auto n = Wide(nearest->normal);
        if (std::abs(n.y) < .5 && !result.wall) result.wall_normal = Narrow(nearestFace);
        result.wall |= std::abs(n.y) < .5;
        result.ceiling |= n.y < -.5;
        if (nearest->penetration > 0) {
            p = p+n*(nearest->penetration+skin);
        } else {
            const double length = Length(remaining);
            const double fraction = (std::max)(0.0,nearest->fraction - skin/(std::max)(length,epsilon));
            p = p+remaining*fraction;
            remaining = remaining*(1-fraction);
            if (!slide) {
                result.center = Narrow(p);
                result.path[result.path_count++] = {result.center,std::abs(n.y)<.5,n.y<-.5};
                return result;
            }
            const double into = Dot(remaining,n);
            if (into < 0) remaining = remaining-n*into;
        }
        result.path[result.path_count++] = {Narrow(p),std::abs(n.y)<.5,n.y<-.5};
    }
    // Stop rather than applying unchecked motion after the work cap.
    result.limited = true;
    result.center = Narrow(p);
    return result;
}
} // namespace port::stage_body
