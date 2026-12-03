// Team + form-9 record world. Synthetic expectations of the reference pair
// handlers (docs/COLLISION_SHAPES.md), not retail parity.
#include "port/stage_team.hpp"
#include "port/stage_ccl.hpp"

#include <cmath>
#include <cstdio>
#include <limits>
#include <stdexcept>

namespace {
using port::input::PadStatus;
using port::stage_ccl::Record;
using port::stage_ccl::World;
using port::stage_team::Team;
namespace shapes = port::ccl_shapes;
int checks = 0;
void Check(bool ok, const char* detail) {
    ++checks;
    if (!ok) throw std::runtime_error(detail);
}
PadStatus Idle() { return PadStatus{}; }

Record Sphere(float x, float y, float z, std::uint8_t push) {
    Record r;
    r.form = 9;
    r.position = {x, y, z};
    r.dims = {4, 0, 0};
    r.side = {0, push, 0, 0};
    return r;
}

void Validation() {
    World w;
    Record bad = Sphere(0, 0, 0, 1);
    for (const int form : {5, 12, 13, -1}) { bad.form = form; Check(!w.Add(bad), "unsupported form accepted"); }
    bad.form = 9;
    bad.position.x = std::numeric_limits<float>::quiet_NaN();
    Check(!w.Add(bad), "NaN position accepted");
    Check(w.Size() == 0, "rejected records stored");
    for (std::size_t i = 0; i < World::capacity; ++i) Check(w.Add(Sphere(100, 0, 0, 1)), "add");
    Check(!w.Add(Sphere(100, 0, 0, 1)), "capacity exceeded");
}

void Unconnected() {
    // Default team and a team with a distant record world behave identically.
    World far;
    Check(far.Add(Sphere(1000, 1000, 1000, 1)), "add far");
    Team plain({0, 0, 0, 0, 0, 0, 0}), hooked({0, 0, 0, 0, 0, 0, 0});
    hooked.SetCclWorld(&far, {});
    for (int i = 0; i < 20; ++i) { plain.Step(Idle()); hooked.Step(Idle()); }
    for (int r = 0; r < 3; ++r) {
        const auto a = plain.Snapshot().positions[r], b = hooked.Snapshot().positions[r];
        Check(a.x == b.x && a.y == b.y && a.z == b.z, "far record changed the team");
        Check(hooked.Snapshot().ccl_contacts[r] == 0, "far record counted contact");
    }
}

void SpherePush() {
    // Leader feet (0,0,0): centre (0,4,0). Record 6 units away, radius 4+4: overlap.
    World world;
    Check(world.Add(Sphere(6, 4, 0, 0x01)), "add sphere");
    Team team({0, 0, 0, 0, 0, 0, 0});
    team.SetCclWorld(&world, {0, 0, 0, 0});
    const auto leader = team.Snapshot().leader;
    const auto before = team.Snapshot().positions[leader];
    team.Step(Idle());
    const auto after = team.Snapshot().positions[leader];
    Check(team.Snapshot().ccl_contacts[leader] == 1, "no contact counted");
    Check(after.x < before.x, "leader not pushed away from the record");
    Check(before.x - after.x < 2.0f, "push exceeds the penetration");
    Check(std::abs(after.y - before.y) < 1e-4f, "horizontal pair moved vertically");
    Check((team.Snapshot().ccl_flags[leader] & shapes::kFlagOverlap) != 0, "overlap flag missing");
}

void GateBlocksPush() {
    // Partner push byte 0: table1[kind 0] & 0 == 0, so the push is refused.
    World world;
    Check(world.Add(Sphere(6, 4, 0, 0x00)), "add sphere");
    Team team({0, 0, 0, 0, 0, 0, 0});
    team.SetCclWorld(&world, {0, 0, 0, 0});
    const auto leader = team.Snapshot().leader;
    const auto before = team.Snapshot().positions[leader];
    team.Step(Idle());
    const auto after = team.Snapshot().positions[leader];
    Check(after.x == before.x && after.y == before.y && after.z == before.z, "blocked push moved the body");
}

void NoOverlap() {
    World world;
    Check(world.Add(Sphere(9, 4, 0, 0x01)), "add sphere");
    Team team({0, 0, 0, 0, 0, 0, 0});
    team.SetCclWorld(&world, {0, 0, 0, 0});
    const auto leader = team.Snapshot().leader;
    team.Step(Idle());
    Check(team.Snapshot().ccl_contacts[leader] == 0, "contact at distance 9 > 8");
}
} // namespace

int main() {
    try {
        Validation();
        Unconnected();
        SpherePush();
        GateBlocksPush();
        NoOverlap();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "stage_ccl_tests failed: %s\n", e.what());
        return 1;
    }
    std::printf("stage_ccl_tests passed %d synthetic-expectation checks (not retail parity)\n", checks);
    return 0;
}
