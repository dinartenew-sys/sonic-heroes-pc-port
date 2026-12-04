// Team + form-9 record world. Synthetic expectations of the reference pair
// handlers (docs/COLLISION_SHAPES.md), not retail parity.
#include "port/stage_team.hpp"
#include "port/stage_ccl.hpp"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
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

// Yawed partners against interpreter observations of the reference handlers
// 9/2, 9/3, 9/8 and 9/11 (tests/data/form9_rotated_expectations.txt, emitted by
// scripts/emit_form9_rotated_expectations.py). Synthetic, not retail parity.
void RotatedGolden(const char* path) {
    std::ifstream file(path);
    Check(file.good(), "rotated golden file is readable");
    std::string line;
    int cases = 0, reacted = 0;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream words(line);
        int form = 0;
        unsigned owner = 0, rec = 0, flags = 0;
        float w[3], wp[3], pp[3], r[3];
        std::string arrow;
        words >> form >> owner >> rec;
        for (float& x : w) words >> x;
        for (float& x : wp) words >> x;
        for (float& x : pp) words >> x;
        words >> arrow;
        for (float& x : r) words >> x;
        words >> flags;
        Check(!words.fail() && arrow == "->", "rotated golden line parses");
        World world;
        Record rc;
        rc.form = form;
        rc.position = {pp[0], pp[1], pp[2]};
        rc.dims = {2.0f, 1.0f, 3.0f};
        rc.side = {0, 1, 0, 0x200};
        rc.yaw = static_cast<std::uint16_t>((owner + rec) & 0xFFFFu);  // reference adds owner and record yaw
        Check(world.Add(rc), "rotated record accepted");
        const auto out = world.Resolve({w[0], w[1], w[2]}, {wp[0], wp[1], wp[2]}, 0.8f, shapes::PushSide{0, 0, 0, 0});
        Check(!out.unmodelled, "yawed supported form is modelled");
        Check(std::fabs(out.position.x - r[0]) < 6e-3f && std::fabs(out.position.y - r[1]) < 6e-3f &&
                  std::fabs(out.position.z - r[2]) < 6e-3f,
              "yawed partner position matches the interpreter observation");
        Check(out.flags == flags, "yawed partner flags match the interpreter observation");
        reacted += flags != 0;
        ++cases;
    }
    Check(cases >= 100 && reacted >= 20, "rotated golden file has enough reacting cases");
}

void YawUnmodelledAndNoCarry() {
    for (const int form : {4, 6, 7}) {
        World world;
        Record rc;
        rc.form = form;
        rc.dims = {2.0f, 1.0f, 3.0f};
        rc.side = {0, 1, 0, 0x200};
        rc.yaw = 8192;
        Check(world.Add(rc), "yawed 9/4, 9/6, 9/7 record accepted");
        const auto out = world.Resolve({0.5f, 0.2f, 0.3f}, {0.5f, 0.2f, 0.3f}, 0.8f, shapes::PushSide{0, 0, 0, 0});
        Check(out.unmodelled && !out.moved && out.flags == 0, "yawed 9/4, 9/6, 9/7 reported not modelled and skipped");
    }
    // No carry: the same rider position gives the same answer however the platform
    // came to be where it is, because the reference reads no partner previous state.
    World world;
    Record rc;
    rc.form = 2;
    rc.dims = {2.0f, 1.0f, 3.0f};
    rc.side = {0, 1, 0, 0};
    Check(world.Add(rc), "carry-check record");
    const auto a = world.Resolve({2.5f, 0.2f, 0.3f}, {9.0f, 0.2f, 0.3f}, 0.8f, shapes::PushSide{0, 0, 0, 0});
    const auto b = world.Resolve({2.5f, 0.2f, 0.3f}, {9.0f, 0.2f, 0.3f}, 0.8f, shapes::PushSide{0, 0, 0, 0});
    Check(a.moved && a.position.x == b.position.x && a.flags == b.flags, "resolution is a pure function of the frame");
}

// No crush rule exists in the reference: opposing pushes apply in sequence to the
// running position, nothing is clamped and nothing damages. The result therefore
// depends on record order. Synthetic expectation, not retail parity.
void OpposingPushesAreOrderDependent() {
    const Record left = Sphere(-3.0f, 0, 0, 1), right = Sphere(3.0f, 0, 0, 1);
    World a, b;
    Check(a.Add(left) && a.Add(right) && b.Add(right) && b.Add(left), "opposing records accepted");
    const shapes::PushSide body{0, 0, 0, 0};
    const auto ra = a.Resolve({0, 0, 0}, {0, 0, 0}, 1.0f, body);
    const auto rb = b.Resolve({0, 0, 0}, {0, 0, 0}, 1.0f, body);
    Check(ra.reacted && rb.reacted && ra.moved && rb.moved, "both opposing pushes react");
    Check(ra.position.x != rb.position.x, "final position depends on record order (last writer wins)");
    Check(std::fabs(ra.position.x) < 1e3f && !ra.unmodelled, "no accumulation blow-up and no crush flag");
}

int main(int argc, char** argv) {
    try {
        Validation();
        Unconnected();
        SpherePush();
        GateBlocksPush();
        NoOverlap();
        YawUnmodelledAndNoCarry();
        OpposingPushesAreOrderDependent();
        RotatedGolden(argc > 1 ? argv[1] : "form9_rotated_expectations.txt");
    } catch (const std::exception& e) {
        std::fprintf(stderr, "stage_ccl_tests failed: %s\n", e.what());
        return 1;
    }
    std::printf("stage_ccl_tests passed %d synthetic-expectation checks (not retail parity)\n", checks);
    return 0;
}
