#pragma once

#include "port/input.hpp"
#include "port/set_runtime.hpp"
#include "port/stage_locator.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace port::stage_ground { class Ground; }

namespace port::stage_team {
struct State {
    // Role order is the locator formation vocabulary: speed, power, fly.
    std::array<set_runtime::Vec3, 3> positions{};
    std::uint8_t leader = 0;
    std::int32_t yaw = 0, last_switch = 0;
    std::uint64_t switches = 0;
    bool terrain_enabled = false;
    std::array<bool, 3> grounded{};
    std::array<std::optional<std::uint32_t>, 3> ground_polygon{};
    std::array<float, 3> vertical_speed{};
    std::uint64_t jumps = 0, landings = 0, airborne_ticks = 0, void_recoveries = 0;
};

class Team {
public:
    // The optional immutable ground sampler must outlive this team.
    explicit Team(stage_locator::Start locator, const stage_ground::Ground* ground = nullptr);
    // Caller supplies one normalized pad sample per 60 Hz simulation tick.
    void Step(const input::PadStatus& normalized);
    const State& Snapshot() const noexcept { return state_; }
private:
    State state_;
    const stage_ground::Ground* ground_;
    std::array<set_runtime::Vec3, 3> spawn_positions_{};
    std::array<std::optional<std::uint32_t>, 3> spawn_polygons_{};
    std::uint8_t start_leader_ = 0;
    void MovePlanar(std::size_t role, float dx, float dz);
    void StepVertical(std::size_t role, bool jump);
    std::int32_t start_yaw_ = 0;
    std::uint16_t previous_buttons_ = 0;
};
} // namespace port::stage_team
