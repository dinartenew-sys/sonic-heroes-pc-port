#pragma once

#include "port/input.hpp"
#include "port/set_runtime.hpp"
#include "port/stage_locator.hpp"

#include <array>
#include <cstdint>

namespace port::stage_team {
struct State {
    // Role order is the locator formation vocabulary: speed, power, fly.
    std::array<set_runtime::Vec3, 3> positions{};
    std::uint8_t leader = 0;
    std::int32_t yaw = 0, last_switch = 0;
    std::uint64_t switches = 0;
};

class Team {
public:
    explicit Team(stage_locator::Start locator);
    // Caller supplies one normalized pad sample per 60 Hz simulation tick.
    void Step(const input::PadStatus& normalized);
    const State& Snapshot() const noexcept { return state_; }
private:
    State state_;
    std::int32_t start_yaw_ = 0;
    std::uint16_t previous_buttons_ = 0;
};
} // namespace port::stage_team
