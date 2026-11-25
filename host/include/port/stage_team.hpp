#pragma once

#include "port/input.hpp"
#include "port/set_runtime.hpp"
#include "port/stage_locator.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace port::stage_ground { class Ground; }

namespace port::stage_team {
// Host-authored role actions; these are not reconstructed retail dispatch.
enum class Action { None, SpeedDash, PowerStrike, Flight };
inline constexpr std::uint32_t kDashTicks = 18, kStrikeTicks = 30, kFlightTicks = 90;
const char* ActionName(Action action) noexcept;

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
    // Automatic follower takeoffs are separate from the controlled jump count.
    std::array<std::uint64_t,3> companion_jumps{};
    std::array<bool,3> pending_companion_jump{};
    // Grounded companions can retrace the leader when a formation step is unsafe.
    std::array<bool,3> following_route{};
    std::array<std::uint64_t,3> route_ticks{}, route_wait_ticks{};
    std::uint32_t route_points = 0;
    Action action = Action::None;
    std::uint32_t action_tick = 0, flight_remaining = kFlightTicks;
    bool strike_active = false;
    std::array<std::uint64_t, 3> action_starts{}, action_ticks{};
    std::array<std::uint64_t, 3> wall_contacts{}, ceiling_contacts{};
    std::uint64_t body_limits = 0;
    std::array<std::uint64_t, 3> spring_launches{};
    std::array<std::uint16_t, 3> spring_no_control{};
    std::array<set_runtime::Vec3,3> spring_planar_velocity{};
    std::array<bool,3> spring_airborne{};
};

inline constexpr float kTargetHalfExtent = 3.0f;
struct BreakableTarget {
    std::array<float,3> position{};
    bool broken = false;
    std::uint64_t hit_frame = 0;

    void ApplyStrike(const State& team, const stage_ground::Ground& ground, std::uint64_t frame);
};

class Team {
public:
    // The optional immutable ground sampler must outlive this team.
    explicit Team(stage_locator::Start locator, const stage_ground::Ground* ground = nullptr);
    // Caller supplies one normalized pad sample per 60 Hz simulation tick.
    void Step(const input::PadStatus& normalized);
    // Task contact response: starts a directional impulse at the current feet.
    // Existing wall/ceiling/landing sweeps integrate it on subsequent ticks.
    void LaunchSpring(std::size_t role, stage_spring::Launch impulse);
    BreakableTarget PlaceStrikeTarget() const;
    const State& Snapshot() const noexcept { return state_; }
private:
    State state_;
    const stage_ground::Ground* ground_;
    std::array<set_runtime::Vec3, 3> spawn_positions_{};
    std::array<std::optional<std::uint32_t>, 3> spawn_polygons_{};
    std::uint8_t start_leader_ = 0;
    void MovePlanar(std::size_t role, float dx, float dz);
    void StepGravity(std::size_t role);
    void StepSpring(std::size_t role);
    void MoveAirborne(std::size_t role, float speed);
    void BeginJump(std::size_t role, bool companion);
    void QueueCompanionJumps(set_runtime::Vec3 takeoff, set_runtime::Vec3 direction);
    void ClearCompanionJumps() noexcept;
    bool ConsumeCompanionJump(std::size_t role, set_runtime::Vec3 step);
    struct JumpCue {
        set_runtime::Vec3 takeoff{}, direction{};
        unsigned remaining = 0;
    };
    std::array<JumpCue,3> jump_cues_{};
    std::array<set_runtime::Vec3,3> air_planar_{};
    bool CanWalk(set_runtime::Vec3 from, set_runtime::Vec3 to, bool match_height) const;
    set_runtime::Vec3 GroundFollowerStep(std::size_t role, set_runtime::Vec3 target,
                                        set_runtime::Vec3 step);
    void ClearGroundRoute() noexcept;
    void RecordGroundRoute();
    static constexpr std::size_t routeCapacity = 512;
    std::array<set_runtime::Vec3,routeCapacity> route_{};
    std::uint64_t route_begin_ = 0, route_end_ = 0;
    std::array<std::uint64_t,3> route_cursor_{};
    void CancelAction() noexcept;
    bool MoveBody(std::size_t role, set_runtime::Vec3 delta, bool slide);
    std::int32_t start_yaw_ = 0;
    std::uint16_t previous_buttons_ = 0;
};
} // namespace port::stage_team
