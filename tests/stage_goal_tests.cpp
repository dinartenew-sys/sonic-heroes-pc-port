#include "port/stage_goal.hpp"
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

// Synthetic goal ring checks: host contact geometry and the SET task path. Not retail parity.
namespace {
namespace sg = port::stage_goal;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
using Motions = std::array<sg::Motion, 3>;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
template<class T> void Okay(const T& t, const char* why) { Check(static_cast<bool>(t), why); }
template<class F> void Reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid goal data accepted");
}
constexpr sg::Point kFar{9000, 9000, 9000};
Motions Only(unsigned role, sg::Point a, sg::Point b) {
    Motions m{{{kFar, kFar}, {kFar, kFar}, {kFar, kFar}}};
    m[role] = {a, b};
    return m;
}

void Geometry() {
    // Body sphere radius 4, centred 4 above the feet; reach = 20 + 4 = 24 from the ring centre.
    const auto hits = [](sg::Point a, sg::Point b) { return sg::Ring({0, 0, 0}, 4).Step(Only(0, a, b)).has_value(); };
    Check(hits({-100, 0, 0}, {100, 0, 0}), "Crossing through the ring reaches the goal");
    Check(hits({-100, 20, 0}, {100, 20, 0}), "Upper tangent (centre 24 above) reaches");
    Check(!hits({-100, 20.01f, 0}, {100, 20.01f, 0}), "Just above the reach misses");
    Check(hits({-100, -28, 0}, {100, -28, 0}) && !hits({-100, -28.01f, 0}, {100, -28.01f, 0}), "Lower tangent uses the lifted centre");
    Check(hits({-24, -4, 0}, {-24, -4, 0}) && !hits({-24.01f, -4, 0}, {-24.01f, -4, 0}), "Stationary inclusive surface");
    Check(!hits({-100, 0, 0}, {-30, 0, 0}), "Stopping short misses");
    Check(!hits({-30, 0, 0}, {-100, 0, 0}), "Moving away misses");
    Check(hits({-1e8f, 0, 0}, {1e8f, 0, 0}), "Long crossing still reaches");

    sg::Ring ring({10, 0, 0}, 4);
    Check(ring.Current() == sg::State::Waiting, "Ring starts in source state 1");
    const auto reach = ring.Step(Only(2, {10, 100, 0}, {10, -100, 0}));
    Check(reach && reach->member == 2 && ring.Current() == sg::State::Reached, "Reach sets source state 2");
    Check(!ring.Step(Only(0, {-100, 0, 0}, {100, 0, 0})), "A reached ring never reports again");

    Motions both{{{{-100, 0, 0}, {100, 0, 0}}, {{-50, 0, 0}, {100, 0, 0}}, {kFar, kFar}}};
    const auto earliest = sg::Ring({0, 0, 0}, 4).Step(both);
    Check(earliest && earliest->member == 1, "The earliest contact along the motion wins");
    Motions tie{{{{-100, 0, 0}, {100, 0, 0}}, {{-100, 0, 0}, {100, 0, 0}}, {kFar, kFar}}};
    Check(sg::Ring({0, 0, 0}, 4).Step(tie)->member == 0, "Ties go to the lower role");

    sg::Ring guarded({0, 0, 0}, 4);
    auto invalid = Only(0, {-100, 0, 0}, {100, 0, 0});
    invalid[2].after[1] = std::numeric_limits<float>::quiet_NaN();
    Reject([&] { guarded.Step(invalid); });
    Check(guarded.Current() == sg::State::Waiting, "Validate every member before changing state");
    Reject([] { sg::Ring({std::numeric_limits<float>::infinity(), 0, 0}, 4); });
    Reject([] { sg::Ring({0, 0, 0}, -1); });
}

void Word(Bytes& b, std::size_t offset, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) b.at(offset + i) = static_cast<std::uint8_t>(v >> (24 - 8 * i));
}
void Float(Bytes& b, std::size_t offset, float v) { std::uint32_t bits; std::memcpy(&bits, &v, 4); Word(b, offset, bits); }
// Placements of object 0x1B at the given origins, range byte 20, no settings payload.
Bytes Layout(std::vector<sg::Point> origins) {
    Bytes b(0x18000 + 72);
    for (std::size_t i = 0; i < origins.size(); ++i) {
        const auto offset = i * 48;
        for (unsigned axis = 0; axis < 3; ++axis) Float(b, offset + axis * 4, origins[i][axis]);
        Word(b, offset + 24, 1); Word(b, offset + 32, 1); b[offset + 41] = 0x1B; b[offset + 43] = 20;
    }
    return b;
}
struct Stage {
    std::shared_ptr<task_tests::TestServices> services = std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, bool enable = true) : tasks(tr::RuntimeConfig{4096, 128, 100000, services}) {
        const auto path = std::filesystem::temp_directory_path() / ("heroes-goal-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
        { std::ofstream out(path, std::ios::binary); out.write(reinterpret_cast<const char*>(b.data()), b.size()); }
        sr::Config config; config.enable_goal = enable;
        auto loaded = sr::StageSetRuntime::LoadStageFiles({path}, {}, config); std::filesystem::remove(path);
        Okay(loaded, "Load goal layout"); set = std::move(loaded.runtime);
        Okay(tasks.Initialize(), "Initialize tasks"); Okay(set->StartGenerator(tasks), "Start generator"); Tick(); Tick();
    }
    void Tick(std::optional<Motions> motions = std::nullopt) {
        if (motions) Okay(set->SetGoalMotions(*motions), "Publish goal motion");
        Okay(tasks.Run(tr::Pass::Exec), "Run tasks");
        const auto a = set->ObserveGenerator(); Okay(a, "Observe generator"); Okay(a.value.status, "Generator status");
    }
    sr::GoalFrame Frame() { auto f = set->ObserveGoal(); Okay(f, "Observe goal"); return std::move(f.value); }
    void Close() {
        Okay(tasks.Shutdown(), "Shutdown"); const auto s = set->Snapshot(); Okay(s, "Shutdown snapshot");
        Check(!s.value.live_tasks && !s.value.reserved_slots && s.value.fault == sr::Error::None, "No remaining lease or fault");
        Check(Frame().live.empty() && services->Outstanding() == 0 && services->allocations == services->frees,
              "Balanced native task ownership");
    }
};

void Runtime() {
    Stage s(Layout({{0, 0, 0}}));
    s.Tick(Only(0, {-100, 50, 0}, {100, 50, 0}));
    auto frame = s.Frame();
    Check(frame.live.size() == 1 && frame.live[0].state == sg::State::Waiting && !frame.reached, "Created ring waits");
    Check(s.set->Inspect(0).value.live_factory == sr::StageFactory::Goal, "Object 0x1B maps to the goal factory");
    s.Tick(Only(1, {-100, 0, 0}, {100, 0, 0}));
    frame = s.Frame();
    Check(frame.reached && frame.reached->member == 1 && frame.reached->slot == 0 &&
          frame.reached->generator_frame == s.set->ObserveGenerator().value.frames, "Crossing member reaches on this frame");
    Check(frame.live[0].state == sg::State::Reached, "Task ring reports source state 2");
    const auto first = *frame.reached;
    s.Tick(Only(0, {-100, 0, 0}, {100, 0, 0}));
    Check(s.Frame().reached->generator_frame == first.generator_frame && s.Frame().reached->member == 1, "Reach is reported once");
    Okay(s.set->RecordPlayerPosition(0, {10000, 0, 0}), "Leave range"); s.Tick(); s.Tick();
    Check(s.Frame().live.empty() && s.Frame().reached, "The clear outlives the unloaded task");
    Okay(s.set->RecordPlayerPosition(0, {}), "Return"); s.Tick(Only(2, {-100, 0, 0}, {100, 0, 0}));
    Check(s.Frame().live.size() == 1 && s.Frame().live[0].state == sg::State::Waiting &&
          s.Frame().reached->member == 1, "A reloaded ring cannot clear again");
    auto invalid = Only(0, {}, {}); invalid[1].before[0] = std::numeric_limits<float>::infinity();
    Check(s.set->SetGoalMotions(invalid).error == sr::Error::InvalidRangeInputs, "Invalid motion rejected before dispatch");
    s.Close();

    Stage pair(Layout({{0, 0, 0}, {200, 0, 0}}));
    pair.Tick(Only(0, {-100, 0, 0}, {300, 0, 0}));
    Check(pair.Frame().live.size() == 2 && pair.Frame().reached && pair.Frame().reached->slot == 0, "First task in order clears");
    Check(pair.Frame().live[1].state == sg::State::Waiting, "Later ring does not reach after the clear");
    pair.Close();

    Stage off(Layout({{0, 0, 0}}), false);
    Check(off.set->SetGoalMotions(Only(0, {}, {})).error == sr::Error::InvalidConfig, "Disabled goal rejects motion");
    off.Tick();
    const auto requests = off.set->LastGeneratorFrame().value.requests;
    Check(off.Frame().live.empty() && !off.Frame().reached && requests.size() == 1 &&
          requests[0].factory == sr::StageFactory::Unsupported, "Disabled goal placement stays unsupported");
    off.Close();

    sr::Config bad; bad.goal_body_radius = std::numeric_limits<float>::quiet_NaN();
    Check(sr::StageSetRuntime::ReadMemory(nullptr, 0, {}, bad).status.error == sr::Error::InvalidConfig, "Body radius validated");
}
} // namespace

int main() {
    try {
        Geometry();
        Runtime();
        std::cout << "stage_goal_tests: " << checks << " checks passed (synthetic)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "stage_goal_tests failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
