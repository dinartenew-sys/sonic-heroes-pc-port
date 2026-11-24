#include "port/set_runtime.hpp"
#include "port/stage_locator.hpp"
#include "task_runtime_test_services.hpp"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
namespace sw = port::stage_switch;
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
int checks = 0;
void Check(bool value, const char* why) { ++checks; if (!value) throw std::runtime_error(why); }
template<class T> void Okay(const T& value, const char* why) { Check(static_cast<bool>(value),why); }
template<class F> void Reject(F f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid switch accepted");
}
void Word(Bytes& b, std::size_t o, std::uint32_t v) {
    for (unsigned i=0;i<4;++i) b.at(o+i)=static_cast<std::uint8_t>(v>>(24-i*8));
}
void Float(Bytes& b, std::size_t o, float v) { std::uint32_t bits; std::memcpy(&bits,&v,4); Word(b,o,bits); }
struct Entry {
    unsigned id = 5, group = 10, type = 2;
    sw::Point position{};
    sw::Angles angles{};
    unsigned reference = 0, reference_id = 0;
};
Bytes Layout(const std::vector<Entry>& entries) {
    Bytes b(0x18000+(entries.size()+1)*36);
    for (std::size_t i=0;i<entries.size();++i) {
        const auto& e=entries[i]; const auto o=i*48, p=0x18000+(i+1)*36+4;
        for (unsigned k=0;k<3;++k) { Float(b,o+k*4,e.position[k]); Word(b,o+12+k*4,static_cast<std::uint32_t>(e.angles[k])); }
        Word(b,o+24,1); Word(b,o+32,1); b[o+40]=static_cast<std::uint8_t>(e.id>>8); b[o+41]=static_cast<std::uint8_t>(e.id);
        b[o+42]=static_cast<std::uint8_t>(e.group); b[o+43]=20; Word(b,o+44,static_cast<std::uint32_t>(i+1));
        if (e.id==5) { b[p]=static_cast<std::uint8_t>(e.type); b[p+1]=static_cast<std::uint8_t>(e.reference); b[p+2]=static_cast<std::uint8_t>(e.reference_id); }
        else if (e.id==1) { Float(b,p,5); b[p+5]=8; }
        else if (e.id==3) Word(b,p,1); // One stationary ring.
    }
    return b;
}
void Write(const std::filesystem::path& path,const Bytes& b) {
    std::ofstream out(path,std::ios::binary);
    out.write(reinterpret_cast<const char*>(b.data()),static_cast<std::streamsize>(b.size()));
    if (!out) throw std::runtime_error("Could not write switch fixture");
}
std::array<sw::Motion,3> Motions(sw::Point a={},sw::Point b={}) {
    return {{{a,b},{{10000,10000,10000},{10000,10000,10000}},{{20000,20000,20000},{20000,20000,20000}}}};
}
struct Stage {
    std::shared_ptr<task_tests::TestServices> services=std::make_shared<task_tests::TestServices>();
    std::unique_ptr<sr::StageSetRuntime> set;
    tr::TaskRuntime tasks;
    Stage(const Bytes& b, sr::Config config={}) : tasks(tr::RuntimeConfig{4096,128,100000,services}) {
        const auto path=std::filesystem::temp_directory_path()/("heroes-switch-"+
            std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bin");
        Write(path,b); config.enable_springs=config.enable_rings=config.enable_switches=true;
        auto loaded=sr::StageSetRuntime::LoadStageFiles({path},{},config); std::filesystem::remove(path);
        Okay(loaded,"Load switch layout"); set=std::move(loaded.runtime);
        Okay(tasks.Initialize(),"Initialize switch tasks"); Okay(set->StartGenerator(tasks),"Start switch generator"); Tick(); Tick();
    }
    void Tick(std::optional<std::array<sw::Motion,3>> motions=std::nullopt, bool good=true) {
        if (motions) {
            Okay(set->SetSwitchMotions(*motions),"Publish switch motions");
            Okay(set->SetSpringMotions(*motions),"Publish spring motions");
            Okay(set->SetRingMotions(*motions),"Publish ring motions");
        }
        Okay(tasks.Run(tr::Pass::Exec),"Dispatch objects");
        const auto generator=set->ObserveGenerator(); Okay(generator,"Observe generator");
        Check(static_cast<bool>(generator.value.status)==good,"Generator status");
    }
    sw::State Switch(unsigned slot=0) {
        auto q=set->ObserveSwitches(); Okay(q,"Observe switches");
        for (const auto& s:q.value.live) if(s.slot==slot) return s.state;
        throw std::runtime_error("Expected live switch");
    }
    void Close() {
        Okay(tasks.Shutdown(),"Shutdown objects"); const auto snapshot=set->Snapshot(); Okay(snapshot,"Shutdown snapshot");
        Check(!snapshot.value.live_tasks && !snapshot.value.reserved_slots && snapshot.value.fault==sr::Error::None,
            "No stale switch lease or fault");
        Check(set->ObserveSwitches().value.live.empty() && services->Outstanding()==0 &&
            services->allocations==services->frees && !services->invalid_frees,"Balanced switch task storage");
    }
};
void Save(sr::StageSetRuntime& set,sr::SlotId slot,std::int32_t state) {
    std::array<std::uint8_t,20> b{}; std::memcpy(b.data()+16,&state,4);
    Okay(set.WriteOriginalWork(slot,b.data(),b.size()),"Seed scalar native switch work");
}
void Groups() {
    Stage s(Layout({{5},{6},{7},{0x1104},{4,20},{0x999,20}}));
    auto g=s.set->ObserveGroup(255); Okay(g,"Empty group query");
    Check(!g.value.all_set && !g.value.all_active && g.value.none_active,"Empty group rules");
    g=s.set->ObserveGroup(20); Check(g.value.all_set && g.value.all_active && g.value.none_active,"Nonempty non-switch group is satisfied");
    g=s.set->ObserveGroup(10); Check(!g.value.all_set && !g.value.all_active && g.value.none_active,"Missing work blocks All queries only");
    for(sr::SlotId i=0;i<4;++i) Save(*s.set,i,2);
    g=s.set->ObserveGroup(10); Check(g.value.all_set && g.value.all_active && !g.value.none_active,"All four recognized IDs participate");
    for(sr::SlotId i=0;i<4;++i) {
        Save(*s.set,i,1); g=s.set->ObserveGroup(10); Check(!g.value.all_set && g.value.all_active,"State one active but unset");
        Save(*s.set,i,-1); g=s.set->ObserveGroup(10); Check(!g.value.all_set && g.value.all_active,"Signed nonzero is active");
        Save(*s.set,i,0); g=s.set->ObserveGroup(10); Check(!g.value.all_active && !g.value.none_active,"Mixed active and zero");
        Okay(s.set->SetConditionBits(i,0,1),"Exclude inactive record");
        const auto list=s.set->RebuildCommunication(10); Okay(list,"Original membership kernel");
        Check(list.list.entries.size()==3 && s.set->ObserveGroup(10).value.all_set,"Query ignores exactly the excluded record");
        Okay(s.set->SetConditionBits(i,1),"Restore eligibility"); Save(*s.set,i,2);
    }
    std::uint8_t short_work=0; Okay(s.set->WriteOriginalWork(0,&short_work,1),"Store undersized raw work");
    Check(s.set->ObserveGroup(10).status.error==sr::Error::InvalidObjectParameters,"Reject truncated work without reading outside it");
    s.Close();
}
void Logic() {
    const bool input[]={true,true,false,true,false};
    const int expected[4][5]={{2,2,2,0,0},{2,2,0,2,0},{2,2,2,2,2},{1,1,0,1,0}};
    for (unsigned type=0;type<4;++type) {
        sw::Logic state;
        for(unsigned tick=0;tick<5;++tick) { state=sw::Update(type,state,input[tick],false); Check(state.state==expected[type][tick],"Switch transition sequence"); }
        const auto blocked=sw::Update(type,{0,false},true,true,true);
        Check(blocked.state==0 && !blocked.pressed,"Blocked hit preserves edge and state");
    }
    Check(sw::Update(3,{1,true},false,true).state==2,"Interlock tests previous work even on release");
    sw::Switch hold({}, {}, {1}); hold.Step(Motions({-1e8f,0,0},{1e8f,0,0}),false,false);
    Check(hold.Snapshot().logic.state==2,"Fast crossing contacts switch");
    hold.Step(std::nullopt,false,false); Check(hold.Snapshot().logic.state==0,"Missing sample releases touch switch");
    for(unsigned role=0;role<3;++role) {
        auto motion=Motions({100,0,0},{100,0,0}); motion[role]={{-20,0,0},{20,0,0}};
        hold.Step(motion,false,false); Check(hold.Snapshot().logic.state==2,"Every formation member operates switches");
    }
    hold.Step(Motions({-1e8f,4.001f,0},{1e8f,4.001f,0}),false,false);
    Check(hold.Snapshot().logic.state==0,"Very long near miss stays outside plate");
    sw::Switch tilted({}, {0,0,16384}, {1}); tilted.Step(Motions({-2,0,0},{-2,0,0}),false,false);
    Check(tilted.Snapshot().logic.state==2,"Oriented box uses placed normal");
    tilted.Step(Motions({2,0,0},{2,0,0}),false,false); Check(tilted.Snapshot().logic.state==0,"Rotated underside excluded");
    auto invalid=Motions(); invalid[2].after[0]=std::numeric_limits<float>::quiet_NaN();
    Reject([&]{hold.Step(invalid,false,false);}); Check(hold.Snapshot().logic.state==0,"Validate entire sample before changing state");
    for(unsigned field:{0u,1u,3u}) { std::array<std::uint8_t,32> p{}; p[field]=255; Reject([&]{sw::Decode(p);}); }
    Reject([]{sw::Update(4,{},true,true);}); Reject([]{sw::Switch bad({}, {}, {},-1);});
}
void Activation() {
    // Creation/task order is placement order: the switch publishes before its consumers.
    Stage s(Layout({{5},{3,10,0,{0,4,0}},{1}})); s.Tick();
    Check(s.set->ObserveRings().value.live.empty() && s.set->ObserveSprings().value.live.empty(),"Gated objects hidden before press");
    s.Tick(Motions());
    Check(s.Switch().logic.state==2 && s.set->ObserveGroup(10).value.all_set,"Press publishes to group");
    Check(s.set->ObserveRings().value.live.size()==1 && s.set->ObserveRings().value.counter.rings==0,"Ring becomes visible without activation-frame pickup");
    Check(s.set->ObserveSprings().value.total_launches==1,"Spring launches on activation frame");
    s.Tick(Motions()); Check(s.set->ObserveRings().value.counter.rings==1,"Ring collects next frame");
    s.Close();

    Stage reverse(Layout({{3,10,0,{0,4,0}},{1},{5}})); reverse.Tick(Motions());
    Check(reverse.set->ObserveRings().value.live.empty() && reverse.set->ObserveSprings().value.total_launches==0,
        "Earlier consumers see old switch work");
    reverse.Tick(Motions()); Check(reverse.set->ObserveRings().value.counter.rings==0 && reverse.set->ObserveSprings().value.total_launches==1,
        "Reverse order activation delayed one update");
    reverse.Tick(Motions()); Check(reverse.set->ObserveRings().value.counter.rings==1,"Delayed ring collects once"); reverse.Close();

    Stage latch(Layout({{5,10,1},{1}})); latch.Tick(Motions()); latch.Tick();
    Check(latch.Switch().logic.state==0 && latch.set->ObserveSprings().value.live.size()==1,"Activated spring stays visible after touch releases");
    Okay(latch.set->SetConditionBits(1,4),"Retire activated spring"); latch.Tick(); latch.Tick(); latch.Tick();
    Check(latch.set->Inspect(1).value.task_live && latch.set->ObserveSprings().value.live.empty(),"Recreated spring checks group again"); latch.Close();

    Stage reference(Layout({{5,20,1},{5,10,2,{30,0,0},{},1,20},{3,10,0,{30,4,0}}})); reference.Tick();
    Check(!reference.Switch(1).visible,"Reference switch starts hidden");
    auto both=Motions(); both[1]={{30,0,0},{30,0,0}}; reference.Tick(both);
    Check(reference.Switch(1).visible && reference.Switch(1).logic.state==0,"Reference activation skips its contact update");
    reference.Tick(Motions({30,0,0},{30,0,0}));
    Check(reference.Switch().logic.state==0 && reference.Switch(1).visible && reference.Switch(1).logic.state==2,
        "Reference visibility latches after source release"); reference.Close();
}
void Interlocks() {
    Stage s(Layout({{5,10,3,{-30,0,0}},{5,10,3,{0,0,0}},{5,10,3,{30,0,0}},{3,10,0,{0,20,0}}}));
    auto motion=Motions({-30,0,0},{-30,0,0}); motion[1]={{0,0,0},{0,0,0}}; motion[2]={{30,0,0},{30,0,0}};
    s.Tick(motion); Check(s.Switch(0).logic.state==1 && s.Switch(1).logic.state==1 && s.Switch(2).logic.state==1,
        "Each interlock initially sees its own old zero state");
    Check(s.set->ObserveRings().value.live.empty(),"Partial interlocks keep reward hidden");
    s.Tick(motion); Check(s.set->ObserveGroup(10).value.all_set && s.set->ObserveRings().value.live.size()==1,"Three member contacts complete interlock group");
    s.Tick(); Check(s.set->ObserveGroup(10).value.all_set,"Completed interlocks retain completion via published work"); s.Close();
    Stage partial(Layout({{5,10,3},{5,10,3,{40,0,0}}})); partial.Tick(Motions()); partial.Tick();
    Check(partial.Switch(0).logic.state==0 && partial.Switch(1).logic.state==0,"Uncompleted interlock releases"); partial.Close();
}
void Lifecycle() {
    Stage s(Layout({{5}})); s.Tick(Motions()); const auto original=s.set->Inspect(0).value;
    Check(original.live_factory==sr::StageFactory::Switch && original.original_work_bytes==20,"Native factory and work shape");
    Check(!s.set->ClearOriginalWork(0),"Live lease protects work");
    Okay(s.set->RecordPlayerPosition(0,{10000,0,0}),"Leave activation range"); s.Tick(); s.Tick();
    Check(s.set->ObserveSwitches().value.live.empty() && s.set->ObserveGroup(10).value.all_set,"Unloaded switch work still participates");
    Okay(s.set->RecordPlayerPosition(0,{}),"Return to switch"); s.Tick();
    Check(s.Switch().logic.state==2 && s.set->Inspect(0).value.task!=original.task,"Fresh lease restores latch state");
    Check(!s.tasks.RequestKill(original.task),"Old task handle cannot kill recreated switch");
    Okay(s.set->SetConditionBits(0,0x14),"Reset on destruction"); s.Tick(); s.Tick(); s.Tick();
    Check(s.Switch().logic.state==0,"Reset flag clears persistent switch state");
    Okay(s.set->SetEnd(0),"End live switch"); s.Tick(Motions());
    Check(!s.set->Snapshot().value.work_bytes && s.set->Inspect(0).value.task_live,"Live SetEnd holds lease safely without work"); s.Close();

    Stage fail(Layout({{5}})); const auto before=fail.set->Inspect(0).value.condition_words;
    fail.services->FailNextAllocation(); fail.Tick(Motions(),false);
    Check(!fail.set->Snapshot().value.work_bytes && !fail.set->Snapshot().value.reserved_slots &&
        fail.set->Inspect(0).value.condition_words==before,"Allocation failure rolls back switch work and flags");
    fail.services->PermitAllocations(); fail.Tick(Motions()); Check(fail.Switch().logic.state==2,"Retry succeeds once"); fail.Close();
    sr::Config limits; limits.max_work_bytes_per_slot=19; limits.max_total_work_bytes=19;
    Stage bounded(Layout({{5}}),limits); bounded.Tick(std::nullopt,false);
    Check(bounded.set->ObserveGenerator().value.status.error==sr::Error::WorkLimit && !bounded.set->Snapshot().value.work_bytes,
        "Switch work limit checked before reservation"); bounded.Close();
    limits.max_work_bytes_per_slot=20; limits.max_total_work_bytes=20;
    Stage total(Layout({{5},{5}}),limits); total.Tick(Motions(),false);
    Check(total.set->Snapshot().value.work_bytes==20 && total.set->Snapshot().value.live_tasks==1 &&
        !total.set->Inspect(1).value.reserved && !total.set->ObserveGroup(10).value.all_set,
        "Total work limit preserves first switch and leaves missing second work unsatisfied"); total.Close();
    for(unsigned mode=0;mode<4;++mode) {
        auto b=Layout({{5}});
        if(mode==0) Word(b,44,0); else b[0x18000+40+(mode==3?3:mode-1)]=255;
        Stage invalid(b); invalid.Tick(std::nullopt,false);
        Check(invalid.set->ObserveGenerator().value.status.error==sr::Error::InvalidObjectParameters &&
            !invalid.set->Snapshot().value.work_bytes,"Malformed settings leave no task or work"); invalid.Close();
    }
}
void Vectors(const std::filesystem::path& output) {
    std::ofstream out(output); out<<'['; bool first=true;
    for(unsigned type=0;type<4;++type) for(int state=0;state<3;++state)
    for(bool pressed:{false,true}) for(bool contact:{false,true}) for(bool group:{false,true}) for(int blocked=0;blocked<3;++blocked) {
        const auto result=sw::Update(type,{state,pressed},contact,group,blocked!=0);
        out<<(first?"":",")<<"["<<type<<','<<state<<','<<pressed<<','<<contact<<','<<group<<','<<blocked<<','<<result.state<<','<<result.pressed<<']'; first=false;
    }
    out<<']'; if(!out) throw std::runtime_error("Writing native switch vectors failed");
}
void Demo(const std::filesystem::path& path,unsigned team) {
    const auto start=port::stage_locator::LookupStart(2,static_cast<std::uint8_t>(team));
    if(!start) throw std::invalid_argument("Team 0..3 required");
    const auto basis=port::stage_spring::Orientation({0,start->yaw,0});
    const auto at=[&](float ahead,float y) { auto p=port::stage_spring::TransformVector(basis,{0,0,ahead}); return sw::Point{start->x+p[0],y,start->z+p[2]}; };
    Write(path,Layout({{5,10,2,at(24,5),{0,start->yaw,0}}, {3,10,0,at(40,9)}, {1,10,0,at(64,5),{0,start->yaw,0}}}));
}
void Original(const std::filesystem::path& directory) {
    std::size_t placements=0; std::array<std::size_t,4> types{};
    for(const auto& file:std::filesystem::directory_iterator(directory)) {
        const auto name=file.path().filename().wstring();
        if(!file.is_regular_file() || name.empty() || name[0]!=L's' || file.path().extension()!=L".bin" ||
            (name.find(L"_P")==std::wstring::npos && name.find(L"_DB")==std::wstring::npos)) continue;
        const auto read=port::set_layout::ReadFile(file.path()); Check(read.ok,"Parse original switch layout");
        for(const auto& raw:read.layout.raw_slots) {
            if(raw[40]!=0 || raw[41]!=5 || !(raw[27]&1)) continue;
            const unsigned misc=(unsigned(raw[44])<<24)|(unsigned(raw[45])<<16)|(unsigned(raw[46])<<8)|raw[47];
            Check(misc && misc<read.layout.misc_records.size(),"Original switch has settings");
            const auto& payload=read.layout.misc_records[misc].bytes;
            const auto parameters=sw::Decode(payload);
            // Isolate original transform/settings, replacing only flags and the
            // file-local settings index. This is not whole-layout simulation.
            auto b=Layout({{5}}); std::copy(raw.begin(),raw.end(),b.begin());
            Word(b,24,1); Word(b,28,0); Word(b,32,1); Word(b,36,0); Word(b,44,1);
            std::copy(payload.begin(),payload.end(),b.begin()+0x18000+40);
            Stage stage(b);
            const auto record=stage.set->Inspect(0).value;
            Check(record.consumed_placement.has_value(),"Original switch position decoded");
            const auto& p=record.consumed_placement->position;
            Okay(stage.set->RecordPlayerPosition(0,p),"Move to original switch");
            if(parameters.reference) throw std::runtime_error("Original audit needs a referenced group fixture");
            stage.Tick(Motions({p.x,p.y,p.z},{p.x,p.y,p.z}));
            Check(stage.Switch().logic.state==(parameters.type==3?1:2),"Original transform responds at its contact origin");
            stage.Tick(Motions({p.x,p.y,p.z},{p.x,p.y,p.z}));
            Check(stage.Switch().logic.state==2,"Original settings complete while held");
            stage.Tick();
            const auto saved=parameters.type==1?0:2;
            Check(stage.Switch().logic.state==saved,"Original settings release correctly");
            Okay(stage.set->SetConditionBits(0,4),"Unload original switch"); stage.Tick(); stage.Tick(); stage.Tick();
            Check(stage.Switch().logic.state==saved,"Original switch restores retained work");
            stage.Close(); ++placements; ++types[parameters.type];
        }
    }
    Check(placements>0,"Nonempty original switch audit");
    std::cout<<placements<<" original switch placements: "<<types[0]<<" alternate, "<<types[1]<<" touch, "
        <<types[2]<<" once, "<<types[3]<<" interlock; isolated transforms/settings/contact/restore passed\n";
}
}
int wmain(int argc,wchar_t** argv) {
    try {
        if(argc==3 && std::wstring(argv[1])==L"--vectors") { Vectors(argv[2]); return 0; }
        if(argc==4 && std::wstring(argv[1])==L"--write-layout") { Demo(argv[2],static_cast<unsigned>(std::stoul(argv[3]))); return 0; }
        if(argc==3 && std::wstring(argv[1])==L"--original") { Original(argv[2]); std::cout<<checks<<" original switch checks passed\n"; return 0; }
        if(argc!=1) throw std::invalid_argument("Unexpected switch test options");
        Logic(); Groups(); Activation(); Interlocks(); Lifecycle();
        std::cout<<checks<<" switch and activation checks passed\n"; return 0;
    } catch(const std::exception& e) { std::cerr<<"Switch checks failed after "<<checks<<": "<<e.what()<<'\n'; return 1; }
}
