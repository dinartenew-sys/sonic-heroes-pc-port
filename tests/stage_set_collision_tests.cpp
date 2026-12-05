#include "port/stage_set_collision.hpp"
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

// Synthetic collision volume checks: settings decode, template choice, engine record, a body pushed out of a volume
// by the host pair engine, and the SET task path. Not retail parity.
namespace {
namespace sc = port::stage_set_collision;
namespace col = port::set_collision;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
template<class T> void Okay(const T& t, const char* why) { Check(static_cast<bool>(t), why); }
template<class F> void Reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid collision volume data accepted");
}
void Put(std::uint8_t* p, std::uint32_t v) { for (unsigned i = 0; i < 4; ++i) p[i] = static_cast<std::uint8_t>(v >> (24 - 8 * i)); }
void PutF(std::uint8_t* p, float f) { std::uint32_t b; std::memcpy(&b, &f, 4); Put(p, b); }
std::array<std::uint8_t, 32> Payload(std::uint32_t shape, float x, float y, float z) {
    std::array<std::uint8_t, 32> p{};
    Put(p.data(), shape); PutF(p.data() + 4, x); PutF(p.data() + 8, y); PutF(p.data() + 12, z);
    return p;
}

void Model() {
    const auto p = col::Decode(Payload(2, 80, 60, 50));
    Check(p.shape == col::Shape::Rectangle && p.size_x == 80 && p.size_y == 60 && p.size_z == 50, "Shape and three sizes");
    Check(std::string(col::ShapeName(col::Shape::CylinderXz)) == "CYLINDER XZ", "Shape names");
    Reject([] { col::Decode(Payload(4, 1, 1, 1)); });
    Reject([] { col::Decode(Payload(0, -1, 0, 0)); });
    Reject([] { col::Decode(Payload(0, 1001, 0, 0)); });
    Reject([] { col::Decode(Payload(0, std::numeric_limits<float>::quiet_NaN(), 0, 0)); });

    const sc::Angles none{}, yaw{0, 0x4000, 0}, roll{0, 0, 0x100};
    Check(sc::Pick(col::Shape::Sphere, none).form == 0 && sc::Pick(col::Shape::Sphere, yaw).index == 0,
          "Sphere: template 0 (form 0) even when turned");
    Check(sc::Pick(col::Shape::Cylinder, none).form == 1 && sc::Pick(col::Shape::Cylinder, yaw).index == 4 &&
          sc::Pick(col::Shape::Cylinder, yaw).form == 3, "Cylinder: form 1, turned template 4 (form 3)");
    Check(sc::Pick(col::Shape::Rectangle, none).form == 4 && sc::Pick(col::Shape::Rectangle, roll).index == 5 &&
          sc::Pick(col::Shape::Rectangle, roll).form == 7, "Rectangle: form 4, turned template 5 (form 7)");
    const auto xz = sc::Pick(col::Shape::CylinderXz, yaw);
    Check(xz.index == 3 && xz.form == 3 && xz.word4 == 0x08000000u, "Cylinder XZ: template 3 even when turned");

    sc::Volume box({10, 20, 30}, none, p);
    Okay(box.Record(), "Upright volume has a record");
    const auto& r = *box.Record();
    Check(r.form == 4 && r.position.x == 10 && r.position.y == 20 && r.position.z == 30 && r.dims.a == 80 &&
          r.dims.b == 60 && r.dims.c == 50 && r.yaw == 0, "Record at the placement with the sizes as dimensions");
    Check(r.side.kind == 4 && r.side.push_byte == 0xFF && r.side.damage_byte == 0xE0 && r.side.word4 == 0,
          "Owner kind 4, push 0xFF, damage 0xE0");
    sc::Volume turned({0, 0, 0}, {0, 0x8000, 0}, col::Decode(Payload(1, 30, 40, 0)));
    Check(turned.Record() && turned.Record()->form == 3 && turned.Record()->yaw == 0x8000, "Yawed cylinder keeps its yaw");
    Check(!sc::Volume({0, 0, 0}, {0x4000, 0, 0}, col::Decode(Payload(3, 10, 51, 0))).Record(),
          "Pitched volume is not modelled");
    Check(!sc::Volume({0, 0, 0}, {0, 0x8000, 0x8000}, p).Record(), "Rolled volume is not modelled");
    Reject([] { sc::Volume({std::numeric_limits<float>::infinity(), 0, 0}, {}, {}); });

    // The pair engine pushes a body out of an upright sphere volume (form 0, radius 30).
    port::stage_ccl::World world;
    Check(world.Add(*sc::Volume({0, 0, 0}, none, col::Decode(Payload(0, 30, 0, 0))).Record()), "Engine accepts the sphere");
    const port::ccl_shapes::PushSide body{0, 1, 0, 0};
    const auto pushed = world.Resolve({20, 0, 0}, {40, 0, 0}, 4, body);
    // Form 9/0 moves each side by 0.49 of the overlap (34 - 20) per run, horizontally.
    Check(pushed.moved && std::fabs(pushed.position.x - (20 + 0.49f * 14)) <= 1e-3f && pushed.position.y == 0,
          "A body inside the sphere is pushed outwards by 0.49 of the overlap");
    const auto clear = world.Resolve({50, 0, 0}, {60, 0, 0}, 4, body);
    Check(!clear.moved && clear.position.x == 50, "A body outside is not moved");
    world.Clear();
    Check(world.Size() == 0 && !world.Resolve({20, 0, 0}, {40, 0, 0}, 4, body).moved, "Clear drops every record");
}

// One collision volume (0x50) at the origin: rectangle 80 x 60 x 50, in misc record 1.
Bytes Layout() {
    Bytes b(0x18000 + 2 * 0x24);
    Put(&b[24], 1); Put(&b[32], 1); b[41] = 0x50; b[43] = 20; Put(&b[0x2C], 1);
    const auto payload = Payload(2, 80, 60, 50);
    std::memcpy(&b[0x18000 + 0x24 + 4], payload.data(), payload.size());
    return b;
}
struct Stage {
    std::shared_ptr<task_tests::TestServices> services = std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, bool enable = true) : tasks(tr::RuntimeConfig{4096, 128, 100000, services}) {
        const auto path = std::filesystem::temp_directory_path() / ("heroes-setcoll-" +
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
        { std::ofstream out(path, std::ios::binary); out.write(reinterpret_cast<const char*>(b.data()), b.size()); }
        sr::Config config; config.enable_set_collision = enable;
        auto loaded = sr::StageSetRuntime::LoadStageFiles({path}, {}, config); std::filesystem::remove(path);
        Okay(loaded, "Load collision volume layout"); set = std::move(loaded.runtime);
        Okay(tasks.Initialize(), "Initialize tasks"); Okay(set->StartGenerator(tasks), "Start generator"); Tick(); Tick();
    }
    void Tick() {
        Okay(tasks.Run(tr::Pass::Exec), "Run tasks");
        const auto a = set->ObserveGenerator(); Okay(a, "Observe generator"); Okay(a.value.status, "Generator status");
    }
    sr::SetCollisionFrame Frame() { auto f = set->ObserveSetCollisions(); Okay(f, "Observe volumes"); return std::move(f.value); }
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
    Check(frame.live.size() == 1 && frame.live[0].parameters.shape == col::Shape::Rectangle &&
          frame.live[0].chosen.index == 2 && frame.live[0].record && frame.live[0].record->form == 4 &&
          frame.live[0].record->dims.a == 80, "Created volume reports its record");
    Check(s.set->Inspect(0).value.live_factory == sr::StageFactory::SetCollision, "Object 0x50 maps to the volume factory");
    for (int i = 0; i < 5; ++i) s.Tick();
    Check(s.Frame().live.size() == 1, "The volume stays while in range");
    s.Close();

    Stage off(Layout(), false);
    off.Tick();
    const auto requests = off.set->LastGeneratorFrame().value.requests;
    Check(off.Frame().live.empty() && requests.size() == 1 && requests[0].factory == sr::StageFactory::Unsupported,
          "Disabled volume placement stays unsupported");
    off.Close();
}
} // namespace

int main() {
    try {
        Model();
        Runtime();
        std::cout << "stage_set_collision_tests: " << checks << " checks passed (synthetic)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "stage_set_collision_tests failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
