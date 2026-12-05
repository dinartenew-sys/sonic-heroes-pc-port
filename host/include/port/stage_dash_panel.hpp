#pragma once

#include "port/stage_spring.hpp"

#include <array>
#include <cstdint>
#include <optional>

// Dash panel, SET id 0x0B (TObjDashpanel). Source observations (src/rel/dashpanel_object.cpp,
// src/rel/obj_box_trigger.cpp, src/game/fn_800E0880.cpp, stage01D .rodata):
// - Parameters: f32 power and s16 no-control time ("fs"). The editor clamp limits power to -5..30 and the time
//   to 0..0x7FFF; the panel speed is 5 + power.
// - Each frame objBoxTrigger inverts the panel frame (yaw about Y, pitch about X, roll about Z, then the
//   placement). A player whose wait counter is 0 and whose point (fn_8003E2E4 kind 1) lies in the box
//   |x| <= 15, |y| <= 1, |z| <= 15 is dashed and waits 4; after the trigger every nonzero counter drops by 1.
// - The dash (fn_800E0880) sets action 3 with the time as no-control and writes local speed (speed, 0, 0)
//   turned by the action angles (x, 0x4000 - (yaw - 0x8000), z), the jump panel path with the yaw reversed.
// Host simplifications, not retail parity: the test point is the member's feet (kind 1 is unresolved, and the
// box is only 2 units thick); the player flag bit 1 test is not modelled; the turned speed keeps the jump
// panel's stage_spring::Orientation convention, with the roll passed through unverified. Carried objects,
// sound, voice and the dash effect are not modelled.
namespace port::stage_dash_panel {
inline constexpr std::uint16_t kObjectId = 0x0B;
inline constexpr float kHalfWidth = 15, kHalfHeight = 1, kHalfDepth = 15, kBias = 5;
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

class Panel final {
public:
    Panel(Point position, Angles angles, Parameters parameters);
    // Feet after this frame's movement, by role. A role already launched this frame (`already`) is skipped.
    std::array<std::optional<stage_spring::Launch>, 3> Step(const std::array<Point, 3>& feet,
                                                            const std::array<bool, 3>& already = {});
    Point Local(Point world) const noexcept; // Panel-box coordinates of a world point.
    bool Inside(Point world) const noexcept;
    const stage_spring::Launch& LaunchValue() const noexcept { return launch_; }
    const State& Snapshot() const noexcept { return state_; }
private:
    State state_;
    stage_spring::Basis rows_{}; // Box axes in world space.
    stage_spring::Launch launch_{};
};
} // namespace port::stage_dash_panel
