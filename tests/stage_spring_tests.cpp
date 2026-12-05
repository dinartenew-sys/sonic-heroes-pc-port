#include "port/stage_spring.hpp"
#include "port/stage_team.hpp"
#include "port/stage_ground.hpp"
#include "port/math_bridge.hpp"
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
bool Near(ss::Point a, ss::Point b) { return Near(a[0],b[0]) && Near(a[1],b[1]) && Near(a[2],b[2]); }
std::array<ss::Motion,3> Motions(ss::Point a, ss::Point b);
void OrientationCases() {
    Check(ss::TransformVector(ss::Orientation({0,0,0}),{0,10,0}) == ss::Point{0,10,0}, "Identity launch");
    Check(ss::TransformVector(ss::Orientation({16384,0,0}),{0,10,0}) == ss::Point{0,0,10}, "X tilt launches toward +Z");
    Check(ss::TransformVector(ss::Orientation({0,0,-16384}),{0,10,0}) == ss::Point{10,0,0}, "Negative Z tilt launches toward +X");
    Check(ss::TransformVector(ss::Orientation({0,12345,32768}),{0,10,0}) == ss::Point{0,-10,0}, "Inverted spring launches downward");
    for (int x : {0,8192,-16384,27123,2147483647})
        for (int y : {0,16384,-21567})
            for (int z : {0,8192,16384,-32768}) {
                const ss::Angles angles{x,y,z};
                const auto basis = ss::Orientation(angles);
                RwMatrixTag reference{};
                fn_80195790(&reference,&AxisY,1-fn_800D7AE4(y),fn_800D7B00(y),0);
                fn_80195790(&reference,&AxisX,1-fn_800D7AE4(x),fn_800D7B00(x),2);
                fn_80195790(&reference,&AxisZ,1-fn_800D7AE4(z),fn_800D7B00(z),2);
                for (const auto p : {ss::Point{1,0,0},ss::Point{0,1,0},ss::Point{0,0,1},ss::Point{2,-3,5}}) {
                    const auto transformed = ss::TransformVector(basis,p);
                    const RwV3d input{p[0],p[1],p[2]}; RwV3d expected{};
                    CalcVector(&reference,&input,&expected);
                    Check(Near(transformed,{expected.x,expected.y,expected.z}),"Y-X-Z orientation agrees with existing matrix bridge");
                    ss::Point restored{};
                    for (unsigned axis=0;axis<3;++axis)
                        for (unsigned c=0;c<3;++c) restored[axis] += static_cast<float>(transformed[c]*basis[axis][c]);
                    Check(Near(restored,p),"Rigid spring orientation inverse and length");
                }
                const auto withOtherYaw = ss::Orientation({x,y+65536,z});
                Check(withOtherYaw == basis,"Integer angles wrap without signed overflow");
                const auto axis = ss::TransformVector(basis,{0,1,0});
                Check(Near(axis,ss::TransformVector(ss::Orientation({x,0,z}),{0,1,0})),"Yaw spins about local up before tilt");
                ss::Spring spring({100,200,-300},{5,0},angles);
                auto inside = ss::TransformVector(basis,{2,4,-3});
                for (unsigned c=0;c<3;++c) inside[c] += spring.Snapshot().position[c];
                const auto hit = spring.Step(Motions(inside,inside));
                Check(hit[0] && Near(hit[0]->velocity,{axis[0]*10,axis[1]*10,axis[2]*10}),
                      "Oriented trigger and impulse use the same basis");
                auto outside = ss::TransformVector(basis,{9,4,0});
                for (unsigned c=0;c<3;++c) outside[c] += spring.Snapshot().position[c];
                Check(!ss::Spring({100,200,-300},{5,0},angles).Step(Motions(outside,outside))[0],"Oriented near-miss stays outside");
            }
    ss::Spring side({0,0,0},{5,0},{0,0,-16384});
    Check(side.Step(Motions({100,0,0},{-100,0,0}))[0].has_value(),"Fast sweep through horizontal spring");
    Check(!ss::Spring({0,0,0},{5,0},{0,0,-16384}).Step(Motions({-1,0,0},{-1,0,0}))[0],
          "Rear of horizontal spring is outside its oriented trigger");
    const float yaw_residue = static_cast<float>(std::sin(3.14159265358979323846));
    Check(ss::Spring({15*yaw_residue,5,2945},{1,12},{0,32768,-8192}).Step(
              Motions({9*yaw_residue,5,2955},{12*yaw_residue,5,2952}))[0].has_value(),
          "Sideways spring accepts a bottom-face crossing with tiny world yaw residue");
    for (const auto angles : {ss::Angles{-8192,32768,0},ss::Angles{0,32768,-8192},ss::Angles{5217,-3214,15487}}) {
        const auto basis = ss::Orientation(angles);
        for (unsigned face=0;face<3;++face) for (float sign : {-1.f,1.f}) {
            auto local=ss::Point{0,4,0};
            local[face] += sign*(face==1?4.f:8.f);
            const auto edge=ss::TransformVector(basis,local);
            Check(ss::Spring({0,0,0},{},angles).Step(Motions(edge,edge))[0].has_value(),
                  "Float-rounded rotated face retains inclusive stationary contact");
            local[face] += sign*.0001f;
            const auto miss=ss::TransformVector(basis,local);
            Check(!ss::Spring({0,0,0},{},angles).Step(Motions(miss,miss))[0],
                  "Boundary tolerance does not admit a one-ten-thousandth-unit near miss");
        }
    }
}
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
    // Tri-spring (0x0002): f32 sizeA (power), f32 sizeB, s16 launch time; host trigger half-width and gravity.
    std::array<std::uint8_t,32> triple{};
    const auto put = [&](std::size_t at, float v) {
        std::uint32_t bits; std::memcpy(&bits,&v,4);
        for (unsigned i=0;i<4;++i) triple[at+i] = static_cast<std::uint8_t>(bits >> (24-8*i));
    };
    put(0,3.f); put(4,0.f); triple[8]=0; triple[9]=20;
    const auto t = ss::DecodeTriple(triple);
    Check(t.power == 3 && t.no_control_ticks == 20 && t.half_width == 12 && t.cooldown == 4 &&
          t.flight_gravity == ss::kTripleFlightGravity, "Tri-spring payload: power, launch time, host width and gravity");
    ss::Spring tri({0,0,0},t);
    const auto wide = tri.Step(Motions({11.5f,1,0},{11.5f,1,0}));
    Check(wide[0] && Near(wide[0]->velocity,{0,8,0}) && wide[0]->gravity == ss::kTripleFlightGravity &&
          wide[0]->no_control_ticks == 20, "Tri-spring launches 5+sizeA up across its width with its flight gravity");
    Check(!ss::Spring({0,0,0},t).Step(Motions({12.5f,1,0},{12.5f,1,0}))[0], "Outside the tri-spring width");
    put(0,10.5f); Reject([&] { ss::DecodeTriple(triple); });
    put(0,3.f); put(4,15.5f); Reject([&] { ss::DecodeTriple(triple); });
    put(4,0.f); triple[8]=0x80; Reject([&] { ss::DecodeTriple(triple); });
    Reject([] { ss::Spring s({0,std::numeric_limits<float>::infinity(),0},{}); });
    ss::Spring s({0,0,0},params);
    const auto hit = s.Step(Motions());
    Check(hit[0] && !hit[1] && !hit[2] && hit[0]->velocity == ss::Point{0,10,0} && hit[0]->no_control_ticks == 3,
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

    auto grouped=Layout(); grouped[42]=1;
    Stage satisfied(grouped); satisfied.Tick(Motions());
    Check(satisfied.Frame().live.size()==1 && satisfied.Frame().total_launches==1,"Nonempty switch-free group launches on activation frame"); satisfied.Close();
    for (int mode=2;mode<5;++mode) {
        auto b = Layout();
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
    t.LaunchSpring(0,{{0,10,0},3});
    Check(t.Snapshot().action == port::stage_team::Action::None && !t.Snapshot().grounded[0] &&
          t.Snapshot().vertical_speed[0] == 10 && t.Snapshot().spring_launches[0] == 1,"Spring cancels action and sets impulse");
    auto controls=b; controls.stick_y=72; controls.buttons|=port::input::kButtonY;
    for (int i=1;i<=3;++i) {
        t.Step(controls);
        Check(t.Snapshot().leader == 0 && t.Snapshot().switches == 0 && t.Snapshot().positions[0].z == z &&
              t.Snapshot().spring_no_control[0] == 3-i,"Exact no-control duration blocks steering, actions and handoff");
        // Host policy: a regular spring flight keeps its launch velocity while its no-control time lasts.
        Check(Near(t.Snapshot().positions[0].y,10.f*i) && t.Snapshot().vertical_speed[0] == 10,
              "Spring flight holds its launch velocity during the no-control time");
    }
    t.Step(controls);
    Check(Near(t.Snapshot().positions[0].y,30.f+9.75f) && t.Snapshot().vertical_speed[0] == 9.75f,
          "Gravity resumes when the no-control time ends");
    Check(t.Snapshot().leader == 0 && t.Snapshot().positions[0].z > z,"Steering resumes without a buffered switch");
    for (int i=0;i<100;++i) t.Step({});
    Check(t.Snapshot().grounded[0] && t.Snapshot().positions[0].y == 0 && t.Snapshot().landings == 1 &&
          t.Snapshot().void_recoveries == 0,"Spring lands through existing foot solver");
    port::stage_team::Team ceiling({0,0,0,0,0,0,0},&room);
    ceiling.LaunchSpring(0,{{0,15,0},0});
    for (int i=0;i<40;++i) {
        ceiling.Step({});
        Check(ceiling.Snapshot().positions[0].y <= 6.001f,"Spring cannot launch through ceiling");
    }
    Check(ceiling.Snapshot().grounded[0] && ceiling.Snapshot().ceiling_contacts[0] > 0 &&
          ceiling.Snapshot().body_limits == 0,"Ceiling interrupts launch and returns to floor");
    Reject([&] { t.LaunchSpring(3,{{0,10,0},0}); });
    Reject([&] { t.LaunchSpring(0,{{0,16,0},0}); });
    port::stage_team::Team noGround({0,0,0,0,0,0,0});
    Reject([&] { noGround.LaunchSpring(0,{{0,10,0},0}); });
}
void AddQuad(port::collision::Resource& r, std::array<ss::Point,4> points) {
    const auto base = static_cast<std::uint16_t>(r.positions.size());
    for (const auto& p : points) {
        r.positions.push_back(p);
        for (unsigned axis=0;axis<3;++axis) {
            r.bounds_min[axis]=(std::min)(r.bounds_min[axis],p[axis]);
            r.bounds_max[axis]=(std::max)(r.bounds_max[axis],p[axis]);
        }
    }
    for (const auto corners : {std::array<std::uint16_t,3>{0,1,2},std::array<std::uint16_t,3>{0,2,3}}) {
        port::collision::Polygon p; p.neighbors.fill(0xffff);
        for (int i=0;i<3;++i) p.indices[i]=base+corners[i];
        r.polygons.push_back(p);
    }
    r.header.position_count=static_cast<std::uint16_t>(r.positions.size());
    r.header.polygon_count=static_cast<std::uint16_t>(r.polygons.size());
}
void SupportCases() {
    const port::stage_ground::Ground floor(Floor());
    auto hit = floor.SweepSupport({0,10,0},{20,-10,0});
    Check(hit && Near(hit->position,{10,0,0}) && Near(hit->fraction,.5f),"Diagonal foot intersection");
    Check(!floor.SweepSupport({0,0,0},{20,10,0}) && !floor.SweepSupport({0,-10,0},{20,10,0}),
          "Upward springs pass walkable floors from below");
    Check(!floor.SweepSupport({0,0,0},{20,0,0}) && !floor.SweepSupport({0,0,0},{0,0,0}),"Tangent and stationary foot motion");
    hit = floor.SweepSupport({0,0,0},{20,-10,0});
    Check(hit && hit->fraction == 0 && Near(hit->position,{0,0,0}),"Downward start contact");
    hit = floor.SweepSupport({0,10,0},{20,0,0});
    Check(hit && hit->fraction == 1 && Near(hit->position,{20,0,0}),"Endpoint support contact");
    port::collision::Resource narrow;
    AddQuad(narrow,{{{2,0,-10},{2,0,10},{3,0,10},{3,0,-10}}});
    const port::stage_ground::Ground platform(std::move(narrow));
    hit = platform.SweepSupport({0,1,0},{5,-1,0});
    Check(hit && Near(hit->position,{2.5f,0,0}) && !platform.Probe(5,1,0,0,2),
          "Continuous support finds a narrow platform missed by an endpoint vertical probe");
    auto levels=Floor();
    AddQuad(levels,{{{-100,4,-100},{-100,4,100},{100,4,100},{100,4,-100}}});
    AddQuad(levels,{{{-100,4,-100},{-100,4,100},{100,4,100},{100,4,-100}}});
    const port::stage_ground::Ground stacked(std::move(levels));
    hit=stacked.SweepSupport({-10,10,0},{10,-10,0});
    Check(hit && Near(hit->position[1],4) && hit->polygon < 4 && hit->polygon >= 2,
          "Nearest support wins, identical layers tie by original polygon order");
    Reject([&] { floor.SweepSupport({0,0,0},{0,std::numeric_limits<float>::infinity(),0}); });
}
void DirectionalTeam() {
    using port::stage_team::Team;
    const port::stage_ground::Ground floor(Floor());
    Team t({0,0,0,0,0,0,0},&floor);
    // An explicit per-flight gravity (here the walking value) opts out of the straight no-control flight.
    t.LaunchSpring(0,{{3,4,0},80,.25f});
    for (int tick=1;tick<=30;++tick) {
        port::input::PadStatus input; input.buttons=port::input::kButtonY|port::input::kButtonB; input.stick_y=72;
        if (tick==4) input.error=-1;
        t.Step(input);
        const auto& state=t.Snapshot();
        Check(Near(state.positions[0].x,3.f*tick) && Near(state.positions[0].y,4.f*tick-.125f*tick*(tick+1)),
              "Directional launch follows ballistic path during control lock and lost input");
        Check(state.spring_airborne[0] && state.leader == 0 && state.spring_planar_velocity[0].x == 3,
              "Control lock preserves launch momentum");
    }
    t.Step({});
    Check(t.Snapshot().grounded[0] && Near(t.Snapshot().positions[0].x,93) && t.Snapshot().positions[0].y == 0 &&
          !t.Snapshot().spring_airborne[0] && t.Snapshot().spring_planar_velocity[0].x == 0,
          "Directional landing clears momentum at the contact point");

    auto geometry=Floor();
    AddQuad(geometry,{{{12,-10,-100},{12,100,-100},{12,100,100},{12,-10,100}}});
    const port::stage_ground::Ground wall(std::move(geometry));
    Team impacted({0,0,0,0,0,0,0},&wall);
    impacted.LaunchSpring(0,{{10,10,0},10,.25f}); impacted.Step({});
    auto s=impacted.Snapshot();
    Check(s.wall_contacts[0] && s.positions[0].x < 8.001f && s.vertical_speed[0] == 9.75f &&
          s.spring_planar_velocity[0].x == 0 && s.positions[0].y > 9.7f && s.spring_airborne[0],
          "Oblique body sweep slides up the wall: the planar impulse stops, the climb continues (host policy)");
    port::stage_solids::World distant;
    distant.Insert({500,0,0},{1,1,1});
    Team mixedImpact({0,0,0,0,0,0,0},&wall,0,&distant);
    mixedImpact.LaunchSpring(0,{{10,10,0},10,.25f});
    distant.Publish({}); mixedImpact.Step({});
    const auto& mixed=mixedImpact.Snapshot();
    // The static solver stops .01 units short; the mixed solver retains the
    // exact contact time so continuing object motion remains coherent.
    Check(Near(mixed.positions[0].x,8) && Near(mixed.positions[0].y,9.75f) &&
          std::hypot(mixed.positions[0].x-s.positions[0].x,mixed.positions[0].y-s.positions[0].y)<.011f &&
          mixed.vertical_speed[0]==9.75f && mixed.spring_planar_velocity[0].x==0 && mixed.spring_airborne[0],
          "Mixed-world spring impact stops the planar impulse and slides up like the static path");
    port::stage_solids::World solidWall;
    const auto box=solidWall.Insert({13,40,0},{1,50,100});
    Team boxImpact({0,0,0,0,0,0,0},&floor,0,&solidWall);
    boxImpact.LaunchSpring(0,{{10,10,0},10,.25f}); solidWall.Publish({}); boxImpact.Step({});
    Check(Near(boxImpact.Snapshot().positions[0].x,mixed.positions[0].x) &&
          Near(boxImpact.Snapshot().positions[0].y,mixed.positions[0].y),
          "Solid-box spring impact matches the equivalent static terrain wall");
    Team mixedStraight({0,0,0,0,0,0,0},&floor,0,&distant);
    mixedStraight.LaunchSpring(0,{{0,10,0},3});
    for (int tick=1;tick<=3;++tick) {
        distant.Publish({}); mixedStraight.Step({});
        Check(Near(mixedStraight.Snapshot().positions[0].y,10.f*tick) && mixedStraight.Snapshot().vertical_speed[0]==10,
              "Mixed-world regular spring flight is straight while its no-control time lasts");
    }
    distant.Publish({}); mixedStraight.Step({});
    Check(mixedStraight.Snapshot().vertical_speed[0]==9.75f && Near(mixedStraight.Snapshot().positions[0].y,39.75f),
          "Mixed-world gravity resumes after the straight flight");
    Team pushed({0,0,0,0,0,0,0},&floor,0,&solidWall);
    pushed.LaunchSpring(0,{{10,10,0},10,.25f});
    solidWall.Publish({{box,{3,40,0}}}); pushed.Step({});
    Check(Near(pushed.Snapshot().positions[0].x,-2) && Near(pushed.Snapshot().positions[0].y,9.75f) &&
          pushed.Snapshot().vertical_speed[0]==9.75f && pushed.Snapshot().spring_planar_velocity[0].x==0 &&
          !pushed.Snapshot().body_overlap[0],
          "The planar impulse stops, the climb continues and the wall keeps pushing until frame end");
    for (int tick=0;tick<100;++tick) impacted.Step({});
    Check(impacted.Snapshot().grounded[0] && impacted.Snapshot().landings == 1 &&
          impacted.Snapshot().body_limits == 0,"After a wall impact the flight falls and lands");

    auto narrow=Floor();
    for (auto& p:narrow.positions) p[1]-=100;
    narrow.bounds_min[1]=narrow.bounds_max[1]=-100;
    AddQuad(narrow,{{{115,0,-10},{115,0,10},{117,0,10},{117,0,-10}}});
    const port::stage_ground::Ground plank(std::move(narrow));
    Team crossing({0,90,0,0,0,0,0},&plank);
    crossing.LaunchSpring(0,{{12,-8,0},20,.25f}); // |v| < 15.
    for (int tick=0;tick<9;++tick) crossing.Step({});
    Check(!crossing.Snapshot().grounded[0],"Airborne traversal before narrow support");
    crossing.Step({});
    Check(crossing.Snapshot().grounded[0] && crossing.Snapshot().positions[0].y == 0 &&
          Near(crossing.Snapshot().positions[0].x,108.f+12.f*6.75f/10.5f) &&
          crossing.Snapshot().ground_polygon[0].value() >= 2,
          "Directional landing catches a two-unit plank crossed between frame endpoints");

    auto lowGeometry=Floor();
    for (auto& position:lowGeometry.positions) position[1]-=100;
    lowGeometry.bounds_min[1]=lowGeometry.bounds_max[1]=-100;
    const port::stage_ground::Ground lowFloor(std::move(lowGeometry));
    port::stage_solids::World movingDeck;
    const auto deck=movingDeck.Insert({0,50,0},{32,2,32});
    Team landing({0,90,0,0,0,0,0},&lowFloor,0,&movingDeck);
    landing.LaunchSpring(0,{{12,-8,0},20,.25f});
    movingDeck.Publish({{deck,{20,90,0}}}); landing.Step({});
    const float fraction=38.f/48.25f;
    const float landingX=12*fraction+20*(1-fraction);
    Check(landing.Snapshot().ground_solid[0] && landing.Snapshot().ground_solid[0]->id==deck &&
          Near(landing.Snapshot().positions[0].x,landingX) && Near(landing.Snapshot().positions[0].y,92) &&
          !landing.Snapshot().spring_airborne[0] && landing.Snapshot().spring_planar_velocity[0].x==0 &&
          landing.Snapshot().body_limits==0,
          "Directional spring landing receives only the deck movement remaining after contact");
    movingDeck.Publish({}); landing.Step({});
    Check(Near(landing.Snapshot().positions[0].x,landingX) && Near(landing.Snapshot().positions[0].y,92),
          "Landed spring momentum and previous deck translation are not replayed");

    Team handoff({0,0,0,0,0,0,0},&floor);
    handoff.LaunchSpring(0,{{3,4,0},0});
    port::input::PadStatus y; y.buttons=port::input::kButtonY;
    const auto handoffBefore=handoff.Snapshot();
    handoff.Step(y);
    const auto handoffAfter=handoff.Snapshot();
    Check(handoffAfter.leader == 1 && handoffAfter.spring_airborne[0] && !handoffAfter.spring_airborne[1] &&
          handoffAfter.spring_planar_velocity[0].x == 3 && handoffAfter.spring_planar_velocity[1].x == 0 &&
          handoffAfter.positions[1].x==handoffBefore.positions[1].x &&
          handoffAfter.positions[1].y==handoffBefore.positions[1].y &&
          handoffAfter.positions[1].z==handoffBefore.positions[1].z,
          "Handoff leaves spring momentum with its member and the new leader at its slot");
    Team flight({0,0,0,0,0,0,0},&floor);
    flight.LaunchSpring(0,{{3,4,0},0});
    y.buttons=port::input::kButtonX; flight.Step(y);
    y.buttons=port::input::kButtonB; flight.Step(y);
    Check(flight.Snapshot().action == port::stage_team::Action::Flight &&
          !flight.Snapshot().spring_airborne[2] && flight.Snapshot().spring_planar_velocity[2].x == 0,
          "Explicit flight action replaces spring momentum after control release");
    Reject([&] { flight.LaunchSpring(0,{{15,15,0},0}); });
    Reject([&] { flight.LaunchSpring(0,{{0,std::numeric_limits<float>::quiet_NaN(),0},0}); });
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
            if (r.communication_id) continue;
            supported_slots.push_back(slot);
        }
        for (const auto slot : supported_slots) {
            ++supported;
            const auto record = set.Inspect(slot).value;
            const auto p = record.consumed_placement->position;
            Okay(set.RecordPlayerPosition(0,p),"Place diagnostic history at original spring");
            const auto before = set.ObserveSprings().value.total_launches;
            bool matched = false;
            const auto a = record.consumed_placement->angles;
            const auto parameters = ss::Decode(*record.stage_misc_payload);
            RwMatrixTag reference{};
            fn_80195790(&reference,&AxisY,1-fn_800D7AE4(a.y),fn_800D7B00(a.y),0);
            fn_80195790(&reference,&AxisX,1-fn_800D7AE4(a.x),fn_800D7B00(a.x),2);
            fn_80195790(&reference,&AxisZ,1-fn_800D7AE4(a.z),fn_800D7B00(a.z),2);
            const RwV3d local{0,5+parameters.power,0}; RwV3d expected{};
            CalcVector(&reference,&local,&expected);
            for (unsigned frame = 0; frame < 3; ++frame) {
                Okay(set.SetSpringMotions(Motions({p.x,p.y,p.z},{p.x,p.y,p.z})),"Original spring contact input");
                Okay(tasks.Run(tr::Pass::Exec),"Original spring task pass");
                Okay(set.ObserveGenerator().value.status,"Original factory settings valid");
                const auto contact = set.ObserveSprings().value.launches[0];
                if (contact && contact->slot == slot) {
                    Check(Near(contact->impulse.velocity,{expected.x,expected.y,expected.z}) &&
                          contact->impulse.no_control_ticks == parameters.no_control_ticks,
                          "Original selected spring emits its own rotated source power and control interval");
                    matched = true;
                }
            }
            auto r = set.Inspect(slot); Okay(r,"Original live spring inspection");
            Check(r.value.task_live && r.value.live_factory == sr::StageFactory::Spring,"Supported original placement created native spring");
            auto f = set.ObserveSprings(); Okay(f,"Observe original spring launches");
            Check(f.value.total_launches > before,"Original placement responds to contact");
            Check(matched,"Contact belongs to the selected original spring");
            total_launches += static_cast<std::size_t>(f.value.total_launches-before);
        }
        Okay(tasks.Shutdown(),"Original spring shutdown");
        const auto closed = set.Snapshot().value;
        Check(closed.live_tasks == 0 && closed.reserved_slots == 0 && closed.fault == sr::Error::None,
              "Original spring task ownership balanced");
    }
    Check(supported > 0,"Original audit must execute supported placements");
    std::cout << "Original layouts: " << placements << " spring placements, " << supported
              << " ungrouped activations, " << total_launches << " contact launches\n";
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    try {
        const std::wstring option = argc > 1 ? argv[1] : L"";
        if ((argc == 3 || argc == 4) && (option == L"--write-layout" ||
            option == L"--write-angled-layout" || option == L"--write-side-layout")) {
            const auto team = argc == 4 ? std::stoi(argv[3]) : 0;
            if (team < 0 || team > 3) throw std::invalid_argument("Team must be 0..3");
            const auto start = port::stage_locator::LookupStart(2,static_cast<std::uint8_t>(team));
            if (!start) throw std::runtime_error("Missing Seaside Hill start");
            const double yaw = start->yaw * (6.2831853071795864769/65536);
            // Fifteen units forward of the start on the authored y=5 floor.
            auto bytes=Layout(1,{start->x+15*static_cast<float>(std::sin(yaw)),5,
                                 start->z+15*static_cast<float>(std::cos(yaw))},1,12);
            Word(bytes,16,static_cast<std::uint32_t>(start->yaw));
            if (option == L"--write-angled-layout") Word(bytes,12,static_cast<std::uint32_t>(-8192));
            if (option == L"--write-side-layout") Word(bytes,20,static_cast<std::uint32_t>(-8192));
            Write(argv[2],bytes);
            return 0;
        }
        if (argc == 3 && std::wstring(argv[1]) == L"--original") {
            OriginalLayouts(argv[2]);
            std::cout << "Original spring audit: " << checks << " checks passed\n";
            return 0;
        }
        if (argc != 1) throw std::invalid_argument("stage_spring_tests [--write-layout|--write-angled-layout|--write-side-layout file.bin [team]|--original stage-prefix]");
        Pure(); OrientationCases(); Lifecycle(); SupportCases(); TeamResponse(); DirectionalTeam();
        std::cout << "Stage spring: " << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
