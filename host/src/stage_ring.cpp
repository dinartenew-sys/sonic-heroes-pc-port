#include "port/stage_ring.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

// Placement/count observations from the pinned revision-0 routines; collected
// bitmap semantics from Jovinull/sonicheroes, MIT, copyright (c) 2026 Jovinull,
// commit c1a87472d74ce6a82051d9340e4c4f1e32276c53. See docs/STAGE_RINGS.md.
namespace port::stage_ring {
namespace {
float Float(const std::uint8_t* p) {
    const std::uint32_t bits = (std::uint32_t(p[0])<<24) | (std::uint32_t(p[1])<<16) |
                               (std::uint32_t(p[2])<<8) | p[3];
    float value; std::memcpy(&value, &bits, sizeof(value)); return value;
}
void Validate(Parameters p) {
    if (p.kind > 3 || p.count > kMaxRings || !std::isfinite(p.length) || !std::isfinite(p.radius) ||
        p.length < 0 || p.length > 1000 || p.radius < 0 || p.radius > 1000 || (p.kind == 3 && p.radius == 0))
        throw std::invalid_argument("Invalid stationary ring parameters");
}
std::optional<double> Contact(const Motion& motion, Point ring) noexcept {
    // Authored pickup sphere: radius 8 around the member's foot + (0,4,0).
    // Solve entry along the resolved movement segment, including tangency.
    double a = 0, b = 0, c = 0;
    std::array<double,3> start{}, delta{};
    for (unsigned axis = 0; axis < 3; ++axis) {
        start[axis] = double(motion.before[axis]) + (axis == 1 ? 4 : 0) - ring[axis];
        delta[axis] = double(motion.after[axis]) - motion.before[axis];
        a += delta[axis]*delta[axis]; b += start[axis]*delta[axis]; c += start[axis]*start[axis];
    }
    if (c <= 64) return 0;
    if (a == 0 || b >= 0) return std::nullopt;
    // Compute perpendicular distance directly; b*b-a*c loses small near misses
    // for long segments. Then recover the sphere's entry on that same line.
    const double closest = -b/a;
    double distance = 0;
    for (unsigned axis=0;axis<3;++axis) {
        const double residual = std::fma(closest,delta[axis],start[axis]);
        distance += residual*residual;
    }
    if (distance > 64) return std::nullopt;
    const double entry = (std::max)(0.0, closest - std::sqrt((64-distance)/a));
    return entry <= 1 ? std::optional<double>(entry) : std::nullopt;
}
} // namespace
Parameters Decode(const std::array<std::uint8_t, 32>& p) {
    Parameters result{unsigned(p[0])*256+p[1], unsigned(p[2])*256+p[3], Float(p.data()+4), Float(p.data()+8)};
    Validate(result);
    result.count = (std::max)(1u, result.count);
    return result;
}
Group::Group(Point origin, Angles angles, Parameters p, Bitmap collected) : collected_(collected) {
    Validate(p);
    for (float v : origin) if (!std::isfinite(v)) throw std::invalid_argument("Invalid ring origin");
    count_ = (std::max)(1u,p.count);
    const auto basis = stage_spring::Orientation(angles);
    constexpr double tau = 6.2831853071795864769;
    for (unsigned i = 0; i < count_; ++i) {
        Point local{};
        const double fraction = count_ == 1 ? 0 : double(i)/(count_-1);
        if (p.kind == 1) local[2] = static_cast<float>(p.length*fraction);
        else if (p.kind == 2) {
            const double angle = tau*i/count_;
            local = {static_cast<float>(p.radius*std::sin(angle)), 0, static_cast<float>(p.radius*std::cos(angle))};
        } else if (p.kind == 3) {
            const double angle = p.length/double(p.radius)*fraction;
            local = {static_cast<float>(p.radius*(std::cos(angle)-1)), 0, static_cast<float>(-p.radius*std::sin(angle))};
        }
        auto& world = positions_[i];
        world = stage_spring::TransformVector(basis,local);
        for (unsigned axis = 0; axis < 3; ++axis) {
            world[axis] += origin[axis];
            if (!std::isfinite(world[axis])) throw std::invalid_argument("Ring arrangement overflow");
        }
    }
}
bool Group::Collected(unsigned i) const noexcept {
    return i < count_ && (collected_[i/32] & (std::uint32_t(1)<<(i%32))) != 0;
}
unsigned Group::Remaining() const noexcept {
    unsigned remaining = 0;
    for (unsigned i = 0; i < count_; ++i) if (!Collected(i)) ++remaining;
    return remaining;
}
Pickups Group::Step(const std::optional<std::array<Motion,3>>& motions) {
    Pickups result;
    if (!motions) return result;
    for (const auto& motion : *motions)
        if (!stage_spring::Valid(motion)) throw std::invalid_argument("Invalid ring contact motion");
    for (unsigned i = 0; i < count_; ++i) {
        if (Collected(i)) continue;
        std::optional<Pickup> first;
        for (unsigned role = 0; role < 3; ++role) {
            const auto t = Contact((*motions)[role],positions_[i]);
            if (t && (!first || *t < first->fraction)) first = Pickup{i,role,*t};
        }
        if (!first) continue;
        collected_[i/32] |= std::uint32_t(1)<<(i%32);
        result.values[result.count++] = *first;
    }
    return result;
}
void Counter::Credit(const Pickups& pickups) noexcept {
    for (unsigned i = 0; i < pickups.count; ++i) {
        if (rings < 999) ++rings;
        ++collected; ++members[pickups.values[i].member];
    }
}
void Counter::Add(unsigned amount) noexcept { rings = amount >= 999 || rings + amount > 999 ? 999 : rings + amount; }
} // namespace port::stage_ring
