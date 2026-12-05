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
    } catch (const std::exception& e) {
        std::fprintf(stderr, "stage_ccl_frame_tests failed: %s\n", e.what());
        return 1;
    }
    std::printf("stage_ccl_frame_tests passed %d synthetic shadow checks (not retail parity)\n", checks);
    return 0;
}
