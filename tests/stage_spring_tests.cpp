#include "port/stage_spring.hpp"
#include "port/stage_team.hpp"
#include "port/stage_ground.hpp"
#include "task_runtime_test_services.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {
namespace ss = port::stage_spring;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
template <class T> void Okay(const T& t, const char* why) { Check(static_cast<bool>(t), why); }
template <class F> void Reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid spring input was accepted");
}
bool Near(float a, float b) { return std::abs(a-b) < .0001f; }
void Word(Bytes& b, std::size_t at, std::uint32_t v) {
    for (unsigned i = 0; i < 4; ++i) b.at(at+i) = static_cast<std::uint8_t>(v >> (24-8*i));
}
void Float(Bytes& b, std::size_t at, float v) {
    std::uint32_t bits; std::memcpy(&bits, &v, 4); Word(b,at,bits);
}
std::array<ss::Motion,3> Motions(ss::Point a = {0,0,0}, ss::Point b = {0,0,0}) {
    return {{{a,b}, {{100,100,100},{100,100,100}}, {{200,200,200},{200,200,200}}}};
}
Bytes Layout(unsigned count = 1, ss::Point p = {0,0,0}, float power = 5, unsigned lock = 3) {
    Bytes b(0x18000+2*36);
    for (unsigned i = 0; i < count; ++i) {
        const auto s = i*48;
        for (unsigned j = 0; j < 3; ++j) Float(b,s+4*j,p[j]);
        Word(b,s+24,1); Word(b,s+32,1);
        b[s+41] = 1; b[s+43] = 3; Word(b,s+44,1);
    }
    Float(b,0x18000+36+4,power);
    b[0x18000+36+8] = static_cast<std::uint8_t>(lock >> 8);
    b[0x18000+36+9] = static_cast<std::uint8_t>(lock);
    return b;
}
void Write(const std::filesystem::path& path, const Bytes& b) {
    std::ofstream out(path,std::ios::binary);
    out.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size()));
    if (!out) throw std::runtime_error("Could not write authored spring fixture");
}
void Pure() {
    auto raw = Layout();
    std::array<std::uint8_t,32> payload;
    std::copy_n(raw.data()+0x18000+40,32,payload.data());
    auto params = ss::Decode(payload);
    Check(params.power == 5 && params.no_control_ticks == 3, "Big-endian spring parameters");
    for (float v : {-5.f,10.f}) { auto s = ss::Spring({0,0,0},{v,32767}); (void)s; ++checks; }
    for (float v : {-5.01f,10.01f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}) {
        Reject([&] { ss::Spring s({0,0,0},{v,0}); });
        Float(raw,0x18000+40,v); std::copy_n(raw.data()+0x18000+40,32,payload.data());
        Reject([&] { ss::Decode(payload); });
    }
    Reject([] { ss::Spring s({0,0,0},{5,32768}); });
    Reject([] { ss::Spring s({0,std::numeric_limits<float>::infinity(),0},{}); });
    ss::Spring s({0,0,0},params);
    const auto hit = s.Step(Motions());
    Check(hit[0] && !hit[1] && !hit[2] && hit[0]->speed == 10 && hit[0]->no_control_ticks == 3,
          "Only the contacting member gets source speed and no-control time");
    Check(s.Snapshot().cooldown[0] == 8 && s.Snapshot().launches == 1,
          "Source cooldown decrements in the launch tick");
    Check(Near(s.Snapshot().scale_y,1.096278f) && Near(s.Snapshot().scale_xz,.903722f), "First source pulse");
    for (int i = 0; i < 8; ++i) Check(!s.Step(Motions())[0], "No retrigger during the next eight ticks");
    Check(s.Step(Motions())[0].has_value(), "Retrigger at tick nine");
    for (int i = 0; i < 600; ++i) {
        Check(!s.Step(std::nullopt)[0], "Missing motion cannot replay a contact");
        const auto& v = s.Snapshot();
        Check(v.scale_y >= .5f && v.scale_y <= 1.5f && Near(v.scale_y+v.scale_xz,2), "Bounded spring pulse");
    }
    Check(s.Snapshot().scale_y == 1 && s.Snapshot().scale_xz == 1, "Pulse settles at rest");
    const auto contact = [](ss::Point a, ss::Point b) { return ss::Spring({0,0,0},{}).Step(Motions(a,b))[0].has_value(); };
    Check(contact({-100,4,0},{100,4,0}), "Fast horizontal crossing cannot tunnel");
    Check(contact({0,100,0},{0,-100,0}), "Fast falling crossing cannot tunnel");
    Check(contact({8,8,8},{8,8,8}), "Inclusive contact corner");
    Check(!contact({8.01f,4,0},{8.01f,4,0}) && !contact({0,-.01f,0},{0,-.01f,0}), "Outside trigger bounds");
    Check(!contact({-100,8.01f,0},{100,8.01f,0}), "Near-miss sweep");
    Check(!ss::Spring({0,0,0},{}).Step(Motions(),{true,false,false})[0], "One accepted spring per member per tick");
    auto invalid = Motions(); invalid[2].after[0] = std::numeric_limits<float>::quiet_NaN();
    const auto total = s.Snapshot().launches;
    Reject([&] { s.Step(invalid); });
    Check(s.Snapshot().launches == total, "Invalid later member does not partially launch earlier members");
    auto all = Motions(); all[1] = all[2] = all[0];
    auto many = ss::Spring({0,0,0},{}).Step(all);
    Check(many[0] && many[1] && many[2], "All members can contact independently");
}
struct Stage {
    std::filesystem::path path;
    std::shared_ptr<task_tests::TestServices> services = std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, bool enabled = true) : tasks(tr::RuntimeConfig{4096,128,100000,services}) {
        path = std::filesystem::temp_directory_path()/
            ("heroes-spring-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
        Write(path,b);
        sr::Config config; config.enable_springs = enabled;
        auto loaded = sr::StageSetRuntime::LoadStageFiles({path}, {}, config);
        std::filesystem::remove(path);
        Okay(loaded,"Import authored spring layout"); set = std::move(loaded.runtime);
        Okay(tasks.Initialize(),"Initialize tasks");
        Okay(set->StartGenerator(tasks),"Start generator");
        Tick(); Tick();
    }
    void Tick(std::optional<std::array<ss::Motion,3>> m = std::nullopt, bool factory_ok = true) {
        if (m) Okay(set->SetSpringMotions(*m),"Publish contact inputs");
        Okay(tasks.Run(tr::Pass::Exec),"Task Exec");
        const auto activity = set->ObserveGenerator(); Okay(activity,"Observe generator");
        Check(static_cast<bool>(activity.value.status) == factory_ok,"Expected factory status");
    }
    sr::SpringFrame Frame() { auto q = set->ObserveSprings(); Okay(q,"Observe springs"); return std::move(q.value); }
    void Close() {
        Okay(tasks.Shutdown(),"Shutdown task tree");
        auto snap = set->Snapshot(); Okay(snap,"Read shutdown snapshot");
        Check(!snap.value.live_tasks && !snap.value.reserved_slots && snap.value.fault == sr::Error::None,
              "Spring leases clean after shutdown");
        Check(Frame().live.empty() && services->Outstanding() == 0 && services->allocations == services->frees &&
              services->invalid_frees == 0,"Balanced spring task memory");
    }
};
void Lifecycle() {
    Stage s(Layout(2));
    s.Tick(Motions());
    const auto f = s.Frame();
    Check(f.live.size() == 2 && f.total_launches == 1 && f.launches[0],"Two live tasks produce just one launch");
    const auto winning = f.launches[0]->slot;
    Check(f.live[winning].state.launches == 1 && f.live[1-winning].state.launches == 0,"Task ordering owns the launch");
    const auto record = s.set->Inspect(winning);
    Okay(record,"Inspect spring binding");
    Check(record.value.live_factory == sr::StageFactory::Spring && !record.value.sample2 &&
          record.value.live_exec_calls == 1,"Explicit spring factory and creation-frame Exec");
    s.Tick(); Check(s.Frame().total_launches == 1 && !s.Frame().launches[0],"Input consumed only once");
    auto invalid = Motions(); invalid[0].before[0] = std::numeric_limits<float>::infinity();
    Check(!s.set->SetSpringMotions(invalid),"Reject invalid input before task callbacks");
    const auto old_handle = record.value.task;
    Okay(s.set->RecordPlayerPosition(0,{10000,0,0}),"Move leader out of range");
    for (int i=0;i<3;++i) s.Tick(Motions());
    Check(s.Frame().live.empty() && s.Frame().total_launches == 1,"Range retirement cannot launch through stale motion");
    Okay(s.set->RecordPlayerPosition(0,{0,0,0}),"Return leader");
    s.Tick();
    Check(s.Frame().live.size() == 2 && s.set->Inspect(winning).value.task != old_handle,
          "Range reentry recreates a fresh generation");
    s.Close();

    Stage fail(Layout());
    fail.services->FailNextAllocation();
    fail.Tick(Motions(),false);
    auto snapshot = fail.set->Snapshot();
    Check(snapshot.value.live_tasks == 0 && snapshot.value.reserved_slots == 0 && fail.Frame().total_launches == 0,
          "Failed task storage allocation leaves no lease or contact effect");
    fail.services->PermitAllocations(); fail.Tick(Motions());
    Check(fail.Frame().live.size() == 1 && fail.Frame().total_launches == 1,"Factory retry launches once");
    Okay(fail.set->SetConditionBits(0,4),"Mark spring must-kill");
    for (int i=0;i<2;++i) fail.Tick();
    Check(fail.Frame().live.empty(),"Must-kill retires spring");
    fail.Close();

    for (int mode=0;mode<5;++mode) {
        auto b = Layout();
        if (mode == 0) Word(b,12,0x4000); // Angled.
        if (mode == 1) b[42] = 1; // Group-controlled.
        if (mode == 2) Word(b,44,0); // Missing settings.
        if (mode == 3) Float(b,0x18000+40,std::numeric_limits<float>::quiet_NaN());
        Stage unsupported(b,mode != 4);
        unsupported.Tick(std::nullopt,mode != 2 && mode != 3);
        Check(unsupported.Frame().live.empty(),"Unsupported/invalid springs are never substituted");
        if (mode == 2 || mode == 3)
            Check(unsupported.set->ObserveGenerator().value.status.error == sr::Error::InvalidObjectParameters,
                  "Malformed supported spring gets an explicit settings error");
        unsupported.Close();
    }
}
port::collision::Resource Floor(bool ceiling = false) {
    port::collision::Resource r;
    const auto quad = [&](float y, bool up) {
        const auto base = static_cast<std::uint16_t>(r.positions.size());
        r.positions.insert(r.positions.end(),{{-200,y,-200},{-200,y,200},{200,y,200},{200,y,-200}});
        for (const auto corners : {std::array<std::uint16_t,3>{0,1,2},std::array<std::uint16_t,3>{0,2,3}}) {
            port::collision::Polygon p; p.neighbors.fill(0xffff);
            for (int i=0;i<3;++i) p.indices[i]=base+corners[up?i:2-i];
            p.normal={0,up?1.f:-1.f,0}; r.polygons.push_back(p);
        }
    };
    quad(0,true); if (ceiling) quad(14,false);
    r.header.position_count=static_cast<std::uint16_t>(r.positions.size());
    r.header.polygon_count=static_cast<std::uint16_t>(r.polygons.size());
    r.bounds_min={-200,0,-200}; r.bounds_max={200,ceiling?14.f:0.f,200};
    return r;
}
void TeamResponse() {
    const port::stage_ground::Ground floor(Floor()), room(Floor(true));
    port::stage_team::Team t({0,0,0,0,0,0,0},&floor);
    port::input::PadStatus b; b.buttons=port::input::kButtonB;
    t.Step(b); Check(t.Snapshot().action == port::stage_team::Action::SpeedDash,"Start dash before spring");
    const auto z = t.Snapshot().positions[0].z;
    t.LaunchSpring(0,{10,3});
    Check(t.Snapshot().action == port::stage_team::Action::None && !t.Snapshot().grounded[0] &&
          t.Snapshot().vertical_speed[0] == 10 && t.Snapshot().spring_launches[0] == 1,"Spring cancels action and sets impulse");
    auto controls=b; controls.stick_y=72; controls.buttons|=port::input::kButtonY;
    for (int i=1;i<=3;++i) {
        t.Step(controls);
        Check(t.Snapshot().leader == 0 && t.Snapshot().switches == 0 && t.Snapshot().positions[0].z == z &&
              t.Snapshot().spring_no_control[0] == 3-i,"Exact no-control duration blocks steering, actions and handoff");
        Check(Near(t.Snapshot().positions[0].y,10.f*i-.125f*i*(i+1)),"Spring impulse enters existing gravity");
    }
    t.Step(controls);
    Check(t.Snapshot().leader == 0 && t.Snapshot().positions[0].z > z,"Steering resumes without a buffered switch");
    for (int i=0;i<100;++i) t.Step({});
    Check(t.Snapshot().grounded[0] && t.Snapshot().positions[0].y == 0 && t.Snapshot().landings == 1 &&
          t.Snapshot().void_recoveries == 0,"Spring lands through existing foot solver");
    port::stage_team::Team ceiling({0,0,0,0,0,0,0},&room);
    ceiling.LaunchSpring(0,{15,0});
    for (int i=0;i<40;++i) {
        ceiling.Step({});
        Check(ceiling.Snapshot().positions[0].y <= 6.001f,"Spring cannot launch through ceiling");
    }
    Check(ceiling.Snapshot().grounded[0] && ceiling.Snapshot().ceiling_contacts[0] > 0 &&
          ceiling.Snapshot().body_limits == 0,"Ceiling interrupts launch and returns to floor");
    Reject([&] { t.LaunchSpring(3,{10,0}); });
    Reject([&] { t.LaunchSpring(0,{16,0}); });
    port::stage_team::Team noGround({0,0,0,0,0,0,0});
    Reject([&] { noGround.LaunchSpring(0,{10,0}); });
}
void OriginalLayouts(const std::filesystem::path& prefix) {
    std::size_t placements = 0, supported = 0, total_launches = 0;
    for (std::uint8_t team = 0; team < 4; ++team) {
        auto paths = sr::StageLayoutPaths(prefix,team,0); Okay(paths,"Select original layouts");
        sr::Config config; config.enable_springs = true;
        auto loaded = sr::StageSetRuntime::LoadStageFiles(paths.value,{},config,sr::MissingLayout::EmptyLayer);
        Okay(loaded,"Load original layouts");
        tr::TaskRuntime tasks;
        Okay(tasks.Initialize(),"Original diagnostic task roots");
        auto& set = *loaded.runtime;
        Okay(set.StartGenerator(tasks),"Original spring generator");
        const auto imported = set.Snapshot().value.imported_slots;
        std::vector<sr::SlotId> supported_slots;
        for (sr::SlotId slot = 0; slot < imported; ++slot) {
            const auto record = set.Inspect(slot); Okay(record,"Read imported original slot");
            const auto& r = record.value;
            if (r.unique_id != 1) continue;
            ++placements;
            Check(r.consumed_placement.has_value() && r.stage_misc_payload.has_value(),"Original spring has placement and settings");
            const auto parameters = ss::Decode(*r.stage_misc_payload);
            Check(parameters.power >= -5 && parameters.power <= 10,"Original power is in source editor bounds");
            const auto a = r.consumed_placement->angles;
            if (r.communication_id || (static_cast<std::uint32_t>(a.x)&65535) || (static_cast<std::uint32_t>(a.z)&65535))
                continue;
            supported_slots.push_back(slot);
        }
        for (const auto slot : supported_slots) {
            ++supported;
            const auto record = set.Inspect(slot).value;
            const auto p = record.consumed_placement->position;
            Okay(set.RecordPlayerPosition(0,p),"Place diagnostic history at original spring");
            const auto before = set.ObserveSprings().value.total_launches;
            for (unsigned frame = 0; frame < 3; ++frame) {
                Okay(set.SetSpringMotions(Motions({p.x,p.y,p.z},{p.x,p.y,p.z})),"Original spring contact input");
                Okay(tasks.Run(tr::Pass::Exec),"Original spring task pass");
                Okay(set.ObserveGenerator().value.status,"Original factory settings valid");
            }
            auto r = set.Inspect(slot); Okay(r,"Original live spring inspection");
            Check(r.value.task_live && r.value.live_factory == sr::StageFactory::Spring,"Supported original placement created native spring");
            auto f = set.ObserveSprings(); Okay(f,"Observe original spring launches");
            Check(f.value.total_launches > before,"Original placement responds to contact");
            total_launches += static_cast<std::size_t>(f.value.total_launches-before);
        }
        Okay(tasks.Shutdown(),"Original spring shutdown");
        const auto closed = set.Snapshot().value;
        Check(closed.live_tasks == 0 && closed.reserved_slots == 0 && closed.fault == sr::Error::None,
              "Original spring task ownership balanced");
    }
    Check(supported > 0,"Original audit must execute supported placements");
    std::cout << "Original layouts: " << placements << " spring placements, " << supported
              << " upright ungrouped activations, " << total_launches << " contact launches\n";
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    try {
        if ((argc == 3 || argc == 4) && std::wstring(argv[1]) == L"--write-layout") {
            const auto team = argc == 4 ? std::stoi(argv[3]) : 0;
            if (team < 0 || team > 3) throw std::invalid_argument("Team must be 0..3");
            const auto start = port::stage_locator::LookupStart(2,static_cast<std::uint8_t>(team));
            if (!start) throw std::runtime_error("Missing Seaside Hill start");
            const double yaw = start->yaw * (6.2831853071795864769/65536);
            // Fifteen units forward of the start on the authored y=5 floor.
            Write(argv[2],Layout(1,{start->x+15*static_cast<float>(std::sin(yaw)),5,
                                  start->z+15*static_cast<float>(std::cos(yaw))},1,12));
            return 0;
        }
        if (argc == 3 && std::wstring(argv[1]) == L"--original") {
            OriginalLayouts(argv[2]);
            std::cout << "Original spring audit: " << checks << " checks passed\n";
            return 0;
        }
        if (argc != 1) throw std::invalid_argument("stage_spring_tests [--write-layout file.bin [team]|--original stage-prefix]");
        Pure(); Lifecycle(); TeamResponse();
        std::cout << "Stage spring: " << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
