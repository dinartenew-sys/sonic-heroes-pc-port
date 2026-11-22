#include "port/input.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <type_traits>

// All inputs and mathematical expectations are authored. No hardware,
// controller recording, original game resource or proprietary SDK is needed.
namespace {
using port::input::PadStatus;
using port::input::Pads;
std::size_t checks = 0, failures = 0, frames = 0;
void Check(bool condition, const char* label) {
    ++checks;
    if (!condition) {
        if (failures < 12) std::cerr << "FAIL: " << label << '\n';
        ++failures;
    }
}
bool Equal(const Pads& first, const Pads& second) {
    // Explicit layout assertions in the bridge prove all 12 bytes are fields.
    static_assert(sizeof(PadStatus) == 12 && sizeof(Pads) == 48);
    return std::memcmp(first.data(), second.data(), sizeof(Pads)) == 0;
}

std::array<std::int8_t, 2> ExpectedStick(int x, int y, int deadZone, int maximum, int diagonal) {
    // Independent octagon construction: project the dead-zone-subtracted
    // absolute point into both first-quadrant half-planes, using an exact
    // rational radial scale. The source chooses a major-axis branch instead.
    const std::int64_t ax = (std::max)(std::abs(x) - deadZone, 0);
    const std::int64_t ay = (std::max)(std::abs(y) - deadZone, 0);
    const std::int64_t extent = static_cast<std::int64_t>(maximum) * diagonal;
    const std::int64_t planeX = diagonal * ax + (maximum - diagonal) * ay;
    const std::int64_t planeY = (maximum - diagonal) * ax + diagonal * ay;
    const std::int64_t divisor = (std::max)({extent, planeX, planeY});
    const int outputX = static_cast<int>(ax * extent / divisor) * (x < 0 ? -1 : 1);
    const int outputY = static_cast<int>(ay * extent / divisor) * (y < 0 ? -1 : 1);
    return {static_cast<std::int8_t>(outputX), static_cast<std::int8_t>(outputY)};
}
std::uint8_t ExpectedTrigger(std::uint8_t value) {
    return static_cast<std::uint8_t>((std::clamp)(static_cast<int>(value) - 30, 0, 150));
}
Pads Expected(const Pads& raw) {
    Pads expected = raw;
    for (auto& value : expected) {
        if (value.error != 0) continue;
        const auto stick = ExpectedStick(value.stick_x, value.stick_y, 15, 72, 40);
        const auto substick = ExpectedStick(value.substick_x, value.substick_y, 15, 59, 31);
        value.stick_x = stick[0]; value.stick_y = stick[1];
        value.substick_x = substick[0]; value.substick_y = substick[1];
        value.trigger_left = ExpectedTrigger(value.trigger_left);
        value.trigger_right = ExpectedTrigger(value.trigger_right);
    }
    return expected;
}
Pads Frame(int x, int y) {
    Pads raw{};
    for (std::size_t i = 0; i < raw.size(); ++i) {
        auto& value = raw[i];
        value.buttons = static_cast<std::uint16_t>(0x9000u + i * 0x1111u);
        value.stick_x = static_cast<std::int8_t>(x); value.stick_y = static_cast<std::int8_t>(y);
        value.substick_x = static_cast<std::int8_t>(y); value.substick_y = static_cast<std::int8_t>(x);
        value.trigger_left = static_cast<std::uint8_t>(x + 128); value.trigger_right = static_cast<std::uint8_t>(y + 128);
        value.analog_a = static_cast<std::uint8_t>((i * 67u + static_cast<unsigned int>(x + 128)) & 255u);
        value.analog_b = static_cast<std::uint8_t>((i * 37u + static_cast<unsigned int>(y + 128)) & 255u);
        value.reserved = static_cast<std::uint8_t>(0x39u + i * 13u);
    }
    return raw;
}
Pads Run(const Pads& raw, const char* label) {
    const Pads saved = raw;
    const auto actual = port::input::Normalize(raw);
    ++frames;
    Check(Equal(actual, Expected(saved)), label);
    Check(Equal(raw, saved), "Normalize preserves all caller bytes");
    return actual;
}

void ExhaustStickPairs() {
    for (int x = -128; x <= 127; ++x)
        for (int y = -128; y <= 127; ++y)
            Run(Frame(x, y), "exhaustive stick pair matches independent octagon expectation");
}
void ExhaustTriggers() {
    for (int trigger = 0; trigger <= 255; ++trigger) {
        auto raw = Frame(100, -80);
        for (std::size_t i = 0; i < raw.size(); ++i) {
            raw[i].trigger_left = static_cast<std::uint8_t>(trigger);
            raw[i].trigger_right = static_cast<std::uint8_t>(255 - trigger);
            raw[i].analog_a = static_cast<std::uint8_t>(trigger);
            raw[i].analog_b = static_cast<std::uint8_t>(255 - trigger);
            raw[i].reserved = static_cast<std::uint8_t>(trigger);
        }
        Run(raw, "every trigger byte in every channel, analog/reserved bytes preserved");
    }
}
void ExhaustErrorChannels() {
    for (int error = -128; error <= 127; ++error) {
        if (!error) continue;
        for (std::size_t channel = 0; channel < 4; ++channel) {
            auto raw = Frame(-128, 127);
            raw[channel].error = static_cast<std::int8_t>(error);
            const auto actual = Run(raw, "all nonzero errors skip only their own channel");
            Check(std::memcmp(&actual[channel], &raw[channel], sizeof(PadStatus)) == 0,
                  "error channel preserves entire record representation");
        }
    }
}
void SpecificContracts() {
    static_assert(std::is_trivially_copyable_v<PadStatus> && std::is_standard_layout_v<PadStatus>);
    static_assert(noexcept(port::input::Normalize(Pads{})));
    using namespace port::input;
    Check(kButtonLeft == 1 && kButtonRight == 2 && kButtonDown == 4 && kButtonUp == 8 && kButtonZ == 0x10 &&
          kButtonR == 0x20 && kButtonL == 0x40 && kButtonA == 0x100 && kButtonB == 0x200 &&
          kButtonX == 0x400 && kButtonY == 0x800 && kButtonStart == 0x1000,
          "public diagnostic button vocabulary is explicit");
    const auto zero = Run({}, "neutral four-record frame"); Check(Equal(zero, {}), "neutral frame stays neutral");
    auto raw = Frame(0, 0);
    raw[0] = {0xffff, 14, -15, 16, -16, 29, 30, 0xfa, 0xad, 0, 0xcc};
    raw[1] = {0x1fff, 15, -16, -15, 14, 31, 179, 0x13, 0x24, 0, 0xbb};
    raw[2] = {0xa55a, 127, 0, 0, -128, 180, 181, 0x35, 0x46, 0, 0xaa};
    raw[3] = {0x5aa5, 127, 127, -128, -128, 255, 0, 0x57, 0x68, 0, 0x99};
    const auto boundary = Run(raw, "named dead-zone, corner, axis, trigger and opaque-byte boundaries");
    Check(boundary[0].stick_x == 0 && boundary[0].stick_y == 0 && boundary[0].substick_x == 1 && boundary[0].substick_y == -1,
          "dead-zone boundary subtracts rather than merely gates");
    Check(boundary[2].stick_x == 72 && boundary[2].substick_y == -59 && boundary[3].stick_x == 40 && boundary[3].stick_y == 40 &&
          boundary[3].substick_x == -31 && boundary[3].substick_y == -31,
          "main/substick axial and diagonal caps differ");
    Check(boundary[0].trigger_left == 0 && boundary[0].trigger_right == 0 && boundary[1].trigger_left == 1 &&
          boundary[1].trigger_right == 149 && boundary[2].trigger_left == 150 && boundary[2].trigger_right == 150 &&
          boundary[3].trigger_left == 150, "trigger threshold and saturation boundaries");
    auto anchors = Frame(87, 0);
    anchors[0].substick_x = 74; anchors[0].substick_y = 0;
    anchors[1].stick_x = 55; anchors[1].stick_y = 55; anchors[1].substick_x = 46; anchors[1].substick_y = 46;
    anchors[2].stick_x = 127; anchors[2].stick_y = 16;
    const auto anchored = Run(anchors, "independently derived source-boundary anchor cases");
    Check(anchored[0].stick_x == 72 && anchored[0].substick_x == 59 &&
          anchored[1].stick_x == 40 && anchored[1].stick_y == 40 && anchored[1].substick_x == 31 &&
          anchored[1].substick_y == 31 && anchored[2].stick_x == 71 && anchored[2].stick_y == 0,
          "independent axial/corner/truncation anchor outputs");
    struct GuardedFrame { std::uint64_t before; Pads pads; std::uint64_t after; };
    GuardedFrame guarded{0xfedcba9876543210ull, raw, 0x0123456789abcdefull};
    Run(guarded.pads, "four distinct channels within guarded caller storage");
    Check(guarded.before == 0xfedcba9876543210ull && guarded.after == 0x0123456789abcdefull,
          "caller storage guards untouched");
    auto subtracted = Run(Frame(16, -16), "raw low magnitude frame");
    Check(subtracted[0].stick_x == 1 && port::input::Normalize(subtracted)[0].stick_x == 0,
          "contract identifies raw frames; double normalization subtracts again");
}
} // namespace
int main() {
    SpecificContracts(); ExhaustStickPairs(); ExhaustTriggers(); ExhaustErrorChannels();
    std::cout << checks << " authored input checks across " << frames << " frames; "
              << "65536 stick pairs for both profiles in all four channels; 256 trigger values; "
              << "255 nonzero errors in every channel; " << failures << " failures\n";
    return failures ? 1 : 0;
}
