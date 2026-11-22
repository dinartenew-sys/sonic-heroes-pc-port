#include "port/xinput.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <Xinput.h>
#include <stdexcept>
#include <type_traits>

namespace port::xinput {
namespace {
static_assert(sizeof(DWORD) == sizeof(std::uint32_t) && sizeof(WORD) == sizeof(std::uint16_t));
static_assert(sizeof(SHORT) == sizeof(std::int16_t) && sizeof(BYTE) == sizeof(std::uint8_t));
static_assert(XUSER_MAX_COUNT == 4 && ERROR_SUCCESS == kSuccess && ERROR_DEVICE_NOT_CONNECTED == kDeviceNotConnected);
static_assert(kDpadUp == XINPUT_GAMEPAD_DPAD_UP && kDpadDown == XINPUT_GAMEPAD_DPAD_DOWN &&
              kDpadLeft == XINPUT_GAMEPAD_DPAD_LEFT && kDpadRight == XINPUT_GAMEPAD_DPAD_RIGHT);
static_assert(kStart == XINPUT_GAMEPAD_START && kBack == XINPUT_GAMEPAD_BACK &&
              kLeftThumb == XINPUT_GAMEPAD_LEFT_THUMB && kRightThumb == XINPUT_GAMEPAD_RIGHT_THUMB);
static_assert(kLeftShoulder == XINPUT_GAMEPAD_LEFT_SHOULDER && kRightShoulder == XINPUT_GAMEPAD_RIGHT_SHOULDER);
static_assert(kA == XINPUT_GAMEPAD_A && kB == XINPUT_GAMEPAD_B && kX == XINPUT_GAMEPAD_X && kY == XINPUT_GAMEPAD_Y);
using GetState = DWORD (WINAPI*)(DWORD, XINPUT_STATE*) WIN_NOEXCEPT;
static_assert(std::is_same_v<decltype(&XInputGetState), GetState>);

Snapshot Read(std::uint32_t slot) noexcept {
    XINPUT_STATE state{};
    Snapshot raw;
    raw.status = XInputGetState(slot, &state);
    if (raw.status != kSuccess) return raw;
    raw.packet_number = state.dwPacketNumber;
    raw.buttons = state.Gamepad.wButtons;
    raw.left_x = state.Gamepad.sThumbLX;
    raw.left_y = state.Gamepad.sThumbLY;
    raw.right_x = state.Gamepad.sThumbRX;
    raw.right_y = state.Gamepad.sThumbRY;
    raw.trigger_left = state.Gamepad.bLeftTrigger;
    raw.trigger_right = state.Gamepad.bRightTrigger;
    return raw;
}
} // namespace

Snapshot PollSlot(std::size_t slot) {
    if (slot >= 4) throw std::out_of_range("XInput user index must be zero through three.");
    return Read(static_cast<std::uint32_t>(slot));
}
Snapshots Poll() noexcept {
    Snapshots raw{};
    for (std::size_t slot = 0; slot < raw.size(); ++slot) raw[slot] = Read(static_cast<std::uint32_t>(slot));
    return raw;
}
} // namespace port::xinput
