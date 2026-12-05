#include "port/stage_object_solids.hpp"

#include <algorithm>
#include <cmath>

namespace port::stage_object_solids {
namespace {
// A body already within this of its pushed-out place stays put (float rounding of the last push).
constexpr float kSettled = 1e-3f;
bool Finite(const Vec3& v) noexcept { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
float Dot(const Vec3& a, const Vec3& b) noexcept { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 Add3(const Vec3& a, const Vec3& b) noexcept { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 Sub(const Vec3& a, const Vec3& b) noexcept { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 Scale(const Vec3& a, float s) noexcept { return {a.x * s, a.y * s, a.z * s}; }
bool Unit(const Vec3& v) noexcept { return Finite(v) && std::fabs(Dot(v, v) - 1) <= 1e-3f; }
bool Above(const Vec3& from, const Vec3& to) noexcept {
    const Vec3 d = Sub(to, from);
    const float len = std::sqrt(Dot(d, d));
    return len > 0 && d.y > 0.7f * len;
}

bool PushBox(const OrientedBox& b, float radius, Vec3& c) noexcept {
    const Vec3 d = Sub(c, b.centre);
    const float half[3] = {b.half.x, b.half.y, b.half.z};
    float l[3], q[3];
    bool inside = true;
    for (unsigned i = 0; i < 3; ++i) {
        l[i] = Dot(d, b.axes[i]);
        q[i] = std::clamp(l[i], -half[i], half[i]);
        if (std::fabs(l[i]) > half[i]) inside = false;
    }
    if (inside) {
        // Centre within the box: leave through the nearest face.
        unsigned axis = 0;
        for (unsigned i = 1; i < 3; ++i)
            if (half[i] - std::fabs(l[i]) < half[axis] - std::fabs(l[axis])) axis = i;
        l[axis] = std::copysign(half[axis] + radius - kInside, l[axis] == 0 ? 1.0f : l[axis]);
    } else {
        const float v[3] = {l[0] - q[0], l[1] - q[1], l[2] - q[2]};
        const float dist = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        if (!(dist < radius - kInside - kSettled)) return false;
        for (unsigned i = 0; i < 3; ++i) l[i] = q[i] + v[i] / dist * (radius - kInside);
    }
    c = Add3(b.centre, Add3(Scale(b.axes[0], l[0]), Add3(Scale(b.axes[1], l[1]), Scale(b.axes[2], l[2]))));
    return true;
}

bool PushCapsule(const Capsule& k, float radius, Vec3& c) noexcept {
    const Vec3 d = Sub(c, k.centre);
    const float t = std::clamp(Dot(d, k.axis), -k.half_length, k.half_length);
    const Vec3 p = Sub(d, Scale(k.axis, t));
    const float dist = std::sqrt(Dot(p, p)), reach = k.radius + radius;
    if (!(dist < reach - kInside - kSettled)) return false;
    Vec3 dir;
    if (dist > 1e-6f) dir = Scale(p, 1 / dist);
    else {
        // On the axis: leave upwards (perpendicular to the axis), or along x for an upright capsule.
        dir = Sub({0, 1, 0}, Scale(k.axis, k.axis.y));
        if (Dot(dir, dir) < 1e-6f) dir = Sub({1, 0, 0}, Scale(k.axis, k.axis.x));
        dir = Scale(dir, 1 / std::sqrt(Dot(dir, dir)));
    }
    c = Add3(k.centre, Add3(Scale(k.axis, t), Scale(dir, reach - kInside)));
    return true;
}
} // namespace

bool World::Add(const OrientedBox& box) noexcept {
    if (count_ >= capacity || !Finite(box.centre) || !Finite(box.half) || box.half.x < 0 || box.half.y < 0 ||
        box.half.z < 0)
        return false;
    for (const auto& a : box.axes) if (!Unit(a)) return false;
    Entry& e = entries_[count_++];
    e.capsule = false;
    e.box = box;
    return true;
}

bool World::Add(const Capsule& capsule) noexcept {
    if (count_ >= capacity || !Finite(capsule.centre) || !Unit(capsule.axis) || !std::isfinite(capsule.radius) ||
        !std::isfinite(capsule.half_length) || capsule.radius < 0 || capsule.half_length < 0)
        return false;
    Entry& e = entries_[count_++];
    e.capsule = true;
    e.cap = capsule;
    return true;
}

Result World::Resolve(Vec3 centre, float radius) const noexcept {
    Result out;
    out.position = centre;
    if (!Finite(centre) || !std::isfinite(radius) || radius <= kInside) return out;
    for (std::size_t i = 0; i < count_; ++i) {
        const Entry& e = entries_[i];
        Vec3 next = out.position;
        if (!(e.capsule ? PushCapsule(e.cap, radius, next) : PushBox(e.box, radius, next))) continue;
        out.above |= Above(out.position, next);
        out.position = next;
        out.moved = true;
    }
    return out;
}

bool Upright(const Angles& angles) noexcept {
    return (angles[0] & 0xffff) == 0 && (angles[1] & 0xffff) == 0 && (angles[2] & 0xffff) == 0;
}

stage_ccl::Record WallRecord(Point position) noexcept {
    stage_ccl::Record r;
    r.form = 4;
    r.position = {position[0], position[1] + kWallCentreY, position[2]};
    r.dims = {kWallHalf, kWallHalf, kWallHalf};
    r.side = kWallSide;
    return r;
}

OrientedBox WallBox(Point position, const Angles& angles) noexcept {
    const auto basis = stage_spring::Orientation(angles);
    OrientedBox b;
    const Point up = stage_spring::TransformVector(basis, {0, kWallCentreY, 0});
    b.centre = {position[0] + up[0], position[1] + up[1], position[2] + up[2]};
    for (unsigned i = 0; i < 3; ++i)
        b.axes[i] = {static_cast<float>(basis[i][0]), static_cast<float>(basis[i][1]), static_cast<float>(basis[i][2])};
    b.half = {kWallHalf, kWallHalf, kWallHalf};
    return b;
}

stage_ccl::Record BoxRecord(Point position) noexcept {
    stage_ccl::Record r;
    r.form = 0;
    r.position = {position[0], position[1] + kBoxCentreY, position[2]};
    r.dims = {kBoxRadius, 0, 0};
    r.side = kBoxSide;
    return r;
}
} // namespace port::stage_object_solids
