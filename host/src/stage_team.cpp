#include "port/stage_team.hpp"
#include "port/stage_ground.hpp"
#include "port/stage_body.hpp"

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
constexpr float elevatedSpawnDrop = 256;
// A one-unit horizontal interval rises by at most sqrt(3) on a walkable face.
constexpr float groundSampleSpacing = 1;
constexpr float jumpSpeed = 3.5f, gravity = .25f, maxFallSpeed = 12;
constexpr float dashStride = 4.5f, flightRise = .75f;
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

BreakableTarget Team::PlaceStrikeTarget() const {
    if (!ground_) throw std::invalid_argument("Strike target requires terrain");
    const auto offset = Rotate(0, dashStride * kDashTicks + strikeReach, start_yaw_);
    const auto& start = spawn_positions_[start_leader_];
    const auto x = start.x + offset.x, z = start.z + offset.z;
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
    CancelAction();
    ClearCompanionJumps();
    ClearGroundRoute();
    state_.grounded[role] = false;
    state_.ground_polygon[role].reset();
    state_.vertical_speed[role] = v[1];
    state_.spring_planar_velocity[role] = {v[0],0,v[2]};
    state_.spring_airborne[role] = true;
    state_.spring_no_control[role] = impulse.no_control_ticks;
    ++state_.spring_launches[role];
}

Team::Team(stage_locator::Start locator, const stage_ground::Ground* ground)
    : ground_(ground), start_yaw_(WrapYaw(locator.yaw)) {
    if (!std::isfinite(locator.x) || !std::isfinite(locator.y) || !std::isfinite(locator.z) ||
        locator.formation < 0 || locator.formation >= 13)
        throw std::invalid_argument("Invalid team start locator");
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
        RecordGroundRoute();
    }
}

bool Team::CanWalk(Vec3 from, Vec3 to, bool match_height) const {
    const float distance = std::hypot(to.x-from.x,to.z-from.z);
    // Bound prediction work independently of a separated member's distance.
    if (distance > 64) return false;
    const auto samples = (std::max)(1u,static_cast<unsigned>(std::ceil(distance/groundSampleSpacing)));
    const auto origin = from;
    for (unsigned i=1;i<=samples;++i) {
        const float fraction = static_cast<float>(i)/samples;
        const float x=origin.x+(to.x-origin.x)*fraction, z=origin.z+(to.z-origin.z)*fraction;
        const auto horizontal=stage_body::Move(*ground_,{from.x,from.y+bodyRadius,from.z},
            {x-from.x,0,z-from.z},bodyRadius,false);
        if (horizontal.contacts || horizontal.limited) return false;
        const auto support=ground_->Probe(x,from.y,z,stepHeight,stepHeight);
        if (!support) return false;
        const auto vertical=stage_body::Move(*ground_,{x,from.y+bodyRadius,z},
            {0,support->y-from.y,0},bodyRadius,false);
        if (vertical.contacts || vertical.limited) return false;
        from={x,support->y,z};
    }
    // A breadcrumb on another level is not reached merely by walking under it.
    return !match_height || std::abs(from.y-to.y)<.01f;
}

void Team::ClearGroundRoute() noexcept {
    route_begin_=route_end_=0;
    route_cursor_.fill(0);
    state_.following_route.fill(false);
    state_.route_points=0;
}

void Team::RecordGroundRoute() {
    const auto leader=state_.leader;
    if (!ground_ || !state_.grounded[leader] || state_.spring_airborne[leader] || state_.action==Action::Flight) {
        ClearGroundRoute();
        return;
    }
    const auto p=state_.positions[leader];
    if (route_end_!=route_begin_) {
        const auto previous=route_[(route_end_-1)%routeCapacity];
        if (std::hypot(p.x-previous.x,p.z-previous.z)<1 && std::abs(p.y-previous.y)<1) return;
    }
    route_[route_end_%routeCapacity]=p;
    ++route_end_;
    if (route_end_-route_begin_>routeCapacity) ++route_begin_;
    state_.route_points=static_cast<std::uint32_t>(route_end_-route_begin_);
}

Vec3 Team::GroundFollowerStep(std::size_t role, Vec3 target, Vec3 step) {
    const auto p=state_.positions[role];
    auto& following=state_.following_route[role];
    // Keep the source-backed quarter-gap correction on freely walkable ground.
    // Once routed, require a clear route to the whole slot before rejoining it.
    const Vec3 endpoint{p.x+step.x,p.y,p.z+step.z};
    const Vec3 direct=following ? target : endpoint;
    if (CanWalk(p,direct,false) && (!following || CanWalk(p,endpoint,false))) { following=false; return step; }
    const bool starting=!following;
    following=true;
    ++state_.route_ticks[role];
    if (route_begin_==route_end_) { ++state_.route_wait_ticks[role]; return {}; }

    // A tight passage uses single file, with a distinct trailing distance for
    // each companion. Do not pull both members onto the leader's latest point.
    const auto slot=(role+2u-state_.leader)%3u;
    const float trailing=10.0f*(slot+1);
    auto goal=route_end_-1;
    float behind=0;
    while (goal>route_begin_ && behind<trailing) {
        const auto a=route_[goal%routeCapacity],b=route_[(goal-1)%routeCapacity];
        behind+=std::hypot(a.x-b.x,a.z-b.z);
        --goal;
    }
    const auto available_end=goal+1;

    auto& cursor=route_cursor_[role];
    if (starting || cursor<route_begin_ || cursor>=available_end) {
        // Distance comparisons are cheap; only a bounded neighborhood of the
        // nearest anchor receives the more expensive body/support prediction.
        float nearest=INFINITY;
        cursor=route_begin_;
        for(auto i=route_begin_;i<available_end;++i) {
            const auto q=route_[i%routeCapacity];
            const float d=std::hypot(q.x-p.x,q.y-p.y,q.z-p.z);
            if(d<nearest) { nearest=d; cursor=i; }
        }
    }
    const auto end=(std::min)(available_end,cursor+32);
    std::optional<std::uint64_t> reachable;
    Vec3 selected{};
    for(auto i=cursor;i<end;++i) {
        const auto q=route_[i%routeCapacity];
        if (!CanWalk(p,q,true)) continue;
        const float dx=q.x-p.x,dz=q.z-p.z,distance=std::hypot(dx,dz);
        const float scale=distance>3 ? 3/distance : 1;
        const Vec3 candidate{dx*scale,0,dz*scale};
        // The bounded stride has different subdivision endpoints from the
        // whole look-ahead segment; validate exactly what MovePlanar will use.
        if (!CanWalk(p,{p.x+candidate.x,p.y,p.z+candidate.z},false)) continue;
        reachable=i;
        selected=candidate;
    }
    if (!reachable) { ++state_.route_wait_ticks[role]; return {}; }
    cursor=*reachable;
    return selected;
}

bool Team::MoveBody(std::size_t role, Vec3 delta, bool slide) {
    auto& p = state_.positions[role];
    const auto moved = stage_body::Move(*ground_, {p.x,p.y+bodyRadius,p.z}, {delta.x,delta.y,delta.z}, bodyRadius, slide);
    p = {moved.center[0], moved.center[1]-bodyRadius, moved.center[2]};
    state_.wall_contacts[role] += moved.wall ? 1 : 0;
    state_.ceiling_contacts[role] += moved.ceiling ? 1 : 0;
    state_.body_limits += moved.limited ? 1 : 0;
    return moved.contacts != 0;
}

void Team::MovePlanar(std::size_t role, float dx, float dz) {
    auto& p = state_.positions[role];
    if (!ground_) { p.x += dx; p.z += dz; return; }
    if (!state_.grounded[role]) {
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
        air_planar_[role].x += dx * (1-fraction);
        air_planar_[role].z += dz * (1-fraction);
        return;
    }
}

void Team::StepSpring(std::size_t role) {
    auto& p = state_.positions[role];
    auto& planar = state_.spring_planar_velocity[role];
    auto& speed = state_.vertical_speed[role];
    speed = (std::max)(-maxFallSpeed,speed-gravity);
    const auto steering = std::exchange(air_planar_[role],{});
    const Vec3 delta{planar.x+steering.x,speed,planar.z+steering.z};
    const auto foot = ground_->SweepSupport({p.x,p.y,p.z},{p.x+delta.x,p.y+delta.y,p.z+delta.z});
    const Vec3 requested = foot ? Vec3{foot->position[0]-p.x,foot->position[1]-p.y,foot->position[2]-p.z} : delta;
    // Limit the body sweep to the earliest floor, so walls beyond a landing
    // cannot affect the result. Spring momentum stops on impact; gravity then
    // resumes. Ordinary walking still uses the existing sliding response.
    const bool blocked = MoveBody(role,requested,false);
    if (blocked) { planar = {}; speed = 0; }
    if (foot && !blocked) {
        p = {foot->position[0],foot->position[1],foot->position[2]};
        planar = {}; speed = 0;
        state_.spring_airborne[role] = false;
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

void Team::BeginJump(std::size_t role, bool companion) {
    state_.vertical_speed[role]=jumpSpeed;
    state_.grounded[role]=false;
    state_.ground_polygon[role].reset();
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
    air_planar_={};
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
        if ((pressed & switchButtons) && (switching == input::kButtonX || switching == input::kButtonY)) {
            ClearCompanionJumps();
            ClearGroundRoute();
            const auto oldLeader = state_.leader;
            const bool backwards = switching == input::kButtonX;
            state_.leader = static_cast<std::uint8_t>((oldLeader + (backwards ? 2 : 1)) % 3);
            // Preserve the team's world anchor when handing over control.
            std::swap(state_.positions[state_.leader], state_.positions[oldLeader]);
            std::swap(state_.grounded[state_.leader], state_.grounded[oldLeader]);
            std::swap(state_.ground_polygon[state_.leader], state_.ground_polygon[oldLeader]);
            std::swap(state_.vertical_speed[state_.leader], state_.vertical_speed[oldLeader]);
            std::swap(state_.spring_planar_velocity[state_.leader], state_.spring_planar_velocity[oldLeader]);
            std::swap(state_.spring_airborne[state_.leader], state_.spring_airborne[oldLeader]);
            state_.last_switch = backwards ? 6 : 7; // fn_80091830 queued form
            ++state_.switches;
            switched = true;
            CancelAction();
        }
        const bool steering = pad.stick_x || pad.stick_y;
        if (steering && state_.action != Action::SpeedDash && state_.action != Action::PowerStrike) {
            const auto turn = static_cast<std::int32_t>(std::lround(std::atan2(pad.stick_x, pad.stick_y) * (65536.0 / tau)));
            state_.yaw = WrapYaw(start_yaw_ + turn);
        }
        // A handoff wins over a simultaneous action press. B takes precedence
        // over A; holding either button never queues another action.
        if (ground_ && !switched && state_.action == Action::None && (pressed & input::kButtonB)) {
            const auto role = state_.leader;
            if ((role == 2 && state_.flight_remaining) || (role != 2 && state_.grounded[role])) {
                state_.action = role == 0 ? Action::SpeedDash : role == 1 ? Action::PowerStrike : Action::Flight;
                state_.action_tick = 0;
                if (state_.action == Action::Flight) {
                    ClearCompanionJumps();
                    ClearGroundRoute();
                    state_.spring_airborne.fill(false);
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
            const float scale = formations[state_.leader].stride /
                                (std::max)(72.0f, std::hypot(x, y));
            const auto step = Rotate(x * scale, y * scale, start_yaw_);
            MovePlanar(state_.leader, step.x, step.z);
        }
    } else {
        // Reconnect and spring control locks require a fresh button edge.
        previous_buttons_ = teamButtons;
        if (pad.error != 0) { ClearCompanionJumps(); ClearGroundRoute(); }
    }
    if (pad.error==0) RecordGroundRoute();
    state_.strike_active = state_.action == Action::PowerStrike &&
                           state_.action_tick >= 6 && state_.action_tick < 14;
    for (std::uint8_t role = 0; role < state_.positions.size(); ++role) {
        if (role == state_.leader) continue;
        if (state_.spring_no_control[role]) continue;
        const auto target = FollowerTarget(state_, role,air_planar_[state_.leader]);
        const auto& position = state_.positions[role];
        // fn_800EE4D0 turns a leader-relative slot and applies one quarter of
        // the gap as velocity. This host tick integrates the planar step.
        Vec3 step{.25f * (target.x - position.x),0,.25f * (target.z - position.z)};
        if (ground_ && ConsumeCompanionJump(role,step)) BeginJump(role,true);
        if (ground_ && state_.grounded[role] && state_.action!=Action::Flight)
            step=GroundFollowerStep(role,target,step);
        else state_.following_route[role]=false;
        MovePlanar(role,step.x,step.z);
    }
    if (ground_) {
        if (state_.action == Action::Flight) {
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
            for (std::size_t role = 0; role < spawn_polygons_.size(); ++role)
                state_.grounded[role] = spawn_polygons_[role].has_value();
            state_.vertical_speed.fill(0);
            state_.spring_no_control.fill(0);
            state_.spring_planar_velocity.fill({});
            state_.spring_airborne.fill(false);
            ClearCompanionJumps();
            ClearGroundRoute();
            CancelAction();
            state_.flight_remaining = kFlightTicks;
            ++state_.void_recoveries;
            break;
        }
    }
    for (auto& ticks : state_.spring_no_control) if (ticks) --ticks;
    for (unsigned role=0;role<3;++role) state_.pending_companion_jump[role]=jump_cues_[role].remaining!=0;
}
} // namespace port::stage_team
