#include "port/stage_team.hpp"
#include "port/stage_ground.hpp"
#include "port/stage_body.hpp"
#include "port/stage_cannon.hpp"
#include "port/stage_dash_panel.hpp"
#include "port/stage_dash_ring.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace port::stage_team {
namespace {
using set_runtime::Vec3;
constexpr double tau = 6.2831853071795864769;
constexpr std::uint16_t switchButtons = input::kButtonX | input::kButtonY;
constexpr std::uint16_t teamButtons = switchButtons | input::kButtonA | input::kButtonB;

// Host movement at 60 Hz. Point feet own support, a four-unit body sphere
// owns walls and ceilings. This is not a recovered player collision shape.
constexpr float spawnRise = 4, spawnDrop = 64, stepHeight = 2;
constexpr float bodyRadius = 4;
static_assert(bodyRadius == Team::kBodyRadius, "Team::kBodyRadius must match the body sphere");
constexpr float elevatedSpawnDrop = 256;
// A one-unit horizontal interval rises by at most sqrt(3) on a walkable face.
constexpr float groundSampleSpacing = 1;
constexpr float jumpSpeed = 3.5f, gravity = .25f, maxFallSpeed = 12;
constexpr float dashStride = 4.5f, flightRise = .75f;
// Host flight stride: the flying leader's planar travel per tick at full stick (host choice; the original flight
// speed is unread). Tails' walking stride (1.2) gave a 90-tick flight about 108 units, short of Seaside Hill's
// ruin pillar gaps (about 150 between the shore at x -1715, the pillars at x -1540 and the jump panels).
constexpr float flightStride = 2.0f;
constexpr float strikeReach = 6.0f;

// fn_80091830 maps these thirteen locator modes to three base formations.
constexpr std::uint8_t roleForMode[] = {0, 1, 2, 2, 0, 1, 1, 0, 1, 2, 0, 1, 2};

// Host flat-ground layout and travel in stage units per simulation tick.
// The two follower positions are ordered by role, cycling from the leader.
struct Formation { float stride; float side[2]; float forward[2]; };
constexpr Formation formations[] = {
    {1.50f, {-7, 7}, {-10, -10}},
    {1.00f, {-9, 9}, {-4, -4}},
    {1.20f, {-3, 3}, {-9, -18}},
};
// Separate the companions during assisted flight so the large power members
// do not hide the flyer in the shared follow view. This is host spacing.
constexpr Formation flyingFormation{1.20f, {-18, 18}, {-6, -6}};
// Host regroup policy: a follower more than this far from its slot for this many ticks, while the leader
// stands on ground, rejoins the formation. Not a measured retail distance or delay.
constexpr float kRegroupDistance = 100.0f;
constexpr std::uint16_t kRegroupTicks = 60;

std::int32_t WrapYaw(std::int32_t yaw) noexcept {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(yaw) & 0xffffu);
}

Vec3 Rotate(float side, float forward, std::int32_t yaw) {
    const double angle = yaw * (tau / 65536.0);
    const double sine = std::sin(angle), cosine = std::cos(angle);
    return {static_cast<float>(side * cosine + forward * sine), 0,
            static_cast<float>(forward * cosine - side * sine)};
}

Vec3 FollowerTarget(const State& state, std::uint8_t role, Vec3 pending = {}) {
    const auto slot = (role + 2u - state.leader) % 3u;
    const auto& formation = state.action == Action::Flight ? flyingFormation : formations[state.leader];
    const auto offset = Rotate(formation.side[slot], formation.forward[slot], state.yaw);
    const auto& origin = state.positions[state.leader];
    return {origin.x + pending.x + offset.x, origin.y, origin.z + pending.z + offset.z};
}
} // namespace

const char* ActionName(Action action) noexcept {
    switch (action) {
        case Action::None: return "none";
        case Action::SpeedDash: return "speed_dash";
        case Action::PowerStrike: return "power_strike";
        case Action::Flight: return "flight";
    }
    return "unknown";
}

const char* CharacterName(Character character) noexcept {
    switch (character) {
        case Character::Sonic: return "Sonic";
        case Character::Knuckles: return "Knuckles";
        case Character::Tails: return "Tails";
        case Character::Shadow: return "Shadow";
        case Character::Omega: return "Omega";
        case Character::Rouge: return "Rouge";
        case Character::Amy: return "Amy";
        case Character::Big: return "Big";
        case Character::Cream: return "Cream";
        case Character::Espio: return "Espio";
        case Character::Vector: return "Vector";
        case Character::Charmy: return "Charmy";
    }
    return "unknown";
}

Action ActionForCharacter(Character character) noexcept {
    switch (character) {
        case Character::Sonic:
        case Character::Shadow:
        case Character::Amy:
        case Character::Espio:
            return Action::SpeedDash;
        case Character::Knuckles:
        case Character::Omega:
        case Character::Big:
        case Character::Vector:
            return Action::PowerStrike;
        case Character::Tails:
        case Character::Rouge:
        case Character::Cream:
        case Character::Charmy:
            return Action::Flight;
    }
    return Action::None;
}

BreakableTarget Team::PlaceStrikeTarget() const {
    if (!ground_) throw std::invalid_argument("Strike target requires terrain");
    // The diagnostic target sits ahead of the power member's formation slot
    // after the speed dash, so a power strike from that slot can reach it.
    // The action demo hands the lead to that member.
    const auto slot = (1u + 2u - start_leader_) % 3u;
    const auto& formation = formations[start_leader_];
    const auto slot_offset = Rotate(formation.side[slot], formation.forward[slot], start_yaw_);
    const auto reach = Rotate(0, dashStride * kDashTicks + strikeReach, start_yaw_);
    const auto& start = spawn_positions_[start_leader_];
    const auto x = start.x + reach.x + slot_offset.x;
    const auto z = start.z + reach.z + slot_offset.z;
    const auto floor = ground_->Probe(x, start.y, z, spawnDrop, elevatedSpawnDrop);
    if (!floor) throw std::invalid_argument("No terrain under the diagnostic strike target placement");
    return {{x, floor->y + kTargetHalfExtent, z}};
}

void BreakableTarget::ApplyStrike(const State& team, const stage_ground::Ground& ground, std::uint64_t frame) {
    if (broken || !team.strike_active) return;
    const auto& feet = team.positions[team.leader];
    const auto forward = Rotate(0, strikeReach, team.yaw);
    const std::array<float,3> origin{feet.x, feet.y + kTargetHalfExtent, feet.z};
    const std::array<float,3> fist{origin[0]+forward.x, origin[1], origin[2]+forward.z};
    std::array<float,3> contact{};
    float distance_squared = 0;
    for (std::size_t i = 0; i < contact.size(); ++i) {
        contact[i] = std::clamp(fist[i], position[i] - kTargetHalfExtent, position[i] + kTargetHalfExtent);
        const float delta = contact[i] - fist[i];
        distance_squared += delta * delta;
    }
    constexpr float strike_radius = 2.0f;
    if (distance_squared > strike_radius * strike_radius || ground.FirstObstruction(origin, contact)) return;
    broken = true;
    hit_frame = frame;
}

void Team::CancelAction() noexcept {
    state_.action = Action::None;
    state_.action_tick = 0;
    state_.strike_active = false;
}

void Team::LaunchSpring(std::size_t role, stage_spring::Launch impulse) {
    const auto& v = impulse.velocity;
    if (!ground_ || role >= 3 || !std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2]) ||
        std::hypot(v[0],v[1],v[2]) > 15.00001f || impulse.no_control_ticks > 0x7fff)
        throw std::invalid_argument("Invalid terrain spring impulse");
    StartFlight(role, impulse);
    // Host policy: a regular spring (no per-flight gravity) flies straight along its axis for its no-control
    // time, then falls. Seaside Hill pairs side-facing springs at (-1910, 457, -6401) and (-2052, 432, -6425)
    // whose straight paths meet each other and the y 480 ledge; under gravity they fall about 60 units short.
    // The retail player spring motion is unread.
    straight_[role] = impulse.gravity <= 0;
    ++state_.spring_launches[role];
}

void Team::LaunchDashRing(std::size_t role, stage_spring::Launch impulse) {
    const auto& v = impulse.velocity;
    if (!ground_ || role >= 3 || !std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2]) ||
        std::hypot(v[0],v[1],v[2]) > stage_dash_ring::kMaxSpeed + 1e-4f || impulse.no_control_ticks > 0x7fff)
        throw std::invalid_argument("Invalid dash ring impulse");
    StartFlight(role, impulse);
    // Host policy: like a regular spring or cannon, the member flies straight along the ring's launch for the
    // no-control time, then falls (action 0x28's motion is unread). Seaside Hill's ring at (-4511, 285, -13290)
    // then carries the team over the quarter pipe onto the y 400 platform; as a walking-gravity arc it peaks
    // near y 380, below the lip. When that time ends the member keeps no planar momentum and falls straight down
    // under walking gravity: Seaside Hill's ring at (1056, 746, -18837), whose 40-tick time ends over the y 670
    // platform at (1300, -19250), would otherwise carry the team 400 units past it into the sea.
    straight_[role] = true;
    ring_flight_[role] = true;
    ++state_.ring_launches[role];
}

void Team::StartFlight(std::size_t role, stage_spring::Launch impulse) {
    const auto& v = impulse.velocity;
    CancelAction();
    ClearCompanionJumps();
    state_.grounded[role] = false;
    state_.ground_polygon[role].reset();
    state_.ground_solid[role].reset();
    state_.ground_surface[role].reset();
    state_.vertical_speed[role] = v[1];
    state_.spring_planar_velocity[role] = {v[0],0,v[2]};
    state_.spring_airborne[role] = true;
    straight_[role] = false;
    ring_flight_[role] = false;
    state_.spring_no_control[role] = impulse.no_control_ticks;
    state_.flight_gravity[role] = std::isfinite(impulse.gravity) && impulse.gravity > 0 ? impulse.gravity : 0;
    state_.cannon_flight[role] = false;
    state_.panel_dash_ticks[role] = 0;
    state_.panel_dash_velocity[role] = {};
    state_.carry_velocity[role] = {};
    carry_slope_[role] = 0;
}

bool Team::SetLeader(std::size_t role) {
    if (role >= 3) throw std::invalid_argument("Invalid team leader role");
    if (role == state_.leader) return false;
    ClearCompanionJumps();
    state_.leader = static_cast<std::uint8_t>(role);
    state_.last_switch = static_cast<std::int32_t>(role);
    state_.switch_transition = kSwitchTransitionTicks;
    ++state_.switches;
    CancelAction();
    return true;
}

bool Team::AnyHeld() const noexcept {
    return std::any_of(state_.held.begin(), state_.held.end(), [](const auto& h) { return h.has_value(); });
}

void Team::Hold(std::size_t role, Vec3 feet) {
    if (!ground_ || role >= 3 || !std::isfinite(feet.x) || !std::isfinite(feet.y) || !std::isfinite(feet.z))
        throw std::invalid_argument("Invalid cannon hold");
    CancelAction();
    ClearCompanionJumps();
    state_.held[role] = feet;
    state_.positions[role] = feet;
    state_.grounded[role] = false;
    state_.ground_polygon[role].reset();
    state_.ground_solid[role].reset();
    state_.ground_surface[role].reset();
    state_.vertical_speed[role] = 0;
    state_.spring_planar_velocity[role] = {};
    state_.spring_airborne[role] = false;
    state_.spring_no_control[role] = 0;
    state_.cannon_flight[role] = false;
    state_.panel_dash_ticks[role] = 0;
    state_.panel_dash_velocity[role] = {};
}

void Team::LaunchCannon(std::size_t role, Vec3 origin, stage_spring::Launch impulse) {
    const auto& v = impulse.velocity;
    if (!ground_ || role >= 3 || !std::isfinite(origin.x) || !std::isfinite(origin.y) || !std::isfinite(origin.z) ||
        !std::isfinite(v[0]) || !std::isfinite(v[1]) || !std::isfinite(v[2]) ||
        std::hypot(v[0],v[1],v[2]) > stage_cannon::kMaxSpeed + 1e-4f || impulse.no_control_ticks > 0x7fff)
        throw std::invalid_argument("Invalid cannon launch");
    CancelAction();
    ClearCompanionJumps();
    state_.held[role].reset();
    state_.positions[role] = origin;
    state_.grounded[role] = false;
    state_.ground_polygon[role].reset();
    state_.ground_solid[role].reset();
    state_.ground_surface[role].reset();
    state_.vertical_speed[role] = v[1];
    state_.spring_planar_velocity[role] = {v[0],0,v[2]};
    state_.spring_airborne[role] = true;
    state_.spring_no_control[role] = impulse.no_control_ticks;
    state_.flight_gravity[role] = 0;
    state_.cannon_flight[role] = true;
    state_.panel_dash_ticks[role] = 0;
    state_.panel_dash_velocity[role] = {};
    // Host policy: CannonPlayer hands the member to fn_800E0B40, which, like the spring launch fn_800E0CC8,
    // writes a local velocity (0, speed, 0) turned by the launch angles and keeps the formation time as the
    // action's no-control value; the player code that moves that action (0x25) is unread. The member flies
    // straight along the barrel for that time, then falls under walking gravity, as a regular spring does.
    // Seaside Hill's cannon at (-4505, 34, -10940) then clears the water to the shore past z -11800; the
    // cannonball's own rule (-0.1 a frame, objCalculateVelocityAsCannonBall) drops it in the water.
    straight_[role] = true;
    ring_flight_[role] = false;
    ++state_.cannon_launches[role];
}

void Team::DashPanel(std::size_t role, stage_spring::Launch impulse) {
    const auto& v = impulse.velocity;
    if (!ground_ || role >= 3 || state_.held[role] || !std::isfinite(v[0]) || !std::isfinite(v[1]) ||
        !std::isfinite(v[2]) || std::hypot(v[0],v[1],v[2]) > stage_dash_panel::kMaxSpeed + 1e-4f ||
        impulse.no_control_ticks > 0x7fff)
        throw std::invalid_argument("Invalid dash panel impulse");
    CancelAction();
    ClearCompanionJumps();
    state_.spring_planar_velocity[role] = {};
    state_.spring_airborne[role] = false;
    state_.cannon_flight[role] = false;
    state_.spring_no_control[role] = impulse.no_control_ticks;
    state_.panel_dash_velocity[role] = {v[0],0,v[2]};
    state_.panel_dash_ticks[role] = (std::max)(impulse.no_control_ticks, std::uint16_t{1});
    state_.carry_velocity[role] = {};
    carry_slope_[role] = 0;
    ++state_.panel_dashes[role];
}

Team::Team(stage_locator::Start locator, const stage_ground::Ground* ground, std::uint8_t roster, const stage_solids::World* solids)
    : ground_(ground), solids_(solids) {
    if (roster >= kRosters.size()) throw std::invalid_argument("Invalid team start locator");
    state_.characters = kRosters[roster].members;
    Place(locator);
}

void Team::Restart(stage_locator::Start locator) {
    // Strong guarantee: a locator without support leaves the team unchanged.
    const auto saved_state = state_;
    const auto saved_positions = spawn_positions_;
    const auto saved_polygons = spawn_polygons_;
    const auto saved_leader = start_leader_;
    const auto saved_yaw = start_yaw_;
    try {
        state_.positions = {};
        state_.grounded.fill(false);
        state_.ground_polygon.fill(std::nullopt);
        Place(locator);
    } catch (...) {
        state_ = saved_state;
        spawn_positions_ = saved_positions;
        spawn_polygons_ = saved_polygons;
        start_leader_ = saved_leader;
        start_yaw_ = saved_yaw;
        throw;
    }
    ResetMotion();
    air_planar_.fill({});
    state_.switch_transition = 0;
    previous_feet_ = state_.positions;
    ++state_.restarts;
}

void Team::ResetMotion() {
    state_.ground_solid.fill(std::nullopt);
    for (std::size_t role = 0; role < state_.grounded.size(); ++role)
        state_.grounded[role] = state_.ground_polygon[role].has_value();
    state_.vertical_speed.fill(0);
    state_.spring_no_control.fill(0);
    state_.spring_planar_velocity.fill({});
    state_.spring_airborne.fill(false);
    state_.held.fill(std::nullopt);
    state_.cannon_flight.fill(false);
    state_.panel_dash_ticks.fill(0);
    state_.panel_dash_velocity.fill({});
    state_.carry_velocity.fill({});
    state_.stranded_ticks.fill(0);
    flew_ = false;
    carry_slope_.fill(0);
    ClearCompanionJumps();
    CancelAction();
    state_.flight_remaining = kFlightTicks;
}

void Team::Place(const stage_locator::Start& locator) {
    if (!std::isfinite(locator.x) || !std::isfinite(locator.y) || !std::isfinite(locator.z) ||
        locator.formation < 0 || locator.formation >= 13)
        throw std::invalid_argument("Invalid team start locator");
    start_yaw_ = WrapYaw(locator.yaw);
    state_.leader = roleForMode[locator.formation];
    state_.yaw = start_yaw_;
    state_.positions[state_.leader] = {locator.x, locator.y, locator.z};
    for (std::uint8_t role = 0; role < state_.positions.size(); ++role) {
        if (role != state_.leader) state_.positions[role] = FollowerTarget(state_, role);
    }
    if (ground_) {
        state_.terrain_enabled = true;
        for (std::size_t role = 0; role < state_.positions.size(); ++role) {
            auto& p = state_.positions[role];
            const auto contact = ground_->Probe(p.x, p.y, p.z, spawnRise, spawnDrop);
            if (!contact) {
                // Neutral locators may start in the air (Chaotix starts 220 units
                // above Seaside Hill). Verify a floor and keep the original height.
                if (locator.state == 0) { // ENUM_STAGE_START_STATE_NONE
                    const auto floor = ground_->Probe(p.x, p.y, p.z, 0, elevatedSpawnDrop);
                    if (floor) {
                        // Both ends of the fall must resolve a single gravity tick.
                        if (p.y - gravity == p.y || floor->y - gravity == floor->y)
                            throw std::invalid_argument("Team start height exceeds airborne movement precision");
                        continue;
                    }
                }
                throw std::invalid_argument("Team start has no walkable surface within the spawn window");
            }
            p.y = contact->y;
            state_.grounded[role] = true;
            state_.ground_polygon[role] = contact->polygon;
        }
        spawn_positions_ = state_.positions;
        spawn_polygons_ = state_.ground_polygon;
        start_leader_ = state_.leader;
    }
    UpdateSurfaces();
}

void Team::Regroup() {
    const auto leader = state_.leader;
    const bool settled = state_.grounded[leader] && !state_.spring_airborne[leader] && !state_.held[leader] &&
                         state_.action != Action::Flight;
    // Carried landing (host policy): companions still airborne when the flyer lands after a flight are set
    // down with it, as the original's carried teammates are, instead of dropping from the flying formation's
    // side slots past a ledge.
    if (flew_ && settled) {
        for (std::uint8_t role = 0; role < 3; ++role) {
            if (role == leader || state_.grounded[role] || state_.held[role]) continue;
            SetDown(role);
            ++state_.carried_landings;
        }
    }
    flew_ = state_.action == Action::Flight || (flew_ && !settled);
    for (std::uint8_t role = 0; role < 3; ++role) {
        if (role == leader) continue;
        const auto slot = FollowerTarget(state_, role);
        const auto& p = state_.positions[role];
        const bool far = std::hypot(slot.x - p.x, state_.positions[leader].y - p.y, slot.z - p.z) > kRegroupDistance;
        if (!far || state_.held[role]) { state_.stranded_ticks[role] = 0; continue; }
        if (state_.stranded_ticks[role] < kRegroupTicks) ++state_.stranded_ticks[role];
        if (!settled || state_.stranded_ticks[role] < kRegroupTicks) continue;
        SetDown(role);
        ++state_.regroups;
    }
}

void Team::Rescue(std::size_t role) {
    if (!ground_ || role >= 3 || role == state_.leader) throw std::invalid_argument("Invalid follower rescue");
    state_.held[role].reset();
    SetDown(static_cast<std::uint8_t>(role));
    ++state_.rescues;
}

void Team::SetDown(std::uint8_t role) {
    // Land on the walking slot's floor near the leader's height, else on the leader's own spot.
    const auto leader = state_.leader;
    const auto slot = FollowerTarget(state_, role);
    const auto& l = state_.positions[leader];
    const auto floor = ground_->Probe(slot.x, l.y, slot.z, 8, 32);
    state_.positions[role] = floor ? Vec3{slot.x, floor->y, slot.z} : l;
    state_.ground_polygon[role] = floor ? std::optional<std::uint32_t>(floor->polygon) : state_.ground_polygon[leader];
    state_.grounded[role] = true;
    state_.ground_solid[role] = floor ? std::nullopt : state_.ground_solid[leader];
    state_.vertical_speed[role] = 0;
    state_.spring_airborne[role] = false;
    state_.spring_no_control[role] = 0;
    state_.spring_planar_velocity[role] = {};
    state_.cannon_flight[role] = false;
    state_.flight_gravity[role] = 0;
    state_.panel_dash_ticks[role] = 0;
    state_.carry_velocity[role] = {};
    carry_slope_[role] = 0;
    state_.stranded_ticks[role] = 0;
}

void Team::UpdateSurfaces() {
    for (unsigned role=0;role<3;++role) {
        if (ground_ && state_.grounded[role] && state_.ground_polygon[role])
            state_.ground_surface[role] = ground_->Describe(*state_.ground_polygon[role]);
        else state_.ground_surface[role].reset();
        if (!materials_) continue;
        state_.ground_material[role] = state_.ground_surface[role]
            ? surface_material::Classify(state_.ground_surface[role]->attribute) : surface_material::Material{};
        if (state_.ground_material[role].death) ++state_.death_surface_ticks[role];
        if (state_.ground_material[role].water) ++state_.water_surface_ticks[role];
    }
}

bool Team::MoveBody(std::size_t role, Vec3 delta, bool slide) {
    auto& p = state_.positions[role];
    const auto moved = stage_body::Move(*ground_, {p.x,p.y+bodyRadius,p.z}, {delta.x,delta.y,delta.z}, bodyRadius, slide);
    p = {moved.center[0], moved.center[1]-bodyRadius, moved.center[2]};
    state_.wall_contacts[role] += moved.wall ? 1 : 0;
    if (moved.wall) wall_normal_[role] = {moved.wall_normal[0], moved.wall_normal[1], moved.wall_normal[2]};
    state_.ceiling_contacts[role] += moved.ceiling ? 1 : 0;
    state_.body_limits += moved.limited ? 1 : 0;
    return moved.contacts != 0;
}

void Team::MovePlanar(std::size_t role, float dx, float dz) {
    auto& p = state_.positions[role];
    if (!ground_) { p.x += dx; p.z += dz; return; }
    if (solid_frame_ || !state_.grounded[role]) {
        air_planar_[role].x += dx; air_planar_[role].z += dz;
        return;
    }
    const auto samples = static_cast<unsigned>(std::ceil(std::hypot(dx, dz) / groundSampleSpacing));
    const auto origin = p;
    float correctionX = 0, correctionZ = 0;
    for (unsigned sample = 0; sample < samples; ++sample) {
        const auto before = p;
        // Small support samples retain slope following. Each planar movement
        // itself uses a continuous body sweep, including long airborne steps.
        // Anchor subdivisions to the complete stride, avoiding accumulated
        // float rounding at distant stage coordinates. Retain blocked/slide
        // displacement as an offset so later samples do not try to catch up.
        const float fraction = static_cast<float>(sample+1)/samples;
        const float targetX = origin.x+dx*fraction+correctionX, targetZ = origin.z+dz*fraction+correctionZ;
        MoveBody(role, {targetX-p.x,0,targetZ-p.z}, true);
        correctionX += p.x-targetX;
        correctionZ += p.z-targetZ;
        if (!state_.grounded[role]) continue;
        const auto contact = ground_->Probe(p.x, p.y, p.z, stepHeight, stepHeight);
        if (contact) {
            MoveBody(role, {0,contact->y-p.y,0}, false);
            if (std::abs(p.y-contact->y) < .0001f) {
                state_.ground_polygon[role] = contact->polygon;
                continue;
            }
            // No room to step onto this floor. Keep the last supported sample
            // rather than placing the feet underneath the rising surface.
            p = before;
            return;
        }
        state_.grounded[role] = false;
        state_.ground_polygon[role].reset();
        state_.ground_solid[role].reset();
        air_planar_[role].x += dx * (1-fraction);
        air_planar_[role].z += dz * (1-fraction);
        return;
    }
}

// Ramp run (host policy): a steep rising face met head-on at speed launches the member up along it, standing
// in for the original's surface following. Uses the first wall normal of the latest move.
bool Team::RampRun(std::size_t role, Vec3 velocity) {
    const float speed = std::hypot(velocity.x, velocity.z);
    const auto n = wall_normal_[role];
    if (speed < kRampRunSpeed || n.y < kRampRunMinNormal || n.y >= .5f ||
        (n.x * velocity.x + n.z * velocity.z) / speed >= -kRampRunFacing)
        return false;
    const float k = std::sqrt((std::max)(1e-6f, 1 - n.y * n.y));
    const Vec3 up{-n.x * n.y / k, k, -n.z * n.y / k}; // upward tangent of the face
    StartFlight(role, {{up.x * speed, up.y * speed, up.z * speed}, 0});
    ++state_.ramp_runs[role];
    return true;
}

void Team::StepCarry(std::size_t role) {
    auto& carry = state_.carry_velocity[role];
    if (carry.x == 0 && carry.z == 0) return;
    if (state_.held[role] || state_.spring_airborne[role]) { carry = {}; carry_slope_[role] = 0; return; }
    float speed = std::hypot(carry.x, carry.z);
    // The leader steers the carried speed with the stick (its yaw), as walking does; dashes keep their own yaw.
    if (role == state_.leader && steering_ && state_.action == Action::None) {
        const auto d = Rotate(0, 1, state_.yaw);
        carry = {d.x * speed, 0, d.z * speed};
    }
    const auto& p = state_.positions[role];
    const bool was_grounded = state_.grounded[role];
    const float y0 = p.y;
    const auto walls = state_.wall_contacts[role];
    wall_normal_[role] = {};
    if (was_grounded) run_velocity_[role] = carry;
    MovePlanar(role, carry.x, carry.z);
    if (state_.wall_contacts[role] != walls) {
        if (!(was_grounded && RampRun(role, carry))) { carry = {}; carry_slope_[role] = 0; }
        return;
    }
    if (!was_grounded) return; // airborne: the carry joins this tick's air motion and does not decay
    const float slope = state_.grounded[role] ? (p.y - y0) / speed : -1.0f;
    const float last = carry_slope_[role];
    if (last > kLaunchSlope && (!state_.grounded[role] || slope < last - kLaunchSlope)) {
        // Leave along the last rising slope with the carried speed.
        const float a = std::atan(last), c = std::cos(a), s = std::sin(a);
        const stage_spring::Launch launch{{carry.x * c, speed * s, carry.z * c}, 0};
        StartFlight(role, launch);
        ++state_.slope_launches[role];
        return;
    }
    carry_slope_[role] = slope;
    speed -= kCarryDecay;
    if (speed <= formations[0].stride) { carry = {}; carry_slope_[role] = 0; return; }
    const float scale = speed / (speed + kCarryDecay);
    carry.x *= scale; carry.z *= scale;
}

float Team::FlightFall(std::size_t role) const noexcept {
    const float speed = state_.vertical_speed[role];
    if (straight_[role] && state_.spring_no_control[role] != 0) return speed;
    return (std::max)(-maxFallSpeed,speed-(state_.flight_gravity[role] > 0 ? state_.flight_gravity[role] : gravity));
}

void Team::StepSpring(std::size_t role) {
    auto& p = state_.positions[role];
    auto& planar = state_.spring_planar_velocity[role];
    auto& speed = state_.vertical_speed[role];
    speed = FlightFall(role);
    const auto steering = std::exchange(air_planar_[role],{});
    const Vec3 delta{planar.x+steering.x,speed,planar.z+steering.z};
    const auto foot = ground_->SweepSupport({p.x,p.y,p.z},{p.x+delta.x,p.y+delta.y,p.z+delta.z});
    const Vec3 requested = foot ? Vec3{foot->position[0]-p.x,foot->position[1]-p.y,foot->position[2]-p.z} : delta;
    // Limit the body sweep to the earliest floor, so walls beyond a landing
    // cannot affect the result. The flight slides along what it touches (host policy): a wall stops the planar
    // impulse while the vertical speed continues, so a launch beside a face rises along it. A ceiling, or a
    // move that makes no progress, ends the flight; walking gravity and the sliding response then take over.
    const auto before = p;
    const auto ceilings = state_.ceiling_contacts[role];
    const bool blocked = MoveBody(role,requested,true);
    if (blocked) {
        planar = {};
        const float wanted = std::hypot(requested.x,requested.y,requested.z);
        const float moved = std::hypot(p.x-before.x,p.y-before.y,p.z-before.z);
        if (state_.ceiling_contacts[role] != ceilings || moved < .01f*wanted) {
            speed = 0;
            // The flight has ended, so its control lock ends with it (host policy): Seaside Hill's fly shot from the
            // cannon at (1101, 29, -17967) meets the overhang at y 905 above the ring line at (737, 559, -18055).
            if (!foot) {
                state_.spring_airborne[role] = false; state_.cannon_flight[role] = false; state_.flight_gravity[role] = 0;
                state_.spring_no_control[role] = 0;
            }
        }
    }
    if (foot && !blocked) {
        p = {foot->position[0],foot->position[1],foot->position[2]};
        planar = {}; speed = 0;
        state_.spring_airborne[role] = false;
        state_.cannon_flight[role] = false;
        state_.grounded[role] = true;
        state_.ground_polygon[role] = foot->polygon;
        ++state_.landings;
    } else {
        ++state_.airborne_ticks;
    }
}

void Team::StepGravity(std::size_t role) {
    if (state_.grounded[role]) return;
    MoveAirborne(role, (std::max)(-maxFallSpeed, state_.vertical_speed[role] - gravity));
}

void Team::MoveAirborne(std::size_t role, float displacement) {
    auto& p = state_.positions[role];
    auto& speed = state_.vertical_speed[role];
    auto& supported = state_.grounded[role];
    auto& polygon = state_.ground_polygon[role];
    const bool was_supported = supported;
    speed = displacement;
    const auto planar = std::exchange(air_planar_[role],{});
    const auto motion = stage_body::Move(*ground_,{p.x,p.y+bodyRadius,p.z},
        {planar.x,speed,planar.z},bodyRadius,true);
    for (unsigned i=0;i<motion.path_count;++i) {
        const auto& part=motion.path[i];
        const Vec3 end{part.center[0],part.center[1]-bodyRadius,part.center[2]};
        const auto foot=ground_->SweepSupport({p.x,p.y,p.z},{end.x,end.y,end.z});
        if (foot) {
            p={foot->position[0],foot->position[1],foot->position[2]};
            speed = 0;
            supported = true;
            polygon = foot->polygon;
            if (!was_supported) ++state_.landings;
            return;
        }
        p=end;
        state_.wall_contacts[role] += part.wall ? 1 : 0;
        state_.ceiling_contacts[role] += part.ceiling ? 1 : 0;
        if (part.ceiling) speed=0;
    }
    if (motion.limited) { ++state_.body_limits; speed=0; }
    supported = false;
    polygon.reset();
    ++state_.airborne_ticks;
}

void Team::MoveWithSolids(std::size_t role, float vertical) {
    const auto planar=std::exchange(air_planar_[role],{});
    state_.vertical_speed[role]=vertical;
    // Retain short ground-following steps, but partition platform time too:
    // each subdivision sees only its own part of the published translation.
    const unsigned samples=state_.grounded[role] ?
        static_cast<unsigned>(std::clamp(std::ceil(std::hypot(planar.x,planar.z)/groundSampleSpacing),1.f,64.f)) : 1;
    for (unsigned sample=0;sample<samples;++sample) {
        const stage_solids::Interval interval{static_cast<float>(sample)/samples,static_cast<float>(sample+1)/samples};
        const float span=interval.end-interval.begin;
        stage_solids::Vector delta{planar.x*span,vertical*span,planar.z*span};
        MoveSolidSegment(role,delta,interval);
    }
    if (!state_.grounded[role]) ++state_.airborne_ticks;
}

void Team::MoveSolidSegment(std::size_t role, stage_solids::Vector delta, stage_solids::Interval interval) {
    auto& p=state_.positions[role];
    const bool was_supported=state_.grounded[role];
    const auto before=p;
    const auto previous_polygon=state_.ground_polygon[role];
    const bool was_on_solid=state_.ground_solid[role].has_value();
    if (const auto& support=state_.ground_solid[role]) {
        if (const auto* body=solids_->Find(support->id))
            for (unsigned axis=0;axis<3;++axis)
                delta[axis]+=(body->current[axis]-body->previous[axis])*(interval.end-interval.begin);
    }
    state_.grounded[role]=false;
    state_.ground_polygon[role].reset();
    state_.ground_solid[role].reset();
    const auto motion=solids_->Move({p.x,p.y+bodyRadius,p.z},delta,bodyRadius,interval,ground_,
        stage_solids::Response::Slide);
    float time=interval.begin;
    bool landed=false;
    auto record=[&](const stage_solids::Motion::Segment& segment) {
        const bool ceiling=segment.normal[1]<-.5f;
        const bool wall=std::abs(segment.normal[0])>.01f || std::abs(segment.normal[2])>.01f;
        state_.wall_contacts[role]+=wall ? 1 : 0;
        state_.ceiling_contacts[role]+=ceiling ? 1 : 0;
        if (wall && wall_normal_[role].x==0 && wall_normal_[role].y==0 && wall_normal_[role].z==0)
            wall_normal_[role]={segment.normal[0],segment.normal[1],segment.normal[2]};
        if (ceiling) state_.vertical_speed[role]=0;
        // Spring flights slide (host policy, as StepSpring): a wall stops the planar impulse, a ceiling ends it.
        if (wall && state_.spring_airborne[role]) state_.spring_planar_velocity[role]={};
        if (ceiling && state_.spring_airborne[role]) {
            state_.spring_planar_velocity[role]={};
            state_.spring_airborne[role]=false;
            state_.cannon_flight[role]=false;
            state_.flight_gravity[role]=0;
            state_.spring_no_control[role]=0;
        }
    };
    for (unsigned i=0;i<motion.count;++i) {
        const auto& part=motion.path[i];
        const stage_solids::Vector start{p.x,p.y,p.z}, end{part.center[0],part.center[1]-bodyRadius,part.center[2]};
        // Platform carry must sweep feet against terrain too: walkable
        // terrain is excluded from body response, and an endpoint probe alone
        // can miss a crossed floor or ramp. SweepSupport tests motion into the
        // face normal, so horizontal carry can also enter rising terrain.
        // Airborne feet also compete for solid support along the resolved path.
        if (!was_supported || was_on_solid) {
            const auto terrain=ground_->SweepSupport(start,end);
            const auto solid=!was_supported ? solids_->Support(start,end,{time,part.time}) :
                std::optional<stage_solids::Contact>{};
            if (solid && (!terrain || solid->fraction<terrain->fraction)) {
                p={solid->position[0],solid->position[1],solid->position[2]};
                const auto* body=solids_->Find(solid->id);
                stage_solids::Vector carry{};
                for (unsigned axis=0;axis<3;++axis)
                    carry[axis]=(body->current[axis]-body->previous[axis])*(interval.end-solid->time);
                const auto carried=solids_->Move({p.x,p.y+bodyRadius,p.z},carry,bodyRadius,{solid->time,interval.end},ground_);
                p={carried.center[0],carried.center[1]-bodyRadius,carried.center[2]};
                for (unsigned j=0;j<carried.count;++j) record(carried.path[j]);
                state_.body_limits+=carried.limited ? 1 : 0;
                landed=true;
                break;
            }
            if (terrain) {
                p={terrain->position[0],terrain->position[1],terrain->position[2]};
                // Continue time even after terrain landing: a later moving
                // wall must still be able to hit these stationary feet.
                const float contact_time=time+(part.time-time)*terrain->fraction;
                const auto rest=solids_->Move({p.x,p.y+bodyRadius,p.z},{},bodyRadius,{contact_time,interval.end},ground_);
                p={rest.center[0],rest.center[1]-bodyRadius,rest.center[2]};
                for (unsigned j=0;j<rest.count;++j) record(rest.path[j]);
                state_.body_limits+=rest.limited ? 1 : 0;
                landed=true;
                break;
            }
        }
        p={end[0],end[1],end[2]};
        time=part.time;
        record(part);
    }
    if (motion.limited && !landed) { ++state_.body_limits; state_.vertical_speed[role]=0; }
    // Grounded walking allows the existing two-unit step window; airborne
    // landings only tolerate contact rounding. Freeze transforms at this endpoint.
    const float window=was_supported ? stepHeight : .002f;
    const auto terrain=ground_->Probe(p.x,p.y,p.z,window,window);
    const auto solid=solids_->Support({p.x,p.y+window,p.z},{p.x,p.y-window,p.z},{interval.end,interval.end});
    const bool choose_solid=solid && (!terrain || solid->position[1]>terrain->y);
    if ((was_supported || landed) && (solid || terrain)) {
        const float y=choose_solid ? solid->position[1] : terrain->y;
        const auto adjusted=solids_->Move({p.x,p.y+bodyRadius,p.z},{0,y-p.y,0},bodyRadius,{interval.end,interval.end},ground_);
        for (unsigned i=0;i<adjusted.count;++i) record(adjusted.path[i]);
        state_.body_limits+=adjusted.limited ? 1 : 0;
        if (!adjusted.limited && std::abs(adjusted.center[1]-bodyRadius-y)<.002f) {
            p={adjusted.center[0],adjusted.center[1]-bodyRadius,adjusted.center[2]};
            // Depenetration during the adjustment can change X/Z. Re-probe
            // the actual feet rather than saving the old footprint/anchor.
            const auto final_terrain=ground_->Probe(p.x,p.y,p.z,.002f,.002f);
            const auto final_solid=solids_->Support({p.x,p.y+.002f,p.z},{p.x,p.y-.002f,p.z},
                                                    {interval.end,interval.end});
            if (final_terrain || final_solid) {
                state_.grounded[role]=true;
                if (final_solid && (!final_terrain || final_solid->position[1]>final_terrain->y))
                    state_.ground_solid[role]=State::SolidSupport{final_solid->id,final_solid->local};
                else state_.ground_polygon[role]=final_terrain->polygon;
                state_.vertical_speed[role]=0;
                state_.spring_airborne[role]=false;
                state_.cannon_flight[role]=false;
                state_.spring_planar_velocity[role]={};
                if (!was_supported) ++state_.landings;
            }
        }
        else if (was_supported && previous_polygon &&
                 std::none_of(motion.path.begin(),motion.path.begin()+motion.count,
                              [](const auto& part){return part.object!=0;})) {
            // A ceiling may refuse the vertical part of a terrain step. Keep
            // the last supported sample only if the return sweep is clear at
            // the current object poses. Never rewind a moving-object push.
            const auto restored=solids_->Move({p.x,p.y+bodyRadius,p.z},
                {before.x-p.x,before.y-p.y,before.z-p.z},bodyRadius,{interval.end,interval.end},ground_);
            if (!restored.limited && std::abs(restored.center[0]-before.x)<.0001f &&
                std::abs(restored.center[1]-bodyRadius-before.y)<.0001f && std::abs(restored.center[2]-before.z)<.0001f) {
                p=before;
                state_.grounded[role]=true;
                state_.ground_polygon[role]=previous_polygon;
                state_.vertical_speed[role]=0;
            }
        }
    }
}

void Team::BeginJump(std::size_t role, bool companion) {
    state_.vertical_speed[role]=jumpSpeed;
    state_.grounded[role]=false;
    state_.ground_polygon[role].reset();
    state_.ground_solid[role].reset();
    if (companion) ++state_.companion_jumps[role]; else ++state_.jumps;
}
void Team::ClearCompanionJumps() noexcept {
    jump_cues_={}; state_.pending_companion_jump.fill(false);
}
void Team::QueueCompanionJumps(Vec3 takeoff, Vec3 direction) {
    ClearCompanionJumps();
    for (unsigned role=0;role<3;++role) {
        if (role==state_.leader || state_.spring_airborne[role] || !state_.grounded[role]) continue;
        jump_cues_[role]={takeoff,direction,90};
    }
}
bool Team::ConsumeCompanionJump(std::size_t role, Vec3 step) {
    auto& cue=jump_cues_[role];
    if (!cue.remaining) return false;
    --cue.remaining;
    if (!state_.grounded[role] || state_.spring_airborne[role]) return false;
    const auto& p=state_.positions[role];
    if (cue.direction.x==0 && cue.direction.z==0) { cue.remaining=0; return true; }
    const auto dx=p.x-cue.takeoff.x, dz=p.z-cue.takeoff.z;
    const auto ahead=dx*cue.direction.x+dz*cue.direction.z;
    const auto across=dx*cue.direction.z-dz*cue.direction.x;
    const auto travel=step.x*cue.direction.x+step.z*cue.direction.z;
    // Delay a running jump until this member reaches the takeoff plane. The
    // bounded corridor permits the normal formation spacing, not distant hops.
    if (ahead>8 || std::abs(across)>24 || std::abs(p.y-cue.takeoff.y)>4) return false;
    if (ahead+travel < -1 || travel<=0) return false;
    cue.remaining=0;
    return true;
}

void Team::Step(const input::PadStatus& pad) {
    previous_feet_ = state_.positions;
    state_.attacked = false;
    StepCore(AnyHeld() ? input::PadStatus{} : pad);
    if (ccl_) ApplyCcl(previous_feet_);
}

void Team::ApplyCcl(const std::array<Vec3,3>& before) {
    for (std::size_t role = 0; role < 3; ++role) {
        const auto& p = state_.positions[role];
        // Positions are feet; the form-9 centre is one body radius above.
        const ccl_shapes::Vec3 centre{p.x, p.y + bodyRadius, p.z};
        const ccl_shapes::Vec3 prev{before[role].x, before[role].y + bodyRadius, before[role].z};
        const auto r = ccl_->Resolve(centre, prev, bodyRadius, ccl_body_);
        ApplyCollision(role, {{r.position.x, r.position.y - bodyRadius, r.position.z}, r.flags, r.reacted, r.moved, r.unmodelled});
    }
}

void Team::ApplyCollision(std::size_t role, const CollisionResult& r) {
    if (role >= 3 || state_.held[role]) return;
    state_.ccl_flags[role] = r.flags;
    state_.ccl_unmodelled[role] += r.unmodelled ? 1 : 0;
    if (!r.reacted && !r.moved) return;
    ++state_.ccl_contacts[role];
    if (!r.moved) return;
    state_.positions[role] = r.feet;
    // Standing on a record cancels downward speed; the next tick's gravity
    // re-lands it, so grounded/support ownership is left to terrain and solids.
    if ((r.flags & ccl_shapes::kFlagAbove) && state_.vertical_speed[role] < 0) {
        state_.vertical_speed[role] = 0;
        ++state_.ccl_landings[role];
    }
}

void Team::StepCore(const input::PadStatus& pad) {
    air_planar_={};
    solid_frame_ = ground_ && solids_ &&
        (std::any_of(solids_->Bodies().begin(),solids_->Bodies().end(),[](const auto& b){return b.has_value();}) ||
         std::any_of(state_.ground_solid.begin(),state_.ground_solid.end(),[](const auto& s){return s.has_value();}));
    if (solid_frame_) for (unsigned role=0;role<3;++role) {
        const auto& support=state_.ground_solid[role];
        if (support && !solids_->Find(support->id)) {
            state_.grounded[role]=false;
            state_.ground_solid[role].reset();
        }
    }
    if (state_.switch_transition) --state_.switch_transition;
    bool jump = false;
    bool switched = false;
    const bool springLocked = std::any_of(state_.spring_no_control.begin(), state_.spring_no_control.end(),
                                          [](std::uint16_t ticks) { return ticks != 0; });
    // A budget belongs to the team, so handoffs and repeated airborne presses
    // cannot refill flight. Only a fully landed formation can recharge it.
    if (ground_ && state_.action != Action::Flight &&
        std::all_of(state_.grounded.begin(), state_.grounded.end(), [](bool b) { return b; }))
        state_.flight_remaining = kFlightTicks;
    if (state_.action != Action::None) {
        ++state_.action_tick;
        if ((state_.action == Action::SpeedDash && state_.action_tick >= kDashTicks) ||
            (state_.action == Action::PowerStrike && state_.action_tick >= kStrikeTicks) ||
            (state_.action == Action::Flight && (!(pad.buttons & input::kButtonB) || !state_.flight_remaining)) ||
            (state_.action != Action::Flight && !state_.grounded[state_.leader]) || pad.error != 0)
            CancelAction();
    }
    if (pad.error == 0 && !springLocked) {
        const auto buttons = static_cast<std::uint16_t>(pad.buttons & teamButtons);
        const auto pressed = static_cast<std::uint16_t>(buttons & ~previous_buttons_);
        previous_buttons_ = buttons;
        jump = (pressed & input::kButtonA) != 0;
        const auto switching = buttons & switchButtons;
        if ((pressed & switchButtons) && (switching == input::kButtonX || switching == input::kButtonY) &&
            state_.switch_transition == 0) {
            ClearCompanionJumps();
            const auto oldLeader = state_.leader;
            const bool backwards = switching == input::kButtonX;
            state_.leader = static_cast<std::uint8_t>((oldLeader + (backwards ? 2 : 1)) % 3);
            // The reconstructed leader-selection routine changes only the
            // team's leader and previous indices. Keep each member's world
            // position, support and momentum with that member, so the new
            // leader starts from its actual formation slot instead of taking
            // the old anchor. Followers then re-slot through the normal
            // quarter-gap correction.
            state_.last_switch = backwards ? 6 : 7; // fn_80091830 queued form
            state_.switch_transition = kSwitchTransitionTicks;
            ++state_.switches;
            switched = true;
            CancelAction();
        }
        const bool steering = pad.stick_x || pad.stick_y;
        steering_ = steering;
        if (steering && state_.action != Action::SpeedDash && state_.action != Action::PowerStrike) {
            const auto turn = static_cast<std::int32_t>(std::lround(std::atan2(pad.stick_x, pad.stick_y) * (65536.0 / tau)));
            state_.yaw = WrapYaw(start_yaw_ + turn);
        }
        // A handoff wins over a simultaneous action press. B takes precedence
        // over A; holding either button never queues another action.
        if (ground_ && !switched && state_.action == Action::None && (pressed & input::kButtonB)) {
            const auto role = state_.leader;
            if ((role == 2 && state_.flight_remaining) || (role != 2 && state_.grounded[role])) {
                state_.action = ActionForCharacter(state_.characters[role]);
                state_.action_tick = 0;
                if (state_.action == Action::Flight) {
                    ClearCompanionJumps();
                    state_.spring_airborne.fill(false);
                    state_.cannon_flight.fill(false);
                    state_.spring_planar_velocity.fill({});
                }
                jump = false;
                ++state_.action_starts[role];
            }
        }
        if (state_.action != Action::None) {
            jump = false;
            ++state_.action_ticks[state_.leader];
        }
        state_.attacked = state_.action == Action::SpeedDash || state_.action == Action::PowerStrike;
        if (ground_ && jump && state_.grounded[state_.leader]) {
            const auto direction=steering ? Rotate(0,1,state_.yaw) : Vec3{};
            QueueCompanionJumps(state_.positions[state_.leader],direction);
            BeginJump(state_.leader,false);
            jump=false;
        }
        if (state_.action == Action::SpeedDash) {
            const auto step = Rotate(0, dashStride, state_.yaw);
            const auto contacts = state_.wall_contacts[state_.leader];
            MovePlanar(state_.leader, step.x, step.z);
            if (state_.wall_contacts[state_.leader] != contacts) CancelAction();
        } else if (steering && state_.action != Action::PowerStrike) {
            // PADClamp caps a cardinal axis at 72. Saturate the disk as a final
            // bound for callers supplying a pair outside its octagonal range.
            const float x = pad.stick_x, y = pad.stick_y;
            const float scale = (state_.action == Action::Flight ? flightStride : formations[state_.leader].stride) /
                                (std::max)(72.0f, std::hypot(x, y));
            const auto step = Rotate(x * scale, y * scale, start_yaw_);
            MovePlanar(state_.leader, step.x, step.z);
        }
    } else {
        // Reconnect and spring control locks require a fresh button edge.
        previous_buttons_ = teamButtons;
        if (pad.error != 0) ClearCompanionJumps();
    }
    run_velocity_.fill({});
    std::array<bool,3> panel_dashed{};
    for (unsigned role = 0; role < 3; ++role) {
        if (!state_.panel_dash_ticks[role] || state_.held[role]) continue;
        panel_dashed[role] = true;
        const auto step = state_.panel_dash_velocity[role];
        if (!--state_.panel_dash_ticks[role]) {
            state_.panel_dash_velocity[role] = {};
            state_.carry_velocity[role] = step; // host speed carry
            carry_slope_[role] = 0;
        }
        const auto walls = state_.wall_contacts[role];
        const bool was_grounded = state_.grounded[role];
        wall_normal_[role] = {};
        if (was_grounded) run_velocity_[role] = step;
        MovePlanar(role, step.x, step.z);
        if (state_.wall_contacts[role] != walls && was_grounded && RampRun(role, step)) {
            state_.panel_dash_ticks[role] = 0;
            state_.panel_dash_velocity[role] = {};
            state_.spring_no_control[role] = 0;
        }
    }
    for (unsigned role = 0; role < 3; ++role)
        if (!panel_dashed[role]) StepCarry(role);
    state_.strike_active = state_.action == Action::PowerStrike &&
                           state_.action_tick >= 6 && state_.action_tick < 14;
    for (std::uint8_t role = 0; role < state_.positions.size(); ++role) {
        if (role == state_.leader) continue;
        if (state_.spring_no_control[role] || state_.held[role] || panel_dashed[role]) continue;
        const auto& carry = state_.carry_velocity[role];
        if (carry.x != 0 || carry.z != 0) continue;
        const auto target = FollowerTarget(state_, role,air_planar_[state_.leader]);
        const auto& position = state_.positions[role];
        // fn_800EE4D0 turns a leader-relative slot and applies one quarter of
        // the gap as velocity. This host tick integrates the planar step.
        const Vec3 step{.25f * (target.x - position.x),0,.25f * (target.z - position.z)};
        if (ground_ && ConsumeCompanionJump(role,step)) BeginJump(role,true);
        MovePlanar(role,step.x,step.z);
    }
    if (ground_) {
        if (solid_frame_) {
            if (state_.action == Action::Flight) --state_.flight_remaining;
            const auto ceilings=state_.ceiling_contacts[state_.leader];
            const auto walls=state_.wall_contacts[state_.leader];
            // Resolve the leader first so flight followers use its final height.
            for (unsigned index=0;index<3;++index) {
                const auto role=static_cast<unsigned>((state_.leader+index)%3);
                if (state_.held[role]) continue;
                float vertical=state_.grounded[role] ? 0.f : state_.spring_airborne[role] ? FlightFall(role) :
                    (std::max)(-maxFallSpeed,state_.vertical_speed[role]-gravity);
                if (state_.action == Action::Flight) {
                    vertical=role==state_.leader ? flightRise : std::clamp(.25f*(state_.positions[state_.leader].y-state_.positions[role].y),-1.5f,1.5f);
                    state_.ground_solid[role].reset();
                    state_.grounded[role]=false;
                }
                if (state_.spring_airborne[role]) {
                    air_planar_[role].x+=state_.spring_planar_velocity[role].x;
                    air_planar_[role].z+=state_.spring_planar_velocity[role].z;
                }
                const auto run_walls=state_.wall_contacts[role];
                const bool run_grounded=state_.grounded[role];
                wall_normal_[role]={};
                MoveWithSolids(role,vertical);
                // Ramp run on the solids path: the deferred ground move met a steep rising face.
                if (run_grounded && state_.wall_contacts[role]!=run_walls &&
                    (run_velocity_[role].x!=0 || run_velocity_[role].z!=0) && RampRun(role,run_velocity_[role])) {
                    state_.panel_dash_ticks[role]=0;
                    state_.panel_dash_velocity[role]={};
                    state_.spring_no_control[role]=0;
                }
            }
            if (state_.ceiling_contacts[state_.leader]!=ceilings) CancelAction();
            if (state_.action==Action::SpeedDash && state_.wall_contacts[state_.leader]!=walls) CancelAction();
        } else if (state_.action == Action::Flight) {
            --state_.flight_remaining;
            const auto ceilings = state_.ceiling_contacts[state_.leader];
            MoveAirborne(state_.leader, flightRise);
            for (std::size_t role = 0; role < state_.positions.size(); ++role) {
                if (role == state_.leader) continue;
                // Lift both companions toward the flyer without teleporting
                // their feet. Descending corrections still sweep for support.
                const auto gap = state_.positions[state_.leader].y - state_.positions[role].y;
                MoveAirborne(role, std::clamp(.25f * gap, -1.5f, 1.5f));
            }
            if (state_.ceiling_contacts[state_.leader] != ceilings) CancelAction();
        } else {
            for (std::size_t role = 0; role < state_.positions.size(); ++role) {
                if (state_.held[role]) continue;
                if (state_.spring_airborne[role]) StepSpring(role);
                else StepGravity(role);
            }
        }
        // A diagnostic stage can have open edges. Restart the formation after
        // passing beneath all possible support, retaining the observed counters.
        for (const auto& p : state_.positions) {
            if (p.y >= ground_->Resource().bounds_min[1] - spawnDrop) continue;
            state_.leader = start_leader_;
            state_.yaw = start_yaw_;
            state_.positions = spawn_positions_;
            state_.ground_polygon = spawn_polygons_;
            ResetMotion();
            ++state_.void_recoveries;
            break;
        }
        Regroup();
    }
    for (unsigned role=0;role<3;++role) {
        auto& ticks=state_.spring_no_control[role];
        if (ticks && !--ticks && ring_flight_[role] && state_.spring_airborne[role])
            state_.spring_planar_velocity[role]={};
        if (!ticks) ring_flight_[role]=false;
    }
    for (unsigned role=0;role<3;++role) state_.pending_companion_jump[role]=jump_cues_[role].remaining!=0;
    for (unsigned role=0;role<3;++role) {
        auto& p=state_.positions[role];
        if (state_.held[role]) { state_.body_overlap[role].reset(); continue; }
        state_.body_overlap[role]=solid_frame_ ?
            solids_->Overlap({p.x,p.y+bodyRadius,p.z},bodyRadius,1,ground_) : std::nullopt;
        if (!state_.body_overlap[role]) continue;
        state_.grounded[role]=false;
        state_.ground_polygon[role].reset();
        state_.ground_solid[role].reset();
        state_.vertical_speed[role]=0;
        state_.spring_planar_velocity[role]={};
        state_.spring_airborne[role]=false;
        state_.cannon_flight[role]=false;
        if (role==state_.leader) CancelAction();
        // An initially impossible gap may have reopened by the final pose.
        // Try only bounded local depenetration there, never another full frame
        // of object translation or a distant teleport out of a solid.
        const stage_solids::Vector center{p.x,p.y+bodyRadius,p.z};
        const auto recovery=solids_->Move(center,{},bodyRadius,{1,1},ground_);
        const float distance=std::hypot(recovery.center[0]-center[0],recovery.center[1]-center[1],
                                        recovery.center[2]-center[2]);
        if (!recovery.limited && distance<=bodyRadius && !solids_->Overlap(recovery.center,bodyRadius,1,ground_)) {
            p={recovery.center[0],recovery.center[1]-bodyRadius,recovery.center[2]};
            state_.body_overlap[role].reset();
            ++state_.body_recoveries[role];
            for (unsigned i=0;i<recovery.count;++i) {
                const auto& normal=recovery.path[i].normal;
                state_.ceiling_contacts[role]+=normal[1]<-.5f ? 1 : 0;
                state_.wall_contacts[role]+=(std::abs(normal[0])>.01f || std::abs(normal[2])>.01f) ? 1 : 0;
            }
        } else ++state_.body_overlap_ticks[role];
    }
    UpdateSurfaces();
}
} // namespace port::stage_team
