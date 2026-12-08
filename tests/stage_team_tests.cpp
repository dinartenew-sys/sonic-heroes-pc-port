#include "port/stage_team.hpp"
#include "port/stage_ground.hpp"
#include "port/stage_session.hpp"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>

namespace {
using port::input::PadStatus;
using port::input::kButtonX;
using port::input::kButtonY;
using port::set_runtime::Vec3;
using port::stage_team::Team;
int checks = 0;

void Check(bool ok, const char* detail) {
    ++checks;
    if (!ok) throw std::runtime_error(detail);
}
bool Near(Vec3 a, Vec3 b) {
    return std::abs(a.x - b.x) < 1e-4f && std::abs(a.y - b.y) < 1e-4f &&
           std::abs(a.z - b.z) < 1e-4f;
}
PadStatus Sample(int x = 0, int y = 0, std::uint16_t buttons = 0) {
    PadStatus pad;
    pad.stick_x = static_cast<std::int8_t>(x);
    pad.stick_y = static_cast<std::int8_t>(y);
    pad.buttons = buttons;
    return pad;
}

void LocatorCases() {
    constexpr std::uint8_t expected[] = {0,1,2,2,0,1,1,0,1,2,0,1,2};
    for (int mode = 0; mode < 13; ++mode) {
        Team team({10,20,30,-16384,mode,0,0});
        const auto snapshot = team.Snapshot();
        Check(snapshot.leader == expected[mode] && snapshot.yaw == 49152,
              "Locator mode or signed yaw did not select the correct initial formation");
        Check(Near(snapshot.positions[snapshot.leader], {10,20,30}), "Leader missed stage start");
        team.Step({});
        for (std::size_t i = 0; i < 3; ++i)
            Check(Near(team.Snapshot().positions[i], snapshot.positions[i]), "Settled neutral team drifted");
    }
    for (int mode : {-1,13}) {
        bool rejected = false;
        try { Team team({0,0,0,0,mode,0,0}); (void)team; }
        catch (const std::invalid_argument&) { rejected = true; }
        Check(rejected, "Invalid locator mode accepted");
    }
    bool rejected = false;
    try { Team team({0,0,std::numeric_limits<float>::infinity(),0,0,0,0}); (void)team; }
    catch (const std::invalid_argument&) { rejected = true; }
    Check(rejected, "Non-finite team start accepted");
}

void MovementCases() {
    Team team({10,3,20,0,0,0,0});
    const auto initial = team.Snapshot();
    team.Step(Sample(0,72));
    const auto first = team.Snapshot();
    Check(Near(first.positions[0], {10,3,21.5f}) && first.yaw == 0, "Forward full tilt");
    for (std::size_t role = 1; role < 3; ++role) {
        const auto p = initial.positions[role];
        Check(Near(first.positions[role], {p.x,p.y,p.z+.375f}), "One-quarter follower correction");
    }
    team.Step(Sample(36,0));
    Check(Near(team.Snapshot().positions[0], {10.75f,3,21.5f}) && team.Snapshot().yaw == 16384,
          "Half tilt should move half a stride and turn toward +X");
    team.Step(Sample(0,72));
    Check(Near(team.Snapshot().positions[0], {10.75f,3,23}) && team.Snapshot().yaw == 0,
          "Steering basis should remain tied to locator yaw");

    constexpr float strides[] = {1.5f,1.0f,1.2f};
    for (int role = 0; role < 3; ++role) {
        Team quarter({0,11,0,16384,role,0,0});
        quarter.Step(Sample(0,72));
        Check(Near(quarter.Snapshot().positions[role], {strides[role],11,0}), "Role speed and quarter-turn heading");
        Team half({0,11,0,32768,role,0,0});
        half.Step(Sample(0,72));
        Check(Near(half.Snapshot().positions[role], {0,11,-strides[role]}), "Half-turn locator movement");
        Team diagonal({0,11,0,0,role,0,0});
        diagonal.Step(Sample(72,72));
        const auto p = diagonal.Snapshot().positions[role];
        Check(std::abs(std::hypot(p.x,p.z) - strides[role]) < 1e-4f &&
              diagonal.Snapshot().yaw == 8192 && p.y == 11, "Diagonal movement saturation or heading");
    }
}

void SwitchCases() {
    for (int start = 0; start < 3; ++start) for (bool forward : {false,true}) {
        Team team({18,2,-6,32768,start,0,0});
        const auto before = team.Snapshot();
        const auto button = forward ? kButtonY : kButtonX;
        team.Step(Sample(0,0,button));
        const auto first = team.Snapshot();
        const auto expectedRole = (start + (forward ? 1 : 2)) % 3;
        Check(first.leader == expectedRole && first.switches == 1 &&
              first.last_switch == (forward ? 7 : 6), "Source switch request or direction");
        Check(Near(first.positions[expectedRole], before.positions[expectedRole]) &&
              first.grounded[expectedRole] == before.grounded[expectedRole] &&
              first.vertical_speed[expectedRole] == before.vertical_speed[expectedRole],
              "Handoff starts the new leader at its own slot with its own support");
        for (std::size_t role = 0; role < 3; ++role) {
            const auto a = before.positions[role], b = first.positions[role];
            Check(std::hypot(b.x-a.x, b.z-a.z) <= 8.0f && b.y == a.y &&
                  first.grounded[role] == before.grounded[role] &&
                  first.vertical_speed[role] == before.vertical_speed[role],
                  "Handoff moves no member beyond one follower correction");
        }
        // Followers converge to the new formation through the ordinary
        // quarter-gap correction rather than an instantaneous re-slot.
        team.Step(Sample(0,0,button));
        Check(team.Snapshot().switches == 1 && team.Snapshot().switch_transition != 0,
              "Holding a switch moved leadership twice or missed the transition");
        team.Step({});
        team.Step(Sample(0,0,button));
        Check(team.Snapshot().switches == 1,
              "A formation request during the handoff transition was accepted");
        while (team.Snapshot().switch_transition) team.Step({});
        team.Step(Sample(0,0,button));
        Check(team.Snapshot().switches == 2, "Transition expiry did not rearm the switch");
        for (int tick = 0; tick < 45; ++tick) team.Step({});
        const auto settled = team.Snapshot();
        team.Step({});
        const auto after = team.Snapshot();
        for (std::size_t role = 0; role < 3; ++role)
            Check(Near(settled.positions[role], after.positions[role]),
                  "Formation settles after the handoff");
    }
    Team team({0,0,0,0,0,0,0});
    team.Step(Sample(0,0,kButtonX | kButtonY));
    team.Step(Sample(0,0,kButtonY));
    Check(team.Snapshot().switches == 0, "Simultaneous switch inputs caused a switch");
    auto lost = Sample(0,72,kButtonX);
    lost.error = -1;
    team.Step(lost);
    Check(Near(team.Snapshot().positions[0], {}) && team.Snapshot().switches == 0,
          "Disconnected pad moved the leader or switched formation");
    team.Step(Sample(0,0,kButtonX));
    Check(team.Snapshot().switches == 0, "Held button on reconnect switched formation");
    team.Step({});
    team.Step(Sample(0,0,kButtonX));
    Check(team.Snapshot().leader == 2, "A fresh press after reconnect did not switch");
}

// Rectangle with optional rise along +Z. Both triangles face upward.
void Platform(port::collision::Resource& mesh, float z0, float z1, float y, float slope = 0) {
    const auto first = static_cast<std::uint16_t>(mesh.positions.size());
    const float y1 = y + slope * (z1 - z0);
    mesh.positions.insert(mesh.positions.end(), {{-64,y,z0},{-64,y1,z1},{64,y1,z1},{64,y,z0}});
    for (const auto corners : {std::array<int,3>{0,1,2}, {0,2,3}}) {
        port::collision::Polygon p;
        for (int i = 0; i < 3; ++i) p.indices[i] = static_cast<std::uint16_t>(first + corners[i]);
        p.normal = {0,1,-slope};
        mesh.polygons.push_back(p);
    }
    mesh.header.position_count = static_cast<std::uint16_t>(mesh.positions.size());
    mesh.header.polygon_count = static_cast<std::uint16_t>(mesh.polygons.size());
    mesh.bounds_min = {-64,(std::min)(mesh.bounds_min[1], (std::min)(y,y1)), (std::min)(mesh.bounds_min[2],z0)};
    mesh.bounds_max = {64,(std::max)(mesh.bounds_max[1], (std::max)(y,y1)), (std::max)(mesh.bounds_max[2],z1)};
}

void ElevatedStarts() {
    using port::stage_ground::Ground;
    using port::stage_locator::Start;
    port::collision::Resource mesh;
    Platform(mesh, -32, 8, 30);
    const Ground floor(std::move(mesh));
    constexpr Start start{0,250,0,0,0,0,0};
    Team falling(start, &floor);
    const auto spawn = falling.Snapshot();
    for (std::size_t role = 0; role < 3; ++role)
        Check(spawn.positions[role].y == 250 && !spawn.grounded[role] &&
              !spawn.ground_polygon[role] && spawn.vertical_speed[role] == 0,
              "Elevated members must start at locator height with no contact");
    for (int tick = 1; tick <= 42; ++tick) {
        falling.Step(Sample(0,0,port::input::kButtonA)); // A held in the air cannot launch a jump.
        const auto& s = falling.Snapshot();
        const float y = tick == 42 ? 30.f : 250.f - .125f * tick * (tick + 1);
        for (std::size_t role = 0; role < 3; ++role)
            Check(Near(s.positions[role], {spawn.positions[role].x,y,spawn.positions[role].z}) &&
                  s.grounded[role] == (tick == 42) && s.ground_polygon[role].has_value() == s.grounded[role],
                  "A 220-unit neutral start must fall under gravity until each foot reaches the floor");
    }
    Check(falling.Snapshot().jumps == 0 && falling.Snapshot().landings == 3 &&
          falling.Snapshot().void_recoveries == 0, "Each elevated member must land once without jumping");

    const auto yStart = [](float y, int state = 0) { return Start{0,y,0,0,0,state,0}; };
    Check(Team(yStart(94), &floor).Snapshot().grounded[0], "Ordinary spawn snap includes a 64-unit drop");
    Check(!Team(yStart(95), &floor).Snapshot().grounded[0], "Elevated start begins beyond the ordinary snap");
    Check(!Team(yStart(286), &floor).Snapshot().grounded[0], "Elevated start includes a 256-unit drop");
    auto rejected = [](Start locator, const Ground& ground) {
        try { Team team(locator, &ground); }
        catch (const std::invalid_argument&) { return true; }
        return false;
    };
    Check(rejected(yStart(286.125f), floor), "A floor beyond the elevated spawn limit must be rejected");
    for (int state : {1,2,3})
        Check(rejected(yStart(250, state), floor), "Only neutral starts support the elevated drop");
    port::collision::Resource ledge;
    Platform(ledge, -2, 2, 30); // Only the leader has floor underfoot.
    Check(rejected(start, Ground(std::move(ledge))), "Each follower requires its own verified landing surface");
    port::collision::Resource distant;
    Platform(distant, -32, 32, 134217728.f);
    Check(rejected(yStart(134217728.f + 224), Ground(std::move(distant))),
          "Heights too large to resolve a gravity tick cannot start airborne");

    port::collision::Resource levels;
    Platform(levels, -32, 8, 30);
    Platform(levels, -1, 2, 240); // Leader starts grounded, followers must descend.
    const Ground mixed(std::move(levels));
    Team recovering(start, &mixed);
    const auto initial = recovering.Snapshot();
    Check(initial.grounded[0] && initial.positions[0].y == 240 && !initial.grounded[1] &&
          !initial.grounded[2], "Start contact is determined independently for each member");
    for (int tick = 0; tick < 150 && !recovering.Snapshot().void_recoveries; ++tick)
        recovering.Step(Sample(0,72));
    const auto& restored = recovering.Snapshot();
    Check(restored.void_recoveries == 1 && restored.grounded == initial.grounded &&
          restored.ground_polygon == initial.ground_polygon && restored.vertical_speed == initial.vertical_speed,
          "Void recovery must restore mixed grounded and airborne contact state");
    for (std::size_t role = 0; role < 3; ++role)
        Check(Near(restored.positions[role], initial.positions[role]), "Recovery must restore each spawn height");
    recovering.Step({});
    Check(restored.positions[0].y == 240 && restored.positions[1].y == 249.75f &&
          restored.positions[2].y == 249.75f, "Post-recovery gravity must resume for airborne members only");
}

// Host restart (death/checkpoint): placement as at construction, motion cleared, counters kept, and the new
// locator becomes the void recovery target.
// Host regroup policy: a follower stranded on a floor 150 below rejoins the grounded leader's slot after
// 60 ticks; a nearby follower and a leader in the air do not trigger it.
void RegroupCases() {
    using port::stage_ground::Ground;
    port::collision::Resource mesh;
    Platform(mesh, -64, 64, 0);
    Platform(mesh, -64, 64, -150);
    const Ground floor(std::move(mesh));
    Team team({0,0,0,0,0,0,0}, &floor);
    for (int i = 0; i < 3; ++i) team.Step(Sample());
    const auto leader = team.Snapshot().leader;
    const auto stranded = static_cast<std::size_t>((leader + 1) % 3);
    const auto other = static_cast<std::size_t>((leader + 2) % 3);
    const auto at = team.Snapshot().positions[stranded];
    team.Hold(stranded, {at.x, -140, at.z});
    team.LaunchCannon(stranded, {at.x, -140, at.z}, {{0, 0, 0}, 0});
    for (int i = 0; i < 20; ++i) team.Step(Sample());
    Check(team.Snapshot().grounded[stranded] && team.Snapshot().positions[stranded].y == -150 &&
          team.Snapshot().regroups == 0, "The follower lands on the lower floor");
    for (int i = 0; i < 30; ++i) team.Step(Sample());
    Check(team.Snapshot().regroups == 0 && team.Snapshot().positions[stranded].y == -150,
          "A follower stranded under 60 ticks stays put");
    for (int i = 0; i < 20; ++i) team.Step(Sample());
    const auto& s = team.Snapshot();
    Check(s.regroups == 1 && s.grounded[stranded] && s.positions[stranded].y == 0 && s.stranded_ticks[stranded] == 0 &&
          std::hypot(s.positions[stranded].x - s.positions[leader].x, s.positions[stranded].z - s.positions[leader].z) < 20,
          "After 60 stranded ticks the follower rejoins its slot on the leader's floor");
    Check(s.positions[other].y == 0 && s.stranded_ticks[other] == 0, "A follower near its slot is not counted");
    // The leader in the air (a spring) defers the regroup, which happens once it lands.
    const auto again = team.Snapshot().positions[stranded];
    team.Hold(stranded, {again.x, -140, again.z});
    team.LaunchCannon(stranded, {again.x, -140, again.z}, {{0, 0, 0}, 0});
    team.LaunchSpring(leader, {{0, 8, 0}, 0});
    for (int i = 0; i < 62; ++i) team.Step(Sample());
    Check(team.Snapshot().regroups == 1 && !team.Snapshot().grounded[leader], "No regroup while the leader is airborne");
    for (int i = 0; i < 20 && team.Snapshot().regroups == 1; ++i) team.Step(Sample());
    Check(team.Snapshot().regroups == 2 && team.Snapshot().grounded[leader] && team.Snapshot().positions[stranded].y == 0,
          "The regroup follows the leader's landing");
}

// Host policy: a dash ring flight flies straight for its no-control time, then drops its planar drift and falls.
void DashRingDriftCases() {
    port::collision::Resource mesh;
    Platform(mesh, -400, 400, 0);
    const port::stage_ground::Ground floor(std::move(mesh));
    Team ring(port::stage_locator::Start{0,0,0,0,0,0,0}, &floor);
    ring.LaunchDashRing(0, {{0, 1, 3}, 10});
    for (int tick = 0; tick < 9; ++tick) ring.Step({});
    Check(ring.Snapshot().spring_no_control[0] == 1 && ring.Snapshot().spring_planar_velocity[0].z == 3 &&
          ring.Snapshot().vertical_speed[0] == 1, "A dash ring flight holds its launch for the no-control time");
    ring.Step({});
    const auto ended = ring.Snapshot();
    Check(ended.spring_no_control[0] == 0 && ended.spring_airborne[0] && ended.spring_planar_velocity[0].x == 0 &&
          ended.spring_planar_velocity[0].z == 0, "A dash ring flight drops its planar drift when control returns");
    const float z = ended.positions[0].z;
    for (int tick = 0; tick < 40 && !ring.Snapshot().grounded[0]; ++tick) ring.Step({});
    Check(ring.Snapshot().grounded[0] && std::abs(ring.Snapshot().positions[0].z - z) < 1e-3f,
          "The member then falls straight down");
    Team spring(port::stage_locator::Start{0,0,0,0,0,0,0}, &floor);
    spring.LaunchSpring(0, {{0, 1, 3}, 10});
    for (int tick = 0; tick < 10; ++tick) spring.Step({});
    Check(spring.Snapshot().spring_planar_velocity[0].z == 3, "A regular spring flight keeps its drift");
}

void RestartCases() {
    using port::stage_ground::Ground;
    using port::stage_locator::Start;
    port::collision::Resource mesh;
    Platform(mesh, -32, 8, 30);
    const Ground floor(std::move(mesh));
    Team team(Start{0,30,0,0,0,0,0}, &floor);
    for (int tick = 0; tick < 4; ++tick) team.Step(Sample(0,72,port::input::kButtonA));
    const auto moving = team.Snapshot();
    Check(moving.jumps == 1 && !moving.grounded[0], "Restart setup must leave the leader airborne");

    const Start post{20,30,-4,16384,0,0,0};
    team.Restart(post);
    const auto placed = team.Snapshot();
    Check(placed.restarts == 1 && placed.jumps == moving.jumps && placed.yaw == 16384 &&
          Near(placed.positions[placed.leader], {20,30,-4}), "Restart must place the leader at the locator");
    for (std::size_t role = 0; role < 3; ++role)
        Check(placed.grounded[role] && placed.vertical_speed[role] == 0 && placed.ground_polygon[role],
              "Restart must clear motion and land each member on supported ground");
    Check(placed.action == port::stage_team::Action::None && placed.switch_transition == 0,
          "Restart must cancel actions and the handoff transition");

    bool rejected = false;
    try { team.Restart(Start{1000,30,1000,0,0,0,0}); }
    catch (const std::invalid_argument&) { rejected = true; }
    Check(rejected && team.Snapshot().restarts == 1, "An unsupported restart must be rejected");
    for (std::size_t role = 0; role < 3; ++role)
        Check(Near(team.Snapshot().positions[role], placed.positions[role]),
              "A rejected restart must leave the team unchanged");

    for (int tick = 0; tick < 400 && team.Snapshot().void_recoveries == moving.void_recoveries; ++tick)
        team.Step(Sample(0,72));
    const auto& recovered = team.Snapshot();
    Check(recovered.void_recoveries == moving.void_recoveries + 1, "Walking off the platform must recover");
    for (std::size_t role = 0; role < 3; ++role)
        Check(Near(recovered.positions[role], placed.positions[role]),
              "Void recovery after a restart must return to the restart placement");
}

void TerrainCases() {
    using port::stage_ground::Ground;
    constexpr auto a = port::input::kButtonA;
    constexpr port::stage_locator::Start start{0,10,0,0,0,0,0};
    port::collision::Resource slopes;
    Platform(slopes, -32, 32, -8, .25f);
    Platform(slopes, -32, 32, 18); // Above the spawn ceiling.
    Ground ground(std::move(slopes));
    Team uphill(start, &ground);
    Check(uphill.Snapshot().terrain_enabled && uphill.Snapshot().positions[0].y == 0,
          "Initial attachment selects the floor in the locator window");
    for (int i = 0; i < 8; ++i) {
        uphill.Step(Sample(0,72));
        const auto& s = uphill.Snapshot();
        for (std::size_t role = 0; role < 3; ++role) {
            const auto p = s.positions[role];
            Check(s.grounded[role] && s.ground_polygon[role] && *s.ground_polygon[role] < 2 &&
                  std::abs(p.y - .25f * p.z) < 1e-4f, "Each member follows its own slope contact");
        }
    }
    port::collision::Resource steep;
    Platform(steep, -40, 40, -60, 1.5f); // 56 degrees, a 2.25-unit rise per Sonic stride.
    Ground steepGround(std::move(steep));
    Team traversing(start, &steepGround);
    for (int tick = 0; tick < 32; ++tick) {
        traversing.Step(Sample(0, tick < 16 ? 72 : -72));
        const auto& state = traversing.Snapshot();
        const auto expectedZ = 1.5f * (tick < 16 ? tick + 1 : 31 - tick);
        Check(std::abs(state.positions[0].z - expectedZ) < 1e-4f,
              "Leader traverses the full stride uphill and downhill");
        for (std::size_t role = 0; role < 3; ++role) {
            const auto p = state.positions[role];
            Check(state.grounded[role] && state.ground_polygon[role] &&
                  std::abs(p.y - 1.5f * p.z) < 1e-4f && state.airborne_ticks == 0,
                  "The leader and both turning followers stay on a continuous steep slope");
        }
    }
    bool rejected = false;
    try { Team outside({0,1000,0,0,0,0,0}, &ground); }
    catch (const std::invalid_argument&) { rejected = true; }
    Check(rejected, "A locator without nearby support must fail explicitly");

    Team jump(start, &ground);
    jump.Step(Sample(0,72,a)); // Running jump leaves the companions grounded until takeoff.
    auto first = jump.Snapshot();
    Check(first.jumps == 1 && !first.grounded[0] && !first.ground_polygon[0] &&
          first.positions[0].y > 0 && first.vertical_speed[0] > 0, "A pressed on support starts the jump");
    // Keep running so the delayed companion reaches the saved takeoff plane
    // and starts its own jump before leadership changes.
    for (int i = 0; i < 30 && jump.Snapshot().grounded[2]; ++i) jump.Step(Sample(0,72));
    const auto beforeHandoff = jump.Snapshot();
    Check(!beforeHandoff.grounded[2] && beforeHandoff.vertical_speed[2] > 0 &&
          beforeHandoff.companion_jumps[2] == 1,
          "Delayed companion starts its own jump before the airborne handoff");
    jump.Step(Sample(0,0,kButtonX));
    const auto handoff = jump.Snapshot();
    const float ownFall = beforeHandoff.vertical_speed[2] - .25f;
    Check(handoff.leader == 2 && !handoff.grounded[2] &&
          handoff.positions[2].x == beforeHandoff.positions[2].x &&
          handoff.positions[2].z == beforeHandoff.positions[2].z &&
          std::abs(handoff.positions[2].y - (beforeHandoff.positions[2].y + ownFall)) < 1e-5f &&
          std::abs(handoff.vertical_speed[2] - ownFall) < 1e-5f && !handoff.grounded[0],
          "Midair handoff keeps the new leader's own position and rising motion");
    for (int i = 0; i < 60; ++i) jump.Step({});
    const auto end = jump.Snapshot();
    Check(end.grounded[2] && end.positions[2].y == 18 && end.ground_polygon[2] &&
          *end.ground_polygon[2] >= 2 && end.vertical_speed[2] == 0 &&
          end.jumps == 1 && end.companion_jumps[2] == 1 && end.airborne_ticks > 2,
          "The handed-over leader lands on the one-sided deck after its own jump");
    auto disconnected = Sample(0,0,a);
    disconnected.error = -1;
    jump.Step(disconnected);
    jump.Step(Sample(0,0,a));
    Check(jump.Snapshot().jumps == 1, "Held jump on reconnection must rearm first");
    jump.Step({});
    jump.Step(Sample(0,0,a));
    Check(jump.Snapshot().jumps == 2 && !jump.Snapshot().grounded[2],
          "A new press after landing initiates another jump");

    port::collision::Resource steps;
    Platform(steps, -32, 2, 0);
    Platform(steps, 2, 100, -9);
    Ground lower(std::move(steps));
    Team ledge(start, &lower);
    for (int i = 0; i < 3; ++i) ledge.Step(Sample(0,72));
    Check(!ledge.Snapshot().grounded[0] && !ledge.Snapshot().ground_polygon[0] &&
          ledge.Snapshot().positions[0].y < 0 && ledge.Snapshot().positions[0].y > -9,
          "Leaving the upper ledge falls across the gap without snapping to the lower platform");
    for (int i = 0; i < 24; ++i) ledge.Step({});
    Check(ledge.Snapshot().grounded[0] && std::abs(ledge.Snapshot().positions[0].y + 9) < 1e-4f,
          "Descending sweep lands at the lower platform without tunnelling");

    port::collision::Resource highStep;
    Platform(highStep, -32, 2, 0);
    Platform(highStep, 2, 32, 3);
    Ground high(std::move(highStep));
    Team below(start, &high);
    below.Step(Sample(0,72));
    below.Step(Sample(0,72));
    Check(!below.Snapshot().grounded[0] && !below.Snapshot().ground_polygon[0] &&
          below.Snapshot().positions[0].y < 0,
          "Losing the lower platform cannot snap the foot up onto an isolated high deck");

    port::collision::Resource island;
    Platform(island, -32, 2, 0);
    Ground edge(std::move(island));
    Team falling(start, &edge);
    const auto spawn = falling.Snapshot();
    for (int i = 0; i < 100 && !falling.Snapshot().void_recoveries; ++i) falling.Step(Sample(0,72));
    const auto& recovered = falling.Snapshot();
    Check(recovered.void_recoveries == 1 && recovered.leader == spawn.leader && recovered.airborne_ticks > 0,
          "Falling below the collision map restores the spawn formation");
    for (std::size_t role = 0; role < 3; ++role)
        Check(Near(recovered.positions[role], spawn.positions[role]) && recovered.grounded[role] &&
              recovered.ground_polygon[role] == spawn.ground_polygon[role] && recovered.vertical_speed[role] == 0,
              "Void recovery restores all three verified contacts");
    Team flat(start);
    flat.Step(Sample(0,0,a));
    Check(!flat.Snapshot().terrain_enabled && !flat.Snapshot().jumps && flat.Snapshot().positions[0].y == 10,
          "Legacy team mode retains planar movement without a terrain sampler");
}

void StrikeTargetPlacement() {
    using port::stage_ground::Ground;
    port::collision::Resource mesh;
    Platform(mesh, -64, 200, 0);
    const Ground ground(std::move(mesh));
    const auto straight = Team({0,0,10,0,0,0,0}, &ground).PlaceStrikeTarget();
    Check(std::abs(straight.position[0] + 7) < 1e-4f &&
          std::abs(straight.position[1] - 3) < 1e-4f &&
          std::abs(straight.position[2] - 87) < 1e-4f,
          "Strike target follows the power slot on the start heading");
    const auto turned = Team({-40,0,10,0x4000,0,0,0}, &ground).PlaceStrikeTarget();
    Check(std::abs(turned.position[0] - 37) < 1e-4f &&
          std::abs(turned.position[1] - 3) < 1e-4f &&
          std::abs(turned.position[2] - 17) < 1e-4f,
          "Rotated strike target follows the rotated power slot");
}

void CharacterDispatch() {
    using namespace port::stage_team;
    using port::stage_ground::Ground;
    constexpr Character all[] = {
        Character::Sonic, Character::Knuckles, Character::Tails,
        Character::Shadow, Character::Omega, Character::Rouge,
        Character::Amy, Character::Big, Character::Cream,
        Character::Espio, Character::Vector, Character::Charmy,
    };
    constexpr const char* names[] = {
        "Sonic", "Knuckles", "Tails", "Shadow", "Omega", "Rouge",
        "Amy", "Big", "Cream", "Espio", "Vector", "Charmy",
    };
    for (std::size_t i = 0; i < std::size(all); ++i) {
        Check(std::string(CharacterName(all[i])) == names[i], "Character name table");
        const auto expected = i % 3 == 0 ? Action::SpeedDash
                            : i % 3 == 1 ? Action::PowerStrike : Action::Flight;
        Check(ActionForCharacter(all[i]) == expected, "Per-character action dispatch table");
    }
    port::collision::Resource mesh;
    Platform(mesh, -64, 64, 0);
    const Ground ground(std::move(mesh));
    for (std::uint8_t team = 0; team < 4; ++team) for (std::uint8_t role = 0; role < 3; ++role) {
        Team t({0,0,10,0,role,0,0}, &ground, team);
        const auto start = t.Snapshot();
        Check(start.characters == kRosters[team].members &&
              std::string(CharacterName(start.characters[role])) == names[team*3+role],
              "Roster character identity");
        t.Step(Sample(0,0,port::input::kButtonB));
        Check(t.Snapshot().action == ActionForCharacter(start.characters[role]) &&
              t.Snapshot().action != Action::None, "Roster member starts its own action");
    }
    bool rejected = false;
    try { Team t({0,0,10,0,0,0,0}, &ground, 4); (void)t; }
    catch (const std::invalid_argument&) { rejected = true; }
    Check(rejected, "Invalid roster index accepted");
}

void TransitionMovement() {
    using namespace port::stage_team;
    using port::stage_ground::Ground;
    constexpr auto a = port::input::kButtonA;
    port::collision::Resource mesh;
    Platform(mesh, -64, 64, 0);
    const Ground ground(std::move(mesh));
    Team t({0,0,10,0,0,0,0}, &ground);
    t.Step(Sample(0,0,kButtonY));
    Check(t.Snapshot().leader == 1 && t.Snapshot().switch_transition != 0,
          "Handoff starts a formation transition");
    const auto before = t.Snapshot();
    t.Step(Sample(0,72));
    const auto moved = t.Snapshot();
    Check(moved.switch_transition != 0 && moved.positions[1].z == before.positions[1].z + 1.0f &&
          moved.grounded[1], "Movement continues during the formation transition");
    t.Step(Sample(0,0,a));
    Check(t.Snapshot().jumps == 1 && !t.Snapshot().grounded[1],
          "Jump continues during the formation transition");
}

void ActionCases() {
    using namespace port::stage_team;
    constexpr auto a = port::input::kButtonA, b = port::input::kButtonB;
    port::collision::Resource mesh;
    Platform(mesh, -256, 256, 0);
    const port::stage_ground::Ground ground(std::move(mesh));
    const auto start = [](int role) { return port::stage_locator::Start{0,10,0,0,role,0,0}; };

    Team dash(start(0), &ground);
    for (unsigned tick = 0; tick < kDashTicks; ++tick) {
        // Try to steer and jump after the initial forward action press.
        dash.Step(tick == 0 ? Sample(0,72,b | a) : Sample(72,0,b | a));
        const auto& s = dash.Snapshot();
        Check(s.action == Action::SpeedDash && s.action_tick == tick && s.yaw == 0 &&
              Near(s.positions[0], {0,0,4.5f * (tick + 1)}) && s.jumps == 0,
              "Dash must own heading and travel for exactly its duration, with B ahead of A");
    }
    dash.Step(Sample(0,0,b));
    Check(dash.Snapshot().action == Action::None && dash.Snapshot().action_starts[0] == 1 &&
          dash.Snapshot().action_ticks[0] == 18 && std::abs(dash.Snapshot().positions[0].z - 81) < .0001f,
          "Held B cannot repeat a completed dash or extend its travel");
    dash.Step({});
    dash.Step(Sample(0,0,b));
    Check(dash.Snapshot().action_starts[0] == 2 && dash.Snapshot().action_tick == 0,
          "A released and repressed dash starts a new action");
    auto lost = Sample(0,0,b); lost.error = -1;
    const auto before = dash.Snapshot().positions[0];
    dash.Step(lost);
    dash.Step(Sample(0,0,b));
    Check(dash.Snapshot().action == Action::None && Near(dash.Snapshot().positions[0], before) &&
          dash.Snapshot().action_starts[0] == 2, "Focus loss cancels dash and requires B to rearm");

    Team strike(start(1), &ground);
    BreakableTarget target{{0,3,6}};
    unsigned active = 0;
    for (unsigned tick = 0; tick < kStrikeTicks; ++tick) {
        strike.Step(Sample(0,72,b | a));
        const auto& s = strike.Snapshot();
        active += s.strike_active ? 1u : 0u;
        target.ApplyStrike(s, ground, tick + 1);
        Check(target.broken == (tick >= 6) && target.hit_frame == (tick < 6 ? 0u : 7u),
              "Power strike breaks a target once on its first active frame");
        if (tick == 6) {
            for (const auto point : {std::array<float,3>{0,3,-6}, {0,3,11.1f}, {0,8.1f,6}, {5.1f,3,6}}) {
                BreakableTarget miss{point};
                miss.ApplyStrike(s, ground, tick + 1);
                Check(!miss.broken && !miss.hit_frame, "Out-of-reach cube must survive");
            }
            BreakableTarget tangent{{5,3,6}};
            tangent.ApplyStrike(s, ground, tick + 1);
            Check(tangent.broken, "Exact tangency against cube side must register");
        }
        Check(s.action == Action::PowerStrike && s.action_tick == tick && Near(s.positions[1], {}) &&
              s.strike_active == (tick >= 6 && tick < 14) && s.jumps == 0,
              "Power strike must remain rooted through wind-up, contact and recovery");
    }
    strike.Step(Sample(0,0,b));
    Check(active == 8 && !strike.Snapshot().strike_active && strike.Snapshot().action == Action::None &&
          strike.Snapshot().action_starts[1] == 1 && strike.Snapshot().action_ticks[1] == 30,
          "Power contact window must end before recovery and must not repeat on hold");

    for (int role : {0,1}) {
        Team air(start(role), &ground);
        air.Step(Sample(0,0,a));
        air.Step(Sample(0,0,b));
        Check(air.Snapshot().action == Action::None && air.Snapshot().action_starts[role] == 0,
              "Dash and strike need ground support");
    }
    Team handoff(start(0), &ground);
    handoff.Step(Sample(0,0,kButtonY | b));
    handoff.Step(Sample(0,0,b));
    Check(handoff.Snapshot().leader == 1 && handoff.Snapshot().action == Action::None &&
          handoff.Snapshot().action_starts[1] == 0, "Handoff consumes a simultaneous B press");
    handoff.Step({});
    handoff.Step(Sample(0,0,b));
    while (handoff.Snapshot().switch_transition) handoff.Step({});
    handoff.Step(Sample(0,0,kButtonX));
    Check(handoff.Snapshot().leader == 0 && handoff.Snapshot().action == Action::None &&
          !handoff.Snapshot().strike_active, "Handoff cancels a power strike");

    // Host flight stride (host policy): a full-stick flight moves the flyer 2.0 a tick, not Tails' walking 1.2.
    Team steered(start(2), &ground);
    steered.Step(Sample(0,0,b));
    const float flight_z = steered.Snapshot().positions[2].z;
    steered.Step(Sample(0,72,b));
    Check(steered.Snapshot().action == Action::Flight &&
          std::abs(steered.Snapshot().positions[2].z - flight_z - 2.0f) < 1e-4f, "Flight stride 2.0 at full stick");

    Team flight(start(2), &ground);
    for (unsigned tick = 0; tick < kFlightTicks; ++tick) {
        flight.Step(Sample(0,0,b));
        const auto& s = flight.Snapshot();
        Check(s.action == Action::Flight && s.action_tick == tick && s.flight_remaining == kFlightTicks - 1 - tick &&
              s.positions[2].y == .75f * (tick + 1) && !s.grounded[0] && !s.grounded[1] && !s.grounded[2] &&
              !s.ground_polygon[0] && !s.ground_polygon[1] && !s.ground_polygon[2],
              "Held flight lifts all three members and spends exactly one shared tick");
    }
    const auto peak = flight.Snapshot();
    Check(peak.positions[0].y > 65 && peak.positions[1].y > 65 && peak.action_starts[2] == 1 &&
          peak.action_ticks[2] == kFlightTicks, "Both companions must travel with the flyer");
    Check(std::abs(peak.positions[0].x + 18) < .001f && std::abs(peak.positions[1].x - 18) < .001f &&
          std::abs(peak.positions[0].z + 6) < .001f && std::abs(peak.positions[1].z + 6) < .001f,
          "Assisted flight must spread both companions to keep the flyer visible");
    flight.Step(Sample(0,0,b));
    Check(flight.Snapshot().action == Action::None && flight.Snapshot().flight_remaining == 0 &&
          flight.Snapshot().vertical_speed[2] == .5f, "Exhaustion resumes gravity with existing momentum");
    flight.Step({});
    flight.Step(Sample(0,0,b));
    Check(flight.Snapshot().action == Action::None && flight.Snapshot().action_starts[2] == 1,
          "An airborne re-press cannot bypass an exhausted flight budget");
    for (int tick = 0; tick < 60; ++tick) flight.Step(Sample(0,0,b));
    const auto& landed = flight.Snapshot();
    Check(landed.action == Action::None && landed.flight_remaining == kFlightTicks && landed.landings == 3 &&
          landed.grounded[0] && landed.grounded[1] && landed.grounded[2] && landed.void_recoveries == 0,
          "Flight must land each member and recharge only after the full formation lands");
    flight.Step({});
    flight.Step(Sample(0,0,b));
    Check(landed.action == Action::Flight && landed.action_starts[2] == 2 && landed.flight_remaining == kFlightTicks - 1,
          "A landed and rearmed flight can begin again");
    flight.Step(Sample(0,0,kButtonY | b));
    Check(landed.action == Action::None && landed.leader == 0 && landed.flight_remaining == kFlightTicks - 1 &&
          !landed.grounded[0], "Airborne handoff cancels flight without refilling or dropping motion");

    Team released(start(2), &ground);
    released.Step(Sample(0,0,a));
    released.Step(Sample(0,0,b));
    Check(released.Snapshot().action == Action::Flight, "Flight can start from a jump");
    released.Step({});
    const auto allowance = released.Snapshot().flight_remaining;
    Check(released.Snapshot().action == Action::None && allowance == kFlightTicks - 1,
          "Releasing B cancels flight without a midair recharge");
    released.Step(Sample(0,0,b));
    Check(released.Snapshot().flight_remaining == allowance - 1 && released.Snapshot().action_tick == 0,
          "Airborne flight resumes using the remainder of the same allowance");
    released.Step(lost);
    released.Step(Sample(0,0,b));
    Check(released.Snapshot().action == Action::None && released.Snapshot().flight_remaining == kFlightTicks - 2,
          "Disconnect stops flight and a held reconnect cannot restart it");

    port::collision::Resource island;
    Platform(island, -32, 2, 0);
    const port::stage_ground::Ground edge(std::move(island));
    Team falling(start(0), &edge);
    falling.Step(Sample(0,0,b));
    falling.Step(Sample(0,0,b));
    Check(falling.Snapshot().action == Action::None && falling.Snapshot().action_ticks[0] == 1,
          "A dash cancels after it loses ground support");
    for (int tick = 0; tick < 90 && !falling.Snapshot().void_recoveries; ++tick) falling.Step({});
    Check(falling.Snapshot().void_recoveries == 1 && falling.Snapshot().action == Action::None &&
          falling.Snapshot().flight_remaining == kFlightTicks, "Void recovery clears transient action state");
    Team planar(start(0));
    planar.Step(Sample(0,0,b));
    Check(planar.Snapshot().action == Action::None && Near(planar.Snapshot().positions[0], {0,10,0}),
          "Role actions require the terrain mode");
}

void BodyCases() {
    using namespace port::stage_team;
    using port::stage_ground::Ground;
    constexpr auto a = port::input::kButtonA, b = port::input::kButtonB;
    constexpr port::stage_locator::Start start{0,10,0,0,0,0,0};
    auto wall = [](port::collision::Resource& r, float z) {
        const auto index = static_cast<std::uint16_t>(r.positions.size());
        r.positions.insert(r.positions.end(), {{-64,-20,z},{64,-20,z},{64,80,z},{-64,80,z}});
        for (const auto corners : {std::array<int,3>{0,1,2}, {0,2,3}}) {
            port::collision::Polygon p;
            p.neighbors.fill(0xffff);
            for (int i = 0; i < 3; ++i) p.indices[i] = static_cast<std::uint16_t>(index+corners[i]);
            r.polygons.push_back(p);
        }
        r.header.position_count = static_cast<std::uint16_t>(r.positions.size());
        r.header.polygon_count = static_cast<std::uint16_t>(r.polygons.size());
    };
    auto roof = [](port::collision::Resource& r, float y) {
        const auto first = r.polygons.size();
        Platform(r,-100,100,y);
        for (auto i = first; i < r.polygons.size(); ++i) std::swap(r.polygons[i].indices[1],r.polygons[i].indices[2]);
    };
    port::collision::Resource room;
    Platform(room,-100,100,0);
    wall(room,18);
    Ground walls(std::move(room));
    BreakableTarget shielded{{0,3,20}};
    Team striker({0,0,14,0,1,0,0}, &walls);
    for (unsigned tick = 0; tick <= 6; ++tick) {
        striker.Step(Sample(0,0,b));
        shielded.ApplyStrike(striker.Snapshot(), walls, tick + 1);
    }
    Check(striker.Snapshot().strike_active && !shielded.broken, "Terrain wall must block target contact");
    Team dash(start,&walls);
    for (int tick = 0; tick < 10; ++tick) dash.Step(Sample(0,0,b));
    const auto& d = dash.Snapshot();
    Check(d.action == Action::None && d.wall_contacts[0] > 0 && d.positions[0].z <= 14 && d.positions[0].z > 13.9f &&
          d.grounded[0] && d.body_limits == 0, "Dash must stop a body radius before the wall and cancel");
    Team interrupted(start,&walls);
    for (int tick = 0; tick < 4; ++tick) interrupted.Step(Sample(0,0, tick == 3 ? a : b));
    Check(interrupted.Snapshot().action_ticks[0] == 4 && interrupted.Snapshot().jumps == 0,
          "Wall impact counts the last dash tick without accepting its simultaneous jump");
    // Host attack policy input: a dash a wall ends still attacked on that tick, and only that tick.
    Team pressed(start,&walls);
    bool ended = false;
    for (int tick = 0; tick < 10 && !ended; ++tick) {
        pressed.Step(Sample(0,0,b));
        const auto& p = pressed.Snapshot();
        if (p.action == Action::None && p.action_ticks[0] > 0) {
            Check(p.attacked && p.wall_contacts[0] > 0, "A dash ended by a wall still reports this tick's attack");
            ended = true;
        } else Check(p.attacked == (p.action == Action::SpeedDash), "A running dash reports its attack");
    }
    pressed.Step(Sample(0,0));
    Check(ended && !pressed.Snapshot().attacked, "The attack flag clears on the next tick without an action");
    for (int tick = 0; tick < 40; ++tick) {
        dash.Step(Sample(36,36));
        for (const auto& p : d.positions) Check(p.z <= 14.001f, "Leader and followers must remain on the wall's near side");
    }
    Check(d.positions[0].x > 25 && d.body_limits == 0, "Diagonal input must slide along the wall");
    const float stopped = d.positions[0].z;
    dash.Step(Sample(0,-72));
    Check(d.positions[0].z < stopped-1.4f, "Retreat from a wall must respond immediately");

    port::collision::Resource low;
    Platform(low,-100,100,0); roof(low,14);
    Ground ceiling(std::move(low));
    Team jump(start,&ceiling);
    bool hit = false;
    for (int tick = 0; tick < 45; ++tick) {
        jump.Step(Sample(0,0,a));
        const auto& s = jump.Snapshot();
        Check(s.positions[0].y <= 6.001f, "Jump head cannot pass through the ceiling");
        if (s.ceiling_contacts[0] && !hit) {
            Check(s.vertical_speed[0] == 0 && !s.grounded[0], "Head impact must zero upward velocity");
            hit = true;
        }
    }
    Check(hit && jump.Snapshot().grounded[0] && jump.Snapshot().grounded[1] && jump.Snapshot().grounded[2] &&
          jump.Snapshot().landings == 3 && jump.Snapshot().jumps == 1 &&
          jump.Snapshot().companion_jumps[1] == 1 && jump.Snapshot().companion_jumps[2] == 1,
          "Standing ceiling jump must land all three members without retriggering");
    auto flyStart = start; flyStart.formation = 2;
    Team fly(flyStart,&ceiling);
    for (int tick = 0; tick < 45; ++tick) {
        fly.Step(Sample(0,0,b));
        for (const auto& p : fly.Snapshot().positions)
            Check(p.y <= 6.001f, "Flight and carried companions cannot pass through the ceiling");
    }
    const auto& f = fly.Snapshot();
    Check(f.ceiling_contacts[2] > 0 && f.action_starts[2] == 1 && f.action_ticks[2] < 90 &&
          f.action == Action::None && f.flight_remaining == kFlightTicks && f.landings == 1 && f.carried_landings == 2 &&
          f.body_limits == 0,
          "Ceiling must cancel flight, land the flyer, set the carried members down and require a new press");
    // Host follower policy: a rescued follower is set down beside the leader; the leader cannot be rescued.
    Team rescued(start,&ceiling);
    bool refused = false;
    try { rescued.Rescue(rescued.Snapshot().leader); } catch (const std::invalid_argument&) { refused = true; }
    try { rescued.Rescue(3); refused = false; } catch (const std::invalid_argument&) {}
    rescued.Rescue(1);
    const auto& r = rescued.Snapshot();
    const auto& lp = r.positions[r.leader];
    Check(refused && r.rescues == 1 && r.grounded[1] &&
          std::hypot(r.positions[1].x-lp.x,r.positions[1].z-lp.z) < 40 && std::abs(r.positions[1].y-lp.y) < 1,
          "Rescue sets a follower down near the leader and refuses the leader or an invalid role");
    port::collision::Resource ramp;
    Platform(ramp,-40,40,-10,.25f); roof(ramp,14);
    Ground tunnel(std::move(ramp));
    Team climbing(start,&tunnel);
    for (int tick = 0; tick < 30; ++tick) climbing.Step(Sample(0,72));
    const auto& c = climbing.Snapshot();
    Check(c.grounded[0] && c.ceiling_contacts[0] > 0 && c.positions[0].y <= 6 &&
          std::abs(c.positions[0].y-.25f*c.positions[0].z) < .001f && c.body_limits == 0,
          "A blocked slope ascent must keep the last supported position instead of entering the floor");
    port::stage_solids::World distant;
    distant.Insert({500,0,0},{1,1,1});
    Team dynamicClimbing(start,&tunnel,0,&distant);
    for (int tick=0;tick<30;++tick) {
        distant.Publish({}); dynamicClimbing.Step(Sample(0,72));
        const auto& state=dynamicClimbing.Snapshot();
        Check(state.grounded[0] && state.positions[0].y<=6.001f &&
              std::abs(state.positions[0].y-.25f*state.positions[0].z)<.001f,
              "Dynamic-world slope ascent retains support when the ceiling prevents a step");
    }
    Check(dynamicClimbing.Snapshot().ceiling_contacts[0]>0 && dynamicClimbing.Snapshot().body_limits==0,
          "Dynamic-world blocked step records ceiling contact without exhausting response");

    port::stage_solids::World movingDeck;
    const auto deck=movingDeck.Insert({0,-2,0},{30,2,30});
    Team carried({0,0,0,0,0,0,0},&walls,0,&movingDeck);
    movingDeck.Publish({{deck,{0,0,0}}}); carried.Step({});
    Check(carried.Snapshot().ground_solid[0].has_value(),"Rising deck acquires terrain-supported member");
    movingDeck.Publish({{deck,{0,0,20}}}); carried.Step({});
    Check(carried.Snapshot().ground_solid[0] && Near(carried.Snapshot().positions[0],{0,2,14}) &&
          carried.Snapshot().wall_contacts[0]>0 && carried.Snapshot().body_limits==0,
          "Platform carry stops against terrain wall while support remains under the member");
    movingDeck.Publish({{deck,{0,0,80}}}); carried.Step({});
    Check(!carried.Snapshot().ground_solid[0] && carried.Snapshot().ground_polygon[0] &&
          Near(carried.Snapshot().positions[0],{0,0,14}),
          "Blocked member transfers to terrain when the deck slides out from underneath");

    port::stage_solids::World lift;
    const auto rising=lift.Insert({0,-2,0},{30,2,30});
    Team trapped({0,0,0,0,0,0,0},&ceiling,0,&lift);
    lift.Publish({{rising,{0,0,0}}}); trapped.Step({});
    lift.Publish({{rising,{0,6,0}}}); trapped.Step({});
    Check(trapped.Snapshot().body_limits>0 && !trapped.Snapshot().ground_solid[0] &&
          trapped.Snapshot().positions[0].y<=6.001f,
          "Unresolvable lift/ceiling contact reports the work limit and does not retain false platform support");
    Check(trapped.Snapshot().body_overlap[0] && trapped.Snapshot().body_overlap_ticks[0]==1 &&
          !trapped.Snapshot().grounded[0] && !trapped.Snapshot().ground_surface[0],
          "Final penetration clears support and is reported separately from iteration limits");
    lift.Publish({{rising,{0,0,0}}}); trapped.Step({});
    Check(!trapped.Snapshot().body_overlap[0] && trapped.Snapshot().body_overlap_ticks[0]==1 &&
          trapped.Snapshot().body_recoveries[0]==1,
          "Reopening the gap clears current overlap without erasing its observed count");
    for (unsigned tick=0;tick<12;++tick) { lift.Publish({}); trapped.Step({}); }
    Check(trapped.Snapshot().ground_solid[0] && !trapped.Snapshot().body_overlap[0],
          "Member can land again after a trapped gap reopens");
}
void MovingSolidCases() {
    port::collision::Resource mesh;
    Platform(mesh,-200,200,-100);
    const port::stage_ground::Ground ground(std::move(mesh));
    port::stage_solids::World world;
    const auto deck=world.Insert({0,-2,0},{30,2,30});
    Team team({0,10,0,0,0,0,0},&ground,0,&world);
    for (unsigned tick=0;tick<30 && !team.Snapshot().ground_solid[0];++tick) {
        world.Publish({}); team.Step({});
    }
    Check(team.Snapshot().ground_solid[0] && team.Snapshot().ground_solid[0]->id==deck &&
          Near(team.Snapshot().positions[0],{}),"Airborne team lands on solid top with stable support identity");
    world.Publish({{deck,{3,0,0}}}); team.Step({});
    Check(Near(team.Snapshot().positions[0],{3,2,0}) && team.Snapshot().grounded[0],
          "Standing member receives one full translation, horizontally and vertically");
    world.Publish({}); team.Step({});
    Check(Near(team.Snapshot().positions[0],{3,2,0}),"Omitted platform update does not replay old carry");
    world.Publish({{deck,{6,0,0}}}); team.Step(Sample(0,0,port::input::kButtonA));
    Check(!team.Snapshot().ground_solid[0] && !team.Snapshot().grounded[0] &&
          Near(team.Snapshot().positions[0],{3,5.25f,0}),"Jump detaches support before platform carry");
    for (unsigned tick=0;tick<40 && !team.Snapshot().ground_solid[0];++tick) {
        world.Publish({}); team.Step({});
    }
    Check(team.Snapshot().ground_solid[0].has_value(),"Jump returns to moving-solid support");
    const auto before=team.Snapshot().positions[0];
    world.Erase(deck); world.Publish({}); team.Step({});
    Check(!team.Snapshot().grounded[0] && !team.Snapshot().ground_solid[0] &&
          team.Snapshot().positions[0].y<before.y,"Removing the last platform starts falling immediately");

    port::stage_solids::World rising;
    const auto lift=rising.Insert({0,-2,0},{30,2,30});
    Team caught({0,10,0,0,0,0,0},&ground,0,&rising);
    rising.Publish({{lift,{0,18,0}}}); caught.Step({});
    Check(caught.Snapshot().ground_solid[0] && Near(caught.Snapshot().positions[0],{0,20,0}),
          "Mid-frame landing receives only remaining lift movement");
    rising.Publish({{lift,{0,8,0}}}); caught.Step({});
    Check(caught.Snapshot().grounded[0] && Near(caught.Snapshot().positions[0],{0,10,0}),
          "Descending support carries standing member without artificial airtime");
    caught.LaunchSpring(0,{{0,3,0},0});
    rising.Publish({{lift,{5,8,0}}}); caught.Step({});
    Check(!caught.Snapshot().ground_solid[0] && Near(caught.Snapshot().positions[0],{0,12.75f,0}),
          "Spring detaches support before translating-platform integration");

    port::stage_solids::World narrow;
    const auto small=narrow.Insert({0,-2,0},{2,2,30});
    Team walker({0,10,0,0,0,0,0},&ground,0,&narrow);
    for (unsigned tick=0;tick<30 && !walker.Snapshot().ground_solid[0];++tick) {
        narrow.Publish({}); walker.Step({});
    }
    narrow.Publish({{small,{1,-2,0}}}); walker.Step(Sample(72));
    Check(walker.Snapshot().ground_solid[0] && Near(walker.Snapshot().positions[0],{2.5f,0,0}),
          "Walking adds player stride to carry exactly once");
    narrow.Publish({}); walker.Step(Sample(72));
    Check(!walker.Snapshot().grounded[0] && !walker.Snapshot().ground_solid[0],
          "Walking beyond the finite deck releases support");
    narrow.Publish({}); walker.Step({});
    Check(walker.Snapshot().positions[0].y<0,"Member falls after walking off the deck");

    port::collision::Resource floorMesh;
    Platform(floorMesh,-200,200,0);
    const port::stage_ground::Ground floor(std::move(floorMesh));
    port::stage_solids::World descending;
    const auto elevator=descending.Insert({0,-2,0},{30,2,30});
    Team rider({0,0,0,0,0,0,0},&floor,0,&descending);
    descending.Publish({{elevator,{0,18,0}}}); rider.Step({});
    Check(rider.Snapshot().ground_solid[0] && Near(rider.Snapshot().positions[0],{0,20,0}),
          "Elevator acquires rider above the terrain before descent");
    descending.Publish({{elevator,{20,-22,0}}}); rider.Step({});
    Check(rider.Snapshot().ground_polygon[0] && !rider.Snapshot().ground_solid[0] &&
          Near(rider.Snapshot().positions[0],{10,0,0}) && !rider.Snapshot().body_overlap[0],
          "Descending carry transfers at terrain contact instead of tunnelling below the floor");
    descending.Publish({{elevator,{40,-42,0}}}); rider.Step({});
    Check(rider.Snapshot().ground_polygon[0] && Near(rider.Snapshot().positions[0],{10,0,0}),
          "Terrain-supported rider no longer follows the departed elevator");

    port::stage_solids::World descentPush;
    const auto pushLift=descentPush.Insert({0,-2,0},{30,2,30});
    const auto lateWall=descentPush.Insert({-40,10,0},{1,10,30});
    Team pushedRider({0,0,0,0,0,0,0},&floor,0,&descentPush);
    descentPush.Publish({{pushLift,{0,18,0}}}); pushedRider.Step({});
    descentPush.Publish({{pushLift,{0,-22,0}},{lateWall,{0,10,0}}}); pushedRider.Step({});
    Check(pushedRider.Snapshot().ground_polygon[0] &&
          Near(pushedRider.Snapshot().positions[0],{5,0,0}) &&
          pushedRider.Snapshot().wall_contacts[0]>0 && !pushedRider.Snapshot().body_overlap[0],
          "After descending carry reaches terrain a later wall still pushes for the remaining interval");

    port::stage_solids::World flushDescent;
    const auto flushLift=flushDescent.Insert({0,-2,0},{30,2,30});
    Team flushRider({0,0,0,0,0,0,0},&floor,0,&flushDescent);
    flushDescent.Publish({{flushLift,{0,0,0}}}); flushRider.Step({});
    flushDescent.Publish({{flushLift,{0,-2,0}}}); flushRider.Step({});
    Check(flushRider.Snapshot().ground_polygon[0] && Near(flushRider.Snapshot().positions[0],{}),
          "Descent ending exactly at terrain transfers support without an extra frame");
    flushDescent.Publish({{flushLift,{0,-22,0}}}); flushRider.Step({});
    Check(flushRider.Snapshot().ground_polygon[0] && Near(flushRider.Snapshot().positions[0],{}),
          "Continued descent from a flush terrain contact leaves the rider on the floor");

    port::collision::Resource rampMesh;
    Platform(rampMesh,-200,200,-100);
    Platform(rampMesh,10,100,0,.5f);
    const port::stage_ground::Ground ramp(std::move(rampMesh));
    port::stage_solids::World rampCarry;
    const auto rampDeck=rampCarry.Insert({0,-2,0},{30,2,30});
    Team rampRider({0,10,0,0,0,0,0},&ramp,0,&rampCarry);
    for (unsigned tick=0;tick<30 && !rampRider.Snapshot().ground_solid[0];++tick) {
        rampCarry.Publish({}); rampRider.Step({});
    }
    Check(rampRider.Snapshot().ground_solid[0] && Near(rampRider.Snapshot().positions[0],{}),
          "Horizontal carry fixture starts on a deck before the rising terrain");
    rampCarry.Publish({{rampDeck,{0,-2,60}}}); rampRider.Step({});
    Check(rampRider.Snapshot().ground_polygon[0] && !rampRider.Snapshot().ground_solid[0] &&
          Near(rampRider.Snapshot().positions[0],{0,0,10}) && !rampRider.Snapshot().body_overlap[0],
          "Horizontal platform carry transfers at the rising terrain instead of passing underneath");
    rampCarry.Publish({{rampDeck,{0,-2,80}}}); rampRider.Step({});
    Check(rampRider.Snapshot().ground_polygon[0] && Near(rampRider.Snapshot().positions[0],{0,0,10}),
          "A deck continuing under the ramp does not drag the transferred rider");

    port::stage_solids::World push;
    const auto wall=push.Insert({-10,10,0},{1,10,30});
    Team standing({0,0,0,0,0,0,0},&floor,0,&push);
    push.Publish({{wall,{0,10,0}}}); standing.Step({});
    Check(Near(standing.Snapshot().positions[0],{5,0,0}) && standing.Snapshot().ground_polygon[0] &&
          standing.Snapshot().wall_contacts[0]>0,"Moving wall pushes idle terrain-supported member");

    port::stage_solids::World interacting;
    const auto interactionDeck=interacting.Insert({0,-2,0},{32,2,32});
    const auto barrier=interacting.Insert({45.5f,10,0},{4,10,5});
    Team elevatorRider({0,0,0,0,0,0,0},&floor,0,&interacting);
    for (std::uint64_t tick=0;tick<100;++tick) {
        const float rise=static_cast<float>(std::clamp<std::uint64_t>(tick,0,8))*.5f;
        const float travel=static_cast<float>(std::clamp<std::uint64_t>(tick,8,40)-8)*.625f;
        interacting.Publish({{interactionDeck,{travel,-2+rise,0}},
                             {barrier,{45.5f-travel,10,0}}});
        elevatorRider.Step({});
    }
    const auto& stopped=elevatorRider.Snapshot();
    Check(stopped.grounded[0] && stopped.ground_solid[0] && stopped.ground_solid[0]->id==interactionDeck &&
          std::abs(stopped.positions[0].x-17.5f)<.1f && std::abs(stopped.positions[0].y-4)<.01f &&
          stopped.wall_contacts[0]>0 && stopped.body_limits==0 && !stopped.body_overlap[0],
          "Moving deck stops at a second solid wall without losing support or leaving penetration");
    interacting.Erase(interactionDeck);
    interacting.Erase(barrier);
    bool returned=false;
    for (unsigned tick=0;tick<40;++tick) {
        interacting.Publish({}); elevatorRider.Step({});
        if (elevatorRider.Snapshot().ground_polygon[0]) { returned=true; break; }
    }
    Check(returned && Near(elevatorRider.Snapshot().positions[0],{17.5f,0,0}) &&
          !elevatorRider.Snapshot().body_overlap[0],
          "Removing both interacting solids leaves the rider on terrain");

    port::stage_solids::World counterMoving;
    const auto movingDeck=counterMoving.Insert({0,-1.5f,0},{32,2,32});
    const auto movingBarrier=counterMoving.Insert({35,10,0},{4,10,5});
    Team counterMoved({0,10,0,0,0,0,0},&floor,0,&counterMoving);
    for (unsigned tick=0;tick<30 && !counterMoved.Snapshot().ground_solid[0];++tick) {
        counterMoving.Publish({}); counterMoved.Step({});
    }
    Check(counterMoved.Snapshot().ground_solid[0] &&
          counterMoved.Snapshot().ground_solid[0]->id==movingDeck,
          "Counter-moving wall fixture begins on a stationary support deck");
    counterMoving.Publish({{movingDeck,{0,-1.5f,0}},{movingBarrier,{0,10,0}}});
    counterMoved.Step({});
    const auto& pushedByMovingWall=counterMoved.Snapshot();
    Check(pushedByMovingWall.grounded[0] && pushedByMovingWall.ground_solid[0] &&
          pushedByMovingWall.ground_solid[0]->id==movingDeck &&
          std::abs(pushedByMovingWall.positions[0].x+8.001f)<.02f &&
          std::abs(pushedByMovingWall.positions[0].y-.5f)<.02f &&
          pushedByMovingWall.wall_contacts[0]>0 && pushedByMovingWall.body_limits==0 &&
          !pushedByMovingWall.body_overlap[0],
          "A moving wall pushes a deck-supported rider with no penetration or lost support");
    counterMoving.Publish({{movingBarrier,{35,10,0}}}); counterMoved.Step({});
    Check(counterMoved.Snapshot().ground_solid[0] &&
          counterMoved.Snapshot().ground_solid[0]->id==movingDeck &&
          std::abs(counterMoved.Snapshot().positions[0].x+8.001f)<.02f &&
          !counterMoved.Snapshot().body_overlap[0],
          "Wall retreat does not pull the supported rider or replay its previous push");

    port::stage_solids::World supportTransfer;
    const auto firstDeck=supportTransfer.Insert({0,-2,0},{16,2,16});
    const auto nextDeck=supportTransfer.Insert({30,-2,0},{16,2,16});
    Team crossing({0,10,0,0,0,0,0},&ground,0,&supportTransfer);
    for (unsigned tick=0;tick<30 && !crossing.Snapshot().ground_solid[0];++tick) {
        supportTransfer.Publish({}); crossing.Step({});
    }
    Check(crossing.Snapshot().ground_solid[0] && crossing.Snapshot().ground_solid[0]->id==firstDeck,
          "Adjacent-deck fixture starts on its first moving support");
    for (unsigned tick=0;tick<12;++tick) {
        supportTransfer.Publish({}); crossing.Step(Sample(72));
    }
    Check(crossing.Snapshot().ground_solid[0] && crossing.Snapshot().ground_solid[0]->id==nextDeck &&
          Near(crossing.Snapshot().positions[0],{18,0,0}),
          "Walking across overlapping deck footprints transfers the saved support identity");
    supportTransfer.Publish({{firstDeck,{0,-2,0}},{nextDeck,{50,-2,0}}}); crossing.Step({});
    Check(crossing.Snapshot().grounded[0] && crossing.Snapshot().ground_solid[0] &&
          crossing.Snapshot().ground_solid[0]->id==nextDeck &&
          Near(crossing.Snapshot().positions[0],{38,0,0}),
          "The newly selected deck carries its rider without replaying the departed deck transform");

    port::stage_solids::World concurrentSupport;
    const auto departingDeck=concurrentSupport.Insert({0,-2,0},{16,2,16});
    const auto arrivingDeck=concurrentSupport.Insert({30,-2,0},{16,2,16});
    Team concurrentRider({0,10,0,0,0,0,0},&ground,0,&concurrentSupport);
    for (unsigned tick=0;tick<30 && !concurrentRider.Snapshot().ground_solid[0];++tick) {
        concurrentSupport.Publish({}); concurrentRider.Step({});
    }
    Check(concurrentRider.Snapshot().ground_solid[0] &&
          concurrentRider.Snapshot().ground_solid[0]->id==departingDeck,
          "Concurrent-motion fixture starts on the departing deck");
    for (unsigned tick=0;tick<12;++tick) {
        const float sharedTravel=10.f*static_cast<float>(tick+1);
        concurrentSupport.Publish({{departingDeck,{sharedTravel,-2,0}},
                                   {arrivingDeck,{30+sharedTravel,-2,0}}});
        concurrentRider.Step(Sample(72));
    }
    Check(concurrentRider.Snapshot().grounded[0] &&
          concurrentRider.Snapshot().ground_solid[0] &&
          concurrentRider.Snapshot().ground_solid[0]->id==arrivingDeck &&
          Near(concurrentRider.Snapshot().positions[0],{138,0,0}),
          "Walking transfers support while both adjacent decks translate together");

    concurrentSupport.Publish({{departingDeck,{130,-2,0}},{arrivingDeck,{165,-2,0}}});
    concurrentRider.Step({});
    Check(concurrentRider.Snapshot().ground_solid[0] &&
          concurrentRider.Snapshot().ground_solid[0]->id==arrivingDeck &&
          Near(concurrentRider.Snapshot().positions[0],{153,0,0}) &&
          concurrentRider.Snapshot().body_limits==0 &&
          !concurrentRider.Snapshot().body_overlap[0],
          "Opposing deck motion carries the rider only with the selected arriving deck");
    concurrentSupport.Publish({{departingDeck,{124,-2,0}},{arrivingDeck,{172,-2,0}}});
    concurrentRider.Step({});
    Check(concurrentRider.Snapshot().ground_solid[0] &&
          concurrentRider.Snapshot().ground_solid[0]->id==arrivingDeck &&
          Near(concurrentRider.Snapshot().positions[0],{160,0,0}) &&
          concurrentRider.Snapshot().body_limits==0 &&
          !concurrentRider.Snapshot().body_overlap[0],
          "Diverging deck motion preserves the new support without stale carry");

    port::stage_solids::World raisedSupport;
    const auto lowDeck=raisedSupport.Insert({0,-2,0},{12,2,12});
    const auto highDeck=raisedSupport.Insert({24,-.5f,0},{12,2,12});
    Team stepUp({0,10,0,0,0,0,0},&ground,0,&raisedSupport);
    for (unsigned tick=0;tick<30 && !stepUp.Snapshot().ground_solid[0];++tick) {
        raisedSupport.Publish({}); stepUp.Step({});
    }
    Check(stepUp.Snapshot().ground_solid[0] && stepUp.Snapshot().ground_solid[0]->id==lowDeck,
          "Different-height fixture starts on its lower support");
    bool reachedHigherSupport=false;
    for (unsigned tick=0;tick<20 && !reachedHigherSupport;++tick) {
        raisedSupport.Publish({}); stepUp.Step(Sample(72));
        const auto& state=stepUp.Snapshot();
        Check(!state.body_overlap[0] && state.body_limits==0,
              "Raised-support transition leaves no unresolved body overlap or contact-limit hit");
        reachedHigherSupport=state.ground_solid[0] && state.ground_solid[0]->id==highDeck;
    }
    Check(reachedHigherSupport && stepUp.Snapshot().grounded[0] &&
          std::abs(stepUp.Snapshot().positions[0].y-1.5f)<.01f,
          "Walking up the adjacent riser transfers support to the higher deck");
    bool returnedToLowerSupport=false;
    for (unsigned tick=0;tick<20 && !returnedToLowerSupport;++tick) {
        raisedSupport.Publish({}); stepUp.Step(Sample(-72));
        const auto& state=stepUp.Snapshot();
        Check(!state.body_overlap[0] && state.body_limits==0,
              "Descending support transition leaves no unresolved body overlap or contact-limit hit");
        returnedToLowerSupport=state.ground_solid[0] && state.ground_solid[0]->id==lowDeck;
    }
    Check(returnedToLowerSupport && stepUp.Snapshot().grounded[0] &&
          std::abs(stepUp.Snapshot().positions[0].y)<.01f,
          "Walking down the adjacent riser transfers support to the lower deck");

    port::collision::Resource slopeMesh;
    Platform(slopeMesh,-30,150,-45,1.5f);
    const port::stage_ground::Ground slope(std::move(slopeMesh));
    port::stage_solids::World distant;
    distant.Insert({500,0,0},{1,1,1});
    Team climber({0,0,0,0,0,0,0},&slope,0,&distant);
    for (unsigned tick=0;tick<10;++tick) {
        distant.Publish({}); climber.Step(Sample(0,0,port::input::kButtonB));
        const auto& state=climber.Snapshot();
        Check(state.grounded[0] && std::abs(state.positions[0].y-1.5f*state.positions[0].z)<.001f,
              "Dynamic-world ground subdivisions retain steep walkable slope during dash");
    }
}
// Synthetic session death: a checkpoint post (SET 0x0E) at the settled leader, then four death walls around the
// start (collision_tests --write-death-box). Checks the pass, the surface death and the restart at the post.
void SessionDeath(const char* zeroPrefix, const char* terrain, const char* deathBox) {
    using port::stage_session::Session;
    using port::stage_session::DeathCause;
    port::set_runtime::Vec3 post{};
    {
        auto probe = Session::Open(zeroPrefix, 0, true, terrain);
        for (int tick = 0; tick < 120; ++tick) probe->Tick();
        const auto& f = probe->Summary().formation;
        post = f.positions[f.leader];
        Check(f.grounded[f.leader] && std::abs(post.x) < 40 && post.z > 2920 && post.z < 3000,
              "Death box fixture must surround the settled leader");
        probe->Close();
    }
    const auto dir = std::filesystem::path(zeroPrefix).parent_path() / "death-layout";
    std::filesystem::create_directories(dir);
    {
        std::vector<std::uint8_t> b(0x18000 + 72);
        const auto word = [&](std::size_t o, std::uint32_t v) {
            for (unsigned i = 0; i < 4; ++i) b.at(o + i) = static_cast<std::uint8_t>(v >> (24 - 8 * i));
        };
        const float origin[3]{post.x, post.y, post.z};
        for (unsigned axis = 0; axis < 3; ++axis) {
            std::uint32_t bits; std::memcpy(&bits, &origin[axis], 4); word(axis * 4, bits);
        }
        word(16, 0x2000); word(24, 1); word(32, 1); b[41] = 0x0E; b[43] = 20;
        std::ofstream out(dir / "s01_PB.bin", std::ios::binary);
        out.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
    }
    auto session = Session::Open((dir / "s01").string(), 0, true, terrain);
    session->EnableDeathSurfaces(deathBox);
    Check(session->Summary().death_polygons == 8, "Every death box polygon carries the death attribute");
    for (int tick = 0; tick < 240 && !session->Summary().checkpoints.passes; ++tick) session->Tick();
    const auto& s = session->Summary();
    Check(s.checkpoints.passes == 1 && s.checkpoints.latest && s.checkpoints.latest->slot == 0 &&
          s.checkpoints.latest->save.yaw == 0x2000, "The team passes the post at its settled start");
    bool late = false;
    try { session->EnableDeathSurfaces(deathBox); } catch (const std::logic_error&) { late = true; }
    Check(late, "Death surfaces must be enabled before the first tick");
    for (int tick = 0; tick < 300 && !session->Summary().deaths; ++tick) session->Tick(Sample(0,72));
    const auto& d = session->Summary();
    Check(d.deaths == 1 && d.last_death && d.last_death->cause == DeathCause::Surface &&
          d.last_death->frame == d.frames && d.last_death->checkpoint && *d.last_death->checkpoint == 0,
          "Walking into a death wall is a surface death at the post");
    const auto& f = d.formation;
    Check(f.restarts == 1 && f.yaw == 0x2000 && std::abs(f.positions[f.leader].x - post.x) < 1e-3f &&
          std::abs(f.positions[f.leader].z - post.z) < 1e-3f && d.rings.counter.rings == 0,
          "The team restarts at the post with its yaw and no rings");
    Check(d.checkpoints.passes == 1, "Restarting on a passed post does not pass it again");
    session->Tick();
    Check(session->Summary().deaths == 1, "The restart tick does not cross a death wall");
    session->Close();
    Check(session->Summary().shutdown_clean, "Session with death surfaces shuts down cleanly");
}

// Synthetic enemy damage (host policy, stage_enemy.hpp): a non-solid ten-ring item box at the settled leader and a
// pawn on the walking path. A touch with rings loses them and knocks the member back; without rings it is a death.
struct Placement { std::uint16_t id; port::set_runtime::Vec3 at; std::array<std::uint8_t, 2> payload; };
std::string WriteLayout(const std::filesystem::path& dir, const std::vector<Placement>& objects) {
    std::filesystem::create_directories(dir);
    std::vector<std::uint8_t> b(0x18000 + (objects.size() + 1) * 0x24);
    const auto word = [&](std::size_t o, std::uint32_t v) {
        for (unsigned i = 0; i < 4; ++i) b.at(o + i) = static_cast<std::uint8_t>(v >> (24 - 8 * i));
    };
    for (std::size_t i = 0; i < objects.size(); ++i) {
        const auto& o = objects[i];
        const std::size_t s = i * 0x30;
        const float at[3]{o.at.x, o.at.y, o.at.z};
        for (unsigned axis = 0; axis < 3; ++axis) {
            std::uint32_t bits; std::memcpy(&bits, &at[axis], 4); word(s + axis * 4, bits);
        }
        word(s + 24, 1); word(s + 32, 1);
        b[s + 40] = static_cast<std::uint8_t>(o.id >> 8); b[s + 41] = static_cast<std::uint8_t>(o.id); b[s + 43] = 20;
        word(s + 0x2C, static_cast<std::uint32_t>(i + 1));
        b.at(0x18000 + (i + 1) * 0x24 + 4) = o.payload[0];
        b.at(0x18000 + (i + 1) * 0x24 + 5) = o.payload[1];
    }
    std::ofstream out(dir / "s01_PB.bin", std::ios::binary);
    out.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
    return (dir / "s01").string();
}
void SessionEnemy(const char* zeroPrefix, const char* terrain) {
    using port::stage_session::Session;
    using port::stage_session::DeathCause;
    namespace se = port::stage_enemy;
    port::set_runtime::Vec3 start{}, path{};
    {
        auto probe = Session::Open(zeroPrefix, 0, true, terrain);
        for (int tick = 0; tick < 120; ++tick) probe->Tick();
        const auto& f = probe->Summary().formation;
        start = f.positions[f.leader];
        for (int tick = 0; tick < 30; ++tick) probe->Tick(Sample(0, 72));
        const auto& g = probe->Summary().formation;
        path = g.positions[g.leader];
        Check(std::hypot(path.x - start.x, path.z - start.z) > 40, "The probe leader walks away from the start");
        probe->Close();
    }
    const auto root = std::filesystem::path(zeroPrefix).parent_path();
    {
        auto session = Session::Open(WriteLayout(root / "enemy-rings", {{0x18, start, {2, 1}}, {se::kPawnId, path, {0, 0}}}),
                                     0, true, terrain);
        for (int tick = 0; tick < 120; ++tick) session->Tick();
        Check(session->Summary().rings.counter.rings == 10 && session->Summary().hurts == 0,
              "The ten-ring box opens at the start");
        const auto launches = session->Summary().formation.spring_launches;
        for (int tick = 0; tick < 200 && !session->Summary().hurts; ++tick) session->Tick(Sample(0, 72));
        const auto& s = session->Summary();
        Check(s.hurts == 1 && s.rings_lost == 10 && s.rings.counter.rings == 0 && s.deaths == 0 && s.last_hurt &&
              s.last_hurt->rings == 10 && s.last_hurt->frame == s.frames && s.protection == se::kHurtFrames &&
              s.enemies.total_defeats == 0, "Touching the pawn with rings loses them, without a death");
        const unsigned m = s.last_hurt->member;
        Check(s.formation.spring_launches[m] == launches[m] + 1, "The touching member is knocked back");
        for (int tick = 0; tick < 20; ++tick) session->Tick(Sample(0, 72));
        Check(session->Summary().hurts == 1 && session->Summary().deaths == 0 &&
              session->Summary().protection == se::kHurtFrames - 20, "The team is protected after a hit");
        session->Close();
        Check(session->Summary().shutdown_clean, "Hurt session shuts down cleanly");
    }
    {
        auto session = Session::Open(WriteLayout(root / "enemy-death", {{se::kPawnId, path, {0, 0}}}), 0, true, terrain);
        for (int tick = 0; tick < 120; ++tick) session->Tick();
        for (int tick = 0; tick < 200 && !session->Summary().deaths; ++tick) session->Tick(Sample(0, 72));
        const auto& d = session->Summary();
        Check(d.deaths == 1 && d.hurts == 0 && d.last_death && d.last_death->cause == DeathCause::Enemy &&
              d.last_death->frame == d.frames && !d.last_death->checkpoint && d.formation.restarts == 1,
              "Touching the pawn without rings is a death at the start");
        session->Close();
        Check(session->Summary().shutdown_clean, "Enemy death session shuts down cleanly");
    }
}
} // namespace

int main(int argc, char* argv[]) {
    try {
        if (argc==5 && std::string(argv[1])=="--death") {
            SessionDeath(argv[2],argv[3],argv[4]);
            SessionEnemy(argv[2],argv[3]);
            std::printf("Stage death and enemy session: %d checks passed (synthetic)\n",checks);
            return 0;
        }
        if (argc==3) {
            auto session=port::stage_session::Session::Open(argv[1],0,true,argv[2]);
            const auto initial=session->Summary().formation.positions[0];
            const auto deck=session->AddSolid({initial.x,initial.y-2,initial.z},{30,2,30});
            session->Tick({},{{deck,{initial.x,initial.y+3,initial.z}}});
            Check(session->Summary().frames==1 && session->Summary().formation.ground_solid[0] &&
                  Near(session->Summary().formation.positions[0],{initial.x,initial.y+5,initial.z}),
                  "Session publishes transforms before moving the team");
            const auto before=session->Summary().formation.positions;
            session->Tick();
            Check(session->Summary().frames==2 && Near(session->Summary().formation.positions[0],before[0]),
                  "Session omitted update freezes the object without replaying motion");
            bool rejected=false;
            try { session->Tick({},{{deck,{initial.x+5,initial.y,initial.z}},{0,{}}}); }
            catch (const std::invalid_argument&) { rejected=true; }
            Check(rejected && session->Summary().frames==2 &&
                  Near(session->Summary().formation.positions[0],before[0]),"Invalid publication rejects the complete session tick");

            session->TrackSolid(deck,{{initial.x,initial.y+4,initial.z},
                                       {initial.x,initial.y+5,initial.z},
                                       {initial.x,initial.y+6,initial.z}});
            bool invalidTrack=false;
            try { session->TrackSolid(deck,{{initial.x,INFINITY,initial.z}}); }
            catch (const std::invalid_argument&) { invalidTrack=true; }
            Check(invalidTrack,"Session rejects a non-finite replacement pose before changing track ownership");
            session->Tick();
            const auto* firstTrackedBody=session->Solids().Find(deck);
            Check(session->Summary().frames==3 && firstTrackedBody &&
                  std::abs(firstTrackedBody->current[1]-(initial.y+4))<1e-4f &&
                  std::abs(session->Summary().formation.positions[0].y-(initial.y+6))<1e-4f &&
                  session->Summary().formation.ground_solid[0] &&
                  session->Summary().formation.ground_solid[0]->id==deck,
                  "Task-owned first pose publishes before Team movement and carries the rider");

            const auto beforeConflict=*firstTrackedBody;
            const auto riderBeforeConflict=session->Summary().formation.positions[0];
            rejected=false;
            try { session->Tick({},{{deck,{initial.x+9,initial.y+4,initial.z}}}); }
            catch (const std::invalid_argument&) { rejected=true; }
            const auto* afterConflict=session->Solids().Find(deck);
            bool transformsUnchanged=afterConflict!=nullptr;
            if (afterConflict) for (unsigned axis=0;axis<3;++axis)
                transformsUnchanged=transformsUnchanged &&
                    std::abs(afterConflict->previous[axis]-beforeConflict.previous[axis])<1e-4f &&
                    std::abs(afterConflict->current[axis]-beforeConflict.current[axis])<1e-4f;
            Check(rejected && session->Summary().frames==3 && transformsUnchanged &&
                  Near(session->Summary().formation.positions[0],riderBeforeConflict),
                  "Duplicate caller and task poses reject atomically without consuming a track frame");

            session->Tick();
            Check(session->Summary().frames==4 &&
                  std::abs(session->Solids().Find(deck)->current[1]-(initial.y+5))<1e-4f &&
                  std::abs(session->Summary().formation.positions[0].y-(initial.y+7))<1e-4f,
                  "Rejected publication retries the same task-owned pose");
            session->Tick();
            Check(session->Summary().frames==5 &&
                  std::abs(session->Solids().Find(deck)->current[1]-(initial.y+6))<1e-4f &&
                  std::abs(session->Summary().formation.positions[0].y-(initial.y+8))<1e-4f,
                  "Task-owned pose track advances once per successful tick");
            session->Tick();
            Check(session->Summary().frames==6 &&
                  std::abs(session->Solids().Find(deck)->previous[1]-(initial.y+6))<1e-4f &&
                  std::abs(session->Summary().formation.positions[0].y-(initial.y+8))<1e-4f,
                  "Completed pose track leaves the solid stationary without replaying motion");
            Check(session->RemoveSolid(deck),"Session removes an owned object");
            session->Tick();
            Check(!session->Summary().formation.ground_solid[0] && !session->Summary().formation.grounded[0],
                  "Session removal detaches saved support");
            session->Close();
            Check(session->Summary().shutdown_clean,"Session with solid ownership shuts down cleanly");
            rejected=false;
            try { session->AddSolid({},{1,1,1}); } catch (const std::logic_error&) { rejected=true; }
            Check(rejected,"Closed session refuses new collision ownership");

            // ADR-0001 phase 2: opt-in pair-engine write-back, once per frame after the team Step.
            {
                auto engine=port::stage_session::Session::Open(argv[1],0,true,argv[2]);
                const auto& start=engine->Summary().formation;
                const auto lead=start.leader;
                const auto feet=start.positions[lead];
                port::stage_ccl::World records;
                port::stage_ccl::Record plain;
                plain.form=0;
                plain.position={feet.x+6,feet.y+port::stage_team::Team::kBodyRadius,feet.z};
                plain.dims={4,0,0};
                plain.side={0,1,0,0};
                Check(records.Add(plain),"Session engine record accepted");
                Check(engine->CclEngineEnabled(),"Phase 3: a terrain session runs the pair engine by default");
                Check(engine->EnableCclEngine(records,{0,1,0,0}),"Session enables the pair engine");
                engine->Tick();
                const auto& after=engine->Summary();
                Check(after.frames==1 && after.ccl_engine_frames==1,"Session runs the pair engine once per frame");
                Check(after.formation.ccl_contacts[lead]==1 && after.formation.positions[lead].x<feet.x,
                      "Session engine pushes the leader away from the record");
                engine->Tick();
                Check(engine->Summary().ccl_engine_frames==2,"Session engine runs every frame");
                Check(engine->DisableCclEngine() && !engine->CclEngineEnabled() && !engine->DisableCclEngine(),
                      "Session engine opt-out stops it once");
                engine->Tick();
                Check(engine->Summary().ccl_engine_frames==2,"Disabled session engine no longer writes back");
                Check(!engine->Summary().clear && !engine->Summary().goal.reached &&
                      engine->Summary().goal.live.empty(),"Goal ring is out of range at the stage start; no clear");
                engine->Close();
                Check(engine->Summary().shutdown_clean,"Session with the pair engine shuts down cleanly");
            }
            std::printf("Stage solid session: %d checks passed\n",checks);
            return 0;
        }
        if (argc!=1) throw std::invalid_argument("Usage: stage_team_tests [stage-prefix terrain.cl]");
        LocatorCases();
        MovementCases();
        SwitchCases();
        TerrainCases();
        StrikeTargetPlacement();
        CharacterDispatch();
        TransitionMovement();
        ElevatedStarts();
        RegroupCases();
        DashRingDriftCases();
        RestartCases();
        ActionCases();
        BodyCases();
        MovingSolidCases();
        std::printf("Stage team: %d checks passed\n", checks);
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
