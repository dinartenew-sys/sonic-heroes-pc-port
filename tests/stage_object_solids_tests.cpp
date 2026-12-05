#include "port/stage_object_solids.hpp"
#include "port/stage_breakable.hpp"
#include "port/stage_signal.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

// Synthetic solid route object checks: engine records of unrotated walls and item boxes, the host push-out
// approximation for rotated walls and signals, and the wall break test after a push. Not retail parity.
namespace {
namespace os = port::stage_object_solids;
using port::ccl_shapes::Vec3;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }
bool Near(float a, float b, float e = 1e-4f) { return std::fabs(a - b) <= e; }
bool Near(const Vec3& a, const Vec3& b, float e = 1e-4f) { return Near(a.x, b.x, e) && Near(a.y, b.y, e) && Near(a.z, b.z, e); }
constexpr float kR = 4; // team body radius

void Records() {
    Check(os::Upright({0, 0x10000, 0}) && !os::Upright({0, 1, 0}) && !os::Upright({0x4000, 0, 0}),
          "Upright: every angle zero modulo a turn");
    const auto w = os::WallRecord({10, 20, 30});
    Check(w.form == 4 && Near(w.position, {10, 45, 30}) && w.dims.a == 25 && w.dims.b == 25 && w.dims.c == 25 &&
          w.side.kind == 5 && w.side.push_byte == 0xFF && w.side.damage_byte == 0 && w.side.word4 == 0x2400 &&
          w.yaw == 0, "Wall record: form-4 box, centre 25 up, half 25, owner kind 5, word4 0x2400");
    const auto b = os::BoxRecord({1, 2, 3});
    Check(b.form == 0 && Near(b.position, {1, 11, 3}) && b.dims.a == 8 && b.side.kind == 5 &&
          b.side.push_byte == 0xFF && b.side.damage_byte == 0xE0 && b.side.word4 == 0,
          "Item box record: form-0 sphere radius 8, 9 up, owner kind 5");

    const auto turned = os::WallBox({0, 0, 0}, {0, 0x4000, 0});
    Check(Near(turned.centre, {0, 25, 0}) && turned.half.x == 25, "Yawed wall box keeps its centre above the placement");
    const auto pitched = os::WallBox({0, 0, 0}, {0x4000, 0, 0});
    Check(Near(pitched.centre.y, 0, 1e-3f) && Near(std::fabs(pitched.centre.z), 25, 1e-3f),
          "Pitched wall box: the 25-up centre turns with the placement");

    // The engine pushes a body out of the exact records.
    port::stage_ccl::World engine;
    Check(engine.Add(w) && engine.Add(b), "Engine accepts both records");
    const port::ccl_shapes::PushSide body{0, 1, 0, 0};
    const auto boxed = engine.Resolve({1 + 10, 11, 3}, {1 + 14, 11, 3}, kR, body);
    Check(boxed.moved && boxed.position.x > 11, "Engine moves a body overlapping an item box outwards");
}

void HostPush() {
    os::World world;
    // Wall turned 45 degrees: local x is along (c, 0, -s) in world space.
    const auto box = os::WallBox({0, 0, 0}, {0, 0x2000, 0});
    Check(world.Add(box), "Host world accepts a rotated box");
    const float s = std::sqrt(0.5f);
    // A centre 27 along local x (2 inside the grown face) goes out to 25 + 4 - kInside.
    const Vec3 in{27 * s, 25, -27 * s};
    auto r = world.Resolve(in, kR);
    const float out = 25 + kR - os::kInside;
    Check(r.moved && !r.above && Near(r.position, {out * s, 25, -out * s}, 1e-3f), "Rotated face pushes along its normal");
    Check(!world.Resolve({30 * s, 25, -30 * s}, kR).moved, "Body beyond the grown face is not moved");
    Check(!world.Resolve(r.position, kR).moved, "A pushed body is stable");
    // Centre inside the box near the top face leaves through the top.
    r = world.Resolve({0, 48, 0}, kR);
    Check(r.moved && r.above && Near(r.position, {0, 50 + kR - os::kInside, 0}, 1e-3f), "Inside centre leaves by the nearest face");
    // Corner: pushed along the diagonal from the box corner.
    os::World plain;
    plain.Add(os::OrientedBox{{0, 0, 0}, {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}}, {10, 10, 10}});
    r = plain.Resolve({12, 12, 0}, kR);
    const float d = (kR - os::kInside) * std::sqrt(0.5f);
    Check(r.moved && Near(r.position, {10 + d, 10 + d, 0}, 1e-3f), "Corner contact pushes along the diagonal");

    // Signal: the reported capsule lies level; a body beside it goes out radially, one on its axis goes up.
    port::stage_signal::Signal sign({0, 0, 0}, {0, 0, 0}, {});
    const auto c = sign.Collision();
    os::World signs;
    Check(signs.Add(os::Capsule{{c.centre[0], c.centre[1], c.centre[2]}, {c.axis[0], c.axis[1], c.axis[2]}, c.radius,
                                c.half_length}), "Host world accepts the signal capsule");
    const float reach = c.radius + kR - os::kInside;
    r = signs.Resolve({5, 0, 2 + 3}, kR);
    Check(r.moved && Near(r.position, {5, 0, 2 + reach}, 1e-3f), "Capsule pushes radially from its axis");
    r = signs.Resolve({-3, 0, 2}, kR);
    Check(r.moved && r.above && Near(r.position, {-3, reach, 2}, 1e-3f), "A body on the axis leaves upwards");
    Check(!signs.Resolve({14 + kR + 1, 0, 2}, kR).moved, "Beyond the capsule end cap: no push");

    Check(!world.Add(os::Capsule{{0, 0, 0}, {0, 2, 0}, 1, 1}), "A non-unit axis is refused");
    Check(!world.Add(os::OrientedBox{{std::numeric_limits<float>::quiet_NaN(), 0, 0}, {}, {1, 1, 1}}), "NaN refused");
    Check(!world.Add(os::OrientedBox{{0, 0, 0}, {}, {-1, 1, 1}}), "Negative size refused");
    os::World full;
    for (std::size_t i = 0; i < os::World::capacity; ++i) full.Add(os::Capsule{{float(i), 0, 0}, {0, 1, 0}, 1, 1});
    Check(full.Size() == os::World::capacity && !full.Add(os::Capsule{}), "Full world refuses more");
    full.Clear();
    Check(full.Size() == 0 && !full.Resolve({0, 0, 0}, kR).moved, "Clear empties the world");
    Check(!world.Resolve({std::numeric_limits<float>::infinity(), 0, 0}, kR).moved, "Non-finite body ignored");
}

// A dashing leader pushed back out of a solid wall still breaks it (the push leaves it kInside within the grown box).
void BreakAfterPush() {
    using port::stage_breakable::Wall;
    const std::array<bool, 3> attack{true, false, false};
    const auto Motion = [](Vec3 a, Vec3 b) {
        port::stage_spring::Motion m;
        m.before = {a.x, a.y, a.z}; m.after = {b.x, b.y, b.z};
        return std::array<port::stage_spring::Motion, 3>{m, {{100, 0, 100}, {100, 0, 100}}, {{100, 0, 100}, {100, 0, 100}}};
    };
    const float s = std::sqrt(0.5f);
    // Rotated wall: host push.
    os::World world;
    world.Add(os::WallBox({0, 0, 0}, {0, 0x2000, 0}));
    const Vec3 before{40 * s, 0, -40 * s}, after{26 * s, 0, -26 * s}; // feet; centre 4 above
    const auto r = world.Resolve({after.x, after.y + kR, after.z}, kR);
    Check(r.moved, "Leader dashing into the rotated wall is pushed out");
    const Vec3 pushed{r.position.x, r.position.y - kR, r.position.z};
    Wall rotated({0, 0, 0}, {0, 0x2000, 0}, kR);
    Check(rotated.Step(Motion(before, pushed), attack) == 0u, "Rotated wall breaks on the pushed motion");
    Wall pressed({0, 0, 0}, {0, 0x2000, 0}, kR);
    Check(pressed.Step(Motion(pushed, pushed), attack) == 0u, "A leader pressed against the wall breaks it");

    // Unrotated wall: the engine's 9/4 response.
    port::stage_ccl::World engine;
    engine.Add(os::WallRecord({0, 0, 0}));
    const port::ccl_shapes::PushSide body{0, 1, 0, 0};
    const Vec3 b0{40, 0, 0}, b1{27, 0, 0};
    const auto e = engine.Resolve({b1.x, b1.y + kR, b1.z}, {b0.x, b0.y + kR, b0.z}, kR, body);
    Check(e.moved && e.position.x > 27, "Engine pushes the dashing leader out of the unrotated wall");
    const Vec3 epushed{e.position.x, e.position.y - kR, e.position.z};
    Wall upright({0, 0, 0}, {0, 0, 0}, kR);
    Check(upright.Step(Motion(b0, epushed), attack) == 0u, "Unrotated wall breaks on the engine-pushed motion");
}
} // namespace

int main() {
    try {
        Records();
        HostPush();
        BreakAfterPush();
        std::cout << "stage_object_solids_tests: " << checks << " checks passed (synthetic)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "stage_object_solids_tests failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
