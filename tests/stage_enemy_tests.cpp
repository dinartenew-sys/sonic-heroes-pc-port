#include "port/stage_enemy.hpp"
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

// Synthetic enemy checks: settings clamps, source scores, the host hit sphere (attack defeats, plain touch counts)
// and the SET task path for pawns and searchers. Not retail parity.
namespace {
namespace se = port::stage_enemy;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
using Motions = std::array<se::Motion, 3>;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
template<class T> void Okay(const T& t, const char* why) { Check(static_cast<bool>(t), why); }
void Put(std::uint8_t* p, std::uint32_t v) { for (unsigned i = 0; i < 4; ++i) p[i] = static_cast<std::uint8_t>(v >> (24 - 8 * i)); }
std::array<std::uint8_t, 32> Bytes4(int a, int b, int c, int d) {
    std::array<std::uint8_t, 32> p{};
    p[0] = std::uint8_t(a); p[1] = std::uint8_t(b); p[2] = std::uint8_t(c); p[3] = std::uint8_t(d);
    return p;
}
se::Motion Move(se::Point a, se::Point b) { se::Motion m; m.before = a; m.after = b; return m; }
const se::Motion kAway = Move({500, 0, 500}, {500, 0, 500});

void Model() {
    auto p = se::DecodePawn(Bytes4(1, 3, 2, 1));
    Check(p.kind == se::Kind::Pawn && p.move == 1 && p.type == 3 && p.weapon == 2 && p.shield == 1, "Pawn settings bytes");
    p = se::DecodePawn(Bytes4(9, 0xFF, 7, 4));
    Check(p.move == 6 && p.type == 0 && p.weapon == 6 && p.shield == 3, "Pawn clamps: move 0..6, kind 0..7, weapon 0..6, shield 0..3");
    auto s = se::DecodeSearcher(Bytes4(5, 1, 9, 6));
    Check(s.kind == se::Kind::Searcher && s.type == 1 && s.move == 3 && s.weapon == 6, "Searcher quality, move and weapon");
    Check(se::Score(se::DecodePawn(Bytes4(0, 0, 0, 0))) == 200 && se::Score(se::DecodePawn(Bytes4(0, 2, 0, 0))) == 400 &&
          se::Score(se::DecodePawn(Bytes4(0, 3, 0, 0))) == 400 && se::Score(se::DecodePawn(Bytes4(0, 7, 0, 0))) == 200,
          "Pawn score: 400 for kinds 2 and 3, else 200");
    Check(se::Score(s) == 200 && se::Score(se::DecodeSearcher(Bytes4(0, 0, 0, 2))) == 100,
          "Searcher score: 200 for the searchlight, else 100");
    try { se::Enemy({std::numeric_limits<float>::quiet_NaN(), 0, 0}, {}, 4); Check(false, "NaN accepted"); }
    catch (const std::invalid_argument&) { ++checks; }

    // Hit sphere radius 8 centred 8 up; member sphere radius 4 centred 4 above the feet: reach 12.
    se::Enemy e({0, 0, 0}, se::DecodePawn(Bytes4(0, 0, 1, 0)), 4);
    Check(e.Centre() == se::Point{0, 8, 0}, "Hit sphere centred 8 above the placement");
    auto c = e.Step({Move({20, 4, 0}, {13, 4, 0}), kAway, kAway}, {true, false, false});
    Check(!c.defeated_by && !c.touched[0] && !e.Defeated(), "Out of reach: nothing");
    c = e.Step({Move({20, 4, 0}, {11, 4, 0}), Move({0, 4, -20}, {0, 4, -11}), kAway}, {false, false, false});
    Check(!c.defeated_by && c.touched[0] && c.touched[1] && !c.touched[2] && !e.Defeated(),
          "A touch without an attack is only counted");
    c = e.Step({Move({13, 4, 0}, {0, 4, 0}), Move({-30, 4, 0}, {0, 4, 0}), kAway}, {true, true, false});
    Check(c.defeated_by == 0u && !c.touched[0] && c.touched[1] && e.Defeated(), "Earliest attacking contact defeats");
    c = e.Step({Move({0, 4, 0}, {0, 4, 0}), kAway, kAway}, {true, false, false});
    Check(!c.defeated_by && !c.touched[0], "A defeated enemy reacts to nothing");
    se::Enemy tie({0, 0, 0}, {}, 4);
    c = tie.Step({kAway, Move({20, 4, 0}, {0, 4, 0}), Move({-20, 4, 0}, {0, 4, 0})}, {false, true, true});
    Check(c.defeated_by == 1u, "Ties go to the lower role");
    auto k = se::Knockback({0, 8, 0}, {3, 0, 4});
    Check(std::abs(k.velocity[0] - 1.2f) < 1e-5f && k.velocity[1] == se::kKnockLift &&
          std::abs(k.velocity[2] - 1.6f) < 1e-5f && k.no_control_ticks == se::kKnockNoControl,
          "Knock-back points away from the hit centre with a lift");
    k = se::Knockback({0, 8, 0}, {0, 0, 0});
    Check(k.velocity == se::Point{0, se::kKnockLift, -se::kKnockSpeed}, "On the axis the knock-back goes back along -z");
}

// One enemy at the origin in misc record 1.
Bytes Layout(std::uint16_t id, const std::array<std::uint8_t, 32>& payload) {
    Bytes b(0x18000 + 2 * 0x24);
    Put(&b[24], 1); Put(&b[32], 1); b[40] = std::uint8_t(id >> 8); b[41] = std::uint8_t(id); b[43] = 20; Put(&b[0x2C], 1);
    std::memcpy(&b[0x18000 + 0x24 + 4], payload.data(), payload.size());
    return b;
}
struct Stage {
    std::shared_ptr<task_tests::TestServices> services = std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, bool enable = true) : tasks(tr::RuntimeConfig{4096, 128, 100000, services}) {
        const auto path = std::filesystem::temp_directory_path() / ("heroes-enemy-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
        { std::ofstream out(path, std::ios::binary); out.write(reinterpret_cast<const char*>(b.data()), b.size()); }
        sr::Config config; config.enable_enemy = enable;
        auto loaded = sr::StageSetRuntime::LoadStageFiles({path}, {}, config); std::filesystem::remove(path);
        Okay(loaded, "Load enemy layout"); set = std::move(loaded.runtime);
        Okay(tasks.Initialize(), "Initialize tasks"); Okay(set->StartGenerator(tasks), "Start generator"); Tick(); Tick();
    }
    void Tick() {
        Okay(tasks.Run(tr::Pass::Exec), "Run tasks");
        const auto a = set->ObserveGenerator(); Okay(a, "Observe generator"); Okay(a.value.status, "Generator status");
    }
    sr::EnemyFrame Frame() { auto f = set->ObserveEnemies(); Okay(f, "Observe enemies"); return std::move(f.value); }
    void Close() {
        Okay(tasks.Shutdown(), "Shutdown"); const auto s = set->Snapshot(); Okay(s, "Shutdown snapshot");
        Check(!s.value.live_tasks && !s.value.reserved_slots && s.value.fault == sr::Error::None, "No remaining lease or fault");
        Check(Frame().live.empty() && services->Outstanding() == 0 && services->allocations == services->frees,
              "Balanced native task ownership");
    }
};

void Runtime() {
    Stage s(Layout(se::kPawnId, Bytes4(0, 2, 1, 0)));
    s.Tick();
    auto frame = s.Frame();
    Check(frame.live.size() == 1 && frame.live[0].parameters.kind == se::Kind::Pawn && frame.live[0].parameters.type == 2 &&
          frame.live[0].parameters.weapon == 1, "Created pawn keeps its settings");
    Check(s.set->Inspect(0).value.live_factory == sr::StageFactory::Enemy, "Object 0x1510 maps to the enemy factory");
    // A plain touch is counted once per member and frame.
    Okay(s.set->SetEnemyMotions({Move({20, 0, 0}, {10, 0, 0}), kAway, kAway}, {false, false, false}), "Publish touch");
    s.Tick();
    frame = s.Frame();
    Check(frame.live.size() == 1 && frame.touched[0] && frame.touch_frames == 1 && frame.defeats.empty(), "Touch counted");
    Check(frame.touched_centre[0] == se::Point{0, 8, 0} && !frame.touched_centre[1], "The touched hit centre is reported");
    s.Tick();
    Check(!s.Frame().touched[0], "Touches are per frame");
    // The attacking leader defeats it: score 400 (kind 2), the placement ends.
    Okay(s.set->SetEnemyMotions({Move({20, 0, 0}, {10, 0, 0}), kAway, kAway}, {true, false, false}), "Publish attack");
    s.Tick();
    frame = s.Frame();
    Check(frame.defeats.size() == 1 && frame.defeats[0].member == 0 && frame.defeats[0].score == 400 &&
          frame.defeats[0].kind == se::Kind::Pawn && frame.total_defeats == 1 && frame.score == 400,
          "Attacking leader defeats the pawn");
    for (int i = 0; i < 4; ++i) s.Tick();
    frame = s.Frame();
    Check(frame.live.empty() && frame.total_defeats == 1, "Defeated enemy does not return");
    s.Close();

    Stage f(Layout(se::kSearcherId, Bytes4(0, 1, 0, 6)));
    f.Tick();
    Check(f.Frame().live.size() == 1 && f.Frame().live[0].parameters.kind == se::Kind::Searcher,
          "Object 0x1500 creates a searcher");
    Okay(f.set->SetEnemyMotions({kAway, kAway, Move({0, 30, 0}, {0, 2, 0})}, {false, false, true}), "Publish attack");
    f.Tick();
    Check(f.Frame().score == 200 && f.Frame().defeats.at(0).member == 2, "Searchlight searcher scores 200");
    f.Close();

    Stage off(Layout(se::kPawnId, Bytes4(0, 0, 0, 0)), false);
    off.Tick();
    const auto requests = off.set->LastGeneratorFrame().value.requests;
    Check(off.Frame().live.empty() && requests.size() == 1 && requests[0].factory == sr::StageFactory::Unsupported,
          "Disabled enemy placement stays unsupported");
    off.Close();
}
} // namespace

int main() {
    try {
        Model();
        Runtime();
        std::cout << "stage_enemy_tests: " << checks << " checks passed (synthetic)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "stage_enemy_tests failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
