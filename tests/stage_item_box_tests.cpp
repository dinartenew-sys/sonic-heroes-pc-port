#include "port/stage_item_box.hpp"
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

// Synthetic item box checks: parameter decode, swept sphere contact (radius 8, centre 9 above the placement),
// opening and the SET task path (ring credit, recorded items, placement end). Not retail parity.
namespace {
namespace sb = port::stage_item_box;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
using Motions = std::array<sb::Motion, 3>;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
template<class T> void Okay(const T& t, const char* why) { Check(static_cast<bool>(t), why); }
template<class F> void Reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid item box data accepted");
}
constexpr sb::Point kFar{9000, 9000, 9000};
Motions Still() { return {sb::Motion{kFar, kFar}, sb::Motion{kFar, kFar}, sb::Motion{kFar, kFar}}; }
Motions Only(unsigned role, sb::Point from, sb::Point to) { auto m = Still(); m[role] = {from, to}; return m; }
void Put(std::uint8_t* p, std::uint32_t v) { for (unsigned i = 0; i < 4; ++i) p[i] = static_cast<std::uint8_t>(v >> (24 - 8 * i)); }
std::array<std::uint8_t, 32> Payload(std::uint8_t item, std::uint8_t flag) {
    std::array<std::uint8_t, 32> p{};
    p[0] = item; p[1] = flag;
    return p;
}

void Model() {
    const auto p = sb::Decode(Payload(1, 0));
    Check(p.index == 1 && p.item == sb::Item::Ring5 && p.solid, "Item byte; flag 0 is solid");
    Check(!sb::Decode(Payload(5, 1)).solid && sb::Decode(Payload(5, 1)).item == sb::Item::Challenge, "Flag 1 is not solid");
    Check(sb::Decode(Payload(0, 0)).item == sb::Item::None, "Index 0 gives no item");
    Check(sb::Decode(Payload(12, 0)).item == sb::Item::TeamFlag8, "Index 12 is the last item");
    Check(sb::Decode(Payload(13, 0)).index == 12 && sb::Decode(Payload(0x7f, 0)).item == sb::Item::TeamFlag8,
          "Indexes above 12 clamp to 12 as the editor does");
    Check(sb::Decode(Payload(0xff, 0)).index == 0 && sb::Decode(Payload(0x80, 0)).item == sb::Item::None,
          "Negative indexes clamp to 0");
    Reject([] { sb::Box({std::numeric_limits<float>::infinity(), 0, 0}, {}, 4); });
    Reject([] { sb::Box({0, 0, 0}, {}, -1); });
    Reject([] { sb::Box({0, 0, 0}, {13, sb::Item::None, true}, 4); });
    Reject([] { sb::Box({0, 0, 0}, {2, sb::Item::Ring5, true}, 4); });

    sb::Box b({0, 0, 0}, sb::Decode(Payload(2, 0)), 4);
    Check(b.Centre() == sb::Point{0, 9, 0}, "Sphere centre 9 above the placement");
    // Body centre 4 above the feet: contact when the centres are within 8 + 4.
    Check(!b.Step(Only(0, {0, -7.02f, 0}, {0, -7.01f, 0})), "Body sphere just below the box");
    Check(!b.Step(Only(0, {100, 5, 0}, {13, 5, 0})) && !b.IsOpen(), "A motion that stops short does not touch");
    auto m = Only(2, {50, 5, 0}, {20, 5, 0});
    m[1] = {{0, 5, 40}, {0, 5, 0}};
    const auto open = b.Step(m);
    Check(open && open->member == 1 && open->item == sb::Item::Ring10 && b.IsOpen(), "Earliest contact opens the box");
    Check(!b.Step(Only(0, {0, 5, 0}, {0, 5, 0})), "An open box does nothing more");
    sb::Box low({0, 0, 0}, p, 4);
    Check(low.Step(Only(2, {0, -7, 0}, {0, -7, 0})).has_value(), "Feet 7 below: body sphere touches from beneath");
    sb::Box tie({0, 0, 0}, p, 4);
    const auto both = tie.Step(Motions{sb::Motion{{0, 5, 0}, {0, 5, 0}}, sb::Motion{{0, 5, 0}, {0, 5, 0}}, sb::Motion{kFar, kFar}});
    Check(both && both->member == 0, "Ties go to the lower role");
    auto bad = Still(); bad[1].after[0] = std::numeric_limits<float>::quiet_NaN();
    Reject([&] { sb::Box({0, 0, 0}, p, 4).Step(bad); });
}

// One item box (0x18) at the origin: five rings, flag 0, in misc record 1.
Bytes Layout(std::uint8_t item = 1) {
    Bytes b(0x18000 + 2 * 0x24);
    Put(&b[24], 1); Put(&b[32], 1); b[41] = 0x18; b[43] = 20; Put(&b[0x2C], 1);
    const auto payload = Payload(item, 0);
    std::memcpy(&b[0x18000 + 0x24 + 4], payload.data(), payload.size());
    return b;
}
struct Stage {
    std::shared_ptr<task_tests::TestServices> services = std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, bool enable = true) : tasks(tr::RuntimeConfig{4096, 128, 100000, services}) {
        const auto path = std::filesystem::temp_directory_path() / ("heroes-itembox-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
        { std::ofstream out(path, std::ios::binary); out.write(reinterpret_cast<const char*>(b.data()), b.size()); }
        sr::Config config; config.enable_item_box = enable;
        auto loaded = sr::StageSetRuntime::LoadStageFiles({path}, {}, config); std::filesystem::remove(path);
        Okay(loaded, "Load item box layout"); set = std::move(loaded.runtime);
        Okay(tasks.Initialize(), "Initialize tasks"); Okay(set->StartGenerator(tasks), "Start generator"); Tick(); Tick();
    }
    void Tick(std::optional<Motions> motions = std::nullopt) {
        if (motions) Okay(set->SetItemBoxMotions(*motions), "Publish item box motions");
        Okay(tasks.Run(tr::Pass::Exec), "Run tasks");
        const auto a = set->ObserveGenerator(); Okay(a, "Observe generator"); Okay(a.value.status, "Generator status");
    }
    sr::ItemBoxFrame Frame() { auto f = set->ObserveItemBoxes(); Okay(f, "Observe item boxes"); return std::move(f.value); }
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
    Check(frame.live.size() == 1 && frame.total_opened == 0 && frame.live[0].parameters.item == sb::Item::Ring5 &&
          frame.live[0].parameters.solid && !frame.live[0].open, "Created box waits");
    Check(s.set->Inspect(0).value.live_factory == sr::StageFactory::ItemBox, "Object 0x18 maps to the item box factory");
    auto touch = Only(1, {50, 5, 0}, {20, 5, 0});
    touch[0] = {{0, 5, 40}, {0, 5, 0}};
    s.Tick(touch);
    frame = s.Frame();
    Check(frame.opened.size() == 1 && frame.opened[0].slot == 0 && frame.opened[0].member == 0 &&
          frame.opened[0].item == sb::Item::Ring5 && frame.total_opened == 1, "First touch opens the box");
    Check(frame.item_rings == 5 && frame.items[1] == 1, "Five-ring item recorded");
    const auto rings = s.set->ObserveRings();
    Okay(rings, "Observe rings");
    Check(rings.value.counter.rings == 5, "Ring item adds to the team ring count");
    for (int i = 0; i < 5; ++i) s.Tick(Only(0, {0, 5, 0}, {0, 5, 0}));
    frame = s.Frame();
    Check(frame.opened.empty() && frame.total_opened == 1 && frame.live.empty(),
          "The opened placement ends and does not return");
    Motions invalid = Still(); invalid[2].before[1] = std::numeric_limits<float>::infinity();
    Check(s.set->SetItemBoxMotions(invalid).error == sr::Error::InvalidRangeInputs, "Invalid motion rejected before dispatch");
    s.Close();

    Stage life(Layout(5));
    life.Tick(Only(2, {0, 5, 0}, {0, 5, 0}));
    frame = life.Frame();
    Check(frame.total_opened == 1 && frame.opened[0].member == 2 && frame.item_rings == 0 && frame.items[5] == 1,
          "A non-ring item is recorded only");
    Check(life.set->ObserveRings().value.counter.rings == 0, "A non-ring item leaves the ring count");
    life.Close();

    Stage off(Layout(), false);
    Check(off.set->SetItemBoxMotions(Still()).error == sr::Error::InvalidConfig, "Disabled item boxes reject motions");
    off.Tick();
    const auto requests = off.set->LastGeneratorFrame().value.requests;
    Check(off.Frame().live.empty() && requests.size() == 1 && requests[0].factory == sr::StageFactory::Unsupported,
          "Disabled item box placement stays unsupported");
    off.Close();
}
} // namespace

int main() {
    try {
        Model();
        Runtime();
        std::cout << "stage_item_box_tests: " << checks << " checks passed (synthetic)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "stage_item_box_tests failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
