#include "port/stage_signal.hpp"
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

// Synthetic signal checks: kind decode, bob, reported capsule and the SET task path. Not retail parity.
namespace {
namespace ss = port::stage_signal;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
template<class T> void Okay(const T& t, const char* why) { Check(static_cast<bool>(t), why); }
bool Near(float a, float b, float e = 1e-5f) { return std::fabs(a - b) <= e; }
bool Near(const ss::Point& a, const ss::Point& b, float e = 1e-5f) {
    return Near(a[0], b[0], e) && Near(a[1], b[1], e) && Near(a[2], b[2], e);
}
void Put(std::uint8_t* p, std::uint32_t v) { for (unsigned i = 0; i < 4; ++i) p[i] = static_cast<std::uint8_t>(v >> (24 - 8 * i)); }

void Model() {
    std::array<std::uint8_t, 32> payload{};
    payload[0] = 2;
    Check(ss::Decode(payload).kind == 2, "Kind in byte 0");
    // counter << 8 as a 16-bit angle: 64 -> 0x4000 (sin 1), 128 -> 0x8000, 192 -> 0xC000, 256 wraps to 0.
    Check(ss::Bob(0) == 0 && ss::Bob(64) == 0.8f && ss::Bob(128) == 0 && ss::Bob(192) == -0.8f && ss::Bob(256) == 0,
          "Bob 0.8 sin(counter << 8): a 256-frame period");
    Check(Near(ss::Bob(32), 0.8f * std::sqrt(0.5f)), "Bob at an eighth turn");
    try { ss::Signal({std::numeric_limits<float>::quiet_NaN(), 0, 0}, {}, {}); Check(false, "NaN position accepted"); }
    catch (const std::invalid_argument&) { ++checks; }

    ss::Signal s({10, 20, 30}, {0, 0, 0}, {1});
    Check(s.Position() == ss::Point{10, 20, 30} && s.Base() == s.Position(), "Starts at the placement");
    s.Step(64);
    Check(s.Position() == ss::Point{10, 20.8f, 30} && s.Base() == ss::Point{10, 20, 30}, "Bobs about the base height");
    auto c = s.Collision();
    Check(Near(c.centre, {10, 20.8f, 32}) && Near(c.axis, {-1, 0, 0}) && c.radius == 4 && c.half_length == 10,
          "Yaw 0: centre 2 along +z, level axis along -x");
    s.Step(256);
    Check(s.Position()[1] == 20, "Back at the base after a period");
    ss::Signal turned({0, 0, 0}, {0, 0x4000, 0}, {});
    c = turned.Collision();
    Check(Near(c.centre, {2, 0, 0}) && Near(c.axis, {0, 0, 1}), "Yaw 0x4000: centre along +x, axis along +z");
    ss::Signal back({0, 0, 0}, {0, 0x8000, 0}, {});
    c = back.Collision();
    Check(Near(c.centre, {0, 0, -2}) && Near(c.axis, {1, 0, 0}), "Yaw 0x8000: centre along -z, axis along +x");
}

// One signal (0x25) at (0, 5, 0), kind 1, in misc record 1.
Bytes Layout() {
    Bytes b(0x18000 + 2 * 0x24);
    float y = 5; std::uint32_t bits; std::memcpy(&bits, &y, 4); Put(&b[4], bits);
    Put(&b[24], 1); Put(&b[32], 1); b[41] = 0x25; b[43] = 20; Put(&b[0x2C], 1);
    b[0x18000 + 0x24 + 4] = 1;
    return b;
}
struct Stage {
    std::shared_ptr<task_tests::TestServices> services = std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, bool enable = true) : tasks(tr::RuntimeConfig{4096, 128, 100000, services}) {
        const auto path = std::filesystem::temp_directory_path() / ("heroes-signal-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
        { std::ofstream out(path, std::ios::binary); out.write(reinterpret_cast<const char*>(b.data()), b.size()); }
        sr::Config config; config.enable_signal = enable;
        auto loaded = sr::StageSetRuntime::LoadStageFiles({path}, {}, config); std::filesystem::remove(path);
        Okay(loaded, "Load signal layout"); set = std::move(loaded.runtime);
        Okay(tasks.Initialize(), "Initialize tasks"); Okay(set->StartGenerator(tasks), "Start generator"); Tick(); Tick();
    }
    void Tick() {
        Okay(tasks.Run(tr::Pass::Exec), "Run tasks");
        const auto a = set->ObserveGenerator(); Okay(a, "Observe generator"); Okay(a.value.status, "Generator status");
    }
    sr::SignalFrame Frame() { auto f = set->ObserveSignals(); Okay(f, "Observe signals"); return std::move(f.value); }
    void Close() {
        Okay(tasks.Shutdown(), "Shutdown"); const auto s = set->Snapshot(); Okay(s, "Shutdown snapshot");
        Check(!s.value.live_tasks && !s.value.reserved_slots && s.value.fault == sr::Error::None, "No remaining lease or fault");
        Check(Frame().live.empty() && services->Outstanding() == 0 && services->allocations == services->frees,
              "Balanced native task ownership");
    }
};

void Runtime() {
    Stage s(Layout());
    s.Tick();
    auto frame = s.Frame();
    Check(frame.live.size() == 1 && frame.live[0].parameters.kind == 1 && frame.live[0].base == ss::Point{0, 5, 0},
          "Created signal keeps kind and base");
    Check(s.set->Inspect(0).value.live_factory == sr::StageFactory::Signal, "Object 0x25 maps to the signal factory");
    const auto before = frame.steps;
    for (int i = 0; i < 10; ++i) s.Tick();
    frame = s.Frame();
    Check(frame.steps == before + 10 && frame.live.size() == 1, "Exec runs every frame and the signal stays");
    const auto number = s.set->LastGeneratorFrame().value.number;
    const auto& live = frame.live[0];
    Check(live.position[0] == 0 && live.position[2] == 0 && std::fabs(live.position[1] - 5) <= 0.8f + 1e-5f,
          "Bobbed position stays within 0.8 of the base");
    Check(Near(live.position[1], 5 + ss::Bob(number), 1e-4f) || Near(live.position[1], 5 + ss::Bob(number - 1), 1e-4f),
          "Bob follows the generator frame number");
    Check(Near(live.capsule.centre, {0, live.position[1], 2}) && Near(live.capsule.axis, {-1, 0, 0}),
          "Capsule is reported with the bobbed position");
    s.Close();

    Stage off(Layout(), false);
    off.Tick();
    const auto requests = off.set->LastGeneratorFrame().value.requests;
    Check(off.Frame().live.empty() && requests.size() == 1 && requests[0].factory == sr::StageFactory::Unsupported,
          "Disabled signal placement stays unsupported");
    off.Close();
}
} // namespace

int main() {
    try {
        Model();
        Runtime();
        std::cout << "stage_signal_tests: " << checks << " checks passed (synthetic)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "stage_signal_tests failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
