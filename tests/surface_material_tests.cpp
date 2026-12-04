// Polygon-attribute predicates against interpreter observations of the real
// DOL callbacks (tests/data/material_mapping_expectations.txt, emitted by
// scripts/probe_material_mapping.py), plus the opt-in Team classification.
// Synthetic expectations, not retail parity.
#include "port/stage_ground.hpp"
#include "port/stage_team.hpp"
#include "port/surface_material.hpp"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
namespace sm = port::surface_material;
int checks = 0;
void Check(bool ok, const char* detail) {
    if (!ok) throw std::runtime_error(detail);
    ++checks;
}

void Golden(const char* path) {
    std::ifstream file(path);
    Check(file.good(), "material golden readable");
    std::string line;
    int rows = 0;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream in(line);
        std::string attr_text, bar;
        in >> attr_text >> bar;
        const auto a = static_cast<std::uint32_t>(std::stoul(attr_text, nullptr, 16));
        int e[8];
        for (int& x : e) in >> x;
        Check(!in.fail(), "malformed golden row");
        const bool got[8] = {sm::IsDeath(a), sm::IsWater(a), sm::AcceptSupport(a), sm::AcceptSupport(a),
                             sm::AcceptNotWater(a), sm::AcceptSphere(a), sm::AcceptTriangleJump(a), sm::AcceptBody(a)};
        for (int i = 0; i < 8; ++i) {
            if (static_cast<int>(got[i]) != e[i]) {
                std::fprintf(stderr, "attr %08x callback %d got %d expected %d\n", a, i, got[i], e[i]);
                Check(false, "predicate differs from interpreter");
            }
        }
        ++rows;
    }
    Check(rows >= 300, "golden has rows");
}

void Floor(port::collision::Resource& r, std::uint32_t attribute) {
    port::collision::Polygon p;
    const float s = 100;
    const float v[4][3] = {{-s,0,-s},{-s,0,s},{s,0,s},{s,0,-s}};
    for (const auto& q : v) r.positions.push_back({q[0], q[1], q[2]});
    p.indices = {0, 1, 2};
    p.neighbors.fill(0xffff);
    p.normal = {0,-1,0};
    p.attribute = attribute;
    r.polygons.push_back(p);
    p.indices = {0, 2, 3};
    r.polygons.push_back(p);
    r.header.polygon_count = 2;
    r.header.position_count = 4;
}

void TeamOptIn() {
    using port::stage_team::Team;
    port::collision::Resource r;
    Floor(r, sm::kDeath);
    const port::stage_ground::Ground ground(std::move(r));
    Team off({0,0,0,0,0,0,0}, &ground), on({0,0,0,0,0,0,0}, &ground);
    on.EnableSurfaceMaterials(true);
    for (int i = 0; i < 5; ++i) { off.Step({}); on.Step({}); }
    Check(off.Snapshot().death_surface_ticks[0] == 0 && !off.Snapshot().ground_material[0].death, "default off changed state");
    Check(on.Snapshot().ground_material[0].death && !on.Snapshot().ground_material[0].water, "death floor not classified");
    Check(on.Snapshot().death_surface_ticks[0] >= 5, "death ticks not counted");
    for (int i = 0; i < 3; ++i) Check(off.Snapshot().positions[i].y == on.Snapshot().positions[i].y, "classification moved the team");
    // A water-attribute floor is rejected as support (0x2), so a team cannot
    // start on it at all: construction reports no walkable surface.
    port::collision::Resource w;
    Floor(w, sm::kWater);
    const port::stage_ground::Ground wg(std::move(w));
    bool refused = false;
    try { Team water({0,0,0,0,0,0,0}, &wg); } catch (const std::invalid_argument&) { refused = true; }
    Check(refused, "water floor accepted as support");
}
} // namespace

int main(int argc, char** argv) {
    try {
        Check(argc == 2, "usage: surface_material_tests GOLDEN");
        Golden(argv[1]);
        Check(sm::Classify(0x80002).triangle_jump && sm::Classify(0x80002).water, "classify bits");
        TeamOptIn();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "FAIL: %s\n", e.what());
        return 1;
    }
    std::printf("surface material checks passed: %d\n", checks);
    return 0;
}
