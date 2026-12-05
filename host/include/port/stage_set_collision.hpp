#pragma once

#include "port/set_collision.hpp"
#include "port/stage_ccl.hpp"
#include "port/stage_spring.hpp"

#include <array>
#include <cstdint>
#include <optional>

// Collision volume, SET id 0x50 (TObjSetCollision). Source observations (src/rel/set_collision_object.cpp;
// stage01D setCollisionCtor 0x5AFC, record templates .data 0x8A8):
// - Parameters: shape (0 sphere, 1 cylinder, 2 rectangle, 3 cylinder XZ) and SizeX/Y/Z (port::set_collision).
// - In the game (not the editor) the constructor builds one collision record, owner kind 4, from template
//   `shape`, or `shape + 3` when a cylinder or rectangle has any nonzero placement angle, then writes SizeX/Y/Z
//   into the record dimensions (+0x14..+0x1C) and recomputes the range. No model is made outside the editor.
//   Templates (kind, form, push, damage; word4): 0 sphere form 0, 1 cylinder form 1, 2 rectangle form 4,
//   3 cylinder XZ form 3 (word4 0x08000000), 4 turned cylinder form 3, 5 turned rectangle form 7; all
//   push 0xFF and damage 0xE0, centred on the placement.
// Host simplifications, not retail parity: the record is a fixed partner in the host pair engine
// (port::stage_ccl), so only placements without pitch or roll are solid; a pitched or rolled volume is reported
// as unmodelled and adds nothing. The yaw is passed as the record yaw, which the engine turns for forms 2, 3, 8
// and 11 only.
namespace port::stage_set_collision {
inline constexpr std::uint16_t kObjectId = 0x50;
inline constexpr std::uint8_t kOwnerKind = 4, kPushByte = 0xFF, kDamageByte = 0xE0;
using Point = stage_spring::Point;
using Angles = stage_spring::Angles;
using Parameters = set_collision::Parameters;

struct Template { std::uint8_t index = 0; int form = 0; std::uint32_t word4 = 0; };
// The template the constructor picks for a shape and the placement angles.
Template Pick(set_collision::Shape shape, const Angles& angles) noexcept;

class Volume final {
public:
    Volume(Point position, Angles angles, Parameters parameters);
    const Template& Chosen() const noexcept { return template_; }
    // The engine record, or nothing when the placement is pitched or rolled (not modelled).
    const std::optional<stage_ccl::Record>& Record() const noexcept { return record_; }
    const Point& Position() const noexcept { return position_; }
    const Angles& Rotation() const noexcept { return angles_; }
    const Parameters& Settings() const noexcept { return parameters_; }
private:
    Point position_{};
    Angles angles_{};
    Parameters parameters_;
    Template template_;
    std::optional<stage_ccl::Record> record_;
};
} // namespace port::stage_set_collision
