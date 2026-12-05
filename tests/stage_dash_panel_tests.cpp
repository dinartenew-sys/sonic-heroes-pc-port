#include "port/stage_dash_panel.hpp"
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

// Synthetic dash panel checks: parameter decode and clamp, box geometry, dash direction, wait timing, the
// team's ground dash and the SET task path. Not retail parity.
namespace {
namespace sd = port::stage_dash_panel;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
using Feet = std::array<sd::Point, 3>;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
template<class T> void Okay(const T& t, const char* why) { Check(static_cast<bool>(t), why); }
template<class F> void Reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid dash panel data accepted");
}
constexpr sd::Point kFar{9000, 9000, 9000};
Feet Only(unsigned role, sd::Point p) { Feet f{kFar, kFar, kFar}; f[role] = p; return f; }
bool Near(sd::Point a, sd::Point b, float tolerance = 1e-4f) {
    return std::fabs(a[0] - b[0]) < tolerance && std::fabs(a[1] - b[1]) < tolerance && std::fabs(a[2] - b[2]) < tolerance;
}
void Put(std::uint8_t* p, std::uint32_t v) { for (unsigned i = 0; i < 4; ++i) p[i] = static_cast<std::uint8_t>(v >> (24 - 8 * i)); }
std::array<std::uint8_t, 32> Payload(float power, std::int16_t time) {
    std::array<std::uint8_t, 32> p{};
    std::uint32_t bits; std::memcpy(&bits, &power, 4); Put(p.data(), bits);
    p[4] = static_cast<std::uint8_t>(static_cast<std::uint16_t>(time) >> 8); p[5] = static_cast<std::uint8_t>(time & 0xff);
    return p;
}

void Geometry() {
    const auto p = sd::Decode(Payload(2, 40));
    Check(p.speed == 7 && p.time == 40, "Speed is 5 + power; time is the s16");
    Check(sd::Decode(Payload(100, 0)).speed == 35 && sd::Decode(Payload(-10, 0)).speed == 0,
          "Power is clamped to -5..30");
    Check(sd::Decode(Payload(0, -5)).time == 0, "Negative time is clamped to 0");
    Reject([] { sd::Decode(Payload(std::numeric_limits<float>::quiet_NaN(), 0)); });
    Reject([] { sd::Panel({std::numeric_limits<float>::infinity(), 0, 0}, {}, {}); });
    Reject([] { sd::Panel({0, 0, 0}, {}, sd::Parameters{36, 0}); });
    Reject([] { sd::Panel({0, 0, 0}, {}, sd::Parameters{7, 0x8000}); });

    const sd::Panel north({0, 0, 0}, {0, 0, 0}, p);
    Check(Near(north.LaunchValue().velocity, {0, 0, -7}) && north.LaunchValue().no_control_ticks == 40,
          "Yaw 0 dashes along -z (the jump panel direction with the yaw reversed); time is the no-control");
    const sd::Panel west({0, 0, 0}, {0, 0x4000, 0}, p);
    Check(Near(west.LaunchValue().velocity, {-7, 0, 0}), "Yaw 0x4000 dashes along -x");
    const sd::Panel pitched({0, 0, 0}, {0x31e, -0x200, 0}, p);
    const auto& v = pitched.LaunchValue().velocity;
    Check(std::fabs(std::hypot(v[0], v[1], v[2]) - 7) < 1e-4f, "Pitch and yaw only turn the dash");

    Check(north.Inside({15, 1, 15}) && north.Inside({-15, -1, -15}), "Box corners are inside");
    Check(!north.Inside({15.01f, 0, 0}) && !north.Inside({0, 1.01f, 0}) && !north.Inside({0, 0, -15.01f}),
          "Half width 15, half height 1, half depth 15");
    const sd::Panel turned({0, 0, 0}, {0, 0x2000, 0}, p);
    Check(!turned.Inside({15, 0, 15}) && turned.Inside({0, 0, 21}) &&
          std::fabs(std::fabs(turned.Local({0, 0, 10})[0]) - 7.0710678f) < 1e-4f,
          "The box turns with the yaw");

    sd::Panel timed({0, 0, 0}, {0, 0, 0}, p);
    auto first = timed.Step(Only(2, {0, 0, 0}));
    Check(first[2] && !first[0] && !first[1] && timed.Snapshot().wait[2] == 3,
          "Inside member dashes; the wait is set to 4 and drops after the trigger");
    for (int frame = 0; frame < 3; ++frame)
        Check(!timed.Step(Only(2, {0, 0, 0}))[2], "A waiting member is not dashed again");
    Check(timed.Step(Only(2, {0, 0, 0}))[2] && timed.Snapshot().launches == 2, "The member dashes again four frames later");
    Check(!sd::Panel({0, 0, 0}, {}, p).Step(Only(0, {0, 0, 0}), {true, false, false})[0],
          "A role already dashed this frame is skipped");
    auto bad = Only(0, {}); bad[1][2] = std::numeric_limits<float>::quiet_NaN();
    Reject([&] { timed.Step(bad); });
}

port::collision::Resource Floor() {
    port::collision::Resource r;
    r.positions = {{-400, 0, -400}, {-400, 0, 400}, {400, 0, 400}, {400, 0, -400}};
    for (const auto corners : {std::array<std::uint16_t, 3>{0, 1, 2}, std::array<std::uint16_t, 3>{0, 2, 3}}) {
        port::collision::Polygon q; q.neighbors.fill(0xffff);
        for (int i = 0; i < 3; ++i) q.indices[i] = corners[i];
        q.normal = {0, 1, 0}; r.polygons.push_back(q);
    }
    r.header.position_count = 4; r.header.polygon_count = 2;
    r.bounds_min = {-400, 0, -400}; r.bounds_max = {400, 0, 400};
    return r;
}

void TeamDash() {
    const port::stage_ground::Ground floor(Floor());
    port::stage_team::Team t({0, 0, 0, 0, 0, 0, 0}, &floor);
    for (int i = 0; i < 5; ++i) t.Step({});
    const auto leader = t.Snapshot().leader;
    const auto start = t.Snapshot().positions[leader];
    Check(t.Snapshot().grounded[leader], "Leader stands on the floor");
    t.DashPanel(leader, {{0, 0, -7}, 10});
    Check(t.Snapshot().panel_dashes[leader] == 1 && t.Snapshot().panel_dash_ticks[leader] == 10 &&
          t.Snapshot().spring_no_control[leader] == 10, "Dash sets its ticks and the no-control time");
    port::input::PadStatus pad; pad.stick_x = 72;
    for (int i = 0; i < 10; ++i) t.Step(pad);
    auto s = t.Snapshot();
    Check(std::fabs(s.positions[leader].z - (start.z - 70)) < 1e-3f && std::fabs(s.positions[leader].x - start.x) < 1e-3f,
          "Ten ticks at speed 7 along the panel; pad steering is locked");
    Check(s.grounded[leader] && s.positions[leader].y == 0 && s.panel_dash_ticks[leader] == 0 &&
          s.spring_no_control[leader] == 0, "The dash follows the floor and ends");
    const auto stop = s.positions[leader];
    t.Step({});
    s = t.Snapshot();
    Check(std::fabs(s.positions[leader].z - (stop.z - 7)) < 1e-3f &&
          std::fabs(std::hypot(s.carry_velocity[leader].x, s.carry_velocity[leader].z) - (7 - port::stage_team::kCarryDecay)) < 1e-4f,
          "The dash speed is carried after the dash and decays (host speed carry)");
    for (int i = 0; i < 80; ++i) t.Step({});
    s = t.Snapshot();
    Check(s.carry_velocity[leader].x == 0 && s.carry_velocity[leader].z == 0 && s.slope_launches[leader] == 0 &&
          s.grounded[leader], "On flat ground the carry ends at the walk stride without a launch");
    const auto rest = s.positions[leader];
    t.Step({});
    Check(t.Snapshot().positions[leader].z == rest.z, "No speed is kept after the carry ends");
    t.DashPanel(leader, {{7, 0, 0}, 0});
    t.Step({});
    Check(std::fabs(t.Snapshot().positions[leader].x - (stop.x + 7)) < 1e-3f, "Time 0 still moves one tick");
    t.LaunchSpring(leader, {{0, 10, 0}, 0});
    t.DashPanel(leader, {{0, 0, -35}, 0});
    Check(!t.Snapshot().spring_airborne[leader] && t.Snapshot().spring_planar_velocity[leader].z == 0,
          "A dash ends spring flight; speed 35 accepted");
    t.LaunchSpring(leader, {{0, 1, 0}, 0});
    Check(t.Snapshot().panel_dash_ticks[leader] == 0, "A spring ends the dash");
    Reject([&] { t.DashPanel(leader, {{0, 0, -35.1f}, 0}); });
    Reject([&] { t.DashPanel(3, {{0, 0, -7}, 0}); });
    t.Hold(1, {10, 1, 10});
    Reject([&] { t.DashPanel(1, {{0, 0, -7}, 0}); });
    port::stage_team::Team noGround({0, 0, 0, 0, 0, 0, 0});
    Reject([&] { noGround.DashPanel(0, {{0, 0, -7}, 0}); });
}

// Flat floor for z 0..400, then a ramp rising 40 over z 0..-100 (slope 0.4) that ends in a drop.
port::collision::Resource Ramp() {
    port::collision::Resource r;
    r.positions = {{-50, 0, 400}, {50, 0, 400}, {50, 0, 0}, {-50, 0, 0}, {50, 40, -100}, {-50, 40, -100}};
    for (const auto corners : {std::array<std::uint16_t, 3>{3, 0, 1}, std::array<std::uint16_t, 3>{3, 1, 2},
                               std::array<std::uint16_t, 3>{5, 3, 2}, std::array<std::uint16_t, 3>{5, 2, 4}}) {
        port::collision::Polygon q; q.neighbors.fill(0xffff);
        for (int i = 0; i < 3; ++i) q.indices[i] = corners[i];
        q.normal = {0, 1, 0}; r.polygons.push_back(q);
    }
    r.header.position_count = 6; r.header.polygon_count = 4;
    r.bounds_min = {-50, 0, -100}; r.bounds_max = {50, 40, 400};
    return r;
}

void SlopeLaunch() {
    const port::stage_ground::Ground ramp(Ramp());
    port::stage_team::Team t({0, 0, 50, 0, 0, 0, 0}, &ramp);
    for (int i = 0; i < 5; ++i) t.Step({});
    const auto leader = t.Snapshot().leader;
    Check(t.Snapshot().grounded[leader], "Leader stands before the ramp");
    t.DashPanel(leader, {{0, 0, -10}, 0});
    for (int i = 0; i < 40 && !t.Snapshot().slope_launches[leader]; ++i) t.Step({});
    const auto& s = t.Snapshot();
    const float rise = 10 * std::sin(std::atan(0.4f));
    Check(s.slope_launches[leader] == 1 && s.spring_airborne[leader] && !s.grounded[leader] &&
          s.vertical_speed[leader] > 2.5f && s.vertical_speed[leader] < rise &&
          s.positions[leader].z < -100, "Carried speed (decaying on the ramp) leaves the ramp's end along its slope");
    Check(s.carry_velocity[leader].x == 0 && s.carry_velocity[leader].z == 0 &&
          s.spring_planar_velocity[leader].z < -7.5f && s.spring_planar_velocity[leader].z > -9.3f,
          "The launch turns the carry into a flight along the slope");
}

// One dash panel (0x0B) at the origin, yaw 0, parameters (2, 40) in misc record 1.
Bytes Layout() {
    Bytes b(0x18000 + 2 * 0x24);
    Put(&b[24], 1); Put(&b[32], 1); b[41] = 0x0B; b[43] = 20; Put(&b[0x2C], 1);
    const auto payload = Payload(2, 40);
    std::memcpy(&b[0x18000 + 0x24 + 4], payload.data(), payload.size());
    return b;
}
struct Stage {
    std::shared_ptr<task_tests::TestServices> services = std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, bool enable = true) : tasks(tr::RuntimeConfig{4096, 128, 100000, services}) {
        const auto path = std::filesystem::temp_directory_path() / ("heroes-dash-panel-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
        { std::ofstream out(path, std::ios::binary); out.write(reinterpret_cast<const char*>(b.data()), b.size()); }
        sr::Config config; config.enable_dash_panel = enable;
        auto loaded = sr::StageSetRuntime::LoadStageFiles({path}, {}, config); std::filesystem::remove(path);
        Okay(loaded, "Load dash panel layout"); set = std::move(loaded.runtime);
        Okay(tasks.Initialize(), "Initialize tasks"); Okay(set->StartGenerator(tasks), "Start generator"); Tick(); Tick();
    }
    void Tick(std::optional<Feet> feet = std::nullopt) {
        if (feet) Okay(set->SetDashPanelFeet(*feet), "Publish dash panel feet");
        Okay(tasks.Run(tr::Pass::Exec), "Run tasks");
        const auto a = set->ObserveGenerator(); Okay(a, "Observe generator"); Okay(a.value.status, "Generator status");
    }
    sr::DashPanelFrame Frame() { auto f = set->ObserveDashPanels(); Okay(f, "Observe dash panels"); return std::move(f.value); }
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
    Check(frame.live.size() == 1 && frame.total_launches == 0 && !frame.launches[0], "Created panel waits");
    Check(s.set->Inspect(0).value.live_factory == sr::StageFactory::DashPanel, "Object 0x0B maps to the dash panel factory");
    s.Tick(Only(1, {0, 0, 0}));
    frame = s.Frame();
    Check(frame.launches[1] && frame.launches[1]->slot == 0 && Near(frame.launches[1]->impulse.velocity, {0, 0, -7}) &&
          frame.launches[1]->impulse.no_control_ticks == 40 && frame.total_launches == 1, "Member dashes on this frame");
    s.Tick(Only(1, {0, 0, 0}));
    Check(!s.Frame().launches[1] && s.Frame().total_launches == 1, "Dashes clear each frame; the member waits");
    auto invalid = Only(0, {}); invalid[2][0] = std::numeric_limits<float>::infinity();
    Check(s.set->SetDashPanelFeet(invalid).error == sr::Error::InvalidRangeInputs, "Invalid feet rejected before dispatch");
    s.Close();

    Stage off(Layout(), false);
    Check(off.set->SetDashPanelFeet(Only(0, {})).error == sr::Error::InvalidConfig, "Disabled panels reject feet");
    off.Tick();
    const auto requests = off.set->LastGeneratorFrame().value.requests;
    Check(off.Frame().live.empty() && requests.size() == 1 && requests[0].factory == sr::StageFactory::Unsupported,
          "Disabled dash panel placement stays unsupported");
    off.Close();
}
} // namespace

int main() {
    try {
        Geometry();
        TeamDash();
        SlopeLaunch();
        Runtime();
        std::cout << "stage_dash_panel_tests: " << checks << " checks passed (synthetic)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "stage_dash_panel_tests failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
