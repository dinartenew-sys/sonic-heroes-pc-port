#pragma once

#include "port/stage_spring.hpp"

#include <array>
#include <cstdint>
#include <optional>

// Jump panel, SET id 0x0F (TObjJumppanel). Source observations (src/rel/jump_panel_*.cpp, stage01D .rodata):
// - Parameters: two floats and an s16 ("ffs"); the speeds are 5 + each float (jumpPanelBias), the s16 is the
//   jump time, passed to the launch and stored as the player's no-control value.
// - Each frame (JumppanelPlayer) the panel's frame is rotated about X by (angle x - 0x1200) and about Y by the
//   placement yaw, then translated to the placement. A player whose point (fn_8003E2E4 kind 1) lies in the
//   local box |x| <= 20, |y| <= 3, -5 <= z <= 50 and whose wait counter is 0 is launched and waits 4 frames.
// - The launch (fn_800E04F4) writes local speed (horizontal, vertical, 0) and turns it by the action angles
//   (x, 0x4000 - yaw, 0) through fn_8003E9B4, i.e. stage_spring::Orientation({x, yaw - 0x4000, 0}).
// Host simplifications, not retail parity: the test point is the member's feet (kind 1 is unresolved; the box
// is 6 units thick, so a raised body centre would miss it); the wait counter counts down at the start of each
// panel frame (the decrement site is not recovered); negative jump times become 0; speeds above the team's
// 15-unit impulse limit are rejected; the launch gravity is 2·vy/time, so the arc returns to launch height
// when the jump time ends (host policy, retail launched gravity unread). Sleds, sound and rumble are not modelled.
namespace port::stage_jump_panel {
inline constexpr std::uint16_t kObjectId = 0x0F;
inline constexpr std::int32_t kPitchOffset = -0x1200; // jumpPanelPitchOffset, -25.3125 degrees
inline constexpr float kHalfWidth = 20, kHalfHeight = 3, kFront = 50, kBack = -5, kBias = 5;
inline constexpr std::int8_t kWaitFrames = 4;
using Point = stage_spring::Point;
using Angles = stage_spring::Angles;

struct Parameters { float speed_h = kBias, speed_v = kBias; std::int16_t time = 0; };
// Explicit big-endian SET payload: f32 horizontal, f32 vertical, s16 time.
Parameters Decode(const std::array<std::uint8_t, 32>& payload);

struct State {
    Point position{};
    Angles angles{}; // angle z is forced to 0, as the constructor does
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
    std::array<std::array<double, 3>, 3> rows_{}; // Box axes in world space.
    stage_spring::Launch launch_{};
};
} // namespace port::stage_jump_panel
