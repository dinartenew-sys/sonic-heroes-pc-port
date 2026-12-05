#include "port/stage_form_gate.hpp"
#include "port/set_runtime.hpp"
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

// Synthetic form gate checks: parameter decode, the kind-to-role map, the swept trigger box in the gate frame,
// re-arming, the SET task path and the team's leader change. Not retail parity.
namespace {
namespace sf = port::stage_form_gate;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
template<class T> void Okay(const T& t, const char* why) { Check(static_cast<bool>(t), why); }
template<class F> void Reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid form gate data accepted");
}
void Put(std::uint8_t* p, std::uint32_t v) { for (unsigned i = 0; i < 4; ++i) p[i] = static_cast<std::uint8_t>(v >> (24 - 8 * i)); }
void PutFloat(std::uint8_t* p, float f) { std::uint32_t bits; std::memcpy(&bits, &f, 4); Put(p, bits); }
std::array<std::uint8_t, 32> Payload(std::uint8_t kind, float width, float height) {
    std::array<std::uint8_t, 32> p{};
    p[0] = kind; PutFloat(p.data() + 4, width); PutFloat(p.data() + 8, height);
    return p;
}
sf::Motion Move(sf::Point from, sf::Point to) { return {from, to}; }

void Model() {
    const auto p = sf::Decode(Payload(1, 40, 5));
    Check(p.kind == sf::Kind::Fly && p.width == 20 && p.height == 5, "Kind, halved width and height");
    Check(sf::FormationRole(sf::Kind::Speed) == 0 && sf::FormationRole(sf::Kind::Fly) == 2 &&
          sf::FormationRole(sf::Kind::Power) == 1, "Kind 0 -> speed, 1 -> fly, 2 -> power");
    Reject([] { sf::Decode(Payload(3, 40, 0)); });
    Reject([] { sf::Decode(Payload(0, std::numeric_limits<float>::quiet_NaN(), 0)); });
    Reject([] { sf::Decode(Payload(0, -40, 0)); });
    Reject([] { sf::Decode(Payload(0, 40, 2000)); });
    Reject([] { sf::Gate({std::numeric_limits<float>::infinity(), 0, 0}, {}, {}, 4); });
    Reject([] { sf::Gate({0, 0, 0}, {}, {}, -1); });

    // Unrotated gate at the origin, half width 40: the body centre (feet + 4) is tested against the box centred
    // at (0, 14, 10) grown by 4, so the feet trigger in x +/-44, y -8..28, z 2..18.
    sf::Gate g({0, 0, 0}, {}, p, 4);
    Check(g.HalfWidth() == 40, "Half width is 20 plus the halved width");
    Check(!g.Step(Move({45, 0, 40}, {45, 0, -40})), "Passing beside the gate misses");
    Check(!g.Step(Move({0, 30, 40}, {0, 30, -40})), "Passing above the trigger misses");
    Check(!g.Step(Move({0, 0, 60}, {0, 0, 20})), "Stopping short misses");
    auto role = g.Step(Move({0, 0, 20}, {0, 0, 10}));
    Check(role && *role == 2 && g.Passed() && g.Passes() == 1, "Leader entering the trigger requests the fly formation");
    Check(!g.Step(Move({0, 0, 10}, {0, 0, 9})) && g.Passed(), "A passed gate waits while the leader stays inside");
    Check(!g.Step(Move({0, 0, 9}, {0, 0, -10})) && !g.Passed(), "Leaving re-arms the gate");
    role = g.Step(Move({43, 0, -10}, {43, 0, 30}));
    Check(role && !g.Passed() && g.Passes() == 2, "Crossing the whole trigger in one frame passes and re-arms");
    Reject([&] { g.Step(Move({0, std::numeric_limits<float>::quiet_NaN(), 0}, {0, 0, 0})); });

    // A quarter-turn yaw turns the thin trigger axis toward world x.
    sf::Gate turned({0, 0, 0}, {0, 0x4000, 0}, sf::Decode(Payload(2, 0, 0)), 4);
    Check(!turned.Step(Move({0, 0, 40}, {0, 0, -40})), "Turned gate: travel along z stays off the thin trigger");
    role = turned.Step(Move({-40, 0, 0}, {40, 0, 0}));
    Check(role && *role == 1, "Turned gate: travel along x passes and requests power");
}

void TeamLeader() {
    port::stage_team::Team t({0, 0, 0, 0, 0, 0, 0});
    Check(!t.SetLeader(0) && t.Snapshot().switches == 0, "Setting the current leader changes nothing");
    Check(t.SetLeader(2), "A new leader is set");
    const auto& s = t.Snapshot();
    Check(s.leader == 2 && s.switches == 1 && s.last_switch == 2 && s.switch_transition != 0,
          "Leader, switch count, form and transition");
    Reject([&] { t.SetLeader(3); });
}

// One form gate (0x26) at the origin: fly kind, width 40, in misc record 1.
Bytes Layout() {
    Bytes b(0x18000 + 2 * 0x24);
    Put(&b[24], 1); Put(&b[32], 1); b[41] = 0x26; b[43] = 20; Put(&b[0x2C], 1);
    const auto payload = Payload(1, 40, 0);
    std::memcpy(&b[0x18000 + 0x24 + 4], payload.data(), payload.size());
    return b;
}
struct Stage {
    std::shared_ptr<task_tests::TestServices> services = std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, bool enable = true) : tasks(tr::RuntimeConfig{4096, 128, 100000, services}) {
        const auto path = std::filesystem::temp_directory_path() / ("heroes-formgate-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
        { std::ofstream out(path, std::ios::binary); out.write(reinterpret_cast<const char*>(b.data()), b.size()); }
        sr::Config config; config.enable_form_gate = enable;
        auto loaded = sr::StageSetRuntime::LoadStageFiles({path}, {}, config); std::filesystem::remove(path);
        Okay(loaded, "Load form gate layout"); set = std::move(loaded.runtime);
        Okay(tasks.Initialize(), "Initialize tasks"); Okay(set->StartGenerator(tasks), "Start generator"); Tick(); Tick();
    }
    void Tick(std::optional<sf::Motion> leader = std::nullopt, std::uint8_t role = 0) {
        if (leader) Okay(set->SetFormGateLeader(*leader, role), "Publish form gate leader");
        Okay(tasks.Run(tr::Pass::Exec), "Run tasks");
        const auto a = set->ObserveGenerator(); Okay(a, "Observe generator"); Okay(a.value.status, "Generator status");
    }
    sr::FormGateFrame Frame() { auto f = set->ObserveFormGates(); Okay(f, "Observe form gates"); return std::move(f.value); }
    void Close() {
        Okay(tasks.Shutdown(), "Shutdown"); const auto s = set->Snapshot(); Okay(s, "Shutdown snapshot");
        Check(!s.value.live_tasks && !s.value.reserved_slots && s.value.fault == sr::Error::None, "No remaining lease or fault");
        Check(Frame().live.empty() && services->Outstanding() == 0 && services->allocations == services->frees,
              "Balanced native task ownership");
    }
};

void Runtime() {
    Stage s(Layout());
    s.Tick(Move({0, 0, 60}, {0, 0, 60}));
    auto frame = s.Frame();
    Check(frame.live.size() == 1 && frame.total_passes == 0 && frame.live[0].parameters.kind == sf::Kind::Fly &&
          !frame.live[0].passed && !frame.request, "Created gate waits");
    Check(s.set->Inspect(0).value.live_factory == sr::StageFactory::FormGate, "Object 0x26 maps to the form gate factory");
    s.Tick(Move({0, 0, 20}, {0, 0, 10}), 1);
    frame = s.Frame();
    Check(frame.request == std::optional<unsigned>(2u) && frame.passes.size() == 1 && frame.passes[0].slot == 0 &&
          frame.passes[0].leader == 1 && frame.passes[0].role == 2 && frame.total_passes == 1 && frame.live[0].passed,
          "Leader entering requests the fly formation");
    s.Tick(Move({0, 0, 10}, {0, 0, 10}), 2);
    frame = s.Frame();
    Check(!frame.request && frame.passes.empty() && frame.live[0].passed, "No repeat while the leader stays inside");
    s.Tick(Move({0, 0, 10}, {0, 0, -20}), 2);
    s.Tick(Move({0, 0, -20}, {0, 0, 10}), 2);
    frame = s.Frame();
    Check(frame.request == std::optional<unsigned>(2u) && frame.total_passes == 2 && frame.live.size() == 1,
          "The gate stays and re-arms");
    s.Tick();
    Check(!s.Frame().request, "No leader motion, no request");
    Check(s.set->SetFormGateLeader(Move({0, 0, 0}, {0, 0, 0}), 3).error == sr::Error::InvalidRangeInputs,
          "Invalid leader rejected");
    Check(s.set->SetFormGateLeader(Move({0, std::numeric_limits<float>::infinity(), 0}, {0, 0, 0}), 0).error ==
          sr::Error::InvalidRangeInputs, "Invalid motion rejected before dispatch");
    s.Close();

    Stage off(Layout(), false);
    Check(off.set->SetFormGateLeader(Move({0, 0, 0}, {0, 0, 0}), 0).error == sr::Error::InvalidConfig,
          "Disabled form gates reject the leader");
    off.Tick();
    const auto requests = off.set->LastGeneratorFrame().value.requests;
    Check(off.Frame().live.empty() && requests.size() == 1 && requests[0].factory == sr::StageFactory::Unsupported,
          "Disabled form gate placement stays unsupported");
    off.Close();
}
} // namespace

int main() {
    try {
        Model();
        TeamLeader();
        Runtime();
        std::cout << "stage_form_gate_tests: " << checks << " checks passed (synthetic)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "stage_form_gate_tests failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
