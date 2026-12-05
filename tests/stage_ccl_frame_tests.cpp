// Shadow adapter (ADR-0001 phase 1): engine versus legacy stage_ccl::World on authored upright
// records. Synthetic numbers, not retail parity. The shadow must never change the World or inputs.
#include "port/stage_ccl_frame.hpp"

#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace {
namespace sf = port::stage_ccl_frame;
namespace sc = port::stage_ccl;
namespace shapes = port::ccl_shapes;
int checks = 0;
void Check(bool ok, const char* detail) {
    ++checks;
    if (!ok) throw std::runtime_error(detail);
}
sc::Record Sphere(float x, float y, float z, std::uint8_t push) {
    sc::Record r;
    r.form = 9;
    r.position = {x, y, z};
    r.dims = {4, 0, 0};
    r.side = {0, push, 0, 0};
    return r;
}

// Deterministic sweep: one record per scene, body on a grid around it, previous position a short step back.
struct Sweep { int scenes = 0, both_quiet = 0, agree = 0, differ = 0, engine_unmodelled = 0, legacy_unmodelled = 0; };
Sweep RunSweep(bool verbose) {
    Sweep t;
    constexpr float kRadius = 4.0f;
    const int forms[] = {0, 1, 2, 3, 4, 6, 7, 8, 9, 10, 11};
    unsigned rng = 12345;
    auto rnd = [&](float lo, float hi) {
        rng = rng * 1664525u + 1013904223u;
        return lo + (hi - lo) * static_cast<float>((rng >> 8) & 0xFFFF) / 65535.0f;
    };
    for (int form : forms) for (int n = 0; n < 60; ++n) {
        sc::Record r;
        r.form = form;
        r.position = {rnd(-3, 3), rnd(-3, 3), rnd(-3, 3)};
        r.dims = {rnd(2, 8), rnd(2, 8), rnd(2, 8)};
        const std::uint8_t push = static_cast<std::uint8_t>(1 + n % 3);
        r.side = {0, push, 0, 0};
        sc::World world;
        if (!world.Add(r)) continue;
        const shapes::PushSide body{0, 1, 0, 0};
        const shapes::Vec3 feet{rnd(-8, 8), rnd(-8, 8) - kRadius, rnd(-8, 8)};
        const shapes::Vec3 prev{feet.x + rnd(-1, 1), feet.y + rnd(-1, 1), feet.z + rnd(-1, 1)};
        sf::Shadow shadow(world, body, kRadius);
        const auto e = shadow.Run({feet, feet, feet}, {prev, prev, prev})[0];
        const auto l = world.Resolve({feet.x, feet.y + kRadius, feet.z}, {prev.x, prev.y + kRadius, prev.z}, kRadius, body);
        ++t.scenes;
        if (e.unmodelled_calls) { ++t.engine_unmodelled; continue; }
        if (l.unmodelled) { ++t.legacy_unmodelled; continue; }
        const shapes::Vec3 lc = l.position;
        const bool same = std::fabs(lc.x - e.position.x) < 2e-3f && std::fabs(lc.y - e.position.y) < 2e-3f &&
                          std::fabs(lc.z - e.position.z) < 2e-3f && l.flags == e.flags;
        if (!l.reacted && !l.moved && !e.moved && e.flags == 0) ++t.both_quiet;
        else if (same) ++t.agree;
        else {
            ++t.differ;
            if (verbose)
                std::printf("  differ form %d n %d: legacy moved=%d (%g,%g,%g) f=%x | engine moved=%d (%g,%g,%g) f=%x\n", form, n,
                            l.moved, lc.x, lc.y, lc.z, l.flags, e.moved, e.position.x, e.position.y, e.position.z, e.flags);
        }
    }
    return t;
}
} // namespace

int main() {
    try {
        constexpr float kRadius = 4.0f;
        const shapes::PushSide body{0, 1, 0, 0};
        const std::array<shapes::Vec3, 3> far_feet{{{0, 0, 0}, {50, 0, 0}, {-50, 0, 0}}};

        // No records: nothing moves, nothing flagged.
        {
            sc::World empty;
            sf::Shadow shadow(empty, body, kRadius);
            const auto r = shadow.Run(far_feet, far_feet);
            for (const auto& x : r) Check(!x.moved && x.flags == 0, "empty world reacted");
        }
        // One overlapping sphere partner: print both paths and compare the legacy and engine deltas.
        {
            sc::World world;
            Check(world.Add(Sphere(5, kRadius, 0, 1)), "add");
            sf::Shadow shadow(world, body, kRadius);
            const auto shadowed = shadow.Run(far_feet, far_feet);
            // Roles 1 and 2 are far from the record: no reaction.
            Check(!shadowed[1].moved && !shadowed[2].moved, "far roles moved");
            const auto legacy = world.Resolve({0, kRadius, 0}, {0, kRadius, 0}, kRadius, body);
            std::printf("legacy moved=%d pos=%g,%g,%g flags=%x | engine moved=%d pos=%g,%g,%g flags=%x unmodelled=%zu\n",
                        legacy.moved, legacy.position.x, legacy.position.y, legacy.position.z, legacy.flags,
                        shadowed[0].moved, shadowed[0].position.x, shadowed[0].position.y, shadowed[0].position.z,
                        shadowed[0].flags, shadowed[0].unmodelled_calls);
            Check(shadowed[0].unmodelled_calls == 0, "9/9 unmodelled in engine");
            Check(legacy.moved == shadowed[0].moved, "legacy and engine disagree on moved");
            if (legacy.moved)
                Check(std::fabs(legacy.position.x - shadowed[0].position.x) < 1e-3f &&
                          std::fabs(legacy.position.z - shadowed[0].position.z) < 1e-3f,
                      "legacy and engine disagree on position");
            Check(world.Size() == 1, "shadow changed the world");
        }
        {
            const Sweep t = RunSweep(true);
            std::printf("sweep: scenes %d quiet %d agree %d differ %d engine-unmodelled %d legacy-unmodelled %d\n", t.scenes,
                        t.both_quiet, t.agree, t.differ, t.engine_unmodelled, t.legacy_unmodelled);
            // Pinned measured state. 17 differences are form-1 partners where the engine also sets the 0x01
            // overlap bit (flags 0x15 vs legacy 0x14, same position); 1 is a form-11 case where legacy moves and
            // the engine does not. Legacy World is the unexplained side: the engine matches the interpreter goldens.
            Check(t.scenes == 660 && t.both_quiet == 258 && t.agree == 384 && t.differ == 18, "sweep counts changed");
        }
    } catch (const std::exception& e) {
        std::fprintf(stderr, "stage_ccl_frame_tests failed: %s\n", e.what());
        return 1;
    }
    std::printf("stage_ccl_frame_tests passed %d synthetic shadow checks (not retail parity)\n", checks);
    return 0;
}
