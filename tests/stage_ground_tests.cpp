#include "port/stage_ground.hpp"
#include "port/collision_math.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using port::stage_ground::Ground;
using port::collision::Resource;
using port::collision_math::Triangle;
using port::collision_math::Vector;
int checks = 0;
void Check(bool value, const char* detail) {
    if (!value) throw std::runtime_error(detail);
    ++checks;
}
template <class Function> void Reject(Function f) {
    try { f(); } catch (const std::invalid_argument&) { ++checks; return; }
    throw std::runtime_error("Invalid ground geometry or query was accepted.");
}
void Add(Resource& r, const Vector& a, const Vector& b, const Vector& c) {
    port::collision::Polygon polygon;
    for (const auto& vertex : {a,b,c}) {
        const auto i = r.positions.size();
        r.positions.push_back(vertex);
        polygon.indices[i % 3] = static_cast<std::uint16_t>(i);
    }
    polygon.neighbors.fill(0xffff);
    // An opaque stored normal must not override geometric winding.
    polygon.normal = {0,-1,0};
    r.polygons.push_back(polygon);
    r.header.polygon_count = static_cast<std::uint16_t>(r.polygons.size());
    r.header.position_count = static_cast<std::uint16_t>(r.positions.size());
}
void Horizontal(Resource& r, float x, float y, float z, float side = 4) {
    Add(r, {x,y,z}, {x,y,z+side}, {x+side,y,z});
}
void Surfaces() {
    Resource r;
    Horizontal(r,0,0,0);
    Horizontal(r,0,2,0);
    Add(r,{0,5,0},{4,5,0},{0,5,4}); // ceiling
    Add(r,{0,3,0},{0,3,4},{4,11,0}); // steeper than sixty degrees
    Add(r,{0,4,0},{0,4,0},{0,4,0});
    Horizontal(r,0,2,0);             // duplicate coplanar face
    Add(r,{8,1,0},{8,1,4},{12,5,0}); // sloped surface y=1+(x-8)
    r.bounds_min.fill(1000);
    r.bounds_max.fill(1000);
    const Ground g(r);
    Check(g.Resource().bounds_min == Vector{0,0,0} && g.Resource().bounds_max == Vector{12,11,4},
          "Recovery bounds are derived from validated geometry");
    const auto top = g.Probe(1,3,1,4,6);
    Check(top && top->polygon == 1 && top->y == 2, "Highest walkable floor and lowest tie ID");
    const auto lower = g.Probe(1,0,1,1,1);
    Check(lower && lower->polygon == 0 && lower->y == 0, "Out-of-reach upper floor excluded");
    const auto begin = g.Probe(0,2,0,0,1);
    const auto end = g.Probe(4,3,0,0,1);
    Check(begin && begin->y == 2 && end && end->y == 2, "Closed segment endpoints and triangle vertices");
    const auto slope = g.Probe(9,3,1,1,5);
    Check(slope && slope->polygon == 6 && slope->y == 2, "Incline uses primitive contact height");
    Check(!g.Probe(3,0,3,10,10), "Point in bounding box outside triangle misses");
    Check(!g.Probe(-2,0,0,10,10) && !g.Probe(0,2,0,0,0), "Outside and zero-length probe miss");
    Check(g.Candidates(0,0,0,0).size() == 6 && g.Candidates(7,0,8,1) == std::vector<std::uint32_t>{6},
          "Closed bounds include shared edges and candidates retain file IDs");
    Check(!Ground(Resource{}).Probe(0,0,0,1,1), "Empty collision resource has no contacts");
    Reject([&]{ auto bad=r; ++bad.header.position_count; Ground g2(std::move(bad)); });
    Reject([&]{ auto bad=r; bad.positions.back()[1]=std::numeric_limits<float>::infinity(); Ground g2(std::move(bad)); });
    Reject([&]{ auto bad=r; bad.polygons.back().indices[0]=65535; Ground g2(std::move(bad)); });
    Reject([&]{ auto bad=r; bad.polygons.back().neighbors[0]=300; Ground g2(std::move(bad)); });
    Reject([&]{ auto bad=r; bad.polygons.back().normal[1]=std::numeric_limits<float>::quiet_NaN(); Ground g2(std::move(bad)); });
    Reject([&]{ g.Probe(1,2,3,-1,1); });
    Reject([&]{ g.Probe(1,2,3,1,std::numeric_limits<float>::quiet_NaN()); });
    Reject([&]{ g.Probe(1,1.e10f,3,1.e10f,0); });
    Reject([&]{ g.Candidates(1,0,0,2); });
}
void CameraObstructions() {
    Resource r;
    // Save the far wall first. Both sides of the nearer wall must block.
    Add(r,{8,-2,-2},{8,2,-2},{8,-2,2});
    Add(r,{4,-2,-2},{4,-2,2},{4,2,-2});
    Add(r,{4,-2,-2},{4,2,-2},{4,-2,2});
    Add(r,{-1,-2,-2},{-1,2,-2},{-1,-2,2});
    Add(r,{2,-1,-1},{2,-1,-1},{2,-1,-1});
    Add(r,{0,3,0},{4,3,0},{0,3,4}); // downward-facing ceiling
    const Ground ground(std::move(r));
    const auto near = ground.FirstObstruction({0,-1,-1},{10,-1,-1});
    Check(near && near->polygon == 1 && near->fraction == .4f, "Nearest two-sided wall and lowest tie ID");
    const auto reverse = ground.FirstObstruction({10,-1,-1},{0,-1,-1});
    Check(reverse && reverse->polygon == 0 && reverse->fraction == .2f, "Nearest wall when viewed from behind");
    const auto edge = ground.FirstObstruction({0,0,0},{4,0,0});
    Check(edge && edge->polygon == 1 && edge->fraction == 1, "Segment end on a shared triangle edge");
    const auto fromWall = ground.FirstObstruction({4,-1,-1},{9,-1,-1});
    Check(fromWall && fromWall->polygon == 0 && fromWall->fraction == .8f, "Skip start face, find next blocker");
    Check(!ground.FirstObstruction({4,-1,-1},{4,0,-1}), "Coplanar travel is clear");
    Check(!ground.FirstObstruction({0,-1,-1},{3,-1,-1}), "Behind, beyond, and degenerate walls are clear");
    Check(!ground.FirstObstruction({0,1,1},{10,1,1}), "Outside triangle inside bounds is clear");
    Check(!ground.FirstObstruction({4,0,0},{4,0,0}), "Zero-length sight segment");
    const auto ceiling = ground.FirstObstruction({1,0,1},{1,6,1});
    Check(ceiling && ceiling->polygon == 5 && ceiling->fraction == .5f, "Ceiling obstructs rising camera");
    Check(!ground.Probe(1,4,1,0,3), "Two-sided ceiling does not support feet");
    Reject([&]{ ground.FirstObstruction({0,0,0},{0,std::numeric_limits<float>::quiet_NaN(),0}); });
    Reject([&]{ ground.FirstObstruction({-1.e10f,0,0},{1.e10f,0,0}); });
}
void ExhaustiveComparison() {
    Resource r;
    for (int row = 0; row < 6; ++row)
        for (int col = 0; col < 8; ++col) {
            const auto h = static_cast<float>((row*3+col*5)%9);
            Horizontal(r,static_cast<float>(col*2),h,static_cast<float>(row*2));
            if (row % 2 == 0) Horizontal(r,static_cast<float>(col*2),h,static_cast<float>(row*2));
        }
    const Ground g(r);
    for (int ix = -1; ix <= 18; ++ix) for (int iz = -1; iz <= 15; ++iz) {
        const float x = static_cast<float>(ix), z = static_cast<float>(iz);
        std::optional<port::stage_ground::Contact> expected;
        std::vector<std::uint32_t> boxes;
        for (std::uint32_t i = 0; i < r.polygons.size(); ++i) {
            const auto& ids = r.polygons[i].indices;
            const Triangle triangle{{r.positions[ids[0]],r.positions[ids[1]],r.positions[ids[2]]}};
            const auto hit = port::collision_math::SegmentTriangle({x,16,z},{0,-32,0},triangle);
            if (hit.hit && (!expected || hit.contact[1] > expected->y))
                expected = port::stage_ground::Contact{hit.contact[1], i};
            if (triangle[0][0] <= x && triangle[2][0] >= x &&
                triangle[0][2] <= z && triangle[1][2] >= z) boxes.push_back(i);
        }
        const auto actual = g.Probe(x,0,z,16,16);
        Check(actual.has_value() == expected.has_value() &&
              (!actual || (actual->y == expected->y && actual->polygon == expected->polygon)),
              "Indexed ground contact differs from exhaustive primitive scan");
        Check(g.Candidates(x,z,x,z) == boxes, "Bounding box index missed or duplicated a polygon");
    }
}
} // namespace

int main() {
    try {
        Surfaces();
        CameraObstructions();
        ExhaustiveComparison();
        std::cout << "Stage ground: " << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
