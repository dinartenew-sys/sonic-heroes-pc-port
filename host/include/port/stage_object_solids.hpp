#pragma once

#include "port/stage_ccl.hpp"
#include "port/stage_spring.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

// Solid route objects: breakable walls (SET 0x104), item boxes (0x18) and signals (0x25).
// Source records (stage01D .data; bytes kind, form, push, damage; word4; centre; dims; record angles):
// - wall 0xAC2C: 0x13, form 4 (box), 0xFF, 0x00; 0x2400; (0, 25, 0); half extents 25, 25, 25; owner kind 5.
// - item box 0x3D14: 0x15, form 0 (sphere), 0xFF, 0xE0; 0; (0, 9, 0); radius 8; owner kind 5. A box with
//   settings flag 1 is not solid.
// - signal 0x4B2C: 0x00, form 8 (capsule), 0xFF, 0xE0; 0x04000000; (0, 0, 2); radius 4, half length 10;
//   record angles (0, 0, 0x4000); owner kind 4.
// Exact path: an unrotated wall and every item box are records in the host pair engine (port::stage_ccl), which
// runs the interpreter-checked 9/4 and 9/0 responses.
// Host approximation, not reference behaviour: the engine does not model yawed 9/4 or tilted partners
// (docs/COLLISION_SHAPES.md, "Rotated partners and moving platforms"), so a rotated wall and every signal are
// pushed out geometrically instead: the body sphere moves along the shortest way out of the oriented box or the
// capsule, ending kInside within it so inclusive contact tests (the wall's break test) still see the touch.
// The signal's word4 0x04000000 single-axis push, wall word4 0x2400 and the item box centre's rotation by the
// placement angles (the host uses 9 straight up, as its opening contact does) are not modelled.
namespace port::stage_object_solids {
using Vec3 = ccl_shapes::Vec3;
using Point = stage_spring::Point;
using Angles = stage_spring::Angles;

inline constexpr float kInside = 0.01f;
inline constexpr float kWallHalf = 25, kWallCentreY = 25;
inline constexpr float kBoxRadius = 8, kBoxCentreY = 9;
inline constexpr ccl_shapes::PushSide kWallSide{5, 0xFF, 0x00, 0x2400};
inline constexpr ccl_shapes::PushSide kBoxSide{5, 0xFF, 0xE0, 0};

struct OrientedBox {
    Vec3 centre{};
    std::array<Vec3, 3> axes{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}}; // Local x, y, z in world space (orthonormal).
    Vec3 half{};
};
struct Capsule { Vec3 centre{}, axis{0, 1, 0}; float radius = 0, half_length = 0; }; // axis: unit length

struct Result {
    bool moved = false;
    bool above = false; // The push pointed mostly up (the body rests on top).
    Vec3 position{};
};

// Host-authored solids, applied in insertion order against the running body centre.
class World final {
public:
    static constexpr std::size_t capacity = 64;
    void Clear() noexcept { count_ = 0; }
    // Returns false when full or a value is not finite, a size is negative or an axis is not unit length.
    bool Add(const OrientedBox& box) noexcept;
    bool Add(const Capsule& capsule) noexcept;
    std::size_t Size() const noexcept { return count_; }
    Result Resolve(Vec3 centre, float radius) const noexcept;
private:
    struct Entry { bool capsule = false; OrientedBox box; Capsule cap; };
    std::array<Entry, capacity> entries_{};
    std::size_t count_ = 0;
};

// True when all three placement angles are zero (mod 65536).
bool Upright(const Angles& angles) noexcept;
// Engine record of an unrotated wall at `position`.
stage_ccl::Record WallRecord(Point position) noexcept;
// The wall's box in world space for any placement rotation.
OrientedBox WallBox(Point position, const Angles& angles) noexcept;
// Engine record of an item box at `position` (centre 9 straight above it).
stage_ccl::Record BoxRecord(Point position) noexcept;
} // namespace port::stage_object_solids
