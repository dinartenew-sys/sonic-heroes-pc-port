#pragma once

#include <array>
#include <cstdint>

namespace port::input {
// GameCube-style diagnostic button vocabulary. Mapping a Windows control to
// these bits is authored host policy, separate from original normalization.
inline constexpr std::uint16_t kButtonLeft = 0x0001, kButtonRight = 0x0002;
inline constexpr std::uint16_t kButtonDown = 0x0004, kButtonUp = 0x0008, kButtonZ = 0x0010;
inline constexpr std::uint16_t kButtonR = 0x0020, kButtonL = 0x0040;
inline constexpr std::uint16_t kButtonA = 0x0100, kButtonB = 0x0200;
inline constexpr std::uint16_t kButtonX = 0x0400, kButtonY = 0x0800, kButtonStart = 0x1000;

struct PadStatus {
    std::uint16_t buttons = 0;
    std::int8_t stick_x = 0, stick_y = 0, substick_x = 0, substick_y = 0;
    std::uint8_t trigger_left = 0, trigger_right = 0, analog_a = 0, analog_b = 0;
    std::int8_t error = 0;
    std::uint8_t reserved = 0;
};
using Pads = std::array<PadStatus, 4>;

// Execute unchanged original PADClamp on owned native copies of four records.
// Nonzero-error records are preserved. Buttons, analog A/B and reserved bytes
// are preserved for every record. The caller's raw frame is never modified.
// Feed raw frames: the source's dead-zone subtraction is not idempotent.
Pads Normalize(const Pads& raw) noexcept;
} // namespace port::input
