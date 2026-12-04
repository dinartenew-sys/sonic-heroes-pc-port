// Collision-owner lifecycle against interpreter observations
// (tests/data/set_ownership_expectations.txt, emitted by scripts/probe_set_ownership.py)
// plus the opt-in export into stage_ccl::World and a Team body.
// Synthetic expectations, not retail parity.
#include "port/ccl_owner.hpp"
#include "port/stage_ccl.hpp"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
namespace co = port::ccl_owner;
int checks = 0;
void Check(bool ok, const char* detail) {
    if (!ok) throw std::runtime_error(detail);
    ++checks;
}

void Golden(const char* path) {
    std::ifstream file(path);
    Check(file.good(), "ownership golden readable");
    std::string line;
    int caps = 0, inits = 0, dtors = 0, frames = 0;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#' || line.rfind("kind ", 0) == 0) continue;
        std::istringstream in(line);
        std::string tag;
        in >> tag;
        if (tag == "cap") {
            int kind, offered, listed;
            in >> kind >> offered >> listed;
            Check(!in.fail(), "malformed cap row");
            co::Registry reg;
            std::vector<co::Owner> owners(static_cast<std::size_t>(offered));
            const co::Shape s{2, 0, 0, 0, {}, {1, 1, 1}};
            std::size_t got = 0;
            for (auto& o : owners) {
                Check(o.Init(&s, 1, static_cast<std::uint8_t>(kind)) == 0, "init");
                got += reg.Entry(o) ? 1 : 0;
            }
            Check(static_cast<int>(got) == listed, "list cap differs from interpreter");
            ++caps;
        } else if (tag == "frame_saved") {
            std::size_t s2, s3;
            in >> s2 >> s3;
            co::Registry reg;
            std::vector<co::Owner> owners(10);
            const co::Shape s{2, 0, 0, 0, {}, {1, 1, 1}};
            for (int i = 0; i < 10; ++i) {
                owners[static_cast<std::size_t>(i)].Init(&s, 1, i < 5 ? 2 : 3);
                reg.Entry(owners[static_cast<std::size_t>(i)]);
            }
            reg.BeginFrame();
            Check(reg.Saved2() == s2 && reg.Saved3() == s3, "frame saved counts");
            for (int k = 0; k < co::kKindCount; ++k) Check(reg.Count(k) == 0, "frame reset");
            ++frames;
        } else if (tag == "init") {
            int kind, form;
            float c[3], d[3];
            std::string flags, range;
            in >> kind >> form >> c[0] >> c[1] >> c[2] >> d[0] >> d[1] >> d[2] >> flags >> range;
            Check(!in.fail(), "malformed init row");
            co::Shape s;
            s.form = static_cast<std::uint8_t>(form);
            s.center = {c[0], c[1], c[2]};
            s.dims = {d[0], d[1], d[2]};
            co::Owner o;
            Check(o.Init(&s, 1, static_cast<std::uint8_t>(kind)) == 0, "init");
            Check(o.flags() == std::stoul(flags, nullptr, 16), "init flags");
            Check(std::fabs(o.range() - std::stof(range)) < 2e-4f * std::fmax(1.0f, std::stof(range)), "init range");
            ++inits;
        } else if (tag == "dtor") {
            std::string owned;
            int arg, refs, refc, zero;
            in >> owned >> arg >> refs >> refc >> zero;
            if (owned != "True") continue; // Init always sets the owns-array flag in the host
            co::Shape s;
            s.reactor_refs = refs;
            co::Owner o;
            o.Init(&s, 1, 2);
            Check(o.Free() == zero, "dtor reactor release");
            ++dtors;
        } else if (tag == "init_fail_ret") {
            co::Owner o;
            Check(o.Init(nullptr, 0, 2) == -1, "init failure value");
        }
    }
    Check(caps == 12 && inits == 45 && dtors == 6 && frames == 1, "golden row counts");
}

void SetObjectToWorld() {
    using namespace port;
    co::Registry reg;
    co::Owner platform, ghost;
    co::Shape box;
    box.form = 2; box.dims = {2, 1, 3}; box.push_byte = 1; box.center = {1, 0, 0};
    Check(platform.Init(&box, 1, 4) == 0, "platform init");
    Check(ghost.Init(&box, 1, 4) == 0, "ghost init");
    co::Pose parent;
    parent.position = {10, 0, 0};
    parent.angle_y = 0x4000;
    Check(co::UpdateFromParent(platform, reg, true, &parent), "listed while running");
    Check(!co::UpdateFromParent(ghost, reg, false, &parent), "cleared when not running");
    Check(reg.Count(4) == 1 && platform.pose.previous.x == 0, "registry state");
    parent.position = {12, 0, 0};
    reg.BeginFrame();
    co::UpdateFromParent(platform, reg, true, &parent);
    Check(platform.pose.previous.x == 10, "previous position follows");
    stage_ccl::World world;
    auto st = co::ExportToWorld(reg, 1u << 4, nullptr, world);
    Check(st.added == 1 && world.Size() == 1, "exported");
    // yaw 0x4000 turns the (1,0,0) offset to (0,0,-1): x' = c*x + s*z, z' = -s*x + c*z
    ccl_shapes::PushSide body{0, 1, 0, 0};
    const auto r = world.Resolve({12, 0.5f, -1}, {12, 0.5f, -1}, 0.5f, body);
    Check(std::isfinite(r.position.x), "resolve finite");
    // tilt and pair-skip bits are reported, not exported
    co::Shape tilt = box;
    tilt.angle_x = 0x100;
    co::Shape skip = box;
    skip.word4 = co::kWord4SkipPair;
    co::Owner t, k;
    t.Init(&tilt, 1, 4); k.Init(&skip, 1, 4);
    reg.BeginFrame();
    reg.Entry(t); reg.Entry(k);
    stage_ccl::World w2;
    st = co::ExportToWorld(reg, 1u << 4, nullptr, w2);
    Check(st.added == 0 && st.skipped_tilt == 1 && st.skipped_pair_bit == 1, "skips reported");
    Check(co::ExportToWorld(reg, 1u << 4, &t, w2).skipped_tilt == 0, "exclude self");
    // kinds above 9 are cleared, never listed; ClearInfo drops the transient bits
    co::Owner big;
    big.Init(&box, 1, 11);
    big.set_flag_bits(0x13F); big.set_hit_count(3);
    Check(!reg.Entry(big) && big.hit_count() == 0 && (big.flags() & 0x13F) == 0, "kind 11 cleared only");
}
} // namespace

int main(int argc, char** argv) {
    try {
        Check(argc == 2, "usage: set_ownership_tests GOLDEN");
        Golden(argv[1]);
        SetObjectToWorld();
    } catch (const std::exception& e) {
        std::fprintf(stderr, "FAIL: %s\n", e.what());
        return 1;
    }
    std::printf("set ownership checks passed: %d\n", checks);
    return 0;
}
