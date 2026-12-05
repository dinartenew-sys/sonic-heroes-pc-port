#pragma once

#include "port/ccl_shapes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace port::stage_ccl {
// Host-authored world of form-0/1/2/3/4/6/7/8/9/10/11 records, upright and
// unrotated, at fixed world positions. This connects the synthetic-expectation
// pair responses of port::ccl_shapes to a Team body; it is not a recovered SET or
// object factory and not retail parity. Yaw (rotation about +Y) of the partner
// is supported for 9/2, 9/3, 9/8 and 9/11 only (docs/COLLISION_SHAPES.md,
// "Rotated partners and moving platforms"); a yawed 9/4, 9/6 or 9/7 partner is
// reported as `unmodelled` and skipped. No carry: the reference pair handlers
// never read the partner owner's previous position, so a moving or rotating
// platform does not carry a rider here either. Not implemented: 9/5, 9/12,
// 9/13, tilted (X/Z) partners, crush policy, material mapping.
struct Record {
    int form = 2;               // partner form (0,1,2,3,4,6,7,8,9,10,11)
    ccl_shapes::Vec3 position{};
    ccl_shapes::Dims dims{};
    ccl_shapes::PushSide side{}; // partner owner kind, push/damage bytes, word4
    // Total partner yaw in 16-bit angle units (65536 per turn): partner owner
    // angle +0x70 plus record angle +0x28; the reference adds the two. A world
    // point is local rotated by +yaw: x' = c*x + s*z, z' = -s*x + c*z.
    std::uint16_t yaw = 0;
};
struct Result {
    bool reacted = false, moved = false, unmodelled = false;
    ccl_shapes::Vec3 position{};  // corrected form-9 centre
    std::uint16_t flags = 0;      // OR of the form-9 owner flag halfwords
};
class World final {
public:
    static constexpr std::size_t capacity = 32;
    // Returns false when full or the record has a non-finite value or unsupported form.
    bool Add(const Record& record) noexcept;
    std::size_t Size() const noexcept { return count_; }
    // Drops every record (a session rebuilds its world from live SET volumes each frame).
    void Clear() noexcept { count_ = 0; }
    const Record& At(std::size_t i) const noexcept { return records_[i]; }
    // Form-9 body: centre `center`, previous centre `previous`, radius `radius`.
    // Records are applied in insertion order against the running position.
    Result Resolve(ccl_shapes::Vec3 center, ccl_shapes::Vec3 previous, float radius,
                   const ccl_shapes::PushSide& body) const noexcept;
private:
    std::array<Record, capacity> records_{};
    std::size_t count_ = 0;
};
} // namespace port::stage_ccl
