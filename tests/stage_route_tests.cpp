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
void Deck(port::collision::Resource& r,float x0,float x1,float z0,float z1,float y0=0,float y1=0) {
    const float slope=(y1-y0)/(z1-z0),scale=std::sqrt(1+slope*slope);
    Quad(r,{{{x0,y0,z0},{x0,y1,z1},{x1,y1,z1},{x1,y0,z0}}},{0,1/scale,-slope/scale});
}
port::collision::Resource RouteAt(Vec3 origin,int yaw,bool walls) {
    port::collision::Resource r;
    Deck(r,-40,40,-40,24); Deck(r,walls?-10.f:-4.f,walls?10.f:4.f,24,70); Deck(r,-10,82,60,80);
    Deck(r,62,82,80,130,0,12.5f); Deck(r,50,100,130,180,12.5f,12.5f);
    if(walls) {
        Quad(r,{{{-10,0,24},{-10,30,24},{-10,30,80},{-10,0,80}}},{1,0,0});
        Quad(r,{{{10,0,24},{10,30,24},{10,30,60},{10,0,60}}},{-1,0,0});
        Quad(r,{{{10,0,60},{82,0,60},{82,30,60},{10,30,60}}},{0,0,1});
        Quad(r,{{{-10,0,80},{62,0,80},{62,30,80},{-10,30,80}}},{0,0,-1});
        Quad(r,{{{62,0,80},{62,40,80},{62,40,130},{62,12.5f,130}}},{1,0,0});
        Quad(r,{{{82,0,60},{82,40,60},{82,40,130},{82,12.5f,130}}},{-1,0,0});
    }
    const double angle=yaw*(6.2831853071795864769/65536.0),s=std::sin(angle),c=std::cos(angle);
    for(auto& p:r.positions) { const float x=p[0],z=p[2]; p={origin.x+static_cast<float>(x*c+z*s),origin.y+p[1],origin.z+static_cast<float>(z*c-x*s)}; }
    for(auto& p:r.polygons) { const float x=p.normal[0],z=p.normal[2]; p.normal={static_cast<float>(x*c+z*s),p.normal[1],static_cast<float>(z*c-x*s)}; }
    return r;
}
void WalkRoutes() {
    for(bool walls:{false,true}) for(const auto origin:{Vec3{},Vec3{-560,5,-10060}})
    for(int yaw:{0,0x4000,0x8000,0xc000}) for(int leader=0;leader<3;++leader) {
        const Ground ground(RouteAt(origin,yaw,walls));
        Team team({origin.x,origin.y,origin.z,yaw,leader,0,0},&ground);
        const double angle=yaw*(6.2831853071795864769/65536.0),s=std::sin(angle),c=std::cos(angle);
        const auto forward=[&](Vec3 p) { return (p.x-origin.x)*s+(p.z-origin.z)*c; };
        const auto side=[&](Vec3 p) { return (p.x-origin.x)*c-(p.z-origin.z)*s; };
        unsigned leg=0,settled=0;
        for(unsigned tick=0;tick<400;++tick) {
            const auto before=team.Snapshot(); const auto p=before.positions[leader];
            if(leg==0 && forward(p)>=70) ++leg;
            if(leg==1 && side(p)>=72) ++leg;
            if(leg==2 && forward(p)>=158) ++leg;
            team.Step(leg==1?Pad(72,0):leg<3?Pad(0,72):Pad());
            const auto& state=team.Snapshot();
            Check(!state.void_recoveries && !state.body_limits,"Route must not recover or exhaust the body solver");
            for(unsigned role=0;role<3;++role) {
                const auto q=state.positions[role];
                if(!state.grounded[role]) { std::cerr<<"Unsupported tick="<<tick<<" role="<<role<<" pos="<<q.x<<","<<q.y<<","<<q.z<<" before="<<before.positions[role].x<<","<<before.positions[role].y<<","<<before.positions[role].z<<" active="<<state.following_route[role]<<"\n"; }
                Check(state.grounded[role] && state.ground_polygon[role].has_value(),"Each member keeps support around both corners and on the ramp");
                const auto floor=port::collision_query::Segment(ground.Resource(),{q.x,q.y+.1f,q.z},{0,-.2f,0});
                Check(floor.ok && floor.hit && std::abs(floor.contact[1]-q.y)<.001f,"Route foot agrees with an exhaustive triangle query");
                if(before.following_route[role] && state.following_route[role])
                    Check(std::hypot(q.x-before.positions[role].x,q.z-before.positions[role].z)<3.01f,"Route travel is bounded without teleporting");
            }
            if(leg==3 && ++settled==80) break;
        }
        const auto& state=team.Snapshot();
        std::cout<<"Route walls="<<walls<<" yaw="<<yaw<<" leader="<<leader<<" origin="<<origin.z; for(unsigned role=0;role<3;++role) std::cout<<" ["<<side(state.positions[role])<<","<<state.positions[role].y<<","<<forward(state.positions[role])<<" route="<<state.route_ticks[role]<<" wait="<<state.route_wait_ticks[role]<<"]"; std::cout<<"\n";
        if(walls) Check(state.route_ticks[0]+state.route_ticks[1]+state.route_ticks[2]>0,"Blocked formation uses the leader route");
        Check(leg==3 && settled==80,"Leader completed both turns and the rising walkway");
        for(unsigned role=0;role<3;++role) {
            const auto p=state.positions[role];
            Check(forward(p)>130 && std::abs(p.y-origin.y-12.5f)<.001f,"Every member reaches the raised final platform");
            Check(!state.following_route[role],"Companions rejoin their formation after the obstruction");
            if(walls && leader!=2 && role!=static_cast<unsigned>(leader)) Check(state.route_ticks[role]>0,"Wide formations route both companions around walls");
        }
    }
}
void BoundedHistory() {
    port::collision::Resource r; Deck(r,-100,100,-100,4000);
    const Ground flat(std::move(r)); Team team({0,0,0,0,0,0,0},&flat);
    for(unsigned i=0;i<1000;++i) team.Step(Pad(0,72));
    Check(team.Snapshot().route_points==512,"Leader history has a fixed capacity through rollover");
    for(unsigned i=0;i<600;++i) team.Step({});
    Check(team.Snapshot().route_points==512,"Standing does not consume or overflow history");
    team.Step(Pad(0,0,port::input::kButtonY));
    Check(team.Snapshot().route_points==1,"Handoff discards the previous leader route");
    auto lost=Pad(); lost.error=-1; team.Step(lost);
    Check(team.Snapshot().route_points==0,"Lost input discards the route");
    team.Step({}); team.LaunchSpring(0,{{0,5,0},8});
    Check(team.Snapshot().route_points==0,"Spring launch discards the route");
}
void DisconnectedLevels() {
    port::collision::Resource r;
    Deck(r,-40,40,-40,12); Deck(r,-40,40,12,240,-20,-20);
    const Ground ground(std::move(r)); Team team({0,0,0,0,0,0,0},&ground);
    for(unsigned tick=0;tick<70;++tick) {
        team.Step(Pad(0,72));
        const auto& s=team.Snapshot();
        Check(!s.void_recoveries,"Stepping to a lower floor is not a void recovery");
        for(unsigned role=1;role<3;++role)
            Check(s.grounded[role] && s.positions[role].y==0 && s.positions[role].z<=12,
                  "Companions hold at an unsupported drop instead of following a lower-level anchor");
    }
    const auto held=team.Snapshot();
    Check(held.grounded[0] && held.positions[0].y==-20,"Leader reaches the separate lower floor");
    for(unsigned tick=0;tick<600;++tick) team.Step({});
    const auto& s=team.Snapshot();
    for(unsigned role=1;role<3;++role) {
        Check(s.route_wait_ticks[role]>=600 && s.following_route[role],"Unavailable ground route waits with finite work");
        Check(s.positions[role].x==held.positions[role].x && s.positions[role].z==held.positions[role].z,
              "Waiting cannot teleport or creep into the gap");
    }
    auto lost=Pad(); lost.error=-1; team.Step(lost);
    Check(team.Snapshot().route_points==0 && team.Snapshot().grounded[1] && team.Snapshot().grounded[2],
          "Losing input clears history without releasing companions over an edge");
}
void RolloverRoute() {
    auto r=RouteAt({0,0,1500},0,true);
    Deck(r,-40,40,-40,1500);
    const Ground ground(std::move(r)); Team team({0,0,0,0,0,0,0},&ground);
    for(unsigned i=0;i<1000;++i) team.Step(Pad(0,72));
    Check(team.Snapshot().route_points==512,"Long approach rolls over route storage before the obstruction");
    for(unsigned tick=0;tick<234;++tick) {
        team.Step(tick<47?Pad(0,72):tick<95?Pad(72,0):tick<154?Pad(0,72):Pad());
        const auto& s=team.Snapshot();
        Check(s.route_points==512 && !s.void_recoveries && !s.body_limits,"Wrapped route remains bounded through both corners");
        for(unsigned role=0;role<3;++role) Check(s.grounded[role],"Wrapped anchors retain foot support");
    }
    const auto& s=team.Snapshot();
    for(unsigned role=1;role<3;++role)
        Check(s.route_ticks[role]>0 && !s.following_route[role] && s.positions[role].z>1630 && s.positions[role].y==12.5f,
              "Companions route and return to formation after history rollover");
    team.Step(Pad(0,0,port::input::kButtonA));
    Check(team.Snapshot().route_points==0,"Leader jump clears grounded route anchors");
    team.Step({}); team.Step(Pad(0,0,port::input::kButtonX)); team.Step({});
    team.Step(Pad(0,0,port::input::kButtonB));
    Check(team.Snapshot().action==port::stage_team::Action::Flight && team.Snapshot().route_points==0,
          "Airborne handoff and flight cannot replay grounded anchors");
}
void WriteRoute(const std::filesystem::path& directory, int team) {
    const auto locator=port::stage_locator::LookupStart(2,team);
    if(!locator) throw std::runtime_error("Course requires a Seaside Hill team 0..3");
    const auto r=RouteAt({locator->x,5,locator->z},locator->yaw,true);
    const auto count=r.polygons.size();
    const std::size_t header=0x28, node=header+count*2, polygons=node+0x20, positions=polygons+count*0x20;
    std::vector<std::uint8_t> bytes(positions+r.positions.size()*12);
    const auto u16=[&](std::size_t at,std::uint16_t value) {
        bytes.at(at)=static_cast<std::uint8_t>(value>>8); bytes.at(at+1)=static_cast<std::uint8_t>(value);
    };
    const auto u32=[&](std::size_t at,std::uint32_t value) {
        for(unsigned i=0;i<4;++i) bytes.at(at+i)=static_cast<std::uint8_t>(value>>(24-i*8));
    };
    const auto f32=[&](std::size_t at,float value) { std::uint32_t word; std::memcpy(&word,&value,4); u32(at,word); };
    u32(0,static_cast<std::uint32_t>(bytes.size())); u32(4,static_cast<std::uint32_t>(node));
    u32(8,static_cast<std::uint32_t>(polygons)); u32(12,static_cast<std::uint32_t>(positions));
    f32(16,locator->x); f32(20,5); f32(24,locator->z); f32(28,512);
    u16(34,static_cast<std::uint16_t>(count)); u16(36,r.header.position_count); u16(38,1); u16(node+14,static_cast<std::uint16_t>(count)); u32(node+16,header);
    for(unsigned i=0;i<count;++i) {
        u16(header+i*2,static_cast<std::uint16_t>(i));
        for(unsigned k=0;k<3;++k) { u16(polygons+i*32+k*2,r.polygons[i].indices[k]); u16(polygons+i*32+6+k*2,0xffff); }
        for(unsigned k=0;k<3;++k) f32(polygons+i*32+12+k*4,r.polygons[i].normal[k]);
    }
    for(std::size_t i=0;i<r.positions.size();++i) for(unsigned k=0;k<3;++k) f32(positions+i*12+k*4,r.positions[i][k]);
    const auto decoded=port::collision::ReadMemory(bytes.data(),bytes.size());
    Check(decoded.ok,"Serialized ground route course must decode");
    std::filesystem::create_directories(directory);
    std::ofstream floor(directory/L"course.cl",std::ios::binary);
    floor.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
    floor.close(); if(!floor) throw std::runtime_error("Writing ground route collision failed");
    // Empty base SET layer: the stage loop runs without scripted objects.
    const std::vector<char> empty(port::set_layout::kMiscOffset);
    std::ofstream layout(directory/L"s01_PB.bin",std::ios::binary);
    layout.write(empty.data(),static_cast<std::streamsize>(empty.size()));
    layout.close(); if(!layout) throw std::runtime_error("Writing empty ground route layout failed");
}
}
int wmain(int argc,wchar_t** argv) {
    try {
        if(argc==4 && std::wstring(argv[1])==L"--write-course") {
            const std::wstring team=argv[3];
            if(team.size()!=1 || team[0]<L'0' || team[0]>L'3') throw std::runtime_error("Team must be 0..3");
            WriteRoute(argv[2],team[0]-L'0'); return 0;
        }
        if(argc!=1) throw std::runtime_error("Usage: stage_route_tests [--write-course directory team]");
        WalkRoutes(); BoundedHistory(); DisconnectedLevels(); RolloverRoute();
        std::cout<<checks<<" ground-route checks passed\n"; return 0;
    } catch(const std::exception& e) { std::cerr<<"Ground route failed after "<<checks<<": "<<e.what()<<'\n'; return 1; }
}

