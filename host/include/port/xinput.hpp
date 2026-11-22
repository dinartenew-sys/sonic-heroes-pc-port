#pragma once

#include "port/input.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace port::xinput {
// Windows API values are checked against the installed SDK in the backend.
constexpr std::uint32_t kSuccess = 0, kDeviceNotConnected = 1167;
enum Button : std::uint16_t {
    kDpadUp = 0x0001, kDpadDown = 0x0002, kDpadLeft = 0x0004, kDpadRight = 0x0008,
    kStart = 0x0010, kBack = 0x0020, kLeftThumb = 0x0040, kRightThumb = 0x0080,
    kLeftShoulder = 0x0100, kRightShoulder = 0x0200,
    kA = 0x1000, kB = 0x2000, kX = 0x4000, kY = 0x8000
};

// Portable value snapshot of documented XINPUT_STATE fields. A failed real
// poll retains only its Windows status; packet and gamepad fields are zero.
struct Snapshot {
    std::uint32_t status = kDeviceNotConnected;
    std::uint32_t packet_number = 0;
    std::uint16_t buttons = 0;
    std::int16_t left_x = 0, left_y = 0, right_x = 0, right_y = 0;
    std::uint8_t trigger_left = 0, trigger_right = 0;
};
using Snapshots = std::array<Snapshot, 4>;

// Authored mapping policy, before original PADClamp. Axes divide by 256 with
// truncation toward zero and no Y flip/dead zone. Triggers pass unchanged;
// analog A/B are zero. Named buttons map explicitly, LB/RB -> L/R, Back -> Z.
// Thumb clicks, Guide/reserved bits are ignored. Errors clear every PadStatus
// byte except signed error: disconnected -1, other Windows error -3.
input::PadStatus Map(const Snapshot& raw) noexcept;
input::Pads Map(const Snapshots& raw) noexcept;

// Real installed Windows SDK XInputGetState boundary, indices zero to three.
// PollSlot rejects other indices before calling Windows. No rumble/state writes.
Snapshot PollSlot(std::size_t slot);
Snapshots Poll() noexcept;
} // namespace port::xinput
