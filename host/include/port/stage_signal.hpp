#pragma once

#include "port/stage_spring.hpp"

#include <array>
#include <cstdint>

// Signal, SET id 0x25 (TObjSignal, "SIGNAL OBJECT"). Source observations (src/rel/signal_class.inc,
// signal_exec.cpp, signal_assets.cpp; stage01D signalCtor 0x46578, collision record .data 0x4B2C, rodata
// 0xB90..0xBD4):
// - Parameters "c": the sign kind in byte 0 (it picks the sign's texture).
// - Exec: the height is the placement height plus 0.8 * sin(frame counter << 8) (signalBobScale; a 256-frame
//   period); the model and the collision follow the position and the placement angles.
// - Collision: one record, owner kind 4, form 8 (capsule), centre (0, 0, 2), radius 4, axis half length 10,
//   record angles (0, 0, 0x4000): the capsule axis is turned from +y onto the placement's local -x, so it lies
//   level across the sign.
// Host simplifications, not retail parity: the capsule is solid only through the host push-out approximation
// (port::stage_object_solids; tilted form-8 records are not in the host collision engine); only the placement yaw turns it (Seaside Hill signals have no pitch or roll); the
// host generator frame number stands in for the game frame counter; the model, shadow and blinking are not drawn.
namespace port::stage_signal {
inline constexpr std::uint16_t kObjectId = 0x25;
inline constexpr float kBobScale = 0.8f, kRadius = 4, kHalfLength = 10, kCentreOffset = 2;
using Point = stage_spring::Point;
using Angles = stage_spring::Angles;

struct Parameters { std::uint8_t kind = 0; };
Parameters Decode(const std::array<std::uint8_t, 32>& payload);

// Bob offset for a frame counter: kBobScale * sin((counter << 8) as a 16-bit angle).
float Bob(std::uint64_t counter) noexcept;

struct Capsule { Point centre{}, axis{}; float radius = kRadius, half_length = kHalfLength; };

class Signal final {
public:
    Signal(Point position, Angles angles, Parameters parameters);
    // One Exec: the bobbed position for this frame counter.
    void Step(std::uint64_t counter) noexcept;
    const Point& Base() const noexcept { return base_; }
    const Point& Position() const noexcept { return position_; }
    const Angles& Rotation() const noexcept { return angles_; }
    const Parameters& Settings() const noexcept { return parameters_; }
    Capsule Collision() const noexcept;
private:
    Point base_{}, position_{};
    Angles angles_{};
    Parameters parameters_;
};
} // namespace port::stage_signal
