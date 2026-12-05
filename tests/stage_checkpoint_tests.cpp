#include "port/stage_checkpoint.hpp"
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

// Synthetic checkpoint post checks: host pass geometry and the SET task path. Not retail parity.
namespace {
namespace sc = port::stage_checkpoint;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
using Feet = std::array<sc::Point, 3>;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
template<class T> void Okay(const T& t, const char* why) { Check(static_cast<bool>(t), why); }
template<class F> void Reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid checkpoint data accepted");
}
constexpr sc::Point kFar{9000, 9000, 9000};
Feet Only(unsigned role, sc::Point p) { Feet f{kFar, kFar, kFar}; f[role] = p; return f; }

void Geometry() {
    // Body radius 4 lifts the feet; the pass centre is post + 8 (star) + 5 (pass height) = 13 above the post.
    const auto passes = [](sc::Point p) { return sc::Post({0, 0, 0}, 0, 0, 4, false).Step(Only(0, p)).has_value(); };
    Check(passes({0, 9, 0}), "Body centre at the pass centre passes");
    Check(passes({16, 9, 0}) && !passes({16.01f, 9, 0}), "Squared reach 256 is inclusive");
    Check(passes({0, 25, 0}) && !passes({0, 25.01f, 0}), "Reach above uses the lifted centre");
    Check(passes({0, -7, 0}) && !passes({0, -7.01f, 0}), "Reach below uses the lifted centre");
    Check(passes({0, 9, -16}) && !passes({0, 9, 16.01f}), "Reach along z");
    Check(!passes({100, 0, 0}), "A distant member does not pass");

    const std::array<std::uint8_t, 32> payload{0x01, 0x02};
    Check(sc::DecodeKind(payload) == 0x0102, "Editor parameter is a big-endian s16");
    const std::array<std::uint8_t, 32> negative{0x80, 0x00};
    Check(sc::DecodeKind(negative) == 0, "Negative parameters clamp to zero");

    sc::Post post({10, 20, 30}, 0x4000, 7, 4, false);
    Check(post.Current() == sc::State::Waiting, "Post star starts in source state 1");
    const auto pass = post.Step(Only(2, {10, 29, 30}));
    Check(pass && pass->member == 2 && post.Current() == sc::State::Passed, "Pass sets source state 2");
    Check(pass->save.position == sc::Point{10, 20, 30} && pass->save.yaw == 0x4000 && pass->save.kind == 7,
          "Pass saves the post position, yaw and parameter");
    Check(!post.Step(Only(0, {10, 29, 30})), "A passed post never reports again");
    Feet both{sc::Point{0, 9, 0}, sc::Point{0, 9, 0}, kFar};
    Check(sc::Post({0, 0, 0}, 0, 0, 4, false).Step(both)->member == 0, "The lowest role inside wins");
    sc::Post already({0, 0, 0}, 0, 0, 4, true);
    Check(already.Current() == sc::State::AlreadyPassed && !already.Step(Only(0, {0, 9, 0})),
          "A post restored as passed (state 3) does not pass");

    sc::Post guarded({0, 0, 0}, 0, 0, 4, false);
    auto invalid = Only(0, {0, 9, 0}); invalid[2][1] = std::numeric_limits<float>::quiet_NaN();
    Reject([&] { guarded.Step(invalid); });
    Check(guarded.Current() == sc::State::Waiting, "Validate every member before changing state");
    Reject([] { sc::Post({std::numeric_limits<float>::infinity(), 0, 0}, 0, 0, 4, false); });
    Reject([] { sc::Post({0, 0, 0}, 0, 0, -1, false); });
    Reject([] { sc::Post({0, 0, 0}, 0, -1, 4, false); });
}

void Word(Bytes& b, std::size_t offset, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) b.at(offset + i) = static_cast<std::uint8_t>(v >> (24 - 8 * i));
}
void Float(Bytes& b, std::size_t offset, float v) { std::uint32_t bits; std::memcpy(&bits, &v, 4); Word(b, offset, bits); }
// Placements of object 0x0E at the given origins with yaw 0x2000, range byte 20, no settings payload.
Bytes Layout(std::vector<sc::Point> origins) {
    Bytes b(0x18000 + 72);
    for (std::size_t i = 0; i < origins.size(); ++i) {
        const auto offset = i * 48;
        for (unsigned axis = 0; axis < 3; ++axis) Float(b, offset + axis * 4, origins[i][axis]);
        Word(b, offset + 16, 0x2000);
        Word(b, offset + 24, 1); Word(b, offset + 32, 1); b[offset + 41] = 0x0E; b[offset + 43] = 20;
    }
    return b;
}
struct Stage {
    std::shared_ptr<task_tests::TestServices> services = std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, bool enable = true) : tasks(tr::RuntimeConfig{4096, 128, 100000, services}) {
        const auto path = std::filesystem::temp_directory_path() / ("heroes-checkpoint-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
        { std::ofstream out(path, std::ios::binary); out.write(reinterpret_cast<const char*>(b.data()), b.size()); }
        sr::Config config; config.enable_checkpoint = enable;
        auto loaded = sr::StageSetRuntime::LoadStageFiles({path}, {}, config); std::filesystem::remove(path);
        Okay(loaded, "Load checkpoint layout"); set = std::move(loaded.runtime);
        Okay(tasks.Initialize(), "Initialize tasks"); Okay(set->StartGenerator(tasks), "Start generator"); Tick(); Tick();
    }
    void Tick(std::optional<Feet> feet = std::nullopt) {
        if (feet) Okay(set->SetCheckpointFeet(*feet), "Publish checkpoint feet");
        Okay(tasks.Run(tr::Pass::Exec), "Run tasks");
        const auto a = set->ObserveGenerator(); Okay(a, "Observe generator"); Okay(a.value.status, "Generator status");
    }
    sr::CheckpointFrame Frame() { auto f = set->ObserveCheckpoints(); Okay(f, "Observe checkpoints"); return std::move(f.value); }
    void Close() {
        Okay(tasks.Shutdown(), "Shutdown"); const auto s = set->Snapshot(); Okay(s, "Shutdown snapshot");
        Check(!s.value.live_tasks && !s.value.reserved_slots && s.value.fault == sr::Error::None, "No remaining lease or fault");
        Check(Frame().live.empty() && services->Outstanding() == 0 && services->allocations == services->frees,
              "Balanced native task ownership");
    }
};

void Runtime() {
    Stage s(Layout({{0, 0, 0}, {300, 0, 0}}));
    s.Tick(Only(0, {100, 0, 0}));
    auto frame = s.Frame();
    Check(frame.live.size() == 2 && frame.live[0].state == sc::State::Waiting && !frame.latest && frame.passes == 0,
          "Created posts wait");
    Check(s.set->Inspect(0).value.live_factory == sr::StageFactory::Checkpoint, "Object 0x0E maps to the checkpoint factory");
    s.Tick(Only(1, {0, 9, 0}));
    frame = s.Frame();
    Check(frame.latest && frame.latest->slot == 0 && frame.latest->member == 1 && frame.passes == 1 &&
          frame.latest->generator_frame == s.set->ObserveGenerator().value.frames, "Member passes on this frame");
    Check(frame.latest->save.position == sc::Point{0, 0, 0} && frame.latest->save.yaw == 0x2000 &&
          frame.latest->save.kind == 0, "Restart is the post placement");
    Check(frame.live[0].state == sc::State::Passed, "Task post reports source state 2");
    s.Tick(Only(0, {0, 9, 0}));
    Check(s.Frame().passes == 1, "A post is passed once");
    s.Tick(Only(2, {300, 9, 0}));
    Check(s.Frame().latest->slot == 1 && s.Frame().latest->member == 2 && s.Frame().passes == 2, "A later post becomes the latest");
    s.Tick(Only(0, {300, 9, 0}));
    Okay(s.set->RecordPlayerPosition(0, {10000, 0, 0}), "Leave range"); s.Tick(); s.Tick();
    Check(s.Frame().live.empty() && s.Frame().latest->slot == 1, "The latest pass outlives the unloaded tasks");
    Okay(s.set->RecordPlayerPosition(0, {}), "Return"); s.Tick(Only(0, {0, 9, 0}));
    frame = s.Frame();
    Check(frame.live.size() == 2 && frame.live[0].state == sc::State::AlreadyPassed && frame.passes == 2 &&
          frame.latest->slot == 1, "A reloaded passed post starts in state 3 and cannot pass again");
    auto invalid = Only(0, {}); invalid[1][0] = std::numeric_limits<float>::infinity();
    Check(s.set->SetCheckpointFeet(invalid).error == sr::Error::InvalidRangeInputs, "Invalid feet rejected before dispatch");
    Okay(s.set->ResetRingCount(), "Ring count reset accepted");
    s.Close();

    Stage off(Layout({{0, 0, 0}}), false);
    Check(off.set->SetCheckpointFeet(Only(0, {})).error == sr::Error::InvalidConfig, "Disabled checkpoint rejects feet");
    off.Tick();
    const auto requests = off.set->LastGeneratorFrame().value.requests;
    Check(off.Frame().live.empty() && !off.Frame().latest && requests.size() == 1 &&
          requests[0].factory == sr::StageFactory::Unsupported, "Disabled checkpoint placement stays unsupported");
    off.Close();

    sr::Config bad; bad.checkpoint_body_radius = std::numeric_limits<float>::quiet_NaN();
    Check(sr::StageSetRuntime::ReadMemory(nullptr, 0, {}, bad).status.error == sr::Error::InvalidConfig, "Body radius validated");
}
} // namespace

int main() {
    try {
        Geometry();
        Runtime();
        std::cout << "stage_checkpoint_tests: " << checks << " checks passed (synthetic)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "stage_checkpoint_tests failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
