#include "port/stage_dash_ring.hpp"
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

// Synthetic dash ring checks: parameter decode and clamp, cylinder geometry, launch direction, wait timing,
// the team's ring launch and the SET task path. Not retail parity.
namespace {
namespace sd = port::stage_dash_ring;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
using Feet = std::array<sd::Point, 3>;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
template<class T> void Okay(const T& t, const char* why) { Check(static_cast<bool>(t), why); }
template<class F> void Reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid dash ring data accepted");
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
    Reject([] { sd::Ring({std::numeric_limits<float>::infinity(), 0, 0}, {}, {}); });
    Reject([] { sd::Ring({0, 0, 0}, {}, sd::Parameters{36, 0}); });
    Reject([] { sd::Ring({0, 0, 0}, {}, sd::Parameters{7, 0x8000}); });

    Check(Near(sd::Ring({0, 0, 0}, {0, 0x8000, 0}, p).LaunchValue().velocity, {0, 0, -7}) &&
          sd::Ring({0, 0, 0}, {0, 0x8000, 0}, p).LaunchValue().no_control_ticks == 40,
          "Yaw 0x8000, no pitch: launch along -z; time is the no-control");
    Check(Near(sd::Ring({0, 0, 0}, {0, 0x4000, 0}, p).LaunchValue().velocity, {7, 0, 0}), "Yaw 0x4000 launches along +x");
    const float h = 7 * 0.70710678f;
    Check(Near(sd::Ring({0, 0, 0}, {0x2000, 0x8000, 0}, p).LaunchValue().velocity, {0, h, -h}),
          "Pitch x: horizontal speed cos x, vertical speed sin x");
    Check(Near(sd::Ring({0, 0, 0}, {0x4000, 0, 0x1234}, p).LaunchValue().velocity, {0, 7, 0}),
          "Pitch 0x4000 launches straight up; the roll does not turn the launch");

    const sd::Ring flat({0, 0, 0}, {0, 0, 0}, p);
    Check(flat.Inside({20, 0, 0}) && flat.Inside({0, -20, 0}) && flat.Inside({0, 0, -40}) && flat.Inside({0, 0, 20}),
          "Cylinder radius 20 about local z, z from -40 to 20");
    Check(!flat.Inside({14.2f, 14.2f, 0}) && !flat.Inside({0, 0, -40.01f}) && !flat.Inside({0, 0, 20.01f}),
          "Outside the radius or the z range");
    const sd::Ring east({0, 0, 0}, {0, 0x4000, 0}, p);
    Check(east.Inside({-40, 0, 0}) && !east.Inside({0, 0, -40}) && !east.Inside({20.01f, 0, 0}),
          "Yaw turns the cylinder with the launch: 40 behind, 20 ahead");
    const sd::Ring pitched({0, 0, 0}, {0x4000, 0, 0}, p);
    Check(Near(pitched.Local({0, 40, 0}), {0, 0, -40}) && pitched.Inside({0, 40, 0}) && !pitched.Inside({0, -40, 0}),
          "Pitch turns local z about X as RenderWare does (z to -y for 0x4000)");
    const sd::Ring rolled({0, 0, 0}, {0, 0, 0x4000}, p);
    Check(Near(rolled.Local({1, 0, 0}), {0, -1, 0}) && rolled.Inside({0, 0, -40}), "Roll turns the cylinder about its axis");

    sd::Ring timed({0, 0, 0}, {0, 0, 0}, p);
    auto first = timed.Step(Only(2, {0, 0, 0}));
    Check(first[2] && !first[0] && !first[1] && timed.Snapshot().wait[2] == 3,
          "Inside member launches; the wait is set to 4 and drops after the trigger");
    for (int frame = 0; frame < 3; ++frame)
        Check(!timed.Step(Only(2, {0, 0, 0}))[2], "A waiting member is not launched again");
    Check(timed.Step(Only(2, {0, 0, 0}))[2] && timed.Snapshot().launches == 2, "The member launches again four frames later");
    Check(!sd::Ring({0, 0, 0}, {}, p).Step(Only(0, {0, 0, 0}), {true, false, false})[0],
          "A role already launched this frame is skipped");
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

void TeamLaunch() {
    const port::stage_ground::Ground floor(Floor());
    port::stage_team::Team t({0, 0, 0, 0, 0, 0, 0}, &floor);
    for (int i = 0; i < 5; ++i) t.Step({});
    const auto leader = t.Snapshot().leader;
    const auto start = t.Snapshot().positions[leader];
    t.LaunchDashRing(leader, {{0, 20, -15}, 30});
    auto s = t.Snapshot();
    Check(s.ring_launches[leader] == 1 && s.spring_launches[leader] == 0 && s.spring_airborne[leader] &&
          !s.grounded[leader] && s.spring_no_control[leader] == 30, "Speed 25 accepted as a ring launch, not a spring");
    t.Step({});
    s = t.Snapshot();
    Check(s.positions[leader].z < start.z - 14 && s.positions[leader].y > start.y + 19, "The member flies the ring arc");
    t.Step({});
    Check(t.Snapshot().vertical_speed[leader] == 20, "Straight along the ring during the no-control time (host policy)");
    for (int i = 0; i < 400 && !t.Snapshot().grounded[leader]; ++i) t.Step({});
    Check(t.Snapshot().grounded[leader] && !t.Snapshot().spring_airborne[leader], "The arc lands");
    t.LaunchDashRing(leader, {{0, 35, 0}, 0});
    Reject([&] { t.LaunchDashRing(leader, {{0, 35.1f, 0}, 0}); });
    Reject([&] { t.LaunchDashRing(3, {{0, 7, 0}, 0}); });
    port::stage_team::Team noGround({0, 0, 0, 0, 0, 0, 0});
    Reject([&] { noGround.LaunchDashRing(0, {{0, 7, 0}, 0}); });
}

// One dash ring (0x0C) at the origin, yaw 0, parameters (2, 40) in misc record 1.
Bytes Layout() {
    Bytes b(0x18000 + 2 * 0x24);
    Put(&b[24], 1); Put(&b[32], 1); b[41] = 0x0C; b[43] = 20; Put(&b[0x2C], 1);
    const auto payload = Payload(2, 40);
    std::memcpy(&b[0x18000 + 0x24 + 4], payload.data(), payload.size());
    return b;
}
struct Stage {
    std::shared_ptr<task_tests::TestServices> services = std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, bool enable = true) : tasks(tr::RuntimeConfig{4096, 128, 100000, services}) {
        const auto path = std::filesystem::temp_directory_path() / ("heroes-dash-ring-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
        { std::ofstream out(path, std::ios::binary); out.write(reinterpret_cast<const char*>(b.data()), b.size()); }
        sr::Config config; config.enable_dash_ring = enable;
        auto loaded = sr::StageSetRuntime::LoadStageFiles({path}, {}, config); std::filesystem::remove(path);
        Okay(loaded, "Load dash ring layout"); set = std::move(loaded.runtime);
        Okay(tasks.Initialize(), "Initialize tasks"); Okay(set->StartGenerator(tasks), "Start generator"); Tick(); Tick();
    }
    void Tick(std::optional<Feet> feet = std::nullopt) {
        if (feet) Okay(set->SetDashRingFeet(*feet), "Publish dash ring feet");
        Okay(tasks.Run(tr::Pass::Exec), "Run tasks");
        const auto a = set->ObserveGenerator(); Okay(a, "Observe generator"); Okay(a.value.status, "Generator status");
    }
    sr::DashRingFrame Frame() { auto f = set->ObserveDashRings(); Okay(f, "Observe dash rings"); return std::move(f.value); }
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
    Check(frame.live.size() == 1 && frame.total_launches == 0 && !frame.launches[0], "Created ring waits");
    Check(s.set->Inspect(0).value.live_factory == sr::StageFactory::DashRing, "Object 0x0C maps to the dash ring factory");
    s.Tick(Only(1, {0, 0, 0}));
    frame = s.Frame();
    Check(frame.launches[1] && frame.launches[1]->slot == 0 && Near(frame.launches[1]->impulse.velocity, {0, 0, 7}) &&
          frame.launches[1]->impulse.no_control_ticks == 40 && frame.total_launches == 1, "Member launches on this frame");
    s.Tick(Only(1, {0, 0, 0}));
    Check(!s.Frame().launches[1] && s.Frame().total_launches == 1, "Launches clear each frame; the member waits");
    auto invalid = Only(0, {}); invalid[2][0] = std::numeric_limits<float>::infinity();
    Check(s.set->SetDashRingFeet(invalid).error == sr::Error::InvalidRangeInputs, "Invalid feet rejected before dispatch");
    s.Close();

    Stage off(Layout(), false);
    Check(off.set->SetDashRingFeet(Only(0, {})).error == sr::Error::InvalidConfig, "Disabled rings reject feet");
    off.Tick();
    const auto requests = off.set->LastGeneratorFrame().value.requests;
    Check(off.Frame().live.empty() && requests.size() == 1 && requests[0].factory == sr::StageFactory::Unsupported,
          "Disabled dash ring placement stays unsupported");
    off.Close();
}
} // namespace

int main() {
    try {
        Geometry();
        TeamLaunch();
        Runtime();
        std::cout << "stage_dash_ring_tests: " << checks << " checks passed (synthetic)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "stage_dash_ring_tests failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
