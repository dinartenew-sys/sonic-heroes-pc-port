#include "port/stage_ruin.hpp"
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

// Synthetic moving ruin checks: parameter decode, the rise rule, collision boxes, the trigger box and the SET task
// path (trigger signals the group, the ruin rises and stays settled). Not retail parity.
namespace {
namespace ru = port::stage_ruin;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
template<class T> void Okay(const T& t, const char* why) { Check(static_cast<bool>(t), why); }
template<class F> void Reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid ruin data accepted");
}
bool Near(float a, float b) { return std::fabs(a - b) <= 1e-3f; }
void Put(std::uint8_t* p, std::uint32_t v) { for (unsigned i = 0; i < 4; ++i) p[i] = static_cast<std::uint8_t>(v >> (24 - 8 * i)); }
void PutF(std::uint8_t* p, float f) { std::uint32_t b; std::memcpy(&b, &f, 4); Put(p, b); }
std::array<std::uint8_t, 32> RuinPayload(std::int8_t kind, float start, float acceleration) {
    std::array<std::uint8_t, 32> p{};
    p[0] = static_cast<std::uint8_t>(kind); PutF(p.data() + 4, start); PutF(p.data() + 8, acceleration);
    return p;
}
std::array<std::uint8_t, 32> TriggerPayload(float x, float y, float z, std::int8_t type) {
    std::array<std::uint8_t, 32> p{};
    PutF(p.data(), x); PutF(p.data() + 4, y); PutF(p.data() + 8, z); p[12] = static_cast<std::uint8_t>(type);
    return p;
}

void Model() {
    const auto p = ru::Decode(RuinPayload(1, -250, 0.2f));
    Check(p.kind == 1 && p.start_y == -250 && Near(p.acceleration, 0.2f), "Kind, start height and acceleration");
    Check(ru::Decode(RuinPayload(7, 0, 0)).kind == 2 && ru::Decode(RuinPayload(-3, 0, 0)).kind == 0, "Kind clamped 0..2");
    Reject([] { ru::Decode(RuinPayload(0, std::numeric_limits<float>::quiet_NaN(), 0)); });
    const auto t = ru::DecodeTrigger(TriggerPayload(1000, 1000, 50, 1));
    Check(t.half_x == 1000 && t.half_y == 1000 && t.half_z == 50 && t.type == 1, "Trigger box and type");

    // No acceleration: 15 still frames, then 1.5 a frame, cut at the placement (0 -> 50 in 50 rising frames).
    ru::Ruin still({10, 50, 20}, ru::Decode(RuinPayload(0, 0, 0)), false);
    Check(still.Snapshot().phase == ru::Phase::Absent && !still.Boxes()[0], "Absent and without boxes until signalled");
    Check(!still.Step(false) && still.Snapshot().phase == ru::Phase::Absent, "Waits without a signal");
    Check(!still.Step(true) && still.Snapshot().phase == ru::Phase::Rising && still.Snapshot().y == 0, "Signal starts the rise");
    for (int i = 0; i < 16; ++i) still.Step(true);
    Check(still.Snapshot().y == 0 && still.Snapshot().speed == ru::kMinSpeed, "Speed floor 1.5 after 15 frames");
    still.Step(true);
    Check(still.Snapshot().y == 1.5f, "Then 1.5 a frame");
    int frames = 17;
    bool settled = false;
    while (!settled && frames < 100) { settled = still.Step(true); ++frames; }
    Check(settled && frames == 50 && still.Snapshot().y == 50 && still.Snapshot().phase == ru::Phase::Settled,
          "Settles exactly at the placement on rising frame 50");
    const auto boxes = still.Boxes();
    Check(boxes[0] && boxes[1] && boxes[0]->centre == ru::Point{10, 150, 20} && boxes[0]->half == ru::Point{26, 100, 26} &&
          boxes[1]->centre == ru::Point{10, 0, 20} && boxes[1]->half == ru::Point{25, 50, 25}, "Kind 0 boxes: top at +200");
    Check(!still.Step(true) && still.Snapshot().y == 50, "Settled ruin stays");

    // Acceleration 0.5: speed builds for 15 frames, then decays by 0.94.
    ru::Ruin fast({0, 1000, 0}, ru::Decode(RuinPayload(1, 0, 0.5f)), false);
    fast.Step(true);
    for (int i = 0; i < 15; ++i) fast.Step(true);
    Check(Near(fast.Snapshot().speed, 7.5f) && Near(fast.Snapshot().y, 52.5f), "15 frames of acceleration");
    fast.Step(true);
    Check(Near(fast.Snapshot().y, 60) && Near(fast.Snapshot().speed, 7.05f), "Decay by 0.94");
    const auto top = fast.Boxes()[0];
    Check(top && Near(top->centre[1], 60 + 175) && top->half == ru::Point{76, 25, 76}, "Kind 1 top box");

    ru::Ruin done({0, 80, 0}, ru::Decode(RuinPayload(0, -100, 0)), true);
    Check(done.Snapshot().phase == ru::Phase::Settled && done.Snapshot().y == 80 && done.Boxes()[0],
          "Condition 0x10000 starts at the placement");
    // A placement below the start sinks (state 4): speed 0, then -0.05 a frame, cut at the placement.
    ru::Ruin lower({0, -200, 0}, ru::Decode(RuinPayload(0, -100, 0)), false);
    Check(!lower.Step(true) && lower.Snapshot().phase == ru::Phase::Sinking && lower.Snapshot().y == -100 &&
          lower.Boxes()[0], "Signal starts the sink at the start height, solid");
    lower.Step(true);
    Check(lower.Snapshot().y == -100 && Near(lower.Snapshot().speed, -0.05f), "First sinking frame moves by speed 0");
    lower.Step(true);
    Check(Near(lower.Snapshot().y, -100.05f) && Near(lower.Snapshot().speed, -0.1f), "Speed drops 0.05 a frame");
    int sunk = 3;
    while (!lower.Step(true) && sunk < 200) ++sunk;
    Check(lower.Snapshot().y == -200 && lower.Snapshot().phase == ru::Phase::Settled && sunk > 60 && sunk < 66,
          "Settles exactly at the placement about 64 frames after the signal");
    Check(!ru::Ruin({0, 50, 0}, ru::Decode(RuinPayload(2, 0, 0)), true).Boxes()[0], "Kind 2 has no collision");
    Reject([] { ru::Ruin({std::numeric_limits<float>::infinity(), 0, 0}, {}, false); });

    const ru::Trigger box({0, 0, 0}, t, 3);
    Check(box.Group() == 3, "Trigger keeps its group");
    Check(box.Touched({ru::Point{900, 0, 53}, {5000, 0, 0}, {5000, 0, 0}}, 4), "Sphere touching a face");
    Check(!box.Touched({ru::Point{0, 0, 55}, {5000, 0, 0}, {0, 0, -60}}, 4), "Spheres clear of the box");
}

// Trigger (0x108, group 1) at the origin in slot 0; ruin (0x105, group 1, kind 0) at (0, 50, 0) in slot 1,
// starting at 0 without acceleration; a group 2 ruin in slot 2.
Bytes Layout() {
    Bytes b(0x18000 + 4 * 0x24);
    const auto slot = [&](unsigned i, std::uint16_t id, std::uint8_t group, float y, std::uint32_t misc) {
        std::uint8_t* r = &b[i * 48];
        PutF(r + 4, y); Put(r + 24, 1); Put(r + 32, 1);
        r[40] = static_cast<std::uint8_t>(id >> 8); r[41] = static_cast<std::uint8_t>(id); r[42] = group; r[43] = 20;
        Put(r + 0x2C, misc);
    };
    slot(0, 0x108, 1, 0, 1); slot(1, 0x105, 1, 50, 2); slot(2, 0x105, 2, 50, 3);
    const auto trigger = TriggerPayload(100, 100, 100, 0), ruin = RuinPayload(0, 0, 0);
    std::memcpy(&b[0x18000 + 1 * 0x24 + 4], trigger.data(), 32);
    std::memcpy(&b[0x18000 + 2 * 0x24 + 4], ruin.data(), 32);
    std::memcpy(&b[0x18000 + 3 * 0x24 + 4], ruin.data(), 32);
    return b;
}
struct Stage {
    std::shared_ptr<task_tests::TestServices> services = std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, bool enable = true) : tasks(tr::RuntimeConfig{4096, 128, 100000, services}) {
        const auto path = std::filesystem::temp_directory_path() / ("heroes-ruin-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
        { std::ofstream out(path, std::ios::binary); out.write(reinterpret_cast<const char*>(b.data()), b.size()); }
        sr::Config config; config.enable_ruins = enable;
        auto loaded = sr::StageSetRuntime::LoadStageFiles({path}, {}, config); std::filesystem::remove(path);
        Okay(loaded, "Load ruin layout"); set = std::move(loaded.runtime);
        Okay(tasks.Initialize(), "Initialize tasks"); Okay(set->StartGenerator(tasks), "Start generator"); Tick(); Tick();
    }
    void Tick() {
        Okay(tasks.Run(tr::Pass::Exec), "Run tasks");
        const auto a = set->ObserveGenerator(); Okay(a, "Observe generator"); Okay(a.value.status, "Generator status");
    }
    sr::RuinFrame Frame() { auto f = set->ObserveRuins(); Okay(f, "Observe ruins"); return std::move(f.value); }
    void Close() {
        Okay(tasks.Shutdown(), "Shutdown"); const auto s = set->Snapshot(); Okay(s, "Shutdown snapshot");
        Check(!s.value.live_tasks && !s.value.reserved_slots && s.value.fault == sr::Error::None, "No remaining lease or fault");
        Check(Frame().live.empty() && services->Outstanding() == 0 && services->allocations == services->frees,
              "Balanced native task ownership");
    }
};

const sr::RuinSnapshot& Slot(const sr::RuinFrame& f, sr::SlotId slot) {
    for (const auto& r : f.live) if (r.slot == slot) return r;
    throw std::runtime_error("Ruin not live");
}

void Runtime() {
    Stage s(Layout());
    for (int i = 0; i < 3; ++i) s.Tick();
    auto frame = s.Frame();
    Check(frame.live.size() == 2 && frame.triggers.size() == 1 && frame.triggers[0].group == 1 &&
          frame.triggers[0].parameters.half_z == 100, "Ruins and trigger live in range");
    Check(s.set->Inspect(0).value.live_factory == sr::StageFactory::RuinTrigger &&
          s.set->Inspect(1).value.live_factory == sr::StageFactory::Ruin, "Ids 0x108 and 0x105 map to the ruin factories");
    Check(Slot(frame, 1).state.phase == ru::Phase::Absent && !frame.signalled[1] && frame.signals == 0,
          "No signal without a member in the box");
    Okay(s.set->SetRuinCentres({ru::Point{5000, 0, 0}, {5000, 0, 0}, {5000, 0, 0}}), "Centres outside");
    s.Tick();
    Check(!s.Frame().signalled[1], "Members outside the box do not signal");
    Okay(s.set->SetRuinCentres({ru::Point{0, 0, 103}, {5000, 0, 0}, {5000, 0, 0}}), "Centre touching the box");
    s.Tick();
    Check(s.Frame().signalled[1] && s.Frame().signals == 1, "A touching member signals group 1");
    for (int i = 0; i < 60; ++i) s.Tick();
    frame = s.Frame();
    const auto& risen = Slot(frame, 1);
    Check(risen.state.phase == ru::Phase::Settled && risen.position[1] == 50 && risen.boxes[0] &&
          risen.boxes[0]->centre[1] == 150 && frame.settled == 1, "Group 1 ruin rose and settled at its placement");
    Check(Slot(frame, 2).state.phase == ru::Phase::Absent && !frame.signalled[2], "The group 2 ruin stays absent");
    s.Close();

    Stage off(Layout(), false);
    off.Tick();
    Check(off.Frame().live.empty() && off.Frame().triggers.empty(), "Disabled ruins stay unsupported");
    off.Close();
}
} // namespace

int main() {
    try {
        Model();
        Runtime();
        std::cout << "stage_ruin_tests: " << checks << " checks passed (synthetic)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "stage_ruin_tests failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
