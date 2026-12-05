// Synthetic expectations only: formulas from docs/COLLISION_SHAPES.md and the
// Python models fitted against the reference DOL in a Gekko interpreter. None of
// this is retail parity.
#include "port/ccl_shapes.hpp"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

using namespace port::ccl_shapes;

namespace {
unsigned checks = 0;
void Check(bool value, const char* message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}
bool Near(float a, float b, float tolerance = 2e-3f) { return std::fabs(a - b) <= tolerance; }
bool NearV(const Vec3& v, float x, float y, float z, float tolerance = 2e-3f) {
    return Near(v.x, x, tolerance) && Near(v.y, y, tolerance) && Near(v.z, z, tolerance);
}

// Receiver kind 2 with push byte 0, other kind 2 with push byte 2: allowed.
const PushSide kRecv{2, 0, 0, 0};
const PushSide kOther{2, 2, 0, 0};

LocalInput Make(Dims f9, Dims partner, Vec3 pos, Vec3 prev) {
    LocalInput in;
    in.form9 = f9;
    in.partner = partner;
    in.position = pos;
    in.previous = prev;
    in.receiver = kRecv;
    in.other = kOther;
    return in;
}

void Gating() {
    Check(PushAllowed({2, 0, 0, 0}, {2, 2, 0, 0}), "kind 2 receives a push-byte 2 other");
    Check(!PushAllowed({2, 0, 0, 0}, {2, 1, 0, 0}), "table 1 refuses a mismatching push byte");
    Check(!PushAllowed({1, 0, 0, 0}, {2, 0xFF, 0, 0}), "kind 1 never receives");
    Check(PushAllowed({8, 0, 0, 0}, {2, 0x01, 0, 0}), "kind 8 accepts any non-zero push byte");
    // Box kind 0 with form-9 push byte 0x10 is blocked by table 2, push byte 0 passes.
    Check(!PushAllowed({2, 0x10, 0, 0}, {0, 2, 0, 0}), "table 2 blocks kind 0 against push byte 0x10");
    Check(PushAllowed({2, 0x00, 0, 0}, {0, 2, 0, 0}), "table 2 passes push byte 0");
    Check(!PushAllowed({2, 0, 0x00, 0x4000}, {2, 2, 0x10, 0x4000}), "0x4000 pair rule with damage bit 0x10 blocks");
    Check(PushAllowed({2, 0, 0x00, 0x4000}, {2, 2, 0x10, 0}), "0x4000 pair rule needs both words");
    Check(PushAllowed({2, 0, 0x00, 0x4000}, {2, 2, 0x00, 0x4000}), "0x4000 pair rule needs the damage bit");
    Check(!PushAllowed({12, 0, 0, 0}, {2, 2, 0, 0}) && !PushAllowed({2, 0, 0, 0}, {13, 2, 0, 0}),
          "kinds outside both tables refuse");
}

void Pair92_93_98() {
    const Dims d9{0.8f, 1.0f, 0.5f}, dp{2.0f, 1.0f, 3.0f};
    // 9/2: reaction extent a9 + a = 2.8, |y| < b9 + b = 2.
    auto r = Resolve92(Make(d9, dp, {2.79f, 0, 0}, {9, 0, 0}));
    Check(r.reacted && r.moved && NearV(r.position, 2.7f, 0, 0), "9/2 side push ends 0.1 inside a9 + a");
    Check(r.form9_flags == 0x11 && r.partner_flags == 0x5, "9/2 side flags");
    Check(!Resolve92(Make(d9, dp, {2.81f, 0, 0}, {9, 0, 0})).reacted, "9/2 outside misses");
    r = Resolve92(Make(d9, dp, {0.3f, 1.5f, 0}, {0.3f, 9, 0}));
    Check(r.moved && NearV(r.position, 0.3f, 2.0f, 0), "9/2 lands on the top face");
    Check(r.form9_flags == 0x19 && r.partner_flags == 0x6, "9/2 landing flags");
    r = Resolve92(Make(d9, dp, {0.3f, -1.5f, 0}, {0.3f, -9, 0}));
    Check(r.moved && NearV(r.position, 0.3f, -2.0f, 0) && r.form9_flags == 0x11 && r.partner_flags == 0x4,
          "9/2 landing on the underside");
    r = Resolve92(Make(d9, dp, {2.6f, 1.5f, 0}, {9, 1.5f, 0}));
    Check(r.reacted && !r.moved && r.form9_flags == 0x1 && r.partner_flags == 0x4, "9/2 ring reports flags only");
    {
        // Interpreter (authored record w4 0x780204, 12-case probe): partner word4 0x04 drops the form-9 overlap bit in
        // the ring only, except for a kind-1 partner.
        LocalInput in = Make(d9, dp, {2.6f, 1.5f, 0}, {9, 1.5f, 0});
        in.other.word4 = 0x04;
        r = Resolve92(in);
        Check(r.reacted && r.form9_flags == 0x0 && r.partner_flags == 0x4, "9/2 ring with partner word4 0x04 drops the overlap bit");
        in.other.kind = 1;
        Check(Resolve92(in).form9_flags == 0x1, "9/2 ring keeps the overlap bit for a kind-1 partner");
    }

    // 9/3: landing at T - 0.05 by previous y, side push to exactly R.
    r = Resolve93(Make(d9, dp, {0.3f, 0.2f, 0}, {0.3f, 4, 0}));
    Check(r.moved && NearV(r.position, 0.3f, 1.95f, 0) && r.form9_flags == 0x19 && r.partner_flags == 0x3,
          "9/3 lands on top from above");
    r = Resolve93(Make(d9, dp, {0.3f, 0.2f, 0}, {0.3f, 0, 0}));
    Check(r.moved && NearV(r.position, 0.3f, -1.95f, 0) && r.form9_flags == 0x19 && r.partner_flags == 0x3,
          "9/3 previous y of exactly zero lands down but reports the face by the current y (interpreter)");
    {
        LocalInput in = Make(d9, dp, {0.6f, 0.2f, 0.8f}, {0.6f, 0, 0.8f});
        in.other.word4 = 0x04000000u;
        r = Resolve93(in);
        Check(r.moved && !r.unmodelled && NearV(r.position, 0.6f, 0.2f, 0.8f + 0.8f * (2.8f - 1.0f)) && r.form9_flags == 0x11 && r.partner_flags == 0x5,
              "9/3 word4 0x04000000 pushes only z, radially scaled, without landing");
    }
    r = Resolve93(Make(d9, dp, {2.5f, 0.2f, 0}, {9, 0, 0}));
    Check(r.moved && NearV(r.position, 2.8f, 0.2f, 0) && r.form9_flags == 0x11 && r.partner_flags == 0x5,
          "9/3 side push to a9 + a");

    // 9/8: capsule.
    r = Resolve98(Make(d9, dp, {1.0f, 0.5f, 0}, {9, 0, 0}));
    Check(r.moved && NearV(r.position, 2.8f, 0.5f, 0) && r.form9_flags == 0x11 && r.partner_flags == 0x5, "9/8 side");
    r = Resolve98(Make(d9, dp, {0, 0.5f, 0}, {9, 0, 0}));
    Check(r.moved && std::isnan(r.position.x) && std::isnan(r.position.y) && std::isnan(r.position.z),
          "9/8 on the exact axis gives NaN in all coordinates (observed in the interpreter)");
    r = Resolve98(Make(d9, dp, {0.3f, 1.4f, 0}, {9, 0, 0}));
    Check(r.moved && r.form9_flags == 0x11 && r.partner_flags == 0x3, "9/8 top cap flags");
    const float dx = r.position.x, dy = r.position.y - 1.0f;
    Check(Near(std::sqrt(dx * dx + dy * dy + r.position.z * r.position.z), 2.8f), "9/8 cap places the point at R");
    r = Resolve98(Make(d9, dp, {0.3f, -2.2f, 0}, {9, 0, 0}));
    Check(r.moved && r.partner_flags == 0x9, "9/8 bottom cap flags");
}

void Pair97_911() {
    const Dims d9{0.8f, 1.0f, 0.5f}, box{2.0f, 1.0f, 3.0f};
    // Probe numbers from the 9/7 interpreter section.
    auto r = Resolve97(Make(d9, box, {2.79f, 0, 0}, {9, 0, 0}), 0);
    Check(r.moved && NearV(r.position, 2.8f, 0, 0), "9/7 side from x = 2.79");
    r = Resolve97(Make(d9, box, {2.5f, 0, 0}, {9, 0, 0}), 0);
    Check(r.moved && NearV(r.position, 2.8f, 0, 0) && r.form9_flags == 0x15 && r.partner_flags == 0x5, "9/7 side from x = 2.5");
    r = Resolve97(Make(d9, box, {-2.5f, 0, 0}, {-9, 0, 0}), 0);
    Check(r.moved && NearV(r.position, -2.8f, 0, 0), "9/7 side from x = -2.5");
    Check(!Resolve97(Make(d9, box, {2.81f, 0, 0}, {9, 0, 0}), 0).reacted, "9/7 overlap ends at x = 2.8");
    Check(!Resolve97(Make(d9, box, {0, 2.01f, 0}, {0, 9, 0}), 0).reacted, "9/7 overlap ends at y = 2.0");
    r = Resolve97(Make(d9, box, {0.5f, 1.2f, 0.2f}, {0.5f, 4, 0.2f}), 0);
    Check(r.moved && NearV(r.position, 0.5f, 1.95f, 0.2f) && r.form9_flags == 0x19 && r.partner_flags == 0x3,
          "9/7 lands on top, final y 1.95 whatever the current y");
    r = Resolve97(Make(d9, box, {0.5f, 1.2f, 0.2f}, {0.5f, -4, 0.2f}), 0);
    Check(r.moved && NearV(r.position, 0.5f, -1.95f, 0.2f) && r.form9_flags == 0x13 && r.partner_flags == 0x9,
          "9/7 previous y below the centre lands on the underside");
    // Edge variant (partner word4 0x04000000): only z moves; interpreter fit scripts/fit_form9_pairs.py edge probe.
    r = Resolve97(Make(d9, box, {1.0f, 0, -1.0f}, {9, 0, 0}), 0x04000000u);
    Check(r.reacted && r.moved && !r.unmodelled && NearV(r.position, 1.0f, 0, 1.8f) && r.form9_flags == 0x15 && r.partner_flags == 0x5,
          "9/7 edge variant: z -> R + 2z on the near side");
    r = Resolve97(Make(d9, box, {1.0f, 0, 1.0f}, {0, 0, -3.0f}), 0x04000000u);
    Check(r.moved && NearV(r.position, 1.0f, 0, -1.8f), "9/7 edge variant: previous z below -0.1 mirrors the push");
    r = Resolve97(Make(d9, box, {1.0f, 0, 0.5f}, {0, 0, -0.05f}), 0x04000000u);
    Check(r.moved && NearV(r.position, 1.0f, 0, 3.8f), "9/7 edge variant: previous z of -0.05 keeps the + side");

    // 9/11: cap contact and the upright-frame wall contact.
    const Dims cyl{2.0f, 1.0f, 0.5f};
    r = Resolve911(Make({0.8f, 0, 0}, cyl, {0.3f, 1.4f, 0}, {0.3f, 4, 0}));
    Check(r.moved && NearV(r.position, 0.3f, 1.75f, 0) && r.form9_flags == 0x19 && r.partner_flags == 0x3,
          "9/11 top cap: y = b + a1 - 0.05");
    r = Resolve911(Make({0.8f, 0, 0}, cyl, {0.3f, -1.4f, 0}, {0.3f, -4, 0}));
    Check(r.moved && NearV(r.position, 0.3f, -1.75f, 0) && r.form9_flags == 0x13 && r.partner_flags == 0x9,
          "9/11 bottom cap");
    // Wall contact, upright frame (interpreter probe): d <= c + a1 pushes out to radius a1 + a along (x, z) / d.
    r = Resolve911(Make({0.8f, 0, 0}, cyl, {1.0f, 0.1f, 0}, {9, 0.1f, 0}));
    Check(r.reacted && r.moved && !r.unmodelled && NearV(r.position, 2.8f, 0.1f, 0) && r.form9_flags == 0x11 && r.partner_flags == 0x5,
          "9/11 wall: pushed out to radius a1 + a");
    r = Resolve911(Make({0.8f, 0, 0}, cyl, {0.0f, 0.1f, 0.5f}, {0, 0.1f, 9}));
    Check(r.moved && NearV(r.position, 0.0f, 0.1f, 2.8f), "9/11 wall: direction follows z");
    auto yawed = Make({0.8f, 0, 0}, cyl, {1.0f, 0.1f, 0}, {9, 0.1f, 0});
    yawed.yawed = true;
    Check(!Resolve911(yawed).unmodelled && Resolve911(yawed).moved, "9/11 wall in a yawed frame is the same local-frame rule");
    Check(!Resolve911(Make({0.8f, 0, 0}, {2.0f, 1.0f, 1.5f}, {0.1f, 0.2f, 0}, {0.1f, 0.2f, 0})).reacted,
          "9/11 inside the inner radius misses (d <= c - a1)");
}

void BlockedPushKeepsPosition() {
    const Dims d9{0.8f, 1.0f, 0.5f}, dp{2.0f, 1.0f, 3.0f};
    auto in = Make(d9, dp, {0.3f, 0.2f, 0}, {0.3f, 4, 0});
    in.other = {0, 2, 0, 0};
    in.receiver = {2, 0x10, 0, 0}; // table 2 for other kind 0 is 0x10
    const auto r = Resolve93(in);
    Check(r.reacted && !r.moved && NearV(r.position, 0.3f, 0.2f, 0), "a blocked push leaves the position");
    Check((r.form9_flags & kFlagPushed) == 0, "a blocked push clears 0x10");
    Check(r.form9_flags == 0x09, "the landing flag survives the block");
}

void Pair94_96() {
    const Dims d9{0.8f, 0.5f, 0.4f}, dp{2.0f, 1.5f, 3.0f};
    // 9/4 landing from above: y = bp + b9 - 0.01 = 1.99.
    auto r = Resolve94(Make(d9, dp, {0.5f, 2.2f, 0.5f}, {0.5f, 4, 0.5f}));
    Check(r.moved && Near(r.position.y, 1.99f) && r.form9_flags == 0x19 && r.partner_flags == 0x2, "9/4 top landing");
    // Landing from below: y = -bp - b9 - 0.01 = -2.01.
    r = Resolve94(Make(d9, dp, {0.5f, -2.0f, 0.5f}, {0.5f, -4, 0.5f}));
    Check(r.moved && Near(r.position.y, -2.01f) && r.form9_flags == 0x13 && r.partner_flags == 0x8, "9/4 bottom landing");
    // Side entry from +x at mid height: x = a_p + a9 - 0.001.
    r = Resolve94(Make(d9, dp, {2.5f, 0.2f, 0}, {12, 0.2f, 0}));
    Check(r.moved && NearV(r.position, 2.799f, 0.2f - 0.5f, 0) && r.form9_flags == 0x15 && r.partner_flags == 0x4,
          "9/4 side push classification and result");
    // 9/6 x- face from the left: x = -a_p + 0.001.
    const Dims d6{0.6f, 0.5f, 0.4f}, p6{2.0f, 1.5f, 2.5f};
    r = Resolve96(Make(d6, p6, {-1.5f, 0, 0}, {-9, 0, 0}));
    Check(r.moved && Near(r.position.x, -1.999f) && r.form9_flags == 0x19, "9/6 x- face");
}

void SpherePairs() {
    PairInput in;
    in.dims1 = {1.0f, 0, 0};
    in.dims2 = {1.0f, 0, 0};
    in.side1 = {2, 2, 0, 0}; // both sides carry push byte 2 so each may receive
    in.side2 = kOther;
    in.center1 = {0.5f, 0.3f, 0};
    auto s = Resolve99(in);
    Check(s.reacted && s.applied1 && s.second_side_exact, "9/9 reacts; the second side is the interpreter-verified -0.51*depth push");
    Check(Near(s.delta1.x, (2.0f - std::sqrt(0.5f * 0.5f + 0.3f * 0.3f)) * 0.49f) && s.delta1.y == 0.0f, "9/9 horizontal 0.49 push on the first owner");
    Check(s.flags1 == (kFlagOverlap | kFlagPushed), "9/9 flags");
    in.center1 = {2.0f, 0, 0};
    Check(!Resolve99(in).reacted, "9/9 exact tangency misses (strict compare)");

    in.center1 = {0.5f, 1.0f, 0};
    in.side2.word4 = 0;
    auto z = Resolve90(in);
    // The depth is r minus the full 3-D centre distance (interpreter, seed 73), the direction is horizontal.
    const float d9 = (2.0f - std::sqrt(0.5f * 0.5f + 1.0f)) * 0.49f;
    Check(z.reacted && Near(z.delta1.x, d9) && Near(z.delta2.x, -d9), "9/0 symmetric push");
    in.side2.word4 = 0x10000000u;
    z = Resolve90(in);
    Check(z.reacted && z.delta1.x == 0.0f && Near(z.delta1.y, (2.0f - 1.0f) * 0.49f), "9/0 vertical direction variant");

    // 9/10 as fn_800282DC: swept segment, radii a + a (no -0.1). Analytic cases; the formula itself is
    // compared with the interpreter by scripts/probe_pair_910.py and the whole-frame goldens.
    Check(Sweep910({0, 0, 0}, {-4, 0, 0}, 0.5f, 0.5f, {-2, 0.9f, 0}), "9/10 sweep: passes the sphere mid-segment");
    Check(!Sweep910({0, 0, 0}, {-4, 0, 0}, 0.5f, 0.5f, {-2, 1.1f, 0}), "9/10 sweep: misses by the radius sum");
    Check(Sweep910({0, 0, 0}, {-4, 0, 0}, 0.5f, 0.5f, {0.8f, 0, 0}), "9/10 sweep: end point inside");
    Check(!Sweep910({0, 0, 0}, {-4, 0, 0}, 0.5f, 0.5f, {1.2f, 0, 0}), "9/10 sweep: beyond the end, not on the line segment");
    Check(!Sweep910({1, 2, 3}, {1, 2, 3}, 0.5f, 0.5f, {1, 2, 3}), "9/10 sweep: zero length segment never hits");

    in.side2.word4 = 0;
    in.center1 = {1.95f, 0, 0};
    Check(!Resolve910(in).reacted, "9/10 trigger ends at a + a9 - 0.1");
    in.center1 = {1.8f, 0, 0};
    const auto t = Resolve910(in);
    Check(t.reacted && t.flags1 == kFlagOverlap && !t.applied1 && t.delta1.x == 0.0f, "9/10 flag only, nothing moved");

    in.center1 = {0.5f, 0, 0};
    in.side1 = {2, 2, 0, 0};
    in.side2 = {2, 0, 0, 0}; // side 1 sees push byte 0 and is refused
    s = Resolve99(in);
    Check(!s.applied1 && s.applied2 && s.flags1 == kFlagOverlap, "gating applies per side");
}

void CylinderPairs() {
    PairInput in;
    in.dims1 = {0.5f, 1.0f, 0.4f};
    in.dims2 = {2.0f, 1.0f, 0};
    in.side1 = kRecv;
    in.side2 = kOther;
    // push variant: landing needs the form-1 top inside the lower two fifths.
    in.center1 = {0.5f, 1.8f, 0}; // bottom1 0.8, top1 2.8; top2 = 1.0
    auto c = Resolve91(in, false);
    Check(c.reacted && c.applied9 && Near(c.delta9.y, 1.0f - 0.8f - 0.01f) && (c.flags9 & kFlagAbove) && (c.flags1 & kFlagBelow),
          "9/1 landing");
    in.center1 = {0.5f, -1.5f, 0}; // bottom1 -2.5, top1 -0.5; bottom2 = -1
    c = Resolve91(in, false);
    Check(c.reacted && c.applied9 && Near(c.delta9.y, -1.0f + 0.01f + 0.5f) && (c.flags9 & kFlagBelow), "9/1 head bump");
    // zero-push variant: fitted to the interpreter in the engine pass (see pair_engine golden);
    // here only the gate and the fact that the branch is now modelled are checked.
    in.dims1 = {0.5f, 0, 0};
    in.center1 = {0.2f, 1.0f, 0};
    c = Resolve91(in, true);
    Check(c.reacted && !c.unmodelled, "9/1 zero-push is modelled");
    in.center1 = {5.0f, 0, 0};
    Check(!Resolve91(in, true).reacted, "9/1 zero-push gate misses");
}

// Hit recording and damage: synthetic model of fn_8003B7C8 / fn_8003B97C (verified
// against the interpreter by scripts/probe_hit_damage.py on the reference DOL
// before the local copy was overwritten; the kind table is supplied here).
void HitAndDamage() {
    const PushSide a{2, 1, 0x02, 0}, b{2, 1, 0x00, 0};
    ContactList la, lb;
    for (int i = 0; i < 10; ++i) RecordContact(la, a, b, static_cast<std::int16_t>(i), 0, 7);
    Check(la.count == 8 && (la.flags & kFlagOverlap), "full contact list drops entries but keeps the flag");
    RecordContact(lb, PushSide{2, 1, 0, 0x08}, b, 0, 0, 7);
    Check(lb.count == 0 && lb.flags == 0, "word4 0x08 skips recording");
    RecordContact(lb, a, PushSide{2, 1, 0, 0x04}, 0, 0, 7);
    Check(lb.count == 0 && lb.flags == 0, "other word4 0x04 skips recording");

    DamageInput in;
    in.attacker = {2, 0, 0x12, 0}; in.victim = {3, 0, 0x04, 0x400};
    in.victim_hp = 10; in.attacker_strength = 3; in.kind_mask = 0x10;
    auto o = ApplyDamage(in);
    Check(o.damaged && o.victim_hp == 7 && (o.victim_flags & 0x20) && (o.victim_damage_byte & 0x10), "damage applies");
    in.attacker.damage_byte = 0x00;  // a solid with a zero damage byte never damages
    Check(!ApplyDamage(in).damaged, "zero damage byte never damages");
    in.attacker.damage_byte = 0x12; in.victim.damage_byte = 0x08;
    Check(!ApplyDamage(in).damaged, "defense not below attack level blocks");
    in.victim.damage_byte = 0x04; in.victim.word4 = 0x800 | 0x400;
    Check(ApplyDamage(in).victim_hp == 9, "word4 0x800 costs one HP");
    in.victim.word4 = 0x20000 | 0x400;
    o = ApplyDamage(in);
    Check(o.damaged && o.victim_hp == 10, "word4 0x20000 keeps HP");
    in.victim.word4 = 0x400; in.victim_flags = 0xA0;
    Check(!ApplyDamage(in).damaged, "guarded and already damaged victim ignored");
    in.victim_flags = 0; in.attacker.kind = 0; in.victim.kind = 1; in.same_team = true;
    Check(!ApplyDamage(in).damaged, "same team kinds 0/1/9 ignored");
    in.victim.kind = 3;
    Check(ApplyDamage(in).damaged, "same team is irrelevant for other victim kinds");
}

// Interpreter-derived damage rows (scripts/probe_hit_damage.py on the pinned DOL,
// attacker A -> victim B). Synthetic expectations, not retail parity.
void DamageGolden(const char* path) {
    static const std::uint8_t table[12] = {32, 32, 64, 64, 128, 128, 0, 0, 0, 32, 0, 0};
    std::ifstream file(path);
    Check(file.good(), "damage golden file is readable");
    std::string line;
    int team[27] = {};
    unsigned rows = 0, effects = 0;
    while (std::getline(file, line)) {
        if (line.rfind("# team ", 0) == 0) {
            std::istringstream w(line.substr(7));
            std::string kv;
            while (w >> kv) {
                const auto c = kv.find(':');
                const int n = std::stoi(kv.substr(0, c));
                if (n >= -3 && n < 24) team[n + 3] = std::stoi(kv.substr(c + 1));
            }
            continue;
        }
        if (line.empty() || line[0] == '#') continue;
        std::istringstream w(line);
        long v[12], g[6];
        std::string bar;
        for (long& x : v) w >> x;
        w >> bar;
        for (long& x : g) w >> x;
        Check(!w.fail() && bar == "|", "damage golden line parses");
        DamageInput in;
        in.attacker = {static_cast<std::uint16_t>(v[0]), 0, static_cast<std::uint8_t>(v[8]), static_cast<std::uint32_t>(v[10])};
        in.victim = {static_cast<std::uint16_t>(v[1]), 0, static_cast<std::uint8_t>(v[9]), static_cast<std::uint32_t>(v[11])};
        in.victim_flags = static_cast<std::uint16_t>(v[3]);
        in.victim_hp = static_cast<std::int16_t>(v[5]);
        in.attacker_strength = static_cast<std::int16_t>(v[4]);
        in.kind_mask = v[1] < 12 ? table[v[1]] : 0;
        in.same_team = team[v[6] + 3] == team[v[7] + 3];
        const DamageOutcome o = ApplyDamage(in);
        Check(o.victim_flags == g[0] && o.victim_damage_byte == g[1] && o.victim_hp == g[2], line.c_str());
        ++rows;
        effects += o.damaged;
    }
    Check(rows >= 1000 && effects >= 20, "damage golden file has enough effective cases");
}

void GoldenFile(const char* path) {
    std::ifstream file(path);
    Check(file.good(), "golden expectation file is readable");
    std::string line;
    unsigned counts[16] = {};
    unsigned moved[16] = {};
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream words(line);
        int form;
        float v[12];
        std::string arrow;
        std::string out[3];
        int flags;
        words >> form;
        for (float& value : v) words >> value;
        words >> arrow >> out[0] >> out[1] >> out[2] >> flags;
        Check(!words.fail() && arrow == "->", "golden line parses");
        const LocalInput in = Make({v[0], v[1], v[2]}, {v[3], v[4], v[5]}, {v[6], v[7], v[8]}, {v[9], v[10], v[11]});
        const Contact r = ResolveLocal(form, in);
        const float got[3] = {r.position.x, r.position.y, r.position.z};
        for (int i = 0; i < 3; ++i) {
            const bool nan = out[i] == "nan";
            if (nan) Check(std::isnan(got[i]), "golden NaN coordinate");
            else Check(std::fabs(got[i] - std::stof(out[i])) < 3e-3f, line.c_str());
        }
        if (flags >= 0) Check(r.form9_flags == flags, line.c_str());
        ++counts[form];
        if (r.moved) ++moved[form];
    }
    for (int form : {2, 3, 4, 6, 8}) {
        Check(counts[form] >= 200, "golden file covers every connected pair");
        Check(moved[form] >= 20, "golden file exercises responses for every connected pair");
    }
}
} // namespace

int main(int argc, char** argv) {
    try {
        Gating();
        Pair92_93_98();
        Pair97_911();
        BlockedPushKeepsPosition();
        Pair94_96();
        SpherePairs();
        CylinderPairs();
        HitAndDamage();
        DamageGolden(argc > 2 ? argv[2] : "hit_damage_expectations.txt");
        GoldenFile(argc > 1 ? argv[1] : "form9_pair_expectations.txt");
    } catch (const std::exception& error) {
        std::cerr << "ccl_response_tests failed: " << error.what() << " (after " << checks << " checks)\n";
        return 1;
    }
    std::cout << "ccl_response_tests passed " << checks << " synthetic-expectation checks (not retail parity)\n";
    return 0;
}
