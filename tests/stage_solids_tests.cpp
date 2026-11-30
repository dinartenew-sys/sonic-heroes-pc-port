#include "port/stage_solids.hpp"
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using namespace port::stage_solids;
unsigned checks=0;
void Check(bool value,const char* message) { ++checks; if(!value) throw std::runtime_error(message); }
bool Near(float a,float b) { return std::abs(a-b)<.0001f; }
template<class F> void Reject(F f) {
    try { f(); } catch(const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid solid operation accepted");
}
void Ownership() {
    World w, foreign;
    const auto a=w.Insert({0,0,0},{2,1,2}), b=w.Insert({10,0,0},{2,1,2});
    const auto other=foreign.Insert({0,0,0},{2,1,2});
    Check(!w.Find(other) && !foreign.Find(a),"Foreign identities do not alias");
    Reject([&]{w.Publish({{a,{1,0,0}},{other,{2,0,0}}});});
    Check(w.Find(a)->current==Vector{} && w.Find(b)->current==Vector{10,0,0},"Invalid batch changes nothing");
    Reject([&]{w.Publish({{a,{1,0,0}},{a,{2,0,0}}});});
    Reject([&]{w.Publish({{a,{1,0,0}},{b,{0,std::numeric_limits<float>::quiet_NaN(),0}}});});
    Check(w.Find(a)->previous==Vector{} && w.Find(a)->current==Vector{},"Duplicate/nonfinite batch is atomic");
    w.Publish({{a,{3,4,5}}});
    Check(w.Anchor(a,{1,1,1})==std::optional<Vector>{{4,5,6}} &&
          w.Anchor(a,{1,1,1},true)==std::optional<Vector>{{1,1,1}},"Anchor transforms both interval endpoints");
    w.Publish({});
    Check(w.Find(a)->previous==w.Find(a)->current,"Omitted body has no stale velocity");
    Check(w.Erase(a) && !w.Erase(a) && !w.Anchor(a,{}),"Removed support invalidates immediately");
    const auto replacement=w.Insert({},{1,1,1});
    Check(replacement!=a && !w.Find(a),"Slot reuse does not resurrect old support");
    Reject([&]{w.Publish({{a,{}}});});
    Reject([&]{w.Insert({},{0,1,1});});
    Reject([&]{w.Insert({100001,0,0},{1,1,1});});
    for(std::size_t i=2;i<World::capacity;++i) w.Insert({},{1,1,1});
    bool full=false; try {w.Insert({},{1,1,1});} catch(const std::length_error&) {full=true;}
    Check(full && w.Find(b),"Capacity rejection preserves live bodies");
}
void RelativeMotion() {
    World w;
    const auto id=w.Insert({0,0,0},{2,1,2});
    auto support=w.Support({0,5,0},{0,-3,0});
    Check(support && support->id==id && Near(support->fraction,.5f) && support->local==Vector{0,1,0},"Stationary deck crossing");
    Check(!w.Support({0,0,0},{0,5,0}) && !w.Support({0,1,0},{1,1,0}),"Upward and tangent feet do not land");
    Check(!w.Support({3,5,0},{3,-3,0}),"Outside finite deck misses");
    w.Publish({{id,{0,4,0}}});
    support=w.Support({0,3,0},{0,3,0});
    Check(support && Near(support->fraction,.5f) && support->position==Vector{0,3,0} &&
          w.Anchor(id,support->local)==std::optional<Vector>{{0,5,0}},"Rising deck hits stationary feet and supplies final anchor");
    w.Publish({{id,{0,0,0}}});
    Check(!w.Support({0,5,0},{0,5,0}),"Descending platform does not newly land stationary feet");
    w.Publish({{id,{10,0,0}}});
    support=w.Support({5,3,0},{5,-1,0});
    Check(support && Near(support->fraction,.5f) && Near(support->local[0],0),"Horizontal platform uses contact-time footprint");
    w.Publish({{id,{0,0,0}}}); w.Publish({});
    auto hit=w.Sweep({-5,0,0},{10,0,0},1);
    Check(hit && Near(hit->hit.fraction,.2f) && hit->hit.normal==Vector{-1,0,0},"Sphere hits finite box face");
    w.Publish({{id,{-10,0,0}}});
    hit=w.Sweep({-5,0,0},{},1);
    Check(hit && Near(hit->hit.fraction,.2f),"Moving wall hits stationary sphere using relative motion");
    Check(!w.Sweep({-5,10,0},{},1),"Swept bounds alone do not hit distant sphere");
    Check(!w.Sweep({-5,0,0},{-10,0,0},1),"Equal body/platform velocity preserves separation");
    w.Publish({{id,{0,0,0}}}); w.Publish({});
    hit=w.Sweep({0,0,0},{},.5f);
    Check(hit && hit->hit.fraction==0 && Near(hit->hit.penetration,1.5f),"Fully contained sphere gets finite exit penetration");
    for(float offset : {-90000.f,0.f,90000.f}) {
        World translated;
        const auto platform=translated.Insert({offset,0,offset},{2,1,2});
        translated.Publish({{platform,{offset,4,offset}}});
        const auto h=translated.Sweep({offset,5,offset},{},1);
        Check(h && Near(h->hit.fraction,.75f) && h->hit.normal==Vector{0,1,0},
              "Rising box sphere contact is translation invariant");
        const auto edge=translated.Support({offset+2,3,offset},{offset+2,3,offset});
        Check(edge && Near(edge->fraction,.5f),"Closed moving-deck edge remains support");
    }
    World empty;
    Reject([&]{empty.Sweep({},{},0);});
    Reject([&]{empty.Support({},{0,std::numeric_limits<float>::infinity(),0});});
}
void ResponseCases() {
    World w;
    const auto box=w.Insert({0,0,0},{2,10,10});
    auto m=w.Move({-5,0,0},{10,0,3},1);
    Check(!m.limited && m.contacts==1 && Near(m.center[0],-3) && Near(m.center[2],3),"Static wall slide");
    m=w.Move({-5,0,0},{10,0,3},1,{},nullptr,Response::Stop);
    Check(!m.limited && Near(m.center[0],-3) && Near(m.center[2],.6f),
          "Stop response discards tangent displacement after static contact");
    w.Publish({{box,{-10,0,0}}});
    m=w.Move({-5,0,0},{},1);
    Check(!m.limited && m.contacts==1 && Near(m.center[0],-13),"Moving wall pushes stationary body");
    Check(m.count==2 && Near(m.path[0].time,.2f) && m.path[1].time==1,"Absolute response path times");
    m=w.Move({-5,0,0},{0,0,3},1,{},nullptr,Response::Stop);
    Check(!m.limited && Near(m.center[0],-13) && Near(m.center[2],.6f) && !w.Overlap(m.center,1),
          "Stopped body still receives the moving wall's remaining normal push");
    m=w.Move({-8,0,0},{},1,{.5f,1});
    Check(!m.limited && Near(m.center[0],-13),"Late response avoids replaying platform motion");
    World corner;
    corner.Insert({0,0,0},{2,10,10}); corner.Insert({-10,0,6},{10,10,2});
    m=corner.Move({-5,0,0},{10,0,10},1);
    Check(!m.limited && m.contacts>=2 && Near(m.center[0],-3) && Near(m.center[2],3),"Ordered corner contacts");
    World trap;
    trap.Insert({-2,0,0},{1.5f,10,10}); trap.Insert({2,0,0},{1.5f,10,10});
    m=trap.Move({0,0,0},{0,0,5},1);
    Check(m.limited && m.count==8 && m.contacts==8 && Near(m.center[2],0),"Impossible gap stops at work cap");
}
port::stage_ground::Ground TerrainWall(float x,std::uint32_t attribute=0) {
    port::collision::Resource r;
    r.positions={Vector{x,-20,-20},Vector{x,20,-20},Vector{x,20,20},Vector{x,-20,20}};
    for(const auto indices : {std::array<std::uint16_t,3>{0,1,2},std::array<std::uint16_t,3>{0,2,3}}) {
        port::collision::Polygon p; p.indices=indices; p.neighbors.fill(0xffff); p.attribute=attribute;
        r.polygons.push_back(p);
    }
    r.header.position_count=4; r.header.polygon_count=2;
    return port::stage_ground::Ground(std::move(r));
}
void MixedResponse() {
    World w;
    const auto id=w.Insert({0,0,0},{1,10,10});
    const auto nearWall=TerrainWall(-2.5f), farWall=TerrainWall(4);
    auto m=w.Move({-5,0,0},{10,0,2},1,{},&nearWall);
    Check(!m.limited && Near(m.center[0],-3.5f) && Near(m.center[2],2) && m.path[0].object==0,
          "Earlier terrain wins over object and retains slide");
    m=w.Move({-5,0,0},{10,0,2},1,{},&farWall);
    Check(!m.limited && Near(m.center[0],-2) && m.path[0].object==id,
          "Earlier object wins over terrain");
    w.Publish({{id,{10,0,0}}});
    const auto crushWall=TerrainWall(6);
    m=w.Move({3,0,0},{},1,{},&crushWall);
    Check(m.limited && m.center[0]<=5.001f && m.contacts==8,
          "Moving object cannot push a body through static terrain when trapped");
    const auto excluded=TerrainWall(6,0x8000);
    m=w.Move({3,0,0},{},1,{},&excluded);
    Check(!m.limited && Near(m.center[0],12),"Mixed response preserves static body surface exclusion");
}
void PartialIntervals() {
    World w;
    const auto id=w.Insert({0,0,0},{2,1,2});
    w.Publish({{id,{0,4,0}}});
    const auto full=w.Sweep({0,5,0},{},1);
    const auto late=w.Sweep({0,5,0},{},1,{.5f,1});
    Check(full && late && Near(full->time,.75f) && Near(late->time,.75f) && Near(late->hit.fraction,.5f),
          "Sub-frame sphere sweep preserves physical contact time without replaying old motion");
    const auto foot=w.Support({0,4,0},{0,4,0},{.5f,1});
    Check(foot && Near(foot->time,.75f) && Near(foot->fraction,.5f) && foot->local==Vector{0,1,0},
          "Late foot crossing preserves global time and contact anchor");
    Check(!w.Support({0,4,0},{0,4,0},{0,.5f}),"Early interval cannot see a later platform crossing");
    const auto frozen=w.Sweep({0,7,0},{0,-4,0},1,{1,1});
    Check(frozen && Near(frozen->hit.fraction,.25f) && frozen->time==1,
          "Zero-time interval tests body movement against a frozen final transform");
    const auto overlap=w.Sweep({0,2,0},{},.5f,{.5f,.75f});
    Check(overlap && overlap->time==.5f && overlap->hit.penetration>0,
          "Initial overlap is evaluated at query start rather than frame start");
    World empty;
    for(const Interval invalid : {Interval{-.1f,1},Interval{0,1.1f},Interval{.8f,.2f},
                                 Interval{0,std::numeric_limits<float>::quiet_NaN()}}) {
        Reject([&]{empty.Support({},{},invalid);});
        Reject([&]{empty.Sweep({},{},1,invalid);});
    }
}
void FinalOverlaps() {
    World w;
    const auto box=w.Insert({0,0,0},{2,1,2});
    Check(!w.Overlap({0,2,0},1),"Touching a deck is not body penetration");
    const auto overlap=w.Overlap({0,1.5f,0},1);
    Check(overlap && overlap->id==box && Near(overlap->hit.penetration,.5f) && overlap->time==1,
          "Frozen query reports penetration depth and stable identity");
    w.Publish({{box,{0,-10,0}}});
    Check(w.Overlap({0,1.5f,0},1,0).has_value() && !w.Overlap({0,1.5f,0},1,1),
          "Overlap uses requested pose rather than swept history");
    World opening;
    const auto left=opening.Insert({-2,0,0},{1.5f,10,10});
    const auto right=opening.Insert({2,0,0},{1.5f,10,10});
    const auto trapped=opening.Move({0,0,0},{},1);
    Check(trapped.limited && opening.Overlap(trapped.center,1),"Impossible stationary gap retains a geometric overlap");
    opening.Publish({{left,{-100,0,0}},{right,{100,0,0}}});
    const auto capped=opening.Move({0,0,0},{},1);
    Check(capped.limited && !opening.Overlap(capped.center,1),
          "Contact budget exhaustion alone does not imply a final-pose overlap");
    World empty;
    const auto wall=TerrainWall(0), excluded=TerrainWall(0,0x8000);
    const auto terrain=empty.Overlap({.5f,0,0},1,1,&wall);
    Check(terrain && terrain->id==0 && Near(terrain->hit.penetration,.5f),"Frozen terrain penetration has static identity");
    Check(!empty.Overlap({.5f,0,0},1,1,&excluded),"Frozen terrain query preserves body surface exclusions");
    Reject([&]{empty.Overlap({},1,1.1f);});
    Reject([&]{empty.Overlap({},0);});
}
}
int main() {
    try { Ownership(); RelativeMotion(); PartialIntervals(); ResponseCases(); MixedResponse(); FinalOverlaps(); std::cout<<"Translating solid queries: "<<checks<<" checks passed\n"; return 0; }
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n';return 1;}
}
