#include "port/stage_ring.hpp"
#include "port/set_runtime.hpp"
#include "port/stage_locator.hpp"
#include "task_runtime_test_services.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iomanip>
#include <limits>
#include <stdexcept>

namespace {
namespace rr = port::stage_ring;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
template<class T> void Okay(const T& t, const char* why) { Check(static_cast<bool>(t),why); }
template<class F> void Reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid ring data accepted");
}
bool Near(float a, float b) { return std::abs(a-b) < .0001f; }
bool Near(rr::Point a, rr::Point b) { return Near(a[0],b[0]) && Near(a[1],b[1]) && Near(a[2],b[2]); }
void Word(Bytes& b, std::size_t offset, std::uint32_t v) {
    for (unsigned i=0;i<4;++i) b.at(offset+i) = static_cast<std::uint8_t>(v>>(24-8*i));
}
void Float(Bytes& b, std::size_t offset, float v) { std::uint32_t bits; std::memcpy(&bits,&v,4); Word(b,offset,bits); }
Bytes Layout(rr::Parameters p = {1,3,80,0}, rr::Point origin = {0,4,0}, unsigned placements = 1) {
    Bytes b(0x18000+72);
    for (unsigned i=0;i<placements;++i) {
        const auto offset = i*48;
        for (unsigned axis=0;axis<3;++axis) Float(b,offset+axis*4,origin[axis]);
        Word(b,offset+24,1); Word(b,offset+32,1); b[offset+41]=3; b[offset+43]=20; Word(b,offset+44,1);
    }
    Word(b,0x18000+40,(p.kind<<16)|p.count); Float(b,0x18000+44,p.length); Float(b,0x18000+48,p.radius);
    return b;
}
void Write(const std::filesystem::path& path, const Bytes& b) {
    std::ofstream out(path,std::ios::binary); out.write(reinterpret_cast<const char*>(b.data()),b.size());
    if (!out) throw std::runtime_error("Writing authored ring fixture failed");
}
std::array<rr::Motion,3> Motions(rr::Point a = {0,0,0}, rr::Point b = {0,0,0}) {
    return {{{a,b},{{9000,9000,9000},{9000,9000,9000}},{{8000,8000,8000},{8000,8000,8000}}}};
}
void Arrangement() {
    for (unsigned kind=0;kind<4;++kind) for (unsigned count : {0u,1u,2u,32u,127u}) {
        const rr::Parameters p{kind,count,120,100};
        const auto raw = Layout(p); std::array<std::uint8_t,32> payload;
        std::copy_n(raw.data()+0x18000+40,32,payload.data());
        const auto decoded = rr::Decode(payload);
        Check(decoded.kind == kind && decoded.count == (std::max)(1u,count) && decoded.length == 120 && decoded.radius == 100,
              "Big-endian decode and constructor minimum count");
        rr::Group g({10,20,30},{},decoded);
        Check(g.Count() == decoded.count && g.Remaining() == decoded.count,"Initial live count");
        if (kind == 0) for (unsigned i=0;i<g.Count();++i) Check(g.Positions()[i] == rr::Point{10,20,30},"Single kind retains overlapping substances");
        if (kind == 1) Check(g.Positions()[0] == rr::Point{10,20,30} &&
            g.Positions()[g.Count()-1] == rr::Point{10,20,g.Count()==1?30.f:150.f},"Line endpoints");
        if (kind == 2) Check(g.Positions()[0] == rr::Point{10,20,130},"Circle begins at positive Z");
        if (kind == 3) Check(g.Positions()[0] == rr::Point{10,20,30},"Arc begins at origin");
    }
    const rr::Group circle({0,0,0},{},{2,4,0,10});
    for (unsigned i=0;i<4;++i) Check(Near(circle.Positions()[i],std::array<rr::Point,4>{{{0,0,10},{10,0,0},{0,0,-10},{-10,0,0}}}[i]),"Circle quadrant orientation");
    const rr::Group arc({0,0,0},{},{3,3,31.4159265f,10});
    Check(Near(arc.Positions()[1],{-10,0,-10}) && Near(arc.Positions()[2],{-20,0,0}),"Arc tangent and terminal position");
    Check(Near(rr::Group({1,2,3},{16384,0,0},{1,2,20,0}).Positions()[1],{1,-18,3}),"Pitched arrangement");
    for (auto p : {rr::Parameters{4,1,0,0},{0,128,0,0},{1,1,-1,0},{1,1,1001,0},{2,1,0,1001},{3,1,0,0},
                   {1,1,std::numeric_limits<float>::infinity(),0},{1,1,0,std::numeric_limits<float>::quiet_NaN()}})
        Reject([&] { rr::Group g({},{},p); });
    auto raw=Layout(); Word(raw,0x18000+40,0xffff0001); std::array<std::uint8_t,32> payload;
    std::copy_n(raw.data()+0x18000+40,32,payload.data()); Reject([&] { rr::Decode(payload); });
}
void Contacts() {
    const auto hit=[](rr::Point a, rr::Point b) { return rr::Group({0,4,0},{},{}).Step(Motions(a,b)).count; };
    Check(hit({-1000,0,0},{1000,0,0}) == 1,"High-speed crossing");
    Check(hit({0,1000,0},{0,-1000,0}) == 1,"High-speed fall");
    Check(hit({-20,8,0},{20,8,0}) == 1,"Tangent contact");
    Check(hit({-20,8.001f,0},{20,8.001f,0}) == 0,"Near-miss sweep");
    Check(hit({-100000000,8.001f,0},{100000000,8.001f,0}) == 0,"Long near-miss cannot disappear in quadratic cancellation");
    Check(hit({-100000000,0,0},{100000000,0,0}) == 1,"Long crossing still collects");
    Check(hit({8,0,0},{8,0,0}) == 1 && hit({8.001f,0,0},{8.001f,0,0}) == 0,"Stationary inclusive surface");
    Check(hit({-20,0,0},{-8,0,0}) == 1 && hit({-20,0,0},{-8.001f,0,0}) == 0,"Endpoint contact");
    Check(hit({-20,0,0},{-30,0,0}) == 0,"Moving away");
    auto motions=Motions(); motions[1]=motions[2]=motions[0];
    rr::Group simultaneous({0,4,0},{},{}); const auto picked=simultaneous.Step(motions);
    Check(picked.count==1 && picked.values[0].member==0 && simultaneous.Remaining()==0,"Simultaneous contact credits exactly one member");
    Check(simultaneous.Step(motions).count==0,"Repeated contact never recredits");
    motions=Motions({-100,0,0},{100,0,0}); motions[1]={{-20,0,0},{100,0,0}};
    Check(rr::Group({0,4,0},{},{}).Step(motions).values[0].member==1,"Earliest sweep contact wins over member order");
    rr::Group invalid({0,4,0},{},{}); motions[2].after[0]=std::numeric_limits<float>::quiet_NaN();
    Reject([&] { invalid.Step(motions); }); Check(invalid.Remaining()==1,"Validate all members before mutation");
    Check(invalid.Step(std::nullopt).count==0,"No motion means no contact");
    rr::Group bitmap({0,4,0},{},{1,127,1000,0}); rr::Counter totals;
    for (unsigned i=0;i<127;++i) {
        auto p=bitmap.Positions()[i]; p[1]-=4;
        const auto pickups=bitmap.Step(Motions(p,p)); totals.Credit(pickups);
        Check(bitmap.Collected(i),"All bitmap positions including 31/32/63/64/126");
    }
    Check(bitmap.Remaining()==0 && totals.collected==127 && totals.members[0]==127,"Bitmap and counter agree");
    rr::Group restored({0,4,0},{},{1,127,1000,0},bitmap.Storage());
    Check(restored.Remaining()==0 && restored.Step(Motions()).count==0,"Collected bitmap restores without duplicate awards");
    rr::Pickups batch; batch.count=127;
    for (auto& p : batch.values) p.member=2;
    for (int i=0;i<10;++i) totals.Credit(batch);
    Check(totals.rings==999 && totals.collected==1397 && totals.members[2]==1270,"Cap team count while retiring every pickup");
}
struct Stage {
    std::shared_ptr<task_tests::TestServices> services=std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, sr::Config config = {}) : tasks(tr::RuntimeConfig{4096,128,100000,services}) {
        const auto path=std::filesystem::temp_directory_path()/("heroes-rings-"+
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
        Write(path,b); config.enable_rings=true;
        auto loaded=sr::StageSetRuntime::LoadStageFiles({path},{},config); std::filesystem::remove(path);
        Okay(loaded,"Load ring layout"); set=std::move(loaded.runtime);
        Okay(tasks.Initialize(),"Initialize tasks"); Okay(set->StartGenerator(tasks),"Start generator"); Tick(); Tick();
    }
    void Tick(std::optional<std::array<rr::Motion,3>> motions=std::nullopt, bool good=true) {
        if (motions) Okay(set->SetRingMotions(*motions),"Publish motion");
        Okay(tasks.Run(tr::Pass::Exec),"Run tasks");
        const auto a=set->ObserveGenerator(); Okay(a,"Observe generator");
        Check(static_cast<bool>(a.value.status)==good,"Factory status");
    }
    sr::RingFrame Frame() { auto f=set->ObserveRings(); Okay(f,"Observe rings"); return std::move(f.value); }
    void Close() {
        Okay(tasks.Shutdown(),"Shutdown"); const auto s=set->Snapshot(); Okay(s,"Shutdown snapshot");
        Check(!s.value.live_tasks && !s.value.reserved_slots && s.value.fault==sr::Error::None,"No remaining lease or fault");
        Check(Frame().live.empty() && services->Outstanding()==0 && services->allocations==services->frees && !services->invalid_frees,
              "Balanced native task ownership");
    }
};
void Lifecycle() {
    Stage s(Layout()); s.Tick(Motions());
    Check(s.Frame().counter.rings==1 && s.Frame().live.size()==2,"Creation-frame pickup disappears");
    const auto initial=s.set->Inspect(0).value;
    Check(initial.live_factory==sr::StageFactory::Ring && initial.original_work_bytes==16 && initial.live_exec_calls==1,"Ring factory and persistent storage");
    s.Tick(); Check(s.Frame().counter.rings==1,"Motion is consumed once");
    auto invalid=Motions(); invalid[2].after[0]=std::numeric_limits<float>::infinity();
    Check(!s.set->SetRingMotions(invalid),"Invalid motion rejected before dispatch");
    Okay(s.set->RecordPlayerPosition(0,{10000,0,0}),"Leave range"); s.Tick(); s.Tick();
    Check(s.Frame().live.empty() && s.set->Snapshot().value.work_bytes==16,"Unload retains collected storage");
    Okay(s.set->RecordPlayerPosition(0,{}),"Return"); s.Tick(Motions());
    Check(s.Frame().live.size()==2 && s.Frame().counter.rings==1 && s.set->Inspect(0).value.task!=initial.task,"Reentry gets fresh task without restoring collected ring");
    s.Tick(Motions({0,0,20},{0,0,100}));
    Check(s.Frame().counter.rings==3 && s.Frame().live.empty(),"Fast sweep collects both remaining rings");
    s.Tick(); s.Tick();
    Check(!s.set->Inspect(0).value.task_live && !(s.set->Inspect(0).value.condition_words[0]&1) &&
          !s.set->Snapshot().value.work_bytes,"Exhausted placement ends and releases its bitmap");
    for (unsigned i=0;i<3;++i) s.Tick(Motions());
    Check(s.Frame().counter.rings==3 && s.Frame().live.empty(),"Exhausted placement does not recreate"); s.Close();

    Stage fail(Layout()); const auto before=fail.set->Inspect(0).value.condition_words;
    fail.services->FailNextAllocation(); fail.Tick(Motions(),false);
    Check(fail.set->Snapshot().value.work_bytes==0 && !fail.set->Snapshot().value.reserved_slots &&
          fail.Frame().counter.collected==0 && fail.set->Inspect(0).value.condition_words==before,"Failed spawn rolls back bitmap, lease, flags and awards");
    fail.services->PermitAllocations(); fail.Tick(Motions());
    Check(fail.Frame().counter.rings==1,"Retry collects once");
    Okay(fail.set->SetConditionBits(0,4),"Kill incomplete group"); fail.Tick(); fail.Tick();
    fail.services->FailNextAllocation(); fail.Tick(std::nullopt,false);
    Check(fail.set->Snapshot().value.work_bytes==16,"Failed reentry preserves previous bitmap");
    fail.services->PermitAllocations(); fail.Tick(Motions());
    Check(fail.Frame().counter.rings==1 && fail.Frame().live.size()==2,"Retry keeps existing collection state");
    Okay(fail.set->SetConditionBits(0,0x14),"Explicit reset-on-destroy"); fail.Tick(); fail.Tick();
    Check(!fail.set->Snapshot().value.work_bytes,"Reset flag frees collection bitmap"); fail.Tick(Motions());
    Check(fail.Frame().counter.rings==2,"Explicit placement reset allows recollection"); fail.Close();

    sr::Config limit; limit.max_work_bytes_per_slot=8; limit.max_total_work_bytes=8;
    Stage bounded(Layout(),limit); bounded.Tick(Motions(),false);
    Check(bounded.set->ObserveGenerator().value.status.error==sr::Error::WorkLimit && !bounded.set->Snapshot().value.work_bytes,"Work budget preflight"); bounded.Close();
    auto grouped=Layout(); grouped[42]=100;
    Stage satisfied(grouped); satisfied.Tick(Motions());
    Check(satisfied.Frame().live.size()==3 && satisfied.Frame().counter.rings==0,"Nonempty switch-free group activates with one-frame collection delay");
    satisfied.Tick(Motions()); Check(satisfied.Frame().counter.rings==1,"Activated group collects normally"); satisfied.Close();
    for (unsigned mode=1;mode<5;++mode) {
        auto b=Layout();
        if (mode==1) Word(b,0x18000+40,0x00040003);
        if (mode==2) Word(b,44,0);
        if (mode==3) Word(b,0x18000+40,0x00010080);
        if (mode==4) Float(b,0x18000+44,std::numeric_limits<float>::quiet_NaN());
        Stage bad(b); bad.Tick(Motions(),mode<2);
        Check(bad.Frame().live.empty() && bad.Frame().counter.rings==0,"Unsupported or corrupt ring is never substituted"); bad.Close();
    }
    Stage cap(Layout({0,127,0,0},{0,4,0},8)); cap.Tick(Motions());
    Check(cap.Frame().counter.rings==999 && cap.Frame().counter.collected==1016 && cap.Frame().live.empty(),"Production task counter saturates across placements");
    cap.Tick(); cap.Tick(); Check(!cap.set->Snapshot().value.work_bytes,"Capped pickups still retire all placements"); cap.Close();
}
void GeometryRow(std::ostream& out, rr::Point origin, rr::Angles angles, rr::Parameters p) {
    const rr::Group group(origin,angles,p);
    out<<"{\"origin\":["<<origin[0]<<','<<origin[1]<<','<<origin[2]<<"],\"angles\":["
       <<angles[0]<<','<<angles[1]<<','<<angles[2]<<"],\"kind\":"<<p.kind<<",\"count\":"<<p.count
       <<",\"length\":"<<p.length<<",\"radius\":"<<p.radius<<",\"positions\":[";
    for (unsigned i=0;i<group.Count();++i) {
        const auto& v=group.Positions()[i]; out<<(i?",[":"[")<<v[0]<<','<<v[1]<<','<<v[2]<<']';
    }
    out<<"]}";
}
void GeometryCases(const std::filesystem::path& output) {
    std::ofstream out(output); out<<std::setprecision(std::numeric_limits<float>::max_digits10)<<'[';
    bool first=true;
    for (unsigned kind=0;kind<4;++kind) for (unsigned count : {0u,1u,2u,4u,32u,127u})
        for (const auto angle : {rr::Angles{},rr::Angles{16384,32768,-8192},rr::Angles{-11723,24983,15432}}) {
            if (!first) out<<','; first=false;
            GeometryRow(out,{123,-456,-40123},angle,{kind,count,900,300});
        }
    out<<']'; if (!out) throw std::runtime_error("Cannot write ring geometry report");
}
void Original(const std::filesystem::path& prefix,const std::filesystem::path& output) {
    std::ofstream out(output); out<<std::setprecision(std::numeric_limits<float>::max_digits10)<<'[';
    std::size_t placements=0,unsupported=0,substances=0;
    for (std::uint8_t team=0;team<4;++team) {
        sr::Config config; config.enable_rings=true;
        auto paths=sr::StageLayoutPaths(prefix,team,0); Okay(paths,"Original paths");
        auto loaded=sr::StageSetRuntime::LoadStageFiles(paths.value,{},config); Okay(loaded,"Original layouts");
        auto& set=*loaded.runtime; const auto imported=set.Snapshot().value.imported_slots;
        std::array<bool,256> satisfied{};
        for(unsigned id=0;id<256;++id) {
            const auto g=set.ObserveGroup(static_cast<std::uint8_t>(id)); Okay(g,"Original eligible group query");
            satisfied[id]=g.value.all_set;
        }
        std::vector<sr::RecordSnapshot> records;
        for (sr::SlotId i=0;i<imported;++i) {
            auto q=set.Inspect(i); Okay(q,"Original record"); records.push_back(q.value);
            // Isolate each selected placement's lifecycle from neighboring objects.
            Okay(set.SetConditionBits(i,0,0x01000041u),"Disable unrelated placement");
        }
        tr::TaskRuntime tasks; Okay(tasks.Initialize(),"Original task roots"); Okay(set.StartGenerator(tasks),"Original generator");
        for (const auto& record : records) {
            if (record.unique_id!=3 || !(record.condition_words[0]&1)) continue;
            Check(record.stage_misc_payload.has_value() && record.consumed_placement.has_value(),"Original ring settings");
            const auto& raw=*record.stage_misc_payload;
            if ((record.communication_id && !satisfied[record.communication_id]) || (raw[0]==0&&raw[1]==4)) { ++unsupported; continue; }
            auto parameters=rr::Decode(raw); parameters.count=unsigned(raw[2])*256+raw[3];
            const auto& v=*record.consumed_placement;
            const rr::Point position{v.position.x,v.position.y,v.position.z};
            const rr::Angles angles{v.angles.x,v.angles.y,v.angles.z};
            rr::Group group(position,angles,parameters);
            if (placements) out<<','; GeometryRow(out,position,angles,parameters); ++placements; substances+=group.Count();
            Okay(set.RecordPlayerPosition(0,v.position),"Original leader placement");
            Okay(set.SetConditionBits(record.slot,1),"Activate selected original group");
            for (unsigned frame=0;frame<3;++frame) { Okay(tasks.Run(tr::Pass::Exec),"Original activation"); Okay(set.ObserveGenerator().value.status,"Original settings accepted"); }
            const auto start=set.ObserveRings().value;
            Check(start.live.size()==group.Count() && set.Inspect(record.slot).value.live_factory==sr::StageFactory::Ring,"Original group creates all substances");
            for (const auto& ring : start.live) {
                Check(ring.slot==record.slot && Near(ring.position,group.Positions()[ring.index]),"Correct placement supplies visible ring");
                auto foot=ring.position; foot[1]-=4;
                Okay(set.SetRingMotions(Motions(foot,foot)),"Contact original ring");
                Okay(tasks.Run(tr::Pass::Exec),"Original pickup pass");
            }
            const auto final=set.ObserveRings().value;
            Check(final.live.empty() && final.counter.collected-start.counter.collected==group.Count(),"All original substances collected exactly once");
            for (unsigned frame=0;frame<2;++frame) Okay(tasks.Run(tr::Pass::Exec),"Original retirement");
            Check(!set.Inspect(record.slot).value.task_live && !set.Snapshot().value.work_bytes,"Original placement released");
        }
        Okay(tasks.Shutdown(),"Original shutdown");
        Check(!set.Snapshot().value.live_tasks && !set.Snapshot().value.reserved_slots && set.Snapshot().value.fault==sr::Error::None,"Original shutdown clean");
    }
    out<<']'; if (!out) throw std::runtime_error("Cannot write original ring report");
    Check(placements>0,"Nonempty original ring audit");
    std::cout<<placements<<" placements, "<<substances<<" ring substances collected, "<<unsupported<<" unsatisfied/moving placements excluded\n";
}
} // namespace
int wmain(int argc,wchar_t** argv) {
    try {
        if (argc==4 && std::wstring(argv[1])==L"--write-layout") {
            const int team=std::stoi(argv[3]); if (team<0||team>3) throw std::invalid_argument("Team 0..3 required");
            const auto start=port::stage_locator::LookupStart(2,static_cast<std::uint8_t>(team));
            const auto basis=port::stage_spring::Orientation({0,start->yaw,0});
            const auto ahead=port::stage_spring::TransformVector(basis,{0,0,24});
            auto b=Layout({1,3,32,0},{start->x+ahead[0],9,start->z+ahead[2]});
            Word(b,16,static_cast<std::uint32_t>(start->yaw)); Write(argv[2],b); return 0;
        }
        if (argc==3 && std::wstring(argv[1])==L"--geometry") { GeometryCases(argv[2]); return 0; }
        if (argc==4 && std::wstring(argv[1])==L"--original") {
            Original(argv[2],argv[3]); std::cout<<checks<<" original ring checks passed\n"; return 0;
        }
        if (argc!=1) throw std::invalid_argument("Unexpected ring test options");
        Arrangement(); Contacts(); Lifecycle(); std::cout<<checks<<" ring checks passed\n"; return 0;
    } catch(const std::exception& e) { std::cerr<<"Ring test failure after "<<checks<<" checks: "<<e.what()<<'\n'; return 1; }
}
