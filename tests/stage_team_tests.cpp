#include "port/stage_team.hpp"

#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>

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
        const auto button = forward ? kButtonY : kButtonX;
        team.Step(Sample(0,0,button));
        const auto first = team.Snapshot();
        const auto expectedRole = (start + (forward ? 1 : 2)) % 3;
        Check(first.leader == expectedRole && first.switches == 1 &&
              first.last_switch == (forward ? 7 : 6), "Source switch request or direction");
        Check(Near(first.positions[first.leader], {18,2,-6}), "Handoff displaced the leader anchor");
        team.Step(Sample(0,0,button));
        Check(team.Snapshot().switches == 1, "Holding a switch moved leadership twice");
        team.Step({});
        team.Step(Sample(0,0,button));
        Check(team.Snapshot().switches == 2, "Released switch did not rearm");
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
} // namespace

int main() {
    try {
        LocatorCases();
        MovementCases();
        SwitchCases();
        std::printf("Stage team: %d checks passed\n", checks);
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "%s\n", error.what());
        return 1;
    }
}
