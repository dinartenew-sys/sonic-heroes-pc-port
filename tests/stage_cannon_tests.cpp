#include "port/stage_cannon.hpp"
#include "port/set_runtime.hpp"
#include "port/stage_ground.hpp"
#include "port/stage_team.hpp"
#include "task_runtime_test_services.hpp"

#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

// Synthetic cannon checks: parameter decode, barrel aim, catch and fire order, the SET task path and the team's
// hold and cannonball flight. Not retail parity.
namespace {
namespace sc = port::stage_cannon;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
using Feet = std::array<sc::Point, 3>;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
template<class T> void Okay(const T& t, const char* why) { Check(static_cast<bool>(t), why); }
template<class F> void Reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid cannon data accepted");
}
constexpr sc::Point kFar{9000, 9000, 9000};
Feet Only(unsigned role, sc::Point p) { Feet f{kFar, kFar, kFar}; f[role] = p; return f; }
bool Near(sc::Point a, sc::Point b, float tolerance = 1e-4f) {
    return std::fabs(a[0] - b[0]) < tolerance && std::fabs(a[1] - b[1]) < tolerance && std::fabs(a[2] - b[2]) < tolerance;
}
void Put(std::uint8_t* p, std::uint32_t v) { for (unsigned i = 0; i < 4; ++i) p[i] = static_cast<std::uint8_t>(v >> (24 - 8 * i)); }
// Groups S, F, P of (elevation, azimuth, time, power).
std::array<std::uint8_t, 32> Payload(std::array<std::int16_t, 12> v) {
    std::array<std::uint8_t, 32> p{};
    for (unsigned i = 0; i < 12; ++i) {
        p[2 * i] = static_cast<std::uint8_t>(static_cast<std::uint16_t>(v[i]) >> 8);
        p[2 * i + 1] = static_cast<std::uint8_t>(v[i] & 0xff);
    }
    return p;
}
// S: (-45, 0, 30, 100); F: (-30, 90, 40, 50); P: (10, 0, -5, 0).
const std::array<std::int16_t, 12> kValues{-45, 0, 30, 100, -30, 90, 40, 50, 10, 0, -5, 0};

void Model() {
    const auto p = sc::Decode(Payload(kValues));
    Check(p.aims[0].pitch == static_cast<std::int32_t>(182.04444885f * -45.f) && p.aims[0].yaw == 0 &&
          p.aims[0].no_control == 30 && p.aims[0].speed == 15, "Speed formation uses the S group");
    Check(p.aims[2].pitch == static_cast<std::int32_t>(182.04444885f * -30.f) &&
          p.aims[2].yaw == static_cast<std::int32_t>(182.04444885f * 90.f) && p.aims[2].no_control == 40 &&
          p.aims[2].speed == 10, "Fly formation uses the F group");
    Check(p.aims[1].pitch == static_cast<std::int32_t>(182.04444885f * 10.f) && p.aims[1].no_control == -5 &&
          p.aims[1].speed == 5, "Power formation uses the P group");
    Check(static_cast<std::int32_t>(182.04444885f * 45.f) == 8192, "Degrees become angle units by truncation");

    Check(sc::Approach(0, 100, 512) == 100 && sc::Approach(0, 2000, 512) == 512 && sc::Approach(0, -2000, 512) == 0xfe00,
          "Approach snaps within a step, else moves one step with a 16-bit result");
    Check(sc::Approach(0xff00, 0x0100, 512) == 0x0100 && sc::Approach(0xfe00, 0x0400, 512) == 0x0000,
          "Approach takes the short way across the wrap");
    Check(Near(sc::Direction(0, 0x4000), {0, 1, 0}) && Near(sc::Direction(0x4000, 0), {0, 0, 1}) &&
          Near(sc::Direction(0x4000, 0x4000), {1, 0, 0}), "Barrel up axis: pitch about X, then yaw about Y");
    Check(sc::Direction(-8192, 0)[2] < 0 && sc::Direction(-8192, 0)[1] > 0, "Negative elevation leans toward -z");

    Reject([] { sc::Cannon({0, 0, 0}, {}, sc::Decode(Payload({0, 0, 0, 451, 0, 0, 0, 0, 0, 0, 0, 0}))); });
    Reject([] { sc::Cannon({std::numeric_limits<float>::quiet_NaN(), 0, 0}, {}, {}); });
    Check(sc::Cannon({0, 0, 0}, {}, sc::Decode(Payload({0, 0, 0, 450, 0, 0, 0, 0, 0, 0, 0, 0}))).Settings().aims[0].speed == 50,
          "Power 450 (speed 50) is the host limit");
    Check(sc::Cannon({0, 0, 0}, {}, p).Settings().aims[1].no_control == 0, "Negative no-control time becomes 0");

    sc::Cannon rest({0, 0, 0}, {0, 0x1000, 0}, p);
    Check(rest.Snapshot().yaw == -0x1000 && rest.Snapshot().rest_yaw == 0x1000, "Barrel starts at minus the placement yaw");
    Check(!rest.Step(Only(0, {0, 36, 0}), 0).caught[0] && rest.Snapshot().yaw == ((-0x1000 + 512) & 0xffff),
          "Idle barrel turns back toward the placement yaw; reach 35 excludes 36");
    for (int i = 0; i < 20; ++i) rest.Step(Only(0, kFar), 0);
    Check(rest.Snapshot().yaw == 0x1000 && rest.Snapshot().phase == sc::Phase::Idle, "Idle barrel settles");

    sc::Cannon c({0, 0, 0}, {}, p);
    auto f = c.Step(Only(1, {21, 28, 0}), 1); // 21^2 + 28^2 = 1225
    Check(f.caught == std::array<bool, 3>{true, true, true} && c.Snapshot().phase == sc::Phase::Aim &&
          c.Snapshot().formation == 1 && c.Snapshot().queue == std::array<std::uint8_t, 3>{1, 0, 2} && c.Snapshot().catches == 1,
          "Leader within reach (inclusive) brings the team in, leader first");
    // Power aim: pitch 10 degrees = 1820 units, 4 frames of 512 to reach, a fifth unchanged frame to fire.
    for (int i = 0; i < 4; ++i) { c.Step(Only(1, kFar), 1); Check(c.Snapshot().phase == sc::Phase::Aim, "Barrel still aiming"); }
    Check(c.Snapshot().pitch == 1820, "Barrel reaches the elevation");
    c.Step(Only(1, kFar), 1);
    Check(c.Snapshot().phase == sc::Phase::Fire, "Unchanged barrel is ready");
    const auto tip = c.Tip();
    const auto d = sc::Direction(c.Snapshot().pitch, c.Snapshot().yaw);
    Check(Near(tip, {25 * d[0], 1 + 25 * d[1], 25 * d[2]}), "Tip is the pivot plus 25 along the barrel");
    std::array<unsigned, 3> order{};
    for (unsigned i = 0; i < 3; ++i) {
        f = c.Step(Only(1, {0, 0, 0}), 1);
        unsigned fired = 3, count = 0;
        for (unsigned r = 0; r < 3; ++r) if (f.shots[r]) { fired = r; ++count; }
        Check(count == 1 && !f.caught[0] && !f.caught[1] && !f.caught[2], "One member fires a frame");
        order[i] = fired;
        Check(Near(f.shots[fired]->origin, tip) && Near(f.shots[fired]->launch.velocity, {5 * d[0], 5 * d[1], 5 * d[2]}) &&
              f.shots[fired]->launch.no_control_ticks == 0, "Shot leaves the tip at the formation speed");
    }
    Check(order == std::array<unsigned, 3>{1, 0, 2} && c.Snapshot().phase == sc::Phase::Idle &&
          c.Snapshot().launches == 3 && c.Snapshot().wait == 15, "Queue order; the cannon then waits 15");
    for (int i = 0; i < 15; ++i) Check(!c.Step(Only(1, {0, 0, 0}), 1).caught[0], "No re-catch during the wait");
    Check(c.Step(Only(1, {0, 0, 0}), 1).caught[1] && c.Snapshot().catches == 2, "Re-catch after the wait");
    Reject([&] { c.Step(Only(0, {}), 3); });
    auto bad = Only(0, {}); bad[2][1] = std::numeric_limits<float>::infinity();
    Reject([&] { c.Step(bad, 0); });
}

port::collision::Resource Floor() {
    port::collision::Resource r;
    r.positions = {{-200, 0, -200}, {-200, 0, 200}, {200, 0, 200}, {200, 0, -200}};
    for (const auto corners : {std::array<std::uint16_t, 3>{0, 1, 2}, std::array<std::uint16_t, 3>{0, 2, 3}}) {
        port::collision::Polygon q; q.neighbors.fill(0xffff);
        for (int i = 0; i < 3; ++i) q.indices[i] = corners[i];
        q.normal = {0, 1, 0}; r.polygons.push_back(q);
    }
    r.header.position_count = 4; r.header.polygon_count = 2;
    r.bounds_min = {-200, 0, -200}; r.bounds_max = {200, 0, 200};
    return r;
}

void TeamFlight() {
    const port::stage_ground::Ground floor(Floor());
    port::stage_team::Team t({0, 0, 0, 0, 0, 0, 0}, &floor);
    t.Hold(1, {10, 1, 10});
    port::input::PadStatus pad; pad.stick_y = 72;
    const auto lead = t.Snapshot().positions[0];
    for (int i = 0; i < 5; ++i) t.Step(pad);
    const auto s = t.Snapshot();
    Check(t.AnyHeld() && s.positions[1].x == 10 && s.positions[1].y == 1 && s.positions[1].z == 10,
          "Held member stays at the pivot");
    Check(s.positions[0].z == lead.z && s.positions[0].x == lead.x, "Pad input is ignored while a member is held");
    t.LaunchCannon(1, {10, 26, 10}, {{0, 2, 0}, 3});
    Check(!t.AnyHeld() && t.Snapshot().cannon_launches[1] == 1 && t.Snapshot().cannon_flight[1], "Fire releases the member");
    // Host policy: straight along the barrel for the formation's no-control time, then walking gravity (0.25).
    for (int i = 1; i <= 3; ++i) {
        t.Step({});
        Check(std::fabs(t.Snapshot().positions[1].y - (26 + 2.f * i)) < 1e-3f && t.Snapshot().vertical_speed[1] == 2,
              "Cannon flight is straight while its no-control time lasts");
    }
    t.Step({});
    Check(std::fabs(t.Snapshot().vertical_speed[1] - 1.75f) < 1e-4f &&
          std::fabs(t.Snapshot().positions[1].y - 33.75f) < 1e-3f, "Walking gravity follows the straight flight");
    for (int i = 0; i < 200; ++i) t.Step({});
    Check(t.Snapshot().grounded[1] && !t.Snapshot().cannon_flight[1], "Cannon flight lands and ends");
    t.LaunchCannon(0, {0, 0, 0}, {{0, 50, 0}, 0});
    Check(t.Snapshot().cannon_launches[0] == 1, "Speed 50 accepted");
    Reject([&] { t.LaunchCannon(0, {0, 0, 0}, {{0, 51, 0}, 0}); });
    Reject([&] { t.Hold(3, {}); });
    port::stage_team::Team noGround({0, 0, 0, 0, 0, 0, 0});
    Reject([&] { noGround.Hold(0, {}); });
}

// One cannon (0x10) at the origin, yaw 0, kValues in misc record 1.
Bytes Layout() {
    Bytes b(0x18000 + 2 * 0x24);
    Put(&b[24], 1); Put(&b[32], 1); b[41] = 0x10; b[43] = 20; Put(&b[0x2C], 1);
    const auto payload = Payload(kValues);
    std::memcpy(&b[0x18000 + 0x24 + 4], payload.data(), payload.size());
    return b;
}
struct Stage {
    std::shared_ptr<task_tests::TestServices> services = std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, bool enable = true) : tasks(tr::RuntimeConfig{4096, 128, 100000, services}) {
        const auto path = std::filesystem::temp_directory_path() / ("heroes-cannon-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
        { std::ofstream out(path, std::ios::binary); out.write(reinterpret_cast<const char*>(b.data()), b.size()); }
        sr::Config config; config.enable_cannon = enable;
        auto loaded = sr::StageSetRuntime::LoadStageFiles({path}, {}, config); std::filesystem::remove(path);
        Okay(loaded, "Load cannon layout"); set = std::move(loaded.runtime);
        Okay(tasks.Initialize(), "Initialize tasks"); Okay(set->StartGenerator(tasks), "Start generator"); Tick(); Tick();
    }
    void Tick(std::optional<Feet> feet = std::nullopt, std::uint8_t leader = 0) {
        if (feet) Okay(set->SetCannonTeam(*feet, leader), "Publish cannon team");
        Okay(tasks.Run(tr::Pass::Exec), "Run tasks");
        const auto a = set->ObserveGenerator(); Okay(a, "Observe generator"); Okay(a.value.status, "Generator status");
    }
    sr::CannonFrame Frame() { auto f = set->ObserveCannons(); Okay(f, "Observe cannons"); return std::move(f.value); }
    void Close() {
        Okay(tasks.Shutdown(), "Shutdown"); const auto s = set->Snapshot(); Okay(s, "Shutdown snapshot");
        Check(!s.value.live_tasks && !s.value.reserved_slots && s.value.fault == sr::Error::None, "No remaining lease or fault");
        Check(Frame().live.empty() && services->Outstanding() == 0 && services->allocations == services->frees,
              "Balanced native task ownership");
    }
};

void Runtime() {
    Stage s(Layout());
    s.Tick(Only(0, {100, 0, 0}));
    auto frame = s.Frame();
    Check(frame.live.size() == 1 && frame.total_catches == 0 && !frame.caught[0], "Created cannon waits");
    Check(s.set->Inspect(0).value.live_factory == sr::StageFactory::Cannon, "Object 0x10 maps to the cannon factory");
    s.Tick(Only(0, {0, 0, 0}));
    frame = s.Frame();
    Check(frame.caught[0] && frame.caught[1] && frame.caught[2] && frame.caught[0]->slot == 0 &&
          Near(frame.caught[0]->pivot, {0, 1, 0}) && frame.total_catches == 1, "Team is caught at the pivot");
    unsigned shots = 0, first = 3;
    for (int i = 0; i < 60 && shots < 3; ++i) {
        s.Tick(Only(0, {0, 1, 0}));
        frame = s.Frame();
        Check(!frame.caught[0], "Catches clear each frame");
        for (unsigned r = 0; r < 3; ++r)
            if (frame.shots[r]) { if (!shots) first = r; ++shots; Check(frame.shots[r]->shot.launch.no_control_ticks == 30, "Speed formation time"); }
    }
    Check(shots == 3 && first == 0 && frame.total_shots == 3 && frame.live[0].state.launches == 3,
          "Speed leader fires first, all three fire");
    auto invalid = Only(0, {}); invalid[2][0] = std::numeric_limits<float>::infinity();
    Check(s.set->SetCannonTeam(invalid, 0).error == sr::Error::InvalidRangeInputs, "Invalid feet rejected before dispatch");
    Check(s.set->SetCannonTeam(Only(0, {}), 3).error == sr::Error::InvalidRangeInputs, "Invalid leader rejected");
    s.Close();

    Stage off(Layout(), false);
    Check(off.set->SetCannonTeam(Only(0, {}), 0).error == sr::Error::InvalidConfig, "Disabled cannons reject the team");
    off.Tick();
    const auto requests = off.set->LastGeneratorFrame().value.requests;
    Check(off.Frame().live.empty() && requests.size() == 1 && requests[0].factory == sr::StageFactory::Unsupported,
          "Disabled cannon placement stays unsupported");
    off.Close();
}
} // namespace

int main() {
    try {
        Model();
        TeamFlight();
        Runtime();
        std::cout << "stage_cannon_tests: " << checks << " checks passed (synthetic)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "stage_cannon_tests failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
