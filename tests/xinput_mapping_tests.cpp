#include "port/xinput.hpp"

#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
std::uint64_t checks = 0, failures = 0;
void Check(bool condition, const char* message) {
    ++checks;
    if (!condition) {
        if (failures < 20) std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}
bool Same(const port::input::PadStatus& a, const port::input::PadStatus& b) {
    static_assert(sizeof(port::input::PadStatus) == 12);
    return std::memcmp(&a, &b, sizeof(a)) == 0;
}
int ExpectedAxis(int value) {
    // Independent magnitude/bit-shift expectation for signed truncation.
    const auto magnitude = static_cast<unsigned int>(value < 0 ? -value : value);
    const int scaled = static_cast<int>(magnitude >> 8);
    return value < 0 ? -scaled : scaled;
}
void ExhaustAxes() {
    port::xinput::Snapshot raw;
    raw.status = port::xinput::kSuccess;
    for (int value = -32768; value <= 32767; ++value) {
        raw.left_x = raw.left_y = raw.right_x = raw.right_y = static_cast<std::int16_t>(value);
        const auto mapped = port::xinput::Map(raw);
        const int expected = ExpectedAxis(value);
        Check(mapped.stick_x == expected, "Every left-X input obeys signed truncation");
        Check(mapped.stick_y == expected, "Every left-Y input preserves orientation and signed truncation");
        Check(mapped.substick_x == expected, "Every right-X input obeys signed truncation");
        Check(mapped.substick_y == expected, "Every right-Y input preserves orientation and signed truncation");
    }
    raw.left_x = -32768; raw.left_y = 32767; raw.right_x = -255; raw.right_y = 256;
    const auto distinct = port::xinput::Map(raw);
    Check(distinct.stick_x == -128 && distinct.stick_y == 127 && distinct.substick_x == 0 && distinct.substick_y == 1,
          "Distinct axis fields stay separate, with no circular dead zone or Y negation");
    raw.left_x = -256; raw.left_y = -1; raw.right_x = 1; raw.right_y = 255;
    const auto thresholds = port::xinput::Map(raw);
    Check(thresholds.stick_x == -1 && thresholds.stick_y == 0 && thresholds.substick_x == 0 && thresholds.substick_y == 0,
          "The exact asymmetric integer endpoint and zero region are preserved");
}
void ExhaustButtons() {
    port::xinput::Snapshot raw;
    raw.status = port::xinput::kSuccess;
    for (unsigned int mask = 0; mask <= 65535; ++mask) {
        raw.buttons = static_cast<std::uint16_t>(mask);
        // Numeric bit permutation is independent of the production named table.
        const auto expected = static_cast<std::uint16_t>(
            ((mask & 0xF000u) >> 4) | ((mask & 0x0010u) << 8) | ((mask & 0x0020u) >> 1) |
            ((mask & 0x0100u) >> 2) | ((mask & 0x0200u) >> 4) |
            ((mask & 0x0001u) << 3) | ((mask & 0x0002u) << 1) |
            ((mask & 0x0004u) >> 2) | ((mask & 0x0008u) >> 2));
        Check(port::xinput::Map(raw).buttons == expected, "Every raw button word translates by the declared named policy");
    }
    raw.buttons = 0x0cc0u;
    Check(port::xinput::Map(raw).buttons == 0, "Thumb, Guide and reserved bits have no automatic mapped button");
    raw.buttons = 0xf33fu;
    Check(port::xinput::Map(raw).buttons == 0x1f7fu, "All named buttons produce the exact GameCube-style diagnostic mask");
}
void ExhaustTriggers() {
    port::xinput::Snapshot raw;
    raw.status = port::xinput::kSuccess;
    for (unsigned int left = 0; left <= 255; ++left) {
        for (unsigned int right = 0; right <= 255; ++right) {
            raw.trigger_left = static_cast<std::uint8_t>(left);
            raw.trigger_right = static_cast<std::uint8_t>(right);
            const auto mapped = port::xinput::Map(raw);
            Check(mapped.trigger_left == left && mapped.trigger_right == right,
                  "Every independent trigger-byte pair passes unchanged before PADClamp");
        }
    }
    Check(port::xinput::Map(raw).analog_a == 0 && port::xinput::Map(raw).analog_b == 0,
          "Independent analog face values have an explicit zero host policy");
}
port::xinput::Snapshot Nonzero() {
    port::xinput::Snapshot raw;
    raw.status = port::xinput::kSuccess; raw.packet_number = 0xfedcba98u; raw.buttons = 0xffffu;
    raw.left_x = -32768; raw.left_y = 32767; raw.right_x = 30000; raw.right_y = -30000;
    raw.trigger_left = 255; raw.trigger_right = 123;
    return raw;
}
void ErrorsAndSlots() {
    auto raw = Nonzero();
    const auto connected = port::xinput::Map(raw);
    Check(connected.error == 0 && connected.buttons == 0x1f7fu, "Connected conversion is explicit");
    for (const std::uint32_t status : {port::xinput::kDeviceNotConnected, 5u, 87u, 0xffffffffu}) {
        raw.status = status;
        port::input::PadStatus empty{};
        empty.error = status == port::xinput::kDeviceNotConnected ? -1 : -3;
        Check(Same(port::xinput::Map(raw), empty), "Disconnect and unexpected errors clear stale controls and retain distinct PAD error kinds");
        Check(raw.status == status && raw.packet_number == 0xfedcba98u && raw.buttons == 0xffffu,
              "Pure conversion never rewrites its original Windows snapshot");
    }
    raw = {};
    raw.status = port::xinput::kSuccess;
    Check(Same(port::xinput::Map(raw), port::input::PadStatus{}), "Reconnect begins with current controls rather than stale previous values");
    port::xinput::Snapshots snapshots{};
    snapshots[0] = Nonzero();
    snapshots[1].status = port::xinput::kSuccess; snapshots[1].buttons = port::xinput::kB; snapshots[1].left_y = 4096;
    snapshots[2] = Nonzero(); snapshots[2].status = port::xinput::kDeviceNotConnected;
    snapshots[3] = Nonzero(); snapshots[3].status = 12345;
    const auto pads = port::xinput::Map(snapshots);
    for (std::size_t slot = 0; slot < pads.size(); ++slot)
        Check(Same(pads[slot], port::xinput::Map(snapshots[slot])), "All four mapped channels remain independent");
    Check(pads[0].stick_x == -128 && pads[1].stick_x == 0 && pads[1].stick_y == 16 &&
          pads[2].error == -1 && pads[3].error == -3, "Distinct four-slot controls and failures do not leak between slots");
    const auto normalized = port::input::Normalize(pads);
    Check(Same(normalized[2], pads[2]) && Same(normalized[3], pads[3]), "Original PADClamp preserves mapped failed channels exactly");
    Check(normalized[0].trigger_left == 150 && normalized[0].trigger_right == 93 &&
          normalized[1].stick_y == 1 && normalized[1].buttons == port::input::kButtonB,
          "Mapped raw controls actually pass through the separate original normalizer");
    Check(pads[0].trigger_left == 255 && pads[1].stick_y == 16, "Normalization does not modify the mapped snapshot");
    for (const std::size_t invalid : {std::size_t{4}, std::size_t{99}, (std::numeric_limits<std::size_t>::max)()}) {
        bool rejected = false;
        try { static_cast<void>(port::xinput::PollSlot(invalid)); }
        catch (const std::out_of_range&) { rejected = true; }
        Check(rejected, "Invalid XInput user index rejects before a real API call");
    }
}
} // namespace
int main() {
    ExhaustAxes(); ExhaustButtons(); ExhaustTriggers(); ErrorsAndSlots();
    std::cout << "Windows input mapping: 4 groups, " << checks << " checks, " << failures << " failures.\n";
    return failures == 0 ? 0 : 1;
}
