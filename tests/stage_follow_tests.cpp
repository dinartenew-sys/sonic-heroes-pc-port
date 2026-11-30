#include "port/stage_team.hpp"
#include "port/stage_ground.hpp"
#include "port/collision_query.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using port::stage_team::Team;
using port::stage_ground::Ground;
using port::set_runtime::Vec3;
using Point=std::array<float,3>;
int checks=0;
void Check(bool value,const char* why) { ++checks; if(!value) throw std::runtime_error(why); }
port::input::PadStatus Pad(int x=0,int y=0,std::uint16_t buttons=0) {
    port::input::PadStatus p; p.stick_x=static_cast<std::int8_t>(x); p.stick_y=static_cast<std::int8_t>(y); p.buttons=buttons; return p;
}
void Quad(port::collision::Resource& r,std::array<Point,4> points,Point normal={0,1,0}) {
    const auto first=static_cast<std::uint16_t>(r.positions.size());
    for(const auto& point:points) {
        if(r.positions.empty()) r.bounds_min=r.bounds_max=point;
        for(unsigned k=0;k<3;++k) { r.bounds_min[k]=(std::min)(r.bounds_min[k],point[k]); r.bounds_max[k]=(std::max)(r.bounds_max[k],point[k]); }
        r.positions.push_back(point);
    }
    for(auto indices:{std::array<unsigned,3>{0,1,2},{0,2,3}}) {
        port::collision::Polygon p;
        for(unsigned k=0;k<3;++k) p.indices[k]=static_cast<std::uint16_t>(first+indices[k]);
        p.normal=normal; r.polygons.push_back(p);
    }
    r.header.position_count=static_cast<std::uint16_t>(r.positions.size());
    r.header.polygon_count=static_cast<std::uint16_t>(r.polygons.size());
}
void Floor(port::collision::Resource& r,float z0,float z1,float y=0) {
    Quad(r,{{{-64,y,z0},{-64,y,z1},{64,y,z1},{64,y,z0}}});
}
port::collision::Resource Course() {
    port::collision::Resource r; Floor(r,-64,12); Floor(r,30,75); Floor(r,93,180); return r;
}
port::collision::Resource CourseAt(Vec3 origin,int yaw) {
    auto r=Course();
    const double angle=yaw*(6.2831853071795864769/65536.0);
    for(std::size_t i=0;i<r.positions.size();++i) {
        auto& p=r.positions[i]; const auto x=p[0],z=p[2];
        p={origin.x+static_cast<float>(x*std::cos(angle)+z*std::sin(angle)),origin.y,
           origin.z+static_cast<float>(z*std::cos(angle)-x*std::sin(angle))};
        if(i==0) r.bounds_min=r.bounds_max=p;
        for(unsigned k=0;k<3;++k) { r.bounds_min[k]=(std::min)(r.bounds_min[k],p[k]); r.bounds_max[k]=(std::max)(r.bounds_max[k],p[k]); }
    }
    return r;
}
// Varied traversal: the same three leader speeds cross a course whose decks sit
// at three different heights. Each gap needs one controlled jump; the middle
// deck is raised four units and the final deck is lowered four, so a
// companion's delayed takeoff must hold while climbing onto one and descend
// onto the other. Forward distances are in stage units; side is the leader's
// right.
port::collision::Resource VariedCourse() {
    port::collision::Resource r;
    Floor(r,-64,12,0);     // start deck at Y=0
    Floor(r,30,75,4);      // middle deck, four units up
    Floor(r,93,180,-4);    // final deck, four units down
    return r;
}
port::collision::Resource VariedCourseAt(Vec3 origin,int yaw) {
    auto r=VariedCourse();
    const double angle=yaw*(6.2831853071795864769/65536.0);
    for(std::size_t i=0;i<r.positions.size();++i) {
        auto& p=r.positions[i]; const auto x=p[0],y=p[1],z=p[2];
        p={origin.x+static_cast<float>(x*std::cos(angle)+z*std::sin(angle)),
           origin.y+y,
           origin.z+static_cast<float>(z*std::cos(angle)-x*std::sin(angle))};
        if(i==0) r.bounds_min=r.bounds_max=p;
        for(unsigned k=0;k<3;++k) { r.bounds_min[k]=(std::min)(r.bounds_min[k],p[k]); r.bounds_max[k]=(std::max)(r.bounds_max[k],p[k]); }
    }
    return r;
}
void VariedRoutes() {
    for(const auto origin:{Vec3{},Vec3{-560,5,-10060}}) for(int yaw:{0,0x4000,0x8000,0xc000})
    for(int leader=0;leader<3;++leader) {
        const Ground ground(VariedCourseAt(origin,yaw));
        Team t({origin.x,origin.y,origin.z,yaw,leader,0,0},&ground);
        const double angle=yaw*(6.2831853071795864769/65536.0);
        const auto forward=[&](Vec3 p) { return static_cast<float>((p.x-origin.x)*std::sin(angle)+(p.z-origin.z)*std::cos(angle)); };
        const auto side=[&](Vec3 p) { return static_cast<float>((p.x-origin.x)*std::cos(angle)-(p.z-origin.z)*std::sin(angle)); };
        const float speed=leader==0?1.5f:leader==1?1.f:1.2f;
        bool jumped=false; unsigned completed=0;
        for(unsigned tick=0;tick<240;++tick) {
            const auto before=t.Snapshot();
            const float z=forward(before.positions[before.leader]);
            const bool start=before.grounded[before.leader] && !jumped &&
                ((completed==0 && z>=9-speed*.5f) || (completed==1 && z>=72-speed*.5f));
            if(start) jumped=true;
            t.Step(Pad(z<138?0:72,z<138?72:0,start?port::input::kButtonA:0));
            const auto& s=t.Snapshot();
            if(s.void_recoveries||s.body_limits)
                std::cerr<<"TRACE t="<<tick<<" yaw="<<yaw<<" L="<<leader
                          <<" pos0="<<s.positions[0].x<<","<<s.positions[0].y<<","<<s.positions[0].z
                          <<" pos1="<<s.positions[1].x<<","<<s.positions[1].y<<","<<s.positions[1].z
                          <<" g="<<(int)s.grounded[0]<<","<<(int)s.grounded[1]<<","<<(int)s.grounded[2]
                          <<" void="<<s.void_recoveries<<" lim="<<s.body_limits<<"\n";
            Check(s.void_recoveries==0 && s.body_limits==0,"Varied route stays out of the void and solver bounds");
            if(jumped && s.grounded[s.leader]) { ++completed; jumped=false; }
            if(z>=138 && side(s.positions[s.leader])>=28) break;
        }
        for(unsigned i=0;i<40;++i) t.Step({});
        const auto& s=t.Snapshot();
        const auto finalY=origin.y-4;
        Check(completed==2 && s.jumps==2,"Varied route issues two controlled jumps, one per gap");
        for(unsigned role=0;role<3;++role) {
            const auto p=s.positions[role];
            Check(s.grounded[role] && forward(p)>=93 && p.y==finalY,
                "Every member reaches the lowered final deck at the varied height");
            Check(s.companion_jumps[role]==(role==s.leader?0u:2u),"Each companion clears both gaps once per takeoff");
            Check(!s.pending_companion_jump[role],"Varied route has no stale jump request");
        }
    }
}
void BlockedCorridor() {
    // The straight forward lane is closed by a wall block on the z=64 seam;
    // everything to the right of it is open. The floor is continuous, so the
    // detour needs no jump: the leader drives forward until the block stalls it
    // (a wall contact, four units before the face), slides right into the open
    // lane and resumes forward. The whole formation cluster is carried into the
    // open side, so every companion clears the block by formation rather than
    // tunneling through the face.
    port::collision::Resource mesh;
    Floor(mesh,-64,148);
    Quad(mesh,{{{-64,0,64},{-64,8,64},{8,8,64},{8,0,64}}},{0,0,1});
    const Ground ground(std::move(mesh));
    for(int leader=0;leader<3;++leader) {
        Team t({0,0,0,0,leader,0,0},&ground);
        for(unsigned tick=0;tick<240;++tick) {
            const auto& lp=t.Snapshot().positions[t.Snapshot().leader];
            // Forward until the block stalls the leader, then right into the
            // open lane, then forward onto the far deck.
            t.Step(lp.z>=59.5f&&lp.x<30?Pad(72,0,0):Pad(0,72,0));
            const auto& s=t.Snapshot();
            if(s.void_recoveries||s.body_limits)
                std::cerr<<"CORRIDOR t="<<tick<<" L="<<leader
                          <<" lead="<<s.positions[s.leader].x<<","<<s.positions[s.leader].z
                          <<" p1="<<s.positions[1].x<<","<<s.positions[1].z
                          <<" p2="<<s.positions[2].x<<","<<s.positions[2].z
                          <<" wall="<<s.wall_contacts[s.leader]
                          <<" void="<<s.void_recoveries<<" lim="<<s.body_limits<<"\n";
            Check(s.void_recoveries==0 && s.body_limits==0,"Corridor detour avoids void recovery and solver bounds");
            if(s.positions[s.leader].z>100) break;
        }
        for(unsigned i=0;i<60;++i) t.Step({});
        const auto& s=t.Snapshot();
        Check(s.positions[s.leader].z>100 && s.grounded[s.leader] && s.wall_contacts[s.leader]>0,
            "Leader detours right around the blocked lane");
        for(unsigned role=0;role<3;++role)
            Check(s.grounded[role] && s.positions[role].z>80 && !s.pending_companion_jump[role],
                "Companions follow the detour onto the far deck");
    }
}
void LedgeLevels() {
    // The main floor (Y=0) ends at z=32; a raised ledge (Y=4) starts at z=44,
    // across a twelve-unit gap. Running forward and issuing one jump carries
    // the whole team over the gap and up onto the ledge, so a single supported
    // transfer lifts every member to the new height. Forward is held through
    // the flight so the air momentum clears the gap.
    port::collision::Resource mesh;
    Floor(mesh,-64,32,0);    // main floor at Y=0, ends at z=32
    Floor(mesh,44,200,4);    // raised ledge at Y=4, across the gap
    const Ground ground(std::move(mesh));
    Team t({0,0,0,0,0,0,0},&ground);
    bool jumped=false;
    for(unsigned tick=0;tick<160;++tick) {
        const auto before=t.Snapshot();
        const bool trigger=before.grounded[before.leader] && !jumped &&
            before.positions[before.leader].z>=24;
        if(trigger) jumped=true;
        t.Step(Pad(0,72,trigger?port::input::kButtonA:0));
        const auto& s=t.Snapshot();
        if(s.void_recoveries||s.body_limits)
            std::cerr<<"LEDGE t="<<tick
                     <<" pos0="<<s.positions[0].x<<","<<s.positions[0].y<<","<<s.positions[0].z
                     <<" pos1="<<s.positions[1].x<<","<<s.positions[1].y<<","<<s.positions[1].z
                     <<" pos2="<<s.positions[2].x<<","<<s.positions[2].y<<","<<s.positions[2].z
                     <<" g="<<(int)s.grounded[0]<<","<<(int)s.grounded[1]<<","<<(int)s.grounded[2]
                     <<" void="<<s.void_recoveries<<" lim="<<s.body_limits<<"\n";
        Check(s.void_recoveries==0 && s.body_limits==0,"Ledge transfer stays out of the void and solver bounds");
        if(jumped && s.grounded[0]&&s.grounded[1]&&s.grounded[2]&&s.positions[0].y==4) break;
    }
    for(unsigned i=0;i<40;++i) t.Step({});
    const auto& s=t.Snapshot();
    Check(s.jumps==1,"Ledge transfer issues one controlled jump");
    for(unsigned role=0;role<3;++role) {
        const auto p=s.positions[role];
        Check(s.grounded[role] && p.y==4 && p.z>=44,
            "Every member lands on the raised ledge");
        Check(s.companion_jumps[role]==(role==s.leader?0u:1u) && !s.pending_companion_jump[role],
            "Companions clear the ledge gap without stale requests");
    }
}
void Routes() {
    for(const auto origin:{Vec3{},Vec3{-560,5,-10060}}) for(int yaw:{0,0x4000,0x8000,0xc000})
    for(int leader=0;leader<3;++leader) {
        const Ground ground(CourseAt(origin,yaw));
        Team t({origin.x,origin.y,origin.z,yaw,leader,0,0},&ground);
        const double angle=yaw*(6.2831853071795864769/65536.0);
        const auto forward=[&](Vec3 p) { return static_cast<float>((p.x-origin.x)*std::sin(angle)+(p.z-origin.z)*std::cos(angle)); };
        const auto side=[&](Vec3 p) { return static_cast<float>((p.x-origin.x)*std::cos(angle)-(p.z-origin.z)*std::sin(angle)); };
        const float speed=leader==0?1.5f:leader==1?1.f:1.2f;
        bool jumped=false; unsigned completed=0;
        for(unsigned tick=0;tick<240;++tick) {
            const auto before=t.Snapshot();
            const float z=forward(before.positions[before.leader]);
            const bool start=before.grounded[before.leader] && !jumped &&
                ((completed==0 && z>=9-speed*.5f) || (completed==1 && z>=72-speed*.5f));
            if(start) jumped=true;
            t.Step(Pad(z<138?0:72,z<138?72:0,start?port::input::kButtonA:0));
            const auto& s=t.Snapshot();
            if(jumped && s.grounded[s.leader]) { ++completed; jumped=false; }
            Check(s.void_recoveries==0 && s.body_limits==0,"Entire formation crosses both gaps without recovery or solver limit");
            if(z>=138 && side(s.positions[s.leader])>=28) break;
        }
        for(unsigned i=0;i<40;++i) t.Step({});
        const auto& s=t.Snapshot();
        Check(completed==2 && s.jumps==2,"Two controlled jumps, one per gap");
        for(unsigned role=0;role<3;++role) {
            Check(s.grounded[role] && forward(s.positions[role])>=93 && s.positions[role].y==origin.y,
                "Every member reaches final platform through rotated or translated routes");
            Check(s.companion_jumps[role]==(role==s.leader?0u:2u),"Each companion jumps once per leader takeoff");
            Check(!s.pending_companion_jump[role],"Completed route has no stale jump request");
        }
    }
}
void Cancellation() {
    port::collision::Resource mesh; Floor(mesh,-128,256); const Ground ground(std::move(mesh));
    constexpr auto a=port::input::kButtonA;
    for(unsigned reason=0;reason<4;++reason) {
        Team t({0,0,0,0,0,0,0},&ground); t.Step(Pad(0,72,a));
        Check(t.Snapshot().pending_companion_jump[1] && !t.Snapshot().companion_jumps[1],"Running jump waits for companion takeoff");
        if(reason==0) t.Step(Pad(0,0,port::input::kButtonX));
        if(reason==1) { auto lost=Pad(); lost.error=-1; t.Step(lost); }
        if(reason==2) { t.LaunchSpring(0,{{0,5,0},8}); t.Step({}); }
        if(reason==3) for(unsigned i=0;i<100;++i) t.Step({});
        for(unsigned role=0;role<3;++role) Check(!t.Snapshot().pending_companion_jump[role],"Cancelled/expired request never remains queued");
        const auto counts=t.Snapshot().companion_jumps;
        for(unsigned i=0;i<40;++i) t.Step(Pad(0,72));
        Check(t.Snapshot().companion_jumps==counts,"Cancelled cue cannot fire on later travel through takeoff");
    }
    Team stationary({0,0,0,0,0,0,0},&ground); stationary.Step(Pad(0,0,a));
    for(unsigned role=0;role<3;++role) Check(!stationary.Snapshot().grounded[role] && stationary.Snapshot().vertical_speed[role]>0,
        "Standing jump lifts all supported members");
    for(unsigned i=0;i<70;++i) stationary.Step(Pad(0,0,a));
    Check(stationary.Snapshot().jumps==1 && stationary.Snapshot().landings==3 && stationary.Snapshot().companion_jumps[1]==1,
        "Held jump does not retrigger companions after landing");
    stationary.Step({}); stationary.Step(Pad(0,0,a));
    Check(stationary.Snapshot().jumps==2 && stationary.Snapshot().companion_jumps[1]==2 &&
        stationary.Snapshot().companion_jumps[2]==2,"Rearmed standing jump lifts each companion once again");

    Team expired({0,0,0,0,0,0,0},&ground); expired.Step(Pad(0,72,a));
    for(unsigned i=0;i<88;++i) expired.Step({});
    Check(expired.Snapshot().pending_companion_jump[1] && expired.Snapshot().pending_companion_jump[2],
        "Unreached takeoff remains pending through tick 89");
    expired.Step({});
    Check(!expired.Snapshot().pending_companion_jump[1] && !expired.Snapshot().pending_companion_jump[2] &&
        !expired.Snapshot().companion_jumps[1] && !expired.Snapshot().companion_jumps[2],
        "Tick 90 expires the request without moving takeoff to the leader");

    Team flight({0,0,0,0,2,0,0},&ground); flight.Step(Pad(0,72,a));
    Check(flight.Snapshot().pending_companion_jump[0],"Flight role starts with a pending running jump");
    flight.Step(Pad(0,0,port::input::kButtonB));
    Check(flight.Snapshot().action==port::stage_team::Action::Flight &&
        !flight.Snapshot().pending_companion_jump[0] && !flight.Snapshot().pending_companion_jump[1],
        "Starting held flight clears pending takeoffs");

    port::collision::Resource levels; Floor(levels,-64,128,0); Floor(levels,-1,2,240);
    const Ground mixed(std::move(levels)); Team airborne({0,250,0,0,0,0,0},&mixed);
    airborne.Step(Pad(0,0,a));
    Check(airborne.Snapshot().jumps==1 && !airborne.Snapshot().companion_jumps[1] &&
        !airborne.Snapshot().companion_jumps[2] && airborne.Snapshot().vertical_speed[1]<0 &&
        airborne.Snapshot().vertical_speed[2]<0,"Already airborne companions cannot acquire another jump");

    Team recovered({0,0,0,0,0,0,0},&ground); recovered.Step(Pad(0,72,a));
    bool pending_before_recovery=false;
    for(unsigned i=0;i<89 && !recovered.Snapshot().void_recoveries;++i) {
        const auto pending=recovered.Snapshot().pending_companion_jump;
        recovered.Step(Pad(-72,0));
        if(recovered.Snapshot().void_recoveries) pending_before_recovery=pending[1]||pending[2];
    }
    Check(pending_before_recovery && recovered.Snapshot().void_recoveries==1 &&
        !recovered.Snapshot().pending_companion_jump[1] && !recovered.Snapshot().pending_companion_jump[2],
        "Void recovery clears a still-live takeoff request");
}
void AirSupport() {
    port::collision::Resource edge; Floor(edge,-64,.5f); Floor(edge,2,80,-50);
    const Ground brink(std::move(edge)); Team takeoff({0,0,0,0,0,0,0},&brink);
    takeoff.Step(Pad(0,72,port::input::kButtonA));
    Check(takeoff.Snapshot().jumps==1 && takeoff.Snapshot().vertical_speed[0]==3.25f &&
        takeoff.Snapshot().positions[0].y==3.25f && takeoff.Snapshot().positions[0].z==1.5f,
        "Jump starts from valid support before horizontal travel crosses the edge");
    // y(n)=3.5*n-.125*n*(n+1), z(n)=1.5*n. Tick 26 ends at
    // (39,3.25), tick 27 at (40.5,0): y=1.5 crosses z=39.807692.
    // Neither planar endpoint overlaps this four-hundredths-wide deck.
    port::collision::Resource r; Floor(r,-64,2); Floor(r,39.79f,39.83f,1.5f); Floor(r,2,80,-50);
    const Ground narrow(std::move(r)); Team t({0,0,0,0,0,0,0},&narrow);
    bool caught=false;
    for(unsigned tick=0;tick<30;++tick) {
        t.Step(Pad(0,72,tick==0?port::input::kButtonA:0));
        const auto& s=t.Snapshot();
        if(s.grounded[0] && s.ground_polygon[0] && *s.ground_polygon[0]>=2 && *s.ground_polygon[0]<4) {
            Check(std::abs(s.positions[0].z-39.807692f)<.0001f && std::abs(s.positions[0].y-1.5f)<.00001f,
                "Diagonal landing stops at the thin deck's actual crossing"); caught=true; break;
        }
    }
    Check(caught,"Ordinary airborne movement finds support between frame endpoints");
    port::collision::Resource room; Floor(room,-128,128);
    Quad(room,{{{8,0,-100},{8,50,-100},{8,50,100},{8,0,100}}},{-1,0,0});
    const Ground wall(std::move(room)); Team sliding({0,0,0,0,0,0,0},&wall);
    for(unsigned tick=0;tick<60;++tick) sliding.Step(Pad(72,72,tick==0?port::input::kButtonA:0));
    const auto& s=sliding.Snapshot();
    Check(s.wall_contacts[0] && s.positions[0].x<4.01f && s.positions[0].z>20 && s.grounded[0],
        "Airborne diagonal wall contact slides, descends and lands without sticking");
}
void AirPathOrdering() {
    // The 27th diagonal jump tick descends from 3.25 to zero. A wall clips
    // X partway through this tick; Z and gravity continue along the wall.
    const float stride=1.5f/std::sqrt(2.f), start=stride*26;
    const float crossing=start+stride*(1.75f/3.25f);
    for(unsigned scenario=0;scenario<3;++scenario) {
        const float wall_x=start+4+stride*(scenario==2?.8f:.4f);
        // 0: deck on the shortcut chord only, 1: deck on the actual slide,
        // 2: floor before a later wall contact that must not be reported.
        const float deck_x=scenario==0?start+.22f:scenario==1?wall_x-4-.003f:crossing;
        port::collision::Resource r; Floor(r,-64,2); Floor(r,2,100,-50);
        Quad(r,{{{deck_x-.025f,1.5f,crossing-.025f},{deck_x-.025f,1.5f,crossing+.025f},
                 {deck_x+.025f,1.5f,crossing+.025f},{deck_x+.025f,1.5f,crossing-.025f}}});
        Quad(r,{{{wall_x,-60,-100},{wall_x,60,-100},{wall_x,60,100},{wall_x,-60,100}}},{-1,0,0});
        const Ground ground(std::move(r)); Team t({0,0,0,0,0,0,0},&ground);
        for(unsigned tick=0;tick<27;++tick) t.Step(Pad(72,72,tick==0?port::input::kButtonA:0));
        const auto& s=t.Snapshot();
        if(scenario==0) Check(!s.grounded[0] && s.positions[0].y<.001f && s.wall_contacts[0]>0,
            "Wall slide cannot land on a deck reached only by the shortcut chord");
        else Check(s.grounded[0] && s.ground_polygon[0] && *s.ground_polygon[0]>=4 && *s.ground_polygon[0]<6 &&
            std::abs(s.positions[0].z-crossing)<.001f && std::abs(s.positions[0].y-1.5f)<.001f,
            "Descending slide stops on the first actual foot support");
        if(scenario==2) Check(!s.wall_contacts[0],"A landing discards later body contacts from the same proposed motion");
        Check(!s.body_limits && !s.void_recoveries,"Air path scenarios resolve without fallback");
    }
    port::collision::Resource r; Floor(r,-64,128);
    Quad(r,{{{-64,14,-64},{64,14,-64},{64,14,128},{-64,14,128}}},{0,-1,0});
    const Ground roof(std::move(r)); Team t({0,0,0,0,0,0,0},&roof);
    bool hit=false;
    for(unsigned tick=0;tick<50;++tick) {
        t.Step(Pad(0,72,tick==0?port::input::kButtonA:0));
        const auto& s=t.Snapshot();
        if(s.ceiling_contacts[0] && !hit) { hit=true; Check(s.vertical_speed[0]==0,"Moving ceiling contact stops the rise"); }
        Check(s.positions[0].y<6.001f && s.positions[0].z>tick*1.5f,
            "Ceiling slide retains free horizontal travel without passing the head through");
    }
    Check(hit && t.Snapshot().grounded[0] && !t.Snapshot().body_limits,
        "Moving head impact resumes gravity and lands");
}
// Authored fixtures only. The flat course uses three platforms with two gaps
// at each roster's source locator. No original collision bytes are copied.
void WriteCourseBytes(const port::collision::Resource& r, const port::stage_locator::Start& locator,
                      const std::filesystem::path& directory, bool varied) {
    constexpr std::size_t header=0x28, node=header+12, polygons=node+0x20, positions=polygons+6*0x20;
    const auto triangleCount=r.polygons.size();
    std::vector<std::uint8_t> bytes(positions+r.positions.size()*12);
    const auto u16=[&](std::size_t at,std::uint16_t value) {
        bytes.at(at)=static_cast<std::uint8_t>(value>>8); bytes.at(at+1)=static_cast<std::uint8_t>(value);
    };
    const auto u32=[&](std::size_t at,std::uint32_t value) {
        for(unsigned i=0;i<4;++i) bytes.at(at+i)=static_cast<std::uint8_t>(value>>(24-i*8));
    };
    const auto f32=[&](std::size_t at,float value) { std::uint32_t word; std::memcpy(&word,&value,4); u32(at,word); };
    u32(0,static_cast<std::uint32_t>(bytes.size())); u32(4,node); u32(8,polygons); u32(12,positions);
    f32(16,locator.x); f32(20,5); f32(24,locator.z); f32(28,512);
    u16(34,static_cast<std::uint16_t>(triangleCount)); u16(36,static_cast<std::uint16_t>(r.positions.size()));
    u16(38,1); u16(node+14,static_cast<std::uint16_t>(triangleCount)); u32(node+16,header);
    for(std::size_t i=0;i<triangleCount;++i) {
        u16(header+i*2,static_cast<std::uint16_t>(i));
        for(unsigned k=0;k<3;++k) { u16(polygons+i*32+k*2,r.polygons[i].indices[k]); u16(polygons+i*32+6+k*2,0xffff); }
        f32(polygons+i*32+16,1);
    }
    for(std::size_t i=0;i<r.positions.size();++i) for(unsigned k=0;k<3;++k) f32(positions+i*12+k*4,r.positions[i][k]);
    const auto decoded=port::collision::ReadMemory(bytes.data(),bytes.size());
    Check(decoded.ok,varied?"Serialized varied course must decode":"Serialized traversal course must decode");
    std::filesystem::create_directories(directory);
    const auto path=directory/(varied?L"varied.cl":L"course.cl");
    std::ofstream floor(path,std::ios::binary);
    floor.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    floor.close(); if(!floor) throw std::runtime_error("Writing traversal collision failed");
    const std::vector<char> empty(port::set_layout::kMiscOffset);
    std::ofstream layout(directory/L"s01_PB.bin",std::ios::binary);
    layout.write(empty.data(),static_cast<std::streamsize>(empty.size()));
    layout.close(); if(!layout) throw std::runtime_error("Writing empty traversal layout failed");
}
void WriteCourse(const std::filesystem::path& directory, int team) {
    const auto locator=port::stage_locator::LookupStart(2,team);
    if(!locator) throw std::runtime_error("Course requires a Seaside Hill team 0..3");
    WriteCourseBytes(CourseAt({locator->x,5,locator->z},locator->yaw),*locator,directory,false);
}
void WriteVariedCourse(const std::filesystem::path& directory, int team) {
    const auto locator=port::stage_locator::LookupStart(2,team);
    if(!locator) throw std::runtime_error("Varied course requires a Seaside Hill team 0..3");
    WriteCourseBytes(VariedCourseAt({locator->x,5,locator->z},locator->yaw),*locator,directory,true);
}
void OriginalRoutes(const std::filesystem::path& path, bool with_solids=false) {
    const auto read=port::collision::ReadFile(path);
    if(!read.ok) throw std::runtime_error(read.error);
    const Ground ground(read.resource);
    for(int roster=0;roster<4;++roster) {
        const auto start=port::stage_locator::LookupStart(2,roster);
        if(!start) throw std::runtime_error("Missing Seaside Hill locator");
        port::stage_solids::World solids;
        if (with_solids) solids.Insert({start->x+1000,start->y,start->z},{1,1,1});
        Team t(*start,&ground,static_cast<std::uint8_t>(roster),with_solids ? &solids : nullptr);
        for(unsigned tick=0;tick<205;++tick) {
            auto pad=Pad();
            if(tick>=50 && tick<142) pad.stick_y=72;
            if(tick>=142 && tick<163) pad.stick_x=72;
            if(tick==56 || tick==98) pad.buttons=port::input::kButtonA;
            if (with_solids) solids.Publish({});
            t.Step(pad);
            const auto& s=t.Snapshot();
            Check(!s.void_recoveries && !s.body_limits,"Original terrain route must not recover or exhaust the body solver");
            if(tick!=55 && tick!=96 && tick!=204) continue;
            for(unsigned role=0;role<3;++role) {
                const auto& p=s.positions[role];
                Check(s.grounded[role] && s.ground_polygon[role].has_value(),"Original terrain route reaches supported checkpoints");
                // A separate exhaustive policy runs the original primitive
                // across every stored polygon, without the host ground index.
                const auto query=port::collision_query::Segment(read.resource,{p.x,p.y+.1f,p.z},{0,-.2f,0});
                Check(query.ok && query.hit && query.tested_polygons==read.resource.polygons.size() &&
                    std::abs(query.contact[1]-p.y)<.001f,"Original terrain contact matches exhaustive polygon query");
            }
        }
        const auto& s=t.Snapshot();
        Check(s.jumps==2 && s.companion_jumps[1]==2 && s.companion_jumps[2]==2 &&
            !s.pending_companion_jump[1] && !s.pending_companion_jump[2],"Original terrain completes both requested team jumps");
        std::cout<<"Original Seaside roster "<<roster<<": 205 ticks, 2 leader/4 companion jumps, "<<s.landings<<" landings; feet";
        for(const auto& p:s.positions) std::cout<<" ["<<p.x<<','<<p.y<<','<<p.z<<']';
        std::cout<<'\n';
    }
}
}
int wmain(int argc,wchar_t** argv) {
    try {
        if(argc==4 && std::wstring(argv[1])==L"--write-course") {
            const std::wstring team=argv[3];
            if(team.size()!=1 || team[0]<L'0' || team[0]>L'3') throw std::runtime_error("Team must be 0..3");
            WriteCourse(argv[2],team[0]-L'0'); return 0;
        }
        if(argc==4 && std::wstring(argv[1])==L"--write-varied-course") {
            const std::wstring team=argv[3];
            if(team.size()!=1 || team[0]<L'0' || team[0]>L'3') throw std::runtime_error("Team must be 0..3");
            WriteVariedCourse(argv[2],team[0]-L'0'); return 0;
        }
        if(argc==3 && (std::wstring(argv[1])==L"--check-real" || std::wstring(argv[1])==L"--check-real-solids")) {
            OriginalRoutes(argv[2],std::wstring(argv[1])==L"--check-real-solids");
            std::cout<<checks<<" original terrain traversal checks passed\n"; return 0;
        }
        if(argc!=1) throw std::runtime_error(
            "Usage: stage_follow_tests [--write-course directory team | --write-varied-course directory team | --check-real collision.cl | --check-real-solids collision.cl]");
        Routes(); Cancellation(); AirSupport(); AirPathOrdering(); VariedRoutes(); BlockedCorridor(); LedgeLevels();
        std::cout<<checks<<" companion traversal checks passed\n"; return 0;
    }
    catch(const std::exception& e) { std::cerr<<"Traversal failed after "<<checks<<": "<<e.what()<<'\n'; return 1; }
}
