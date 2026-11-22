#include "port/xinput.hpp"

namespace port::xinput {
namespace {
std::int8_t Axis(std::int16_t value) noexcept {
    return static_cast<std::int8_t>(static_cast<int>(value) / 256);
}
} // namespace

input::PadStatus Map(const Snapshot& raw) noexcept {
    input::PadStatus mapped{};
    if (raw.status != kSuccess) {
        mapped.error = raw.status == kDeviceNotConnected ? -1 : -3;
        return mapped;
    }
    struct Translation { std::uint16_t windows, gamecube; };
    constexpr Translation buttons[] = {
        {kDpadUp, input::kButtonUp}, {kDpadDown, input::kButtonDown},
        {kDpadLeft, input::kButtonLeft}, {kDpadRight, input::kButtonRight},
        {kStart, input::kButtonStart}, {kBack, input::kButtonZ},
        {kLeftShoulder, input::kButtonL}, {kRightShoulder, input::kButtonR},
        {kA, input::kButtonA}, {kB, input::kButtonB},
        {kX, input::kButtonX}, {kY, input::kButtonY}
    };
    for (const auto& translation : buttons)
        if (raw.buttons & translation.windows) mapped.buttons |= translation.gamecube;
    mapped.stick_x = Axis(raw.left_x);
    mapped.stick_y = Axis(raw.left_y);
    mapped.substick_x = Axis(raw.right_x);
    mapped.substick_y = Axis(raw.right_y);
    mapped.trigger_left = raw.trigger_left;
    mapped.trigger_right = raw.trigger_right;
    return mapped;
}

input::Pads Map(const Snapshots& raw) noexcept {
    input::Pads mapped{};
    for (std::size_t slot = 0; slot < raw.size(); ++slot) mapped[slot] = Map(raw[slot]);
    return mapped;
}
} // namespace port::xinput
