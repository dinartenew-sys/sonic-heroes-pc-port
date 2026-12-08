#pragma once

#include "port/input.hpp"
#include "port/set_runtime.hpp"
#include "port/stage_locator.hpp"
#include "port/stage_surface.hpp"
#include "port/surface_material.hpp"
#include "port/stage_solids.hpp"
#include "port/stage_ccl.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace port::stage_ground { class Ground; }

namespace port::stage_team {
// Host-authored role actions; these are not reconstructed retail dispatch.
enum class Action { None, SpeedDash, PowerStrike, Flight };
inline constexpr std::uint32_t kDashTicks = 18, kStrikeTicks = 30, kFlightTicks = 180;
// New formation requests are refused for the five ticks after a handoff. The
// six-tick window includes the handoff tick; the source checks a mid-transition
// state, but its duration is not recovered, so this duration is a host choice.
inline constexpr std::uint8_t kSwitchTransitionTicks = 6;
// Host speed carry (State::carry_velocity); host choices, not source data.
inline constexpr float kCarryDecay = 0.1f, kLaunchSlope = 0.2f;
// Host ramp run: a member carrying at least kRampRunSpeed that meets a steep rising face head-on (normal y in
// kRampRunMinNormal..0.5, against the carry by more than kRampRunFacing) leaves along the face at its speed.
inline constexpr float kRampRunSpeed = 6.0f, kRampRunMinNormal = 0.05f, kRampRunFacing = 0.5f;
const char* ActionName(Action action) noexcept;

// Story roster characters in speed, power and fly role order.
enum class Character : std::uint8_t {
    Sonic, Knuckles, Tails, Shadow, Omega, Rouge,
    Amy, Big, Cream, Espio, Vector, Charmy
};
struct Roster { std::array<Character,3> members; }; // speed, power, fly
inline constexpr std::array<Roster,4> kRosters{{
    {{{Character::Sonic, Character::Knuckles, Character::Tails}}},
    {{{Character::Shadow, Character::Omega, Character::Rouge}}},
    {{{Character::Amy, Character::Big, Character::Cream}}},
    {{{Character::Espio, Character::Vector, Character::Charmy}}},
}};
const char* CharacterName(Character character) noexcept;
// Maps each recovered roster character to its host-authored leader action.
Action ActionForCharacter(Character character) noexcept;

struct State {
    // Role order is the locator formation vocabulary: speed, power, fly.
    std::array<set_runtime::Vec3, 3> positions{};
    std::array<Character, 3> characters{};
    std::uint8_t leader = 0;
    std::int32_t yaw = 0, last_switch = 0;
    // Ticks left in the handoff formation transition; nonzero refuses a new
    // leader request.
    std::uint8_t switch_transition = 0;
    std::uint64_t switches = 0;
    bool terrain_enabled = false;
    std::array<bool, 3> grounded{};
    std::array<std::optional<std::uint32_t>, 3> ground_polygon{};
    std::array<std::optional<stage_surface::Surface>, 3> ground_surface{};
    struct SolidSupport { stage_solids::Id id; stage_solids::Vector local; };
    std::array<std::optional<SolidSupport>, 3> ground_solid{};
    std::array<float, 3> vertical_speed{};
    std::uint64_t jumps = 0, landings = 0, airborne_ticks = 0, void_recoveries = 0;
    // Host regroup policy: ticks each follower has been stranded far from its slot, and how often a stranded
    // follower rejoined the grounded leader's formation. Retail regroups stranded members; its rule is unread.
    std::array<std::uint16_t, 3> stranded_ticks{};
    std::uint64_t regroups = 0;
    // Host carried-landing policy: companions set down with the flyer when it lands after a flight.
    std::uint64_t carried_landings = 0;
    std::uint64_t rescues = 0; // Rescue calls (a follower crossed a death surface)
    std::uint64_t restarts = 0; // Caller-requested Restart calls (checkpoint or start).
    // Automatic follower takeoffs are separate from the controlled jump count.
    std::array<std::uint64_t,3> companion_jumps{};
    std::array<bool,3> pending_companion_jump{};
    Action action = Action::None;
    std::uint32_t action_tick = 0, flight_remaining = kFlightTicks;
    bool strike_active = false;
    // The leader's speed dash or power strike ran this tick, even if a wall contact ended it in the same tick.
    bool attacked = false;
    std::array<std::uint64_t, 3> action_starts{}, action_ticks{};
    std::array<std::uint64_t, 3> wall_contacts{}, ceiling_contacts{};
    std::uint64_t body_limits = 0;
    std::array<std::optional<stage_solids::Impact>,3> body_overlap{};
    std::array<std::uint64_t,3> body_overlap_ticks{};
    std::array<std::uint64_t,3> body_recoveries{};
    std::array<std::uint64_t, 3> spring_launches{};
    std::array<std::uint16_t, 3> spring_no_control{};
    std::array<set_runtime::Vec3,3> spring_planar_velocity{};
    std::array<bool,3> spring_airborne{};
    // Per-flight fall per tick from Launch::gravity (0: walking gravity). A wall or ceiling that blocks a spring
    // flight ends it; the member then falls and slides under walking gravity (host policy).
    std::array<float,3> flight_gravity{};
    // Cannon (Hold, LaunchCannon): a held member stays at its feet until fired; a fired member flies like a
    // regular spring (straight for the formation's no-control time, then walking gravity) until it lands.
    std::array<std::optional<set_runtime::Vec3>,3> held{};
    std::array<bool,3> cannon_flight{};
    std::array<std::uint64_t,3> cannon_launches{};
    // Dash panel (DashPanel): a planar velocity applied by the walking sweep for the remaining ticks.
    std::array<set_runtime::Vec3,3> panel_dash_velocity{};
    std::array<std::uint16_t,3> panel_dash_ticks{};
    std::array<std::uint64_t,3> panel_dashes{};
    std::array<std::uint64_t,3> ring_launches{};
    // Host speed carry (labelled approximation, not the original player physics): when a dash panel's time
    // ends the member keeps its planar velocity, losing kCarryDecay a grounded tick until it falls to the walk
    // stride. A carrying member that runs off, or crests, a slope rising more than kLaunchSlope leaves the
    // ground along that slope (StartFlight; counted in slope_launches). Ramp runs (kRampRunSpeed) stand in for
    // the original's surface following up quarter-pipes, which the host does not have (counted in ramp_runs).
    std::array<set_runtime::Vec3,3> carry_velocity{};
    std::array<std::uint64_t,3> slope_launches{};
    std::array<std::uint64_t,3> ramp_runs{};
    // Opt-in form-9 record response (SetCclWorld). Counts ticks per role; the
    // flags are the last owner flag halfword. Synthetic expectation, not retail.
    std::array<std::uint64_t,3> ccl_contacts{}, ccl_landings{}, ccl_unmodelled{};
    std::array<std::uint16_t,3> ccl_flags{};
    // Opt-in (EnableSurfaceMaterials): decoded attribute bits of the support
    // polygon and per-role tick counters. Observation only; no kill/water
    // response is applied. Synthetic expectation, not retail parity.
    std::array<surface_material::Material,3> ground_material{};
    std::array<std::uint64_t,3> death_surface_ticks{}, water_surface_ticks{};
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
    // Both optional collision sources must outlive this team. The solid owner
    // publishes one complete transform interval before each Step.
    explicit Team(stage_locator::Start locator, const stage_ground::Ground* ground = nullptr,
                  std::uint8_t roster = 0, const stage_solids::World* solids = nullptr);
    // Caller supplies one normalized pad sample per 60 Hz simulation tick.
    void Step(const input::PadStatus& normalized);
    // Host restart: places the formation at a new locator as the constructor does (support probe, airborne
    // start for state 0), clears motion, actions and the handoff transition, and makes the locator the void
    // recovery target and control basis. Counters other than `restarts` are kept. Throws, leaving the team
    // unchanged, when the locator is invalid or has no support. Not the original death/restart sequence.
    void Restart(stage_locator::Start locator);
    // Yaw of the control basis: stick (x, y) moves along Rotate(x, y, ControlYaw()).
    std::int32_t ControlYaw() const noexcept { return start_yaw_; }
    // Optional form-9 record world, null by default so existing behavior is
    // unchanged. `body` is the team members' owner kind and push bytes, a host
    // choice (the team has no recovered owner kind). Must outlive this team.
    void SetCclWorld(const stage_ccl::World* world, ccl_shapes::PushSide body) noexcept {
        ccl_ = world; ccl_body_ = body;
    }
    bool HasCclWorld() const noexcept { return ccl_ != nullptr; }
    // ADR-0001 pose interface for an external collision pass run once per frame
    // after Step (port::stage_ccl_frame). Positions are feet. PreviousFeet is
    // the feet at the start of the last Step.
    const std::array<set_runtime::Vec3,3>& PreviousFeet() const noexcept { return previous_feet_; }
    struct CollisionResult {
        set_runtime::Vec3 feet{}; // used only when moved
        std::uint16_t flags = 0;  // owner flag halfword of the frame
        bool reacted = false, moved = false, unmodelled = false;
    };
    // Same bookkeeping as the legacy SetCclWorld response: flags, contact,
    // landing and unmodelled counters; a landing cancels downward speed.
    void ApplyCollision(std::size_t role, const CollisionResult& result);
    static constexpr float kBodyRadius = 4.0f; // form-9 centre is this far above the feet
    // Opt-in classification of support surfaces by decoded attribute bits.
    // Default off, so existing behavior and snapshots are unchanged.
    void EnableSurfaceMaterials(bool on) noexcept { materials_ = on; }
    // Task contact response: starts a directional impulse at the current feet.
    // Existing wall/ceiling/landing sweeps integrate it on subsequent ticks.
    void LaunchSpring(std::size_t role, stage_spring::Launch impulse);
    // Dash ring launch: the spring flight above with the ring's higher limit, speeds up to
    // stage_dash_ring::kMaxSpeed (35). Counted in `ring_launches`, not `spring_launches`. Host stand-in for
    // the unrecovered action 0x28 motion, not retail parity.
    void LaunchDashRing(std::size_t role, stage_spring::Launch impulse);
    // Cannon entry: pins `role` at `feet` (no sweep) with its motion cleared until LaunchCannon or a restart.
    // While any member is held the team ignores pad input. Requires terrain.
    void Hold(std::size_t role, set_runtime::Vec3 feet);
    // Cannon fire: releases `role`, sets its feet at `origin` (no sweep) and starts a cannonball flight.
    // Speeds up to stage_cannon::kMaxSpeed (50) are accepted.
    void LaunchCannon(std::size_t role, set_runtime::Vec3 origin, stage_spring::Launch impulse);
    bool AnyHeld() const noexcept;
    // Host follower rescue: sets companion `role` down beside the leader (its walking slot's floor, else the
    // leader's spot) with its motion cleared; counted in `rescues`. Throws for the leader or without terrain.
    void Rescue(std::size_t role);
    // Dash panel (fn_800E0880, action 3) host stand-in: drops any spring or cannon flight and moves `role` by
    // the impulse's planar part each tick, through the walking sweep (slopes, walls, ledges), for
    // max(no_control_ticks, 1) ticks; the no-control time locks pad input as a spring does. The vertical
    // part is ignored. Constant speed with no deceleration is a host simplification, not retail parity.
    // Speeds up to stage_dash_panel::kMaxSpeed (35) are accepted. Requires terrain.
    void DashPanel(std::size_t role, stage_spring::Launch impulse);
    // Form gate formation change (fn_80091830 with an absolute form): makes `role` leader the way a pad switch
    // does (companion jump cues cleared, action cancelled, handoff transition started, `switches` counted) but
    // ignores the transition lock. Returns false, changing nothing, when `role` already leads.
    bool SetLeader(std::size_t role);
    BreakableTarget PlaceStrikeTarget() const;
    const State& Snapshot() const noexcept { return state_; }
private:
    State state_;
    const stage_ground::Ground* ground_;
    const stage_solids::World* solids_;
    bool solid_frame_ = false;
    void StepCore(const input::PadStatus& normalized);
    void Place(const stage_locator::Start& locator);
    void ResetMotion();
    void ApplyCcl(const std::array<set_runtime::Vec3,3>& before);
    const stage_ccl::World* ccl_ = nullptr;
    bool materials_ = false;
    ccl_shapes::PushSide ccl_body_{};
    void MoveWithSolids(std::size_t role, float vertical);
    void MoveSolidSegment(std::size_t role, stage_solids::Vector delta, stage_solids::Interval interval);
    std::array<set_runtime::Vec3, 3> spawn_positions_{};
    std::array<set_runtime::Vec3, 3> previous_feet_{};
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
    std::array<set_runtime::Vec3,3> wall_normal_{}; // first wall normal of the latest move, zero without one
    std::array<set_runtime::Vec3,3> run_velocity_{}; // this tick's grounded dash or carry step (ramp runs)
    std::array<float,3> carry_slope_{}; // rise per unit of the last grounded carry step
    void StepCarry(std::size_t role);
    void CancelAction() noexcept;
    void StartFlight(std::size_t role, stage_spring::Launch impulse);
    void UpdateSurfaces();
    void Regroup();
    void SetDown(std::uint8_t role); // place a companion on its walking slot's floor, or the leader's spot
    bool flew_ = false;              // a flight has run since the leader last stood settled
    // Regular spring and cannon flights hold their launch velocity (no gravity) while their no-control time lasts.
    std::array<bool,3> straight_{};
    // Dash ring flights drop their planar momentum when the no-control time ends (host policy, LaunchDashRing).
    std::array<bool,3> ring_flight_{};
    // Next vertical speed of a spring-airborne member: held while straight, else its flight gravity or walking gravity.
    float FlightFall(std::size_t role) const noexcept;
    bool RampRun(std::size_t role, set_runtime::Vec3 velocity);
    bool MoveBody(std::size_t role, set_runtime::Vec3 delta, bool slide);
    std::int32_t start_yaw_ = 0;
    std::uint16_t previous_buttons_ = 0;
    bool steering_ = false; // the leader's stick was off centre this tick
};
} // namespace port::stage_team
