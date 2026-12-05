#include "port/stage_jump_panel.hpp"
#include "port/set_runtime.hpp"
#include "task_runtime_test_services.hpp"

#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

// Synthetic jump panel checks: host box geometry, launch transform, wait timing and the SET task path.
// Not retail parity.
namespace {
namespace sj = port::stage_jump_panel;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
using Feet = std::array<sj::Point, 3>;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
template<class T> void Okay(const T& t, const char* why) { Check(static_cast<bool>(t), why); }
template<class F> void Reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid jump panel data accepted");
}
constexpr sj::Point kFar{9000, 9000, 9000};
Feet Only(unsigned role, sj::Point p) { Feet f{kFar, kFar, kFar}; f[role] = p; return f; }
bool Near(sj::Point a, sj::Point b, float tolerance = 1e-4f) {
    return std::fabs(a[0] - b[0]) < tolerance && std::fabs(a[1] - b[1]) < tolerance && std::fabs(a[2] - b[2]) < tolerance;
}
void Put(std::uint8_t* p, std::uint32_t v) { for (unsigned i = 0; i < 4; ++i) p[i] = static_cast<std::uint8_t>(v >> (24 - 8 * i)); }
void PutFloat(std::uint8_t* p, float v) { std::uint32_t bits; std::memcpy(&bits, &v, 4); Put(p, bits); }
std::array<std::uint8_t, 32> Payload(float h, float v, std::int16_t time) {
    std::array<std::uint8_t, 32> p{};
    PutFloat(p.data(), h); PutFloat(p.data() + 4, v);
    p[8] = static_cast<std::uint8_t>(static_cast<std::uint16_t>(time) >> 8); p[9] = static_cast<std::uint8_t>(time & 0xff);
    return p;
}

void Geometry() {
    const auto p = sj::Decode(Payload(2, 1, 160));
    Check(p.speed_h == 7 && p.speed_v == 6 && p.time == 160, "Speeds are 5 + each float; time is the s16");
    Reject([] { sj::Decode(Payload(std::numeric_limits<float>::quiet_NaN(), 1, 0)); });

    // Yaw 0x8000 (Seaside Hill's usual placement): the box's forward axis is (0, sin 25.3125, -cos 25.3125).
    const sj::Panel panel({0, 0, 0}, {0, 0x8000, 0}, p);
    const double s = std::sin(25.3125 * 3.14159265358979323846 / 180), c = std::cos(25.3125 * 3.14159265358979323846 / 180);
    const auto along = [&](double t) { return sj::Point{0, static_cast<float>(s * t), static_cast<float>(-c * t)}; };
    Check(Near(panel.Local(along(10)), {0, 0, 10}), "Box forward rises 25.3125 degrees toward the panel's yaw");
    Check(panel.Inside({0, 0, 0}) && panel.Inside(along(50)) && !panel.Inside(along(50.01)), "Front bound 50");
    Check(panel.Inside(along(-5)) && !panel.Inside(along(-5.01)), "Back bound -5");
    Check(panel.Inside({20, 0, 0}) && !panel.Inside({20.01f, 0, 0}), "Half width 20");
    Check(panel.Inside({0, 0, -5}) && !panel.Inside({0, 0, -10}), "Flat ground leaves the 3-unit-thick box");
    Check(Near(panel.LaunchValue().velocity, {0, 6, -7}) && panel.LaunchValue().no_control_ticks == 160,
          "Launch: horizontal speed along the panel's yaw, vertical speed up, jump time as no-control");
    const sj::Panel east({0, 0, 0}, {0, 0x4000, 0}, p);
    Check(Near(east.LaunchValue().velocity, {7, 6, 0}) && east.Local({10, 0, 0})[2] > 9,
          "Yaw 0x4000 launches and faces +x");
    Check(sj::Panel({0, 0, 0}, {0, 0, 0}, sj::Decode(Payload(1, 1, -200))).LaunchValue().no_control_ticks == 0,
          "Negative jump time becomes 0");
    Check(std::fabs(panel.LaunchValue().gravity - 2 * 6.f / 160) < 1e-6f,
          "Host launch gravity 2*vy/time returns the arc to launch height when the jump time ends");
    Check(sj::Panel({0, 0, 0}, {0, 0, 0}, sj::Decode(Payload(1, 1, 0))).LaunchValue().gravity == 0,
          "Jump time 0 keeps the team gravity");
    Reject([] { sj::Panel({0, 0, 0}, {}, sj::Decode(Payload(7, 7, 0))); });
    Reject([] { sj::Panel({std::numeric_limits<float>::infinity(), 0, 0}, {}, {}); });

    sj::Panel timed({0, 0, 0}, {0, 0x8000, 0}, p);
    auto first = timed.Step(Only(2, {0, 0, 0}));
    Check(first[2] && !first[0] && !first[1] && timed.Snapshot().wait[2] == 4, "Inside member launches and waits 4");
    for (int frame = 0; frame < 4; ++frame)
        Check(!timed.Step(Only(2, {0, 0, 0}))[2], "A waiting member is not launched again");
    Check(timed.Step(Only(2, {0, 0, 0}))[2] && timed.Snapshot().launches == 2, "The member relaunches after the wait");
    Check(!sj::Panel({0, 0, 0}, {0, 0x8000, 0}, p).Step(Only(0, {0, 0, 0}), {true, false, false})[0],
          "A role already launched this frame is skipped");
    auto bad = Only(0, {}); bad[1][2] = std::numeric_limits<float>::quiet_NaN();
    Reject([&] { timed.Step(bad); });
}

// One jump panel (0x0F) at the origin, yaw 0x8000, parameters (2, 1, 160) in misc record 1.
Bytes Layout() {
    Bytes b(0x18000 + 2 * 0x24);
    Put(&b[16], 0x8000); Put(&b[24], 1); Put(&b[32], 1); b[41] = 0x0F; b[43] = 20; Put(&b[0x2C], 1);
    const auto payload = Payload(2, 1, 160);
    std::memcpy(&b[0x18000 + 0x24 + 4], payload.data(), payload.size());
    return b;
}
struct Stage {
    std::shared_ptr<task_tests::TestServices> services = std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, bool enable = true) : tasks(tr::RuntimeConfig{4096, 128, 100000, services}) {
        const auto path = std::filesystem::temp_directory_path() / ("heroes-jump-panel-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
        { std::ofstream out(path, std::ios::binary); out.write(reinterpret_cast<const char*>(b.data()), b.size()); }
        sr::Config config; config.enable_jump_panel = enable;
        auto loaded = sr::StageSetRuntime::LoadStageFiles({path}, {}, config); std::filesystem::remove(path);
        Okay(loaded, "Load jump panel layout"); set = std::move(loaded.runtime);
        Okay(tasks.Initialize(), "Initialize tasks"); Okay(set->StartGenerator(tasks), "Start generator"); Tick(); Tick();
    }
    void Tick(std::optional<Feet> feet = std::nullopt) {
        if (feet) Okay(set->SetJumpPanelFeet(*feet), "Publish jump panel feet");
        Okay(tasks.Run(tr::Pass::Exec), "Run tasks");
        const auto a = set->ObserveGenerator(); Okay(a, "Observe generator"); Okay(a.value.status, "Generator status");
    }
    sr::JumpPanelFrame Frame() { auto f = set->ObserveJumpPanels(); Okay(f, "Observe jump panels"); return std::move(f.value); }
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
    Check(s.set->Inspect(0).value.live_factory == sr::StageFactory::JumpPanel, "Object 0x0F maps to the jump panel factory");
    s.Tick(Only(1, {0, 0, 0}));
    frame = s.Frame();
    Check(frame.launches[1] && frame.launches[1]->slot == 0 && Near(frame.launches[1]->impulse.velocity, {0, 6, -7}) &&
          frame.launches[1]->impulse.no_control_ticks == 160 && frame.total_launches == 1, "Member launches on this frame");
    s.Tick(Only(1, {0, 0, 0}));
    Check(!s.Frame().launches[1] && s.Frame().total_launches == 1, "Launches clear each frame; the member waits");
    auto invalid = Only(0, {}); invalid[2][0] = std::numeric_limits<float>::infinity();
    Check(s.set->SetJumpPanelFeet(invalid).error == sr::Error::InvalidRangeInputs, "Invalid feet rejected before dispatch");
    s.Close();

    Stage off(Layout(), false);
    Check(off.set->SetJumpPanelFeet(Only(0, {})).error == sr::Error::InvalidConfig, "Disabled panels reject feet");
    off.Tick();
    const auto requests = off.set->LastGeneratorFrame().value.requests;
    Check(off.Frame().live.empty() && requests.size() == 1 && requests[0].factory == sr::StageFactory::Unsupported,
          "Disabled jump panel placement stays unsupported");
    off.Close();
}
} // namespace

int main() {
    try {
        Geometry();
        Runtime();
        std::cout << "stage_jump_panel_tests: " << checks << " checks passed (synthetic)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "stage_jump_panel_tests failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
