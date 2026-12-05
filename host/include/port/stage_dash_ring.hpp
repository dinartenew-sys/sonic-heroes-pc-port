#pragma once

#include "port/stage_spring.hpp"

#include <array>
#include <cstdint>
#include <optional>

// Dash ring, SET id 0x0C (TObjDashring). Source observations (src/rel/dash_ring_edit.cpp,
// src/game/fn_800E0710.cpp; stage01D Exec 0xD678, trigger 0xD064, rodata 0x250..0x284):
// - Parameters: f32 power and s16 no-control time ("fs"); the editor clamp limits power to -5..30 and the time
//   to 0..0x7FFF. The speed is 5 + power.
// - Each frame the trigger inverts the ring frame (rotate about Z by angle z, then X by angle x, then Y by
//   angle y, then translate to the placement). A player whose wait counter is 0 and whose point
//   (fn_8003E2E4 kind 1) satisfies x*x + y*y <= 400 and -40 <= z <= 20 in that frame is launched and waits 4;
//   after the trigger every nonzero counter drops by 1.
// - The launch (fn_800E0710, action 0x28) takes local speed (speed cos x, speed sin x, 0) (fn_800D7AE4 and
//   fn_800D7B00 are cosine and sine) and the angles (0, y, 0), turned as the jump panel's launch:
//   stage_spring::Orientation({0, y - 0x4000, 0}).
// Host simplifications, not retail parity: the test point is the member's feet (kind 1 is unresolved); the
// team-mode branch that also gives the two other members a wait (fn_80091FAC/fn_80091F54) and the carried
// object pass (radius 25, z -45..25) are not modelled; the member then flies straight along the launch for the
// no-control time and then falls (Team::LaunchDashRing), not the unrecovered action 0x28 motion. Sound, rumble, effects and graphics are not modelled.
namespace port::stage_dash_ring {
inline constexpr std::uint16_t kObjectId = 0x0C;
inline constexpr float kRadius = 20, kBack = -40, kFront = 20, kBias = 5;
inline constexpr float kMinPower = -5, kMaxPower = 30, kMaxSpeed = kBias + kMaxPower;
inline constexpr std::int8_t kWaitFrames = 4;
using Point = stage_spring::Point;
using Angles = stage_spring::Angles;

struct Parameters { float speed = kBias; std::uint16_t time = 0; };
// Explicit big-endian SET payload: f32 power, s16 time; both clamped as the editor clamp does.
Parameters Decode(const std::array<std::uint8_t, 32>& payload);

struct State {
    Point position{};
    Angles angles{};
    std::array<std::int8_t, 3> wait{};
    std::uint64_t launches = 0;
};

class Ring final {
public:
    Ring(Point position, Angles angles, Parameters parameters);
    // Feet after this frame's movement, by role. A role already launched this frame (`already`) is skipped.
    std::array<std::optional<stage_spring::Launch>, 3> Step(const std::array<Point, 3>& feet,
                                                            const std::array<bool, 3>& already = {});
    Point Local(Point world) const noexcept; // Ring-frame coordinates of a world point.
    bool Inside(Point world) const noexcept;
    const stage_spring::Launch& LaunchValue() const noexcept { return launch_; }
    const State& Snapshot() const noexcept { return state_; }
private:
    State state_;
    stage_spring::Basis rows_{}; // Ring axes in world space.
    stage_spring::Launch launch_{};
};
} // namespace port::stage_dash_ring
