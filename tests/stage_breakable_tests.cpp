#include "port/stage_breakable.hpp"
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

// Synthetic breakable wall checks: the swept attack contact against the rotated box, earliest contact, the end
// timer, the SET task path (score, placement end) and the shared swept box helper. Not retail parity.
namespace {
namespace sb = port::stage_breakable;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
using Motions = std::array<sb::Motion, 3>;
using Attack = std::array<bool, 3>;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
template<class T> void Okay(const T& t, const char* why) { Check(static_cast<bool>(t), why); }
template<class F> void Reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid breakable wall data accepted");
}
constexpr sb::Point kFar{9000, 9000, 9000};
Motions Still() { return {sb::Motion{kFar, kFar}, sb::Motion{kFar, kFar}, sb::Motion{kFar, kFar}}; }
Motions Only(unsigned role, sb::Point from, sb::Point to) { auto m = Still(); m[role] = {from, to}; return m; }
constexpr Attack kAll{true, true, true}, kNone{false, false, false};
void Put(std::uint8_t* p, std::uint32_t v) { for (unsigned i = 0; i < 4; ++i) p[i] = static_cast<std::uint8_t>(v >> (24 - 8 * i)); }

void Helper() {
    namespace sf = port::stage_form_gate;
    const std::array<float, 3> half{1, 1, 1};
    const auto t = sf::SweptBoxEntry({-3, 0, 0}, {1, 0, 0}, half);
    Check(t && std::fabs(*t - 0.5) < 1e-9, "Entry fraction along the segment");
    Check(sf::SweptBoxEntry({0, 0, 0}, {0, 0, 0}, half) == std::optional<double>(0.0), "A still point inside enters at 0");
    Check(!sf::SweptBoxEntry({-3, 2, 0}, {3, 2, 0}, half), "A segment above the box misses");
    Check(sf::InsideBox({1, -1, 1}, half) && !sf::InsideBox({1.01f, 0, 0}, half), "Inclusive box faces");
}

void Model() {
    Reject([] { sb::Wall({std::numeric_limits<float>::quiet_NaN(), 0, 0}, {}, 4); });
    Reject([] { sb::Wall({0, 0, 0}, {}, -1); });
    // Wall at the origin: the body centre (feet + 4) against the box centred at (0, 25, 0) grown to 29.
    sb::Wall w({0, 0, 0}, {}, 4);
    Check(w.State() == sb::Phase::Standing, "A new wall stands");
    Check(!w.Step(Only(0, {0, 0, 60}, {0, 0, 0}), kNone), "Touching without an attack does nothing");
    Check(!w.Step(Only(0, {0, 0, 60}, {0, 0, 30}), kAll), "An attack that stops short does nothing");
    Check(!w.Step(Only(0, {0, 60, 60}, {0, 60, -60}), kAll), "An attack above the wall misses");
    auto m = Only(2, {50, 0, 0}, {20, 0, 0});
    m[1] = {{0, 0, 40}, {0, 0, 0}};
    const auto member = w.Step(m, kAll);
    Check(member && *member == 1 && w.State() == sb::Phase::Broken, "Earliest attacking contact breaks the wall");
    Check(!w.Step(m, kAll), "A broken wall breaks only once");
    for (int i = 2; i <= 81; ++i) w.Step(Still(), kNone);
    Check(w.State() == sb::Phase::Broken, "The end timer is still running 81 frames after the break");
    w.Step(Still(), kNone);
    Check(w.State() == sb::Phase::Ended, "The wall ends on the 82nd frame after the break");
    sb::Wall tie({0, 0, 0}, {}, 4);
    const auto both = tie.Step({sb::Motion{{0, 0, 0}, {0, 0, 0}}, sb::Motion{{0, 0, 0}, {0, 0, 0}}, sb::Motion{kFar, kFar}}, kAll);
    Check(both && *both == 0, "Ties go to the lower role");
    sb::Wall skip({0, 0, 0}, {}, 4);
    const auto second = skip.Step({sb::Motion{{0, 0, 0}, {0, 0, 0}}, sb::Motion{{0, 0, 0}, {0, 0, 0}}, sb::Motion{kFar, kFar}},
                                  Attack{false, true, false});
    Check(second && *second == 1, "Only attacking members count");

    // A 45-degree yaw: a point 35 along world x is inside the turned box (local x and z about 24.7), not the
    // unturned one.
    sb::Wall turned({0, 0, 0}, {0, 0x2000, 0}, 4), straight({0, 0, 0}, {}, 4);
    Check(turned.Step(Only(0, {35, 0, 0}, {35, 0, 0}), kAll).has_value(), "Turned box reaches the diagonal");
    Check(!straight.Step(Only(0, {35, 0, 0}, {35, 0, 0}), kAll), "Unturned box does not");
    auto bad = Still(); bad[2].after[1] = std::numeric_limits<float>::infinity();
    Reject([&] { sb::Wall({0, 0, 0}, {}, 4).Step(bad, kNone); });
}

// One breakable wall (0x104) at the origin with no parameter block.
Bytes Layout() {
    Bytes b(0x18000 + 2 * 0x24);
    Put(&b[24], 1); Put(&b[32], 1); b[40] = 0x01; b[41] = 0x04; b[43] = 20;
    return b;
}
struct Stage {
    std::shared_ptr<task_tests::TestServices> services = std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, bool enable = true) : tasks(tr::RuntimeConfig{4096, 128, 100000, services}) {
        const auto path = std::filesystem::temp_directory_path() / ("heroes-breakable-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
        { std::ofstream out(path, std::ios::binary); out.write(reinterpret_cast<const char*>(b.data()), b.size()); }
        sr::Config config; config.enable_breakable = enable;
        auto loaded = sr::StageSetRuntime::LoadStageFiles({path}, {}, config); std::filesystem::remove(path);
        Okay(loaded, "Load breakable wall layout"); set = std::move(loaded.runtime);
        Okay(tasks.Initialize(), "Initialize tasks"); Okay(set->StartGenerator(tasks), "Start generator"); Tick(); Tick();
    }
    void Tick(std::optional<Motions> motions = std::nullopt, Attack attacking = kNone) {
        if (motions) Okay(set->SetBreakableMotions(*motions, attacking), "Publish breakable motions");
        Okay(tasks.Run(tr::Pass::Exec), "Run tasks");
        const auto a = set->ObserveGenerator(); Okay(a, "Observe generator"); Okay(a.value.status, "Generator status");
    }
    sr::BreakableFrame Frame() { auto f = set->ObserveBreakables(); Okay(f, "Observe breakable walls"); return std::move(f.value); }
    void Close() {
        Okay(tasks.Shutdown(), "Shutdown"); const auto s = set->Snapshot(); Okay(s, "Shutdown snapshot");
        Check(!s.value.live_tasks && !s.value.reserved_slots && s.value.fault == sr::Error::None, "No remaining lease or fault");
        Check(Frame().live.empty() && services->Outstanding() == 0 && services->allocations == services->frees,
              "Balanced native task ownership");
    }
};

void Runtime() {
    Stage s(Layout());
    s.Tick(Still());
    auto frame = s.Frame();
    Check(frame.live.size() == 1 && frame.live[0].phase == sb::Phase::Standing && frame.total_breaks == 0,
          "Created wall stands");
    Check(s.set->Inspect(0).value.live_factory == sr::StageFactory::Breakable, "Object 0x104 maps to the breakable factory");
    s.Tick(Only(1, {0, 0, 40}, {0, 0, 0}), kNone);
    Check(s.Frame().breaks.empty(), "No attack, no break");
    s.Tick(Only(1, {0, 0, 40}, {0, 0, 0}), Attack{false, true, false});
    frame = s.Frame();
    Check(frame.breaks.size() == 1 && frame.breaks[0].slot == 0 && frame.breaks[0].member == 1 &&
          frame.total_breaks == 1 && frame.score == 20 && frame.live[0].phase == sb::Phase::Broken,
          "Attacking member breaks the wall and scores 20");
    for (int i = 0; i < 81; ++i) s.Tick();
    frame = s.Frame();
    Check(frame.live.size() == 1 && frame.total_ended == 0 && frame.breaks.empty(), "The broken wall waits for its timer");
    s.Tick();
    for (int i = 0; i < 5; ++i) s.Tick(Only(0, {0, 0, 0}, {0, 0, 0}), kAll);
    frame = s.Frame();
    Check(frame.live.empty() && frame.total_ended == 1 && frame.total_breaks == 1 && frame.score == 20,
          "The placement ends and does not return");
    Motions invalid = Still(); invalid[0].before[0] = std::numeric_limits<float>::quiet_NaN();
    Check(s.set->SetBreakableMotions(invalid, kNone).error == sr::Error::InvalidRangeInputs, "Invalid motion rejected");
    s.Close();

    Stage off(Layout(), false);
    Check(off.set->SetBreakableMotions(Still(), kNone).error == sr::Error::InvalidConfig, "Disabled walls reject motions");
    off.Tick();
    const auto requests = off.set->LastGeneratorFrame().value.requests;
    Check(off.Frame().live.empty() && requests.size() == 1 && requests[0].factory == sr::StageFactory::Unsupported,
          "Disabled wall placement stays unsupported");
    off.Close();
}
} // namespace

int main() {
    try {
        Helper();
        Model();
        Runtime();
        std::cout << "stage_breakable_tests: " << checks << " checks passed (synthetic)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "stage_breakable_tests failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
