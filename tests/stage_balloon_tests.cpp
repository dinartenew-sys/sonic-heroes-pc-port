#include "port/stage_balloon.hpp"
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

// Synthetic item balloon checks: parameter decode, item table, swept sphere contact, burst and the SET task path
// (ring credit, bounces, placement end). Not retail parity.
namespace {
namespace sb = port::stage_balloon;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
using Motions = std::array<sb::Motion, 3>;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
template<class T> void Okay(const T& t, const char* why) { Check(static_cast<bool>(t), why); }
template<class F> void Reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid item balloon data accepted");
}
constexpr sb::Point kFar{9000, 9000, 9000};
Motions Still() { return {sb::Motion{kFar, kFar}, sb::Motion{kFar, kFar}, sb::Motion{kFar, kFar}}; }
Motions Only(unsigned role, sb::Point from, sb::Point to) { auto m = Still(); m[role] = {from, to}; return m; }
void Put(std::uint8_t* p, std::uint32_t v) { for (unsigned i = 0; i < 4; ++i) p[i] = static_cast<std::uint8_t>(v >> (24 - 8 * i)); }
std::array<std::uint8_t, 32> Payload(std::uint8_t item, float offset) {
    std::array<std::uint8_t, 32> p{};
    p[0] = item;
    std::uint32_t bits; std::memcpy(&bits, &offset, 4); Put(p.data() + 4, bits);
    return p;
}

void Model() {
    const auto p = sb::Decode(Payload(2, 1));
    Check(p.index == 2 && p.item == sb::Item::Ring10 && p.size == 2, "Item byte and size 1 + offset");
    Check(sb::Decode(Payload(0, 0)).item == sb::Item::None, "Index 0 gives no item");
    Check(sb::Decode(Payload(12, 0)).item == sb::Item::TeamFlag8, "Index 12 is the last item");
    Reject([] { sb::Decode(Payload(13, 0)); });
    Reject([] { sb::Decode(Payload(1, std::numeric_limits<float>::quiet_NaN())); });
    Reject([] { sb::Decode(Payload(1, -1)); });
    Reject([] { sb::Decode(Payload(1, 20)); });
    Check(sb::RingAmount(sb::Item::Ring1) == 1 && sb::RingAmount(sb::Item::Ring5) == 5 &&
          sb::RingAmount(sb::Item::Ring10) == 10 && sb::RingAmount(sb::Item::Ring20) == 20 &&
          sb::RingAmount(sb::Item::Barrier) == 0 && sb::RingAmount(sb::Item::None) == 0, "Ring amounts per item");
    const auto bounce = sb::Balloon::Bounce();
    Check(bounce.velocity == sb::Point{0, 2, 0} && bounce.no_control_ticks == 0, "Bounce is straight up at speed 2");
    Reject([] { sb::Balloon({std::numeric_limits<float>::infinity(), 0, 0}, {}, 4); });
    Reject([] { sb::Balloon({0, 0, 0}, {}, -1); });

    sb::Balloon b({0, 0, 0}, p, 4);
    Check(b.Radius() == 24, "Radius is 12 times the size");
    // Body centre 4 above the feet: contact when the centres are within 24 + 4.
    Check(!b.Step(Only(0, {0, -33, 0}, {0, -32.01f, 0})), "Body sphere just outside the balloon");
    Check(!b.Step(Only(0, {100, 0, 0}, {60, 0, 0})) && !b.IsBurst(), "A motion that stops short does not touch");
    auto m = Only(2, {50, 0, 0}, {20, 0, 0});
    m[1] = {{0, 0, 60}, {0, 0, 0}};
    const auto burst = b.Step(m);
    Check(burst && burst->member == 1 && burst->bounced == std::array<bool, 3>{false, true, true} &&
          burst->item == sb::Item::Ring10 && b.IsBurst(), "Earliest contact takes the item; every touching member bounces");
    Check(!b.Step(Only(0, {0, 0, 0}, {0, 0, 0})), "A burst balloon does nothing more");
    sb::Balloon tie({0, 0, 0}, p, 4);
    const auto both = tie.Step(Motions{sb::Motion{{0, 0, 0}, {0, 0, 0}}, sb::Motion{{0, 0, 0}, {0, 0, 0}}, sb::Motion{kFar, kFar}});
    Check(both && both->member == 0, "Ties go to the lower role");
    auto bad = Still(); bad[1].after[0] = std::numeric_limits<float>::quiet_NaN();
    Reject([&] { sb::Balloon({0, 0, 0}, p, 4).Step(bad); });
}

// One item balloon (0x19) at the origin: ten rings, size 2, in misc record 1.
Bytes Layout() {
    Bytes b(0x18000 + 2 * 0x24);
    Put(&b[24], 1); Put(&b[32], 1); b[41] = 0x19; b[43] = 20; Put(&b[0x2C], 1);
    const auto payload = Payload(2, 1);
    std::memcpy(&b[0x18000 + 0x24 + 4], payload.data(), payload.size());
    return b;
}
struct Stage {
    std::shared_ptr<task_tests::TestServices> services = std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, bool enable = true) : tasks(tr::RuntimeConfig{4096, 128, 100000, services}) {
        const auto path = std::filesystem::temp_directory_path() / ("heroes-balloon-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
        { std::ofstream out(path, std::ios::binary); out.write(reinterpret_cast<const char*>(b.data()), b.size()); }
        sr::Config config; config.enable_balloon = enable;
        auto loaded = sr::StageSetRuntime::LoadStageFiles({path}, {}, config); std::filesystem::remove(path);
        Okay(loaded, "Load item balloon layout"); set = std::move(loaded.runtime);
        Okay(tasks.Initialize(), "Initialize tasks"); Okay(set->StartGenerator(tasks), "Start generator"); Tick(); Tick();
    }
    void Tick(std::optional<Motions> motions = std::nullopt) {
        if (motions) Okay(set->SetBalloonMotions(*motions), "Publish balloon motions");
        Okay(tasks.Run(tr::Pass::Exec), "Run tasks");
        const auto a = set->ObserveGenerator(); Okay(a, "Observe generator"); Okay(a.value.status, "Generator status");
    }
    sr::BalloonFrame Frame() { auto f = set->ObserveBalloons(); Okay(f, "Observe balloons"); return std::move(f.value); }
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
    Check(frame.live.size() == 1 && frame.total_bursts == 0 && frame.live[0].parameters.item == sb::Item::Ring10 &&
          !frame.live[0].burst, "Created balloon waits");
    Check(s.set->Inspect(0).value.live_factory == sr::StageFactory::Balloon, "Object 0x19 maps to the balloon factory");
    auto touch = Only(1, {50, 0, 0}, {20, 0, 0});
    touch[0] = {{0, 0, 60}, {0, 0, 0}};
    s.Tick(touch);
    frame = s.Frame();
    Check(frame.bursts.size() == 1 && frame.bursts[0].slot == 0 && frame.bursts[0].member == 0 &&
          frame.bursts[0].item == sb::Item::Ring10 && frame.total_bursts == 1, "First touch bursts the balloon");
    Check(frame.bounces[0] == std::optional<sr::SlotId>(sr::SlotId{0}) && frame.bounces[1] == std::optional<sr::SlotId>(sr::SlotId{0}) &&
          !frame.bounces[2], "Both touching members bounce");
    Check(frame.item_rings == 10 && frame.items[2] == 1, "Ten-ring item recorded");
    const auto rings = s.set->ObserveRings();
    Okay(rings, "Observe rings");
    Check(rings.value.counter.rings == 10, "Ring item adds to the team ring count");
    for (int i = 0; i < 5; ++i) s.Tick(Only(0, {0, 0, 0}, {0, 0, 0}));
    frame = s.Frame();
    Check(frame.bursts.empty() && !frame.bounces[0] && frame.total_bursts == 1 && frame.live.empty(),
          "The burst placement ends and does not return");
    Motions invalid = Still(); invalid[2].before[1] = std::numeric_limits<float>::infinity();
    Check(s.set->SetBalloonMotions(invalid).error == sr::Error::InvalidRangeInputs, "Invalid motion rejected before dispatch");
    s.Close();

    Stage off(Layout(), false);
    Check(off.set->SetBalloonMotions(Still()).error == sr::Error::InvalidConfig, "Disabled balloons reject motions");
    off.Tick();
    const auto requests = off.set->LastGeneratorFrame().value.requests;
    Check(off.Frame().live.empty() && requests.size() == 1 && requests[0].factory == sr::StageFactory::Unsupported,
          "Disabled balloon placement stays unsupported");
    off.Close();
}
} // namespace

int main() {
    try {
        Model();
        Runtime();
        std::cout << "stage_balloon_tests: " << checks << " checks passed (synthetic)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "stage_balloon_tests failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
