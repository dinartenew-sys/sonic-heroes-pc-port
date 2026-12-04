#include "port/ccl_owner.hpp"

#include <algorithm>
#include <cmath>

namespace port::ccl_owner {
namespace {
float Extent(int form, const ccl_shapes::Dims& d) noexcept {
    switch (form) {
    case 0: return d.a;
    case 8: return d.a + d.b;
    case 1: case 2: case 3: case 10: case 11: return std::sqrt(d.a * d.a + d.b * d.b);
    default: return std::sqrt(d.a * d.a + d.b * d.b + d.c * d.c);
    }
}
} // namespace

void Owner::CalcRange() noexcept {
    float m = 0.0f;
    for (std::size_t i = 0; i < count_; ++i) {
        const Shape& s = shapes_[i];
        const float c = std::sqrt(s.center.x * s.center.x + s.center.y * s.center.y + s.center.z * s.center.z);
        m = std::max(m, c + Extent(s.form, s.dims));
    }
    range_ = m < 0.1f ? 25.0f : 1.01f * m;
}

int Owner::Init(const Shape* shapes, std::size_t count, std::uint8_t kind) noexcept {
    if (!shapes || count == 0 || count > kMaxShapes) return -1;
    std::copy(shapes, shapes + count, shapes_.begin());
    count_ = count;
    flags_ = static_cast<std::uint16_t>(flags_ | kFlagOwnsShapes);
    if (kind == 2 || kind == 3 || kind == 7) flags_ = static_cast<std::uint16_t>(flags_ | kFlagKindExtra);
    kind_ = kind;
    ClearInfo();
    CalcRange();
    return 0;
}

void Owner::ClearInfo() noexcept {
    hit_count_ = 0;
    flags_ = static_cast<std::uint16_t>(flags_ & ~kEntryClearedFlags);
    for (std::size_t i = 0; i < count_; ++i) shapes_[i].damage_byte &= static_cast<std::uint8_t>(~0x10u);
}

void Owner::EditShape(std::size_t i, const Shape& s) noexcept {
    if (i >= count_) return;
    shapes_[i] = s;
    CalcRange();
}

int Owner::Free() noexcept {
    int reached_zero = 0;
    for (std::size_t i = 0; i < count_; ++i)
        if (shapes_[i].reactor_refs > 0 && --shapes_[i].reactor_refs <= 0) ++reached_zero;
    if (flags_ & kFlagOwnsShapes) {
        count_ = 0;
        flags_ = static_cast<std::uint16_t>(flags_ & ~kFlagOwnsShapes);
    }
    return reached_zero;
}

bool Registry::Entry(Owner& owner) noexcept {
    owner.ClearInfo();
    const int k = owner.kind();
    if (k >= kKindCount) return false;
    auto& list = lists_[static_cast<std::size_t>(k)];
    if (list.size() >= kListCap[static_cast<std::size_t>(k)]) return false;
    list.push_back(&owner);
    return true;
}

void Registry::BeginFrame() noexcept {
    saved2_ = lists_[2].size();
    saved3_ = lists_[3].size();
    for (auto& l : lists_) l.clear();
}

bool UpdateFromParent(Owner& owner, Registry& registry, bool running, const Pose* parent) noexcept {
    if (running && parent) {
        owner.pose.previous = owner.pose.position;
        owner.pose.position = parent->position;
        owner.pose.angle_x = parent->angle_x;
        owner.pose.angle_y = parent->angle_y;
        owner.pose.angle_z = parent->angle_z;
        return registry.Entry(owner);
    }
    owner.ClearInfo();
    return false;
}

ExportStats ExportToWorld(const Registry& registry, std::uint32_t kind_mask, const Owner* exclude,
                          stage_ccl::World& world) noexcept {
    ExportStats st;
    for (int k = 0; k < kKindCount; ++k) {
        if (!(kind_mask & (1u << k))) continue;
        for (const Owner* o : registry.List(k)) {
            if (o == exclude) continue;
            for (std::size_t i = 0; i < o->shape_count(); ++i) {
                const Shape& s = o->shape(i);
                if (s.word4 & kWord4SkipPair) { ++st.skipped_pair_bit; continue; }
                const bool fixed = (s.word4 & (kWord4WorldSpace | kWord4AddOffset)) != 0;
                const bool owner_turns = !fixed;
                if (s.angle_x || s.angle_z || (owner_turns && (o->pose.angle_x || o->pose.angle_z))) {
                    ++st.skipped_tilt;
                    continue;
                }
                const std::uint16_t oy = owner_turns ? o->pose.angle_y : 0;
                stage_ccl::Record r;
                r.form = s.form;
                r.dims = s.dims;
                r.side = {o->kind(), s.push_byte, s.damage_byte, s.word4};
                r.yaw = static_cast<std::uint16_t>(oy + s.angle_y);
                ccl_shapes::Vec3 c = s.center;
                if (s.word4 & kWord4WorldSpace) {
                    r.position = c;
                } else {
                    if (oy) {
                        const double t = static_cast<double>(oy) * (6.283185307179586 / 65536.0);
                        const float sn = static_cast<float>(std::sin(t)), cs = static_cast<float>(std::cos(t));
                        c = {cs * c.x + sn * c.z, c.y, -sn * c.x + cs * c.z};
                    }
                    r.position = {o->pose.position.x + c.x, o->pose.position.y + c.y, o->pose.position.z + c.z};
                }
                if (world.Add(r)) ++st.added; else ++st.rejected;
            }
        }
    }
    return st;
}
} // namespace port::ccl_owner
