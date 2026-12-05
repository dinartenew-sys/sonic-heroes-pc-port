#include "port/ccl_shapes.hpp"

#include <cmath>
#include <limits>

namespace port::ccl_shapes {
namespace {
bool Overlap(const RecordView& first, const RecordView& second) noexcept {
    // Keep the operation order and single-precision rounding of the verified
    // PPC predicate. Volatile temporaries prevent wider intermediate values
    // on 32-bit x86 builds from changing strict tangency decisions.
    volatile float dx = first.center[0] - second.center[0];
    volatile float dy = first.center[1] - second.center[1];
    volatile float dz = first.center[2] - second.center[2];
    volatile float dx2 = dx * dx;
    volatile float dy2 = dy * dy;
    volatile float dz2 = dz * dz;
    volatile float xy = dx2 + dy2;
    volatile float distance2 = dz2 + xy;
    volatile float radius = first.dimensions[0] + second.dimensions[0];
    volatile float radius2 = radius * radius;
    return distance2 < radius2;
}
}

bool Form9Form9Overlap(const RecordView& first, const RecordView& second) noexcept {
    return Overlap(first, second);
}

bool Form9Form0Overlap(const RecordView& first, const RecordView& second) noexcept {
    return Overlap(first, second);
}

} // namespace port::ccl_shapes

// ---------------------------------------------------------------------------
// Form-9 pair responses. See docs/COLLISION_SHAPES.md. Synthetic-interpreter
// expectations of the reference handlers, not retail parity.
namespace port::ccl_shapes {
float RecordReach(int form, const Dims& d) noexcept {
    switch (form) {
    case 0: return d.a;
    case 8: return d.a + d.b;
    case 1: case 2: case 3: case 10: case 11: return std::sqrt(d.a * d.a + d.b * d.b);
    default: return std::sqrt(d.a * d.a + d.b * d.b + d.c * d.c);
    }
}

namespace {

constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();

float Sq(float v) noexcept { return v * v; }
float Hyp(float x, float z) noexcept { return std::sqrt(x * x + z * z); }

// Gate for a form-9 move: a blocked push leaves the position and drops 0x10.
Contact Gate(Contact contact, const LocalInput& in) noexcept {
    if (contact.reacted && contact.moved && PushAllowed(in.other, in.receiver)) {
        contact.partner_moved = true;
        contact.partner_delta = {-(contact.position.x - in.position.x), -(contact.position.y - in.position.y),
                                 -(contact.position.z - in.position.z)};
        contact.partner_flags = static_cast<std::uint16_t>(contact.partner_flags | kFlagPushed);
    }
    if (contact.reacted && contact.moved && !PushAllowed(in.receiver, in.other)) {
        contact.position = in.position;
        contact.moved = false;
        contact.form9_flags = static_cast<std::uint16_t>(contact.form9_flags & ~kFlagPushed);
    }
    return contact;
}

Contact Start(const LocalInput& in) noexcept {
    Contact c;
    c.position = in.position;
    return c;
}

Contact Move(Contact c, Vec3 position, std::uint16_t f9, std::uint16_t fp) noexcept {
    c.reacted = true;
    c.moved = true;
    c.position = position;
    c.form9_flags = f9;
    c.partner_flags = fp;
    return c;
}

Contact Flags(Contact c, std::uint16_t f9, std::uint16_t fp) noexcept {
    c.reacted = true;
    c.form9_flags = f9;
    c.partner_flags = fp;
    return c;
}

Contact Unmodelled(Contact c) noexcept {
    c.reacted = true;
    c.unmodelled = true;
    return c;
}

Vec3 Horizontal(float x, float y, float z, float dx, float dz) noexcept { return {x + dx, y, z + dz}; }

} // namespace

bool PushAllowed(const PushSide& receiver, const PushSide& other) noexcept {
    if (receiver.kind >= kPushTable1.size() || other.kind >= kPushTable1.size()) return false;
    if ((kPushTable1[receiver.kind] & other.push_byte) == 0) return false;
    if ((receiver.word4 & 0x4000u) != 0 && (other.word4 & 0x4000u) != 0 && (other.damage_byte & 0x10u) != 0)
        return false;
    if ((kPushTable2[other.kind] & receiver.push_byte) != 0) return false;
    return true;
}

// 9/4 and 9/6 never push the partner in the interpreter (0 of 36 reacting calls where the
// generic gate would allow it), so their partner push is cleared here.
Contact NoPartnerPush(Contact c) noexcept {
    c.partner_moved = false;
    c.partner_delta = {};
    c.partner_flags = static_cast<std::uint16_t>(c.partner_flags & ~kFlagPushed);
    return c;
}

// 9/2 fn_80037490: cylinder. Partner record flag 0x10000000 assumed clear.
Contact Resolve92(const LocalInput& in) noexcept {
    Contact c = Start(in);
    const float a9 = in.form9.a, b9 = in.form9.b, c9 = in.form9.c;
    const float ap = in.partner.a, bp = in.partner.b;
    const float x = in.position.x, y = in.position.y, z = in.position.z;
    const float rho = Hyp(x, z), t = b9 + bp, r = a9 + ap;
    if (!(rho < r && std::fabs(y) < t)) return c;
    if (y * y < Sq(t - 3.0f)) {
        const float s = r - rho - 0.1f;
        if (rho * rho < 0.01f) return Gate(Move(c, {x, y, z + 0.1f * s}, 0x11, 0x5), in);
        return Gate(Move(c, Horizontal(x, y, z, x / rho * s, z / rho * s), 0x11, 0x5), in);
    }
    if (y <= 0.1f && y > -0.1f) {
        // Thin band around the partner mid-plane when t = b9 + bp is within 0.1 of 3: the interpreter
        // pushes +z by 0.1 * (t - |y|) (the rho < 0.1 fallback form), whatever rho is.
        return NoPartnerPush(Gate(Move(c, {x, y, z + 0.1f * (t - std::fabs(y))}, 0x11, 0x4), in));
    }
    if (rho < c9 + ap) {
        const bool top = y > 0.0f;
        // Cap contact never pushes the partner in the interpreter (3 of 3 fuzz scenes where the
        // generic gate would have), unlike the side branch above.
        return NoPartnerPush(Gate(Move(c, {x, std::copysign(t, y), z}, top ? 0x19 : 0x11, top ? 0x6 : 0x4), in));
    }
    // Ring between c9 + a and a9 + a: flags only. Partner word4 0x04 drops the form-9 overlap bit here (interpreter,
    // authored record w4 0x780204 and a 12-case probe; the side and cap branches keep it; a kind-1 partner keeps it).
    if ((in.other.word4 & 0x04u) != 0 && in.other.kind != 1) return Flags(c, 0x0, 0x4);
    return Flags(c, 0x1, 0x4);
}

// 9/3 fn_800361FC: cylinder, landing face from the previous local y.
Contact Resolve93(const LocalInput& in) noexcept {
    Contact c = Start(in);
    const float a9 = in.form9.a, b9 = in.form9.b, c9 = in.form9.c;
    const float ap = in.partner.a, bp = in.partner.b;
    const float x = in.position.x, y = in.position.y, z = in.position.z;
    const float rho = Hyp(x, z), t = b9 + bp, r = a9 + ap;
    if (!(rho < r && std::fabs(y) < t)) return c;
    if ((in.other.word4 & 0x0C000000u) != 0) {
        // Partner word4 0x04000000 / 0x08000000 (interpreter sweep, scripts-local y3): no landing; a radial
        // side push to rho = a9 + a. 0x04000000 applies only the z component (x is zeroed after the
        // direction is normalised, not renormalised); 0x08000000 alone pushes both. A direction shorter
        // than 0.1 falls back to the previous (x, z), then to +z.
        float dx = x, dz = z;
        if (dx * dx + dz * dz <= 0.01f) {
            dx = in.previous.x; dz = in.previous.z;
            if (dx * dx + dz * dz <= 0.01f) { dx = 0.0f; dz = 1.0f; }
        }
        const float n = Hyp(dx, dz);
        dx /= n; dz /= n;
        if ((in.other.word4 & 0x04000000u) != 0) dx = 0.0f;
        const float s = r - rho;
        return Gate(Move(c, Horizontal(x, y, z, dx * s, dz * s), 0x11, 0x5), in);
    }
    if (rho < c9 + ap) {
        // The target height follows the previous local y, the reported face the current y
        // (interpreter: previous y above, current y below gives a move up with the "below" flags).
        const bool up = in.previous.y > 0.0f, face_up = y > 0.0f;
        return Gate(Move(c, {x, up ? (t - 0.05f) : -(t - 0.05f), z}, face_up ? 0x19 : 0x13, face_up ? 0x3 : 0x9), in);
    }
    const float s = r - rho;
    return Gate(Move(c, Horizontal(x, y, z, x / rho * s, z / rho * s), 0x11, 0x5), in);
}

// 9/8 fn_8002C4C4: capsule on the partner Y axis, half length b, radius a9 + a.
namespace {
// Interpreter-verified for 9/8 (400 fuzz scenes: 8 with both sides gated): when the form-9 owner and
// the partner can both be pushed, each moves half of the single-sided distance.
Contact HalveWhenBothMove(Contact c, const LocalInput& in) noexcept {
    if (c.moved && c.partner_moved) {
        c.position = {in.position.x + 0.5f * (c.position.x - in.position.x), in.position.y + 0.5f * (c.position.y - in.position.y),
                      in.position.z + 0.5f * (c.position.z - in.position.z)};
        c.partner_delta = {0.5f * c.partner_delta.x, 0.5f * c.partner_delta.y, 0.5f * c.partner_delta.z};
    }
    return c;
}
Contact Resolve98Single(const LocalInput& in) noexcept;
} // namespace

Contact Resolve98(const LocalInput& in) noexcept {
    // 0x04000000 and 0x10000000 on the partner record select other branches of fn_8002C4C4 (they move
    // the pair along different axes); both together act as 0x10000000.
    const std::uint32_t axis = in.other.word4 & 0x14000000u;
    if (axis != 0) {
        // Interpreter-fitted (scripts/fit_form9_8_variants.py, 1800 random cases, 0 mismatches): same
        // reaction gate as the capsule, but the push is along one axis only. 0x04000000 moves z to
        // sign(z) * sqrt(R^2 - x^2); 0x10000000 moves y to +-(bp + sqrt(R^2 - rho)) (rho, not rho^2),
        // signed by y inside the shaft and by the hit cap outside it. The form-9 flags are 0x11 and the
        // partner flags 0x5 inside the shaft, 0x3 above and 0x9 below it.
        Contact c = Start(in);
        const float r = in.form9.a + in.partner.a, bp = in.partner.b;
        const float x = in.position.x, y = in.position.y, z = in.position.z;
        const float rho2 = x * x + z * z;
        if (!(rho2 < r * r)) return c;
        int face = 0; // 0 shaft, 1 top cap, -1 bottom cap
        if (std::fabs(y) > bp) {
            if (rho2 + Sq(y - bp) < r * r) face = 1;
            else if (rho2 + Sq(y + bp) < r * r) face = -1;
            else return c;
        }
        const std::uint16_t pf = face == 0 ? 0x5 : (face > 0 ? 0x3 : 0x9);
        // Both bits together (0x14000000) behave exactly as 0x10000000 (interpreter, 900 random cases, 0 mismatches).
        if (axis == 0x04000000u) return HalveWhenBothMove(Gate(Move(c, {x, y, std::copysign(std::sqrt(r * r - x * x), z)}, 0x11, pf), in), in);
        const float mag = bp + std::sqrt(r * r - std::sqrt(rho2));
        const float sgn = face == 0 ? y : static_cast<float>(face);
        return HalveWhenBothMove(Gate(Move(c, {x, std::copysign(mag, sgn), z}, 0x11, pf), in), in);
    }
    return HalveWhenBothMove(Resolve98Single(in), in);
}

namespace {
Contact Resolve98Single(const LocalInput& in) noexcept {
    Contact c = Start(in);
    const float a9 = in.form9.a;
    const float ap = in.partner.a, bp = in.partner.b;
    const float x = in.position.x, y = in.position.y, z = in.position.z;
    const float r = a9 + ap, rho2 = x * x + z * z;
    if (!(rho2 < r * r)) return c;
    if (std::fabs(y) <= bp) {
        const float rho = std::sqrt(rho2);
        if (rho == 0.0f) return Gate(Move(c, {kNaN, kNaN, kNaN}, 0x11, 0x5), in); // 0/0 on the exact axis
        return Gate(Move(c, {x * r / rho, y, z * r / rho}, 0x11, 0x5), in);
    }
    float cy = 0.0f;
    bool top = false;
    if (rho2 + Sq(y - bp) < r * r) { cy = bp; top = true; }
    else if (rho2 + Sq(y + bp) < r * r) { cy = -bp; }
    else return c;
    const float dy = y - cy;
    const float s = r / std::sqrt(x * x + dy * dy + z * z);
    return Gate(Move(c, {x * s, cy + dy * s, z * s}, 0x11, top ? 0x3 : 0x9), in);
}
} // namespace

// 9/6 fn_800311CC, mode word 0, upright partner, record flag bit clear.
Contact Resolve96(const LocalInput& in) noexcept {
    Contact c = Start(in);
    const float a9 = in.form9.a, b9 = in.form9.b, c9 = in.form9.c;
    const float ap = in.partner.a, bp = in.partner.b, cp = in.partner.c;
    const float x = in.position.x, y = in.position.y, z = in.position.z;
    const float px = in.previous.x, py = in.previous.y, pz = in.previous.z;
    const float h = a9;
    const float xc = b9 - x, xp = b9 - px;
    const float f5 = xc - b9;
    if (f5 < ap) { // strict: a tie (f5 == ap) does not react (interpreter, fuzz f6_40)
        const float f2 = 0.6f * f5 + 0.4f * (xc + b9);
        if (ap < f2 || ((xp - b9) > ap - 0.1f && xc < xp)) {
            if (std::fabs(z) < c9 + cp && std::fabs(y) < c9 + bp) return Gate(Move(c, {-ap + 0.001f, y, z}, 0x19, 0x3), in);
            return c;
        }
    }
    const float f2 = xc + b9;
    if (-ap < f2 && f2 < 2.0f - ap) {
        if (std::fabs(z) < h + cp && std::fabs(y) < h + bp) return Gate(Move(c, {ap + 2.0f * b9, y, z}, 0x13, 0x9), in);
        return c;
    }
    if (!(f2 > -ap && ap > f5)) return c;
    const float e1 = h + cp, e2 = h + bp;
    const bool curIn = std::fabs(z) < e1 && std::fabs(y) < e2;
    const bool prevIn = std::fabs(pz) < e1 && std::fabs(py) < e2;
    if (prevIn) {
        if (!curIn) return c;
        const float u = pz, v = py;
        int r;
        if (e1 > e2) {
            const float g = u + e1 - e2;
            if (-g > v && v > g) r = 0;
            else {
                const float hh = u - e1 + e2;
                if (-hh < v && v < hh) r = 1;
                else r = v < 0 ? 2 : 3;
            }
        } else {
            const float g = v + e2 - e1;
            if (-g > u && u > g) r = 2;
            else {
                const float hh = v - e2 + e1;
                if (-hh < u && u < hh) r = 3;
                else r = u < 0 ? 0 : 1;
            }
        }
        if (r == 0) return Gate(Move(c, {x, y, -e1 + 0.001f}, 0x15, 0x5), in);
        if (r == 1) return Gate(Move(c, {x, y, e1 - 0.001f}, 0x15, 0x5), in);
        if (r == 2) return Gate(Move(c, {x, -e2 + 0.001f, z}, 0x15, 0x5), in);
        return Gate(Move(c, {x, e2 - 0.001f, z}, 0x15, 0x5), in);
    }
    const float dz = z - pz, dy = y - py;
    Vec3 out{x, y, z};
    bool hit = false;
    int faces = 0;
    if (dz > 0.0f) {
        const float fz = -e1;
        if (pz <= fz && fz <= z) {
            const float yi = py + (dy / dz) * (fz - pz);
            if (-e2 <= yi && yi <= e2) { out.z = fz + 0.001f; hit = true; ++faces; }
        }
    } else {
        const float fz = e1;
        if (z <= fz && fz <= pz && dz != 0.0f) {
            const float yi = py + (dy / dz) * (fz - pz);
            if (-e2 <= yi && yi <= e2) { out.z = fz - 0.001f; hit = true; ++faces; }
        }
    }
    if (dy > 0.0f) {
        const float fy = -e2;
        if (py <= fy && fy <= y && dy != 0.0f) {
            const float zi = pz + (dz / dy) * (fy - py);
            if (-e1 <= zi && zi <= e1) { out.y = fy + 0.001f; hit = true; ++faces; }
        }
    } else {
        const float fy = e2;
        if (y <= fy && fy <= py && dy != 0.0f) {
            const float zi = pz + (dz / dy) * (fy - py);
            if (-e1 <= zi && zi <= e1) { out.y = fy - 0.001f; hit = true; ++faces; }
        }
    }
    if (!hit) return c;
    c = Gate(Move(c, out, 0x15, 0x5), in);
    c.repeat = faces > 1;
    return c;
}

// 9/4 fn_800383A4: landing blocks and swept side-push classification only
// (mode word 0, partner yaw 0, partner/record flag bits clear). Other cases that
// the model leaves unclassified report no reaction; they are not "decoded no".
Contact Resolve94Body(const LocalInput& in) noexcept {
    Contact c = Start(in);
    const float a9 = in.form9.a, b9 = in.form9.b, c9 = in.form9.c;
    const float ap = in.partner.a, bp = in.partner.b, cp = in.partner.c;
    const float x = in.position.x, y = in.position.y, z = in.position.z;
    const float px = in.previous.x, py = in.previous.y, pz = in.previous.z;
    const float X = x - b9 * in.yaw_cos, Z = z - b9 * in.yaw_sin;
    const float f7 = (X * X + Z * Z) - (px * px + pz * pz);
    const float f19 = y - b9, f20 = y + b9, f4 = bp + b9 - 1.0f, PY = py + b9;
    bool top = false;
    if (f19 <= bp + 0.01f && PY >= f4 && std::fabs(X) < c9 + ap && std::fabs(Z) < c9 + cp) top = true;
    else if (f7 < 0.0f && f19 <= bp + 1.0f && y >= f4 && PY >= f4 && std::fabs(X) < a9 + ap && std::fabs(Z) < a9 + cp)
        top = true;
    if (top) return Gate(Move(c, {x, y + bp - 0.01f - f19, z}, 0x19, 0x2), in);
    if (f20 > -bp - 0.01f && (PY <= -f4 || (PY <= -bp && y <= -bp)) && std::fabs(X) < 0.99f * (a9 + ap) &&
        std::fabs(Z) < 0.99f * (a9 + cp) && std::fabs(px) < 0.99f * (a9 + ap) && std::fabs(pz) < 0.99f * (a9 + cp))
        return Gate(Move(c, {x, y - bp - 0.01f - f20, z}, 0x13, 0x8), in);
    // swept side push
    if (!(-bp - b9 + 0.3f < y && y < bp + b9 - 0.01f)) return c;
    const float hx = ap + a9, hz = cp + a9;
    char axis = 0;
    float sign = 0;
    // Partner word4 0x04000000 forces the z axis (hypothesis from the interpreter, checked by the golden and
    // fuzz scenes); 0x10000000 keeps the reaction but leaves x and z where they are (only y - b9 moves).
    const bool force_z = (in.other.word4 & 0x04000000u) != 0, keep_xz = (in.other.word4 & 0x10000000u) != 0;
    if (std::fabs(px) < hx && std::fabs(pz) < hz) {
        if (!(std::fabs(X) < hx && std::fabs(Z) < hz)) return c;
        // Equal face distances go to the axis with the smaller half extent, x when they are equal (the same wedge
        // structure as 9/6; interpreter seeds 1119 (x), fuzz 41000 f4_14 (z)).
        const float dxf = hx - std::fabs(px), dzf = hz - std::fabs(pz);
        if (!force_z && (dxf < dzf || (dxf == dzf && hx <= hz))) { axis = 'x'; sign = px > 0 ? 1.0f : -1.0f; }
        else { axis = 'z'; sign = pz > 0 ? 1.0f : -1.0f; }
    } else {
        // Forced-z (partner word4 0x04000000): a path that stays outside the x half extent at both ends does not react
        // (interpreter, fresh seeds 60000 f4_42 / 60001 f4_41 / 60003 f4_39).
        if (force_z && std::fabs(px) > hx && std::fabs(X) > hx) return c;
        float ent = -1e9f, ex = 1e9f;
        const float s0[2] = {px, pz}, d[2] = {X - px, Z - pz}, h[2] = {hx, hz};
        for (int i = force_z ? 1 : 0; i < 2; ++i) {
            if (d[i] == 0.0f) {
                if (std::fabs(s0[i]) > h[i]) return c;
                continue;
            }
            float t1 = (-h[i] - s0[i]) / d[i], t2 = (h[i] - s0[i]) / d[i];
            if (t1 > t2) { const float t = t1; t1 = t2; t2 = t; }
            if (t1 > ent) { ent = t1; axis = i == 0 ? 'x' : 'z'; sign = d[i] > 0 ? -1.0f : 1.0f; }
            if (t2 < ex) ex = t2;
        }
        if (ex < ent || ent < 0.0f || ent > 1.0f) return c; // tangent entry==exit still hits (interpreter, fuzz f4_11, f4_54)
        // fn_800383A4 tests the entering x face and the entering z face independently (inclusive bounds, the crossing
        // coordinate interpolated in float); a corner path fires both, and the z face is stored last.
        const float dxs = X - px, dzs = Z - pz;
        if (!force_z && dxs != 0.0f && dzs != 0.0f) {
            const float fx = dxs > 0.0f ? -hx : hx, fz = dzs > 0.0f ? -hz : hz;
            const bool crx = dxs > 0.0f ? (px <= fx && fx <= X) : (X <= fx && fx <= px);
            const bool crz = dzs > 0.0f ? (pz <= fz && fz <= Z) : (Z <= fz && fz <= pz);
            const float zc = pz + (dzs / dxs) * (fx - px), xc = px + (dxs / dzs) * (fz - pz);
            if (crx && crz && -hz <= zc && zc <= hz && -hx <= xc && xc <= hx) { axis = 'z'; sign = pz > 0 ? 1.0f : -1.0f; c.repeat = true; }
        }
    }
    if (keep_xz) return Gate(Move(c, {x, y - b9, z}, 0x15, 0x4), in);
    if (axis == 'x') return Gate(Move(c, {sign * (hx - 0.001f), y - b9, Z}, 0x15, 0x4), in);
    return Gate(Move(c, {X, y - b9, sign * (hz - 0.001f)}, 0x15, 0x4), in);
}

// fn_800383A4 mode word (global 0x8042C1A0, 0x8003846C): the form-9 centre is shifted by -b9 (even modes) or +b9
// (odd) along x (0,1), y (2,3) or z (4,5); mode 0 is the body above. Mode m runs the mode-0 body at the position
// moved by D = shift(m) - shift(0). A side push keeps that result; every other outcome moves back by D
// (interpreter fit, 3500 random cases, 0 mismatches). Modes outside 0..5 are unmodelled.
Contact Resolve94(const LocalInput& in) noexcept {
    const int m = in.axis_mode;
    if (m < 0 || m > 5) { Contact c = Start(in); c.unmodelled = true; return c; }
    if (m == 0) return Resolve94Body(in);
    const float b = in.form9.b;
    float d[3] = {0.0f, 0.0f, 0.0f};
    d[m / 2] = (m & 1) ? b : -b;
    d[0] += b; // undo the mode-0 x shift
    LocalInput t = in;
    t.position = {in.position.x + d[0], in.position.y + d[1], in.position.z + d[2]};
    Contact c = Resolve94Body(t);
    const bool side = c.form9_flags == 0x15;
    // Partner word4 0x10000000 (side reaction without an x/z move) keeps x and z and only moves y (interpreter, fuzz f4_62).
    if (side && (in.other.word4 & 0x10000000u) != 0) c.position = {in.position.x, c.position.y, in.position.z};
    else if (!side) c.position = {c.position.x - d[0], c.position.y - d[1], c.position.z - d[2]};
    return c;
}

// 9/7 fn_80032ADC, box variant only (upright box, record flag 0x04000000 clear).
Contact Resolve97(const LocalInput& in, std::uint32_t partner_word4) noexcept {
    Contact c = Start(in);
    const float a9 = in.form9.a, b9 = in.form9.b, c9 = in.form9.c;
    const float a7 = in.partner.a, b7 = in.partner.b, c7 = in.partner.c;
    const float x = in.position.x, y = in.position.y, z = in.position.z;
    if (!(std::fabs(x) <= a9 + a7 && std::fabs(y) <= b9 + b7 && std::fabs(z) <= a9 + c7)) return c; // inclusive at tangency (interpreter, seed 20)
    if ((partner_word4 & 0x04000000u) != 0) {
        // Edge variant (interpreter fit, 500 random cases, 0 mismatches): only z moves. R = a9 + c7; the side
        // s is + unless the previous z is below -0.1; in that signed frame u = s * z goes to R, or to
        // R + 2u when u is negative. Flags 0x15 / 0x5. x and y stay.
        const float R = a9 + c7, s = in.previous.z < -0.1f ? -1.0f : 1.0f, u = s * z;
        return Gate(Move(c, {x, y, s * (u < 0.0f ? R + 2.0f * u : R)}, 0x15, 0x5), in);
    }
    const float f30 = c9, f29 = b9; // upright box
    if (std::fabs(x) >= a7 + f30 || std::fabs(z) >= c7 + f30) {
        // Side branch (fn_80032ADC 0x80033db8): the horizontal direction is the current local (x, 0, z), or the previous
        // one when its squared length is <= 0.01, or +x when that is also <= 0.01. It is normalised, the weaker axis is
        // zeroed (a tie keeps both), then it is normalised again; the push depth comes from the x axis when the
        // direction still has an x component, else from z.
        float dx = x, dz = z;
        if (dx * dx + dz * dz <= 0.01f) {
            dx = in.previous.x; dz = in.previous.z;
            if (dx * dx + dz * dz <= 0.01f) { dx = 1.0f; dz = 0.0f; }
        }
        float n = Hyp(dx, dz);
        dx /= n; dz /= n;
        if (std::fabs(dx) > std::fabs(dz)) dz = 0.0f;
        else if (std::fabs(dz) > std::fabs(dx)) dx = 0.0f;
        n = Hyp(dx, dz);
        dx /= n; dz /= n;
        const float depth = std::fabs(dx) > 0.0f ? (a9 + a7) - std::fabs(x) : (a9 + c7) - std::fabs(z);
        c = Gate(Move(c, {x + dx * depth, y, z + dz * depth}, 0x15, 0x5), in);
        // Partner word4 0x10000000 skips only the form-9 position write (0x80034118); the flags and the partner
        // push (computed from the unwritten delta) stay (interpreter, fuzz f7_55).
        if (c.moved && (partner_word4 & 0x10000000u) != 0) c.position = in.position;
        return c;
    }
    const bool up = in.previous.y > 0.0f;
    const float ny = b7 + f29 - 0.05f;
    return Gate(Move(c, {x, up ? ny : -ny, z}, up ? 0x19 : 0x13, up ? 0x3 : 0x9), in);
}

// 9/11 fn_8002B11C: cap contact only; wall contact is not implemented.
Contact Resolve911(const LocalInput& in) noexcept {
    Contact c = Start(in);
    const float a1 = in.form9.a;
    const float a = in.partner.a, b = in.partner.b, cc = in.partner.c;
    const float x = in.position.x, y = in.position.y, z = in.position.z;
    const float d = Hyp(x, z);
    if (!(d < a1 + a && d > cc - a1 && std::fabs(y) <= b + a1)) return c;
    if (std::fabs(y) > b - a1) {
        const bool up = y > 0.0f;
        const float ny = up ? (b + a1) - 0.05f : -(b + a1) + 0.05f;
        return Gate(Move(c, {x, ny, z}, up ? 0x19 : 0x13, up ? 0x3 : 0x9), in);
    }
    // Wall contact, upright frame (interpreter probe: d at or below c + a1 pushes outward to radius a1 + a, beyond
    // it the push goes inward to c - a1; the direction is (x, 0, z) / d, or (1, 0, 0) when d^2 < 0.01).
    // Flags 0x11 and 0x5 (the 0x04 on the form-11 owner).
    float dx = 1.0f, dz = 0.0f;
    if (d * d >= 0.01f) { const float inv = 1.0f / d; dx = x * inv; dz = z * inv; }
    const float push = d <= cc + a1 ? (a1 + a) - d : (cc - a1) - d;
    return Gate(Move(c, {x + dx * push, y, z + dz * push}, 0x11, 0x5), in);
}

// fn_80032510 (9/13), decoded from the DOL: the path from the previous to the current form-9 centre is
// walked in 2.5-unit steps (ceil(len/2.5) steps, a zero-length path counts as 0.01), each point lifted by
// the form-9 b and tested in the upright partner frame; the first point inside the one-sided slab
// (x-a9 < a, x+a9 > -a, y+b9 > -b, y-b9 < b, -30 < z < a9) sets x to that point's x and z to a9+0.1; y is not stored.
Contact Resolve913(const LocalInput& in) noexcept {
    Contact c;
    c.position = in.position;
    const float a9 = in.form9.a, b9 = in.form9.b, a = in.partner.a, b = in.partner.b;
    const float dx = in.position.x - in.previous.x, dy = in.position.y - in.previous.y, dz = in.position.z - in.previous.z;
    float len = std::sqrt(dx * dx + (dy * dy + dz * dz));
    float sx = 0.0f, sy = 0.0f, sz = 0.0f, slen = len;
    if (len > 0.0f) {
        const float inv = 1.0f / len;
        sx = 2.5f * (dx * inv); sy = 2.5f * (dy * inv); sz = 2.5f * (dz * inv);
    } else {
        slen = 0.01f;
    }
    int n = static_cast<int>(std::ceil(slen / 2.5f));
    float px = in.previous.x, py = in.previous.y + b9, pz = in.previous.z;
    for (int r = n; r >= 0;) {
        --r;
        if (r > 0) { px += sx; py += sy; pz += sz; }
        else { px = in.position.x; py = in.position.y + b9; pz = in.position.z; }
        const float f2 = pz - a9;
        if (py + b9 > -b && py - b9 < b && px + a9 > -a && px - a9 < a && f2 < 0.0f && pz > -30.0f) {
            c.moved = true;
            c.position = {px, in.position.y, a9 + 0.1f}; // y is never stored by the handler
            return c;
        }
    }
    return c;
}

// fn_800342CC (9/5), flat case decoded from the DOL (partner angle words zero, so tan = 0 and the frame
// rotations are the identity). The same sweep as 9/13 walks from the previous to the current centre; each
// point is lifted by the form-9 b9 and tested in the partner frame: |z| < c + a9 first, then the top landing
// (|x| < a + c9, |z| < c + c9, b - 3 < y <= b), the head bump (|x| < a + c9, -b <= y + 2*b9 <= 3 - b) and the
// side push (|x| < a + a9 and a window of the lifted y), with a 0.3-scaled push toward the wedge face.
Contact Resolve915(const LocalInput& in) noexcept {
    Contact c = Start(in);
    const float a9 = in.form9.a, b9 = in.form9.b, c9 = in.form9.c;
    const float pa = in.partner.a, pb = in.partner.b, pc = in.partner.c;
    const float dx = in.position.x - in.previous.x, dy = in.position.y - in.previous.y, dz = in.position.z - in.previous.z;
    float len = std::sqrt(dx * dx + (dy * dy + dz * dz));
    float sx = 0.0f, sy = 0.0f, sz = 0.0f, slen = len;
    if (len > 0.0f) {
        const float inv = 1.0f / len;
        sx = 2.5f * (dx * inv); sy = 2.5f * (dy * inv); sz = 2.5f * (dz * inv);
    } else {
        slen = 0.01f;
    }
    int n = static_cast<int>(std::ceil(slen / 2.5f));
    const float f22 = pc + a9, hx = pa + a9, xa = pa + c9, zc = pc + c9;
    const float lo = 2.0f + ((-pb) - a9), hi = (pb + a9) - 4.0f;
    float px = in.previous.x, py = in.previous.y + b9, pz = in.previous.z;
    for (int r = n; r > 0;) {
        --r;
        if (r > 0) { px += sx; py += sy; pz += sz; }
        else { px = in.position.x; py = in.position.y + b9; pz = in.position.z; }
        const float lx = px, ly = py, lz = pz;
        if (!(-f22 < lz && lz < f22)) continue;
        const float f15 = ly - b9, f17 = ly + b9;
        if (-zc < lz && lz < zc && -xa < lx && lx < xa && (pb - 3.0f) < f15 && f15 <= pb) {
            const float ny = in.position.y + ((pb - f15) - 0.001f);
            return Gate(Move(c, {in.position.x, ny, in.position.z}, 0x19, 0x2), in);
        }
        if (-xa < lx && lx < xa && -pb <= f17 && f17 <= (-pb) + 3.0f) {
            float ny = in.position.y;
            if ((in.owner_flags & 0x8u) == 0) ny = in.position.y + (((-pb) - ly) - b9);
            return Gate(Move(c, {in.position.x, ny, in.position.z}, 0x13, 0x8), in);
        }
        if (!(-hx < lx && lx < hx && ly < hi && ly > lo)) continue;
        const float w1 = lz * hx, w2 = lx * f22;
        const float s = w1 + w2, d = w1 - w2;
        float vx = 0.0f, vz = 0.0f;
        if (d > 0.0f) {
            if (s > 0.0f) vz = 0.999f * f22 - lz; else vx = 0.999f * (-hx) - lx;
        } else {
            if (s < 0.0f) vz = 0.999f * (-f22) - lz; else vx = 0.999f * hx - lx;
        }
        return Gate(Move(c, {in.position.x + 0.3f * vx, in.position.y, in.position.z + 0.3f * vz}, 0x15, 0x4), in);
    }
    return c;
}

namespace {
// 9/6 reads the global mode word (0x8042C1A0) and runs the same body on a permuted frame
// (interpreter fit, 2000 random cases): the plane axis is x for modes 0/1, y for 2/3, z for 4/5, and odd modes
// mirror it. Mode-0 coordinates are (plane, other y-role, other z-role) = (+-p[P], p[F22], p[F24]).
Contact Resolve96Mode(const LocalInput& in) noexcept {
    const int m = in.axis_mode;
    if (m < 0 || m > 5) { Contact c = Start(in); c.unmodelled = true; return c; }
    if (m == 0) return Resolve96(in);
    static constexpr int kP[6] = {0, 0, 1, 1, 2, 2}, kY[6] = {1, 1, 2, 2, 0, 0}, kZ[6] = {2, 2, 0, 0, 1, 1};
    const float sg = (m & 1) ? -1.0f : 1.0f;
    auto at = [](const Vec3& v, int i) { return i == 0 ? v.x : i == 1 ? v.y : v.z; };
    auto fwd = [&](const Vec3& v) { return Vec3{sg * at(v, kP[m]), at(v, kY[m]), at(v, kZ[m])}; };
    LocalInput t = in;
    t.position = fwd(in.position);
    t.previous = fwd(in.previous);
    const float d[3] = {in.partner.a, in.partner.b, in.partner.c};
    t.partner = {d[kP[m]], d[kY[m]], d[kZ[m]]};
    Contact c = Resolve96(t);
    float o[3];
    o[kP[m]] = sg * c.position.x; o[kY[m]] = c.position.y; o[kZ[m]] = c.position.z;
    c.position = {o[0], o[1], o[2]};
    return c;
}
} // namespace

Contact ResolveLocal(int partner_form, const LocalInput& input) noexcept {
    switch (partner_form) {
    case 2: return Resolve92(input);
    case 3:
        return Resolve93(input);
    case 4: {
        // Interpreter-verified: the partner flag bits that 9/4 writes are dropped when the
        // partner record word4 has 0x08 (the same bit that suppresses contact recording).
        // Partner word4 0x04 drops the form-9 side/above bits (0x0C), and 0x04000000 / 0x10000000
        // select other code paths of the handler (they move or skip differently) that are not
        // modelled, so they are bounded as unmodelled instead of guessed.
        Contact c = NoPartnerPush(Resolve94(input));
        // The form-9 record bits act symmetrically (interpreter word4 sweep): form-9 0x04 behaves like
        // partner 0x08, form-9 0x08 like partner 0x04.
        if ((input.other.word4 & 0x08u) != 0 || (input.receiver.word4 & 0x04u) != 0) c.partner_flags = 0;
        if ((input.other.word4 & 0x04u) != 0 || (input.receiver.word4 & 0x08u) != 0) c.form9_flags &= static_cast<std::uint16_t>(~0x0Eu);
        return c;
    }
    case 6: {
        // Interpreter-verified: the partner overlap bit that 9/6 writes is dropped when the
        // partner record word4 has 0x08; its other partner bits stay.
        Contact c = NoPartnerPush(Resolve96Mode(input));
        if ((input.other.word4 & 0x08u) != 0 || (input.receiver.word4 & 0x04u) != 0) c.partner_flags &= static_cast<std::uint16_t>(~kFlagOverlap);
        return c;
    }
    case 7: return Resolve97(input, input.other.word4);
    case 8: return Resolve98(input);
    case 11: return Resolve911(input);
    case 13: return Resolve913(input);
    case 5: return NoPartnerPush(Resolve915(input));
    default: {
        Contact c;
        c.position = input.position;
        c.unmodelled = true;
        return c;
    }
    }
}

namespace {
struct Sep {
    float dx, dy, dz, dist2;
};
Sep Separation(const PairInput& in) noexcept {
    const float dx = in.center1.x - in.center2.x, dy = in.center1.y - in.center2.y, dz = in.center1.z - in.center2.z;
    return {dx, dy, dz, dx * dx + dy * dy + dz * dz};
}
// Horizontal direction (y forced to 0). Squared length under 0.01 uses the
// constant fallback (0, 0, 0.1); this is the documented constant, unnormalised.
Vec3 HorizontalDir(const Sep& s, float& length) noexcept {
    const float l2 = s.dx * s.dx + s.dz * s.dz;
    if (l2 < 0.01f) { length = 0.0f; return {0.0f, 0.0f, 0.1f}; }
    length = std::sqrt(l2);
    return {s.dx / length, 0.0f, s.dz / length};
}
SpherePair Finish(SpherePair p, const PairInput& in, Vec3 d1, Vec3 d2) noexcept {
    p.flags1 = p.flags2 = kFlagOverlap;
    p.applied1 = PushAllowed(in.side1, in.side2);
    p.applied2 = PushAllowed(in.side2, in.side1);
    if (p.applied1) { p.delta1 = d1; p.flags1 |= kFlagPushed; }
    if (p.applied2) { p.delta2 = d2; p.flags2 |= kFlagPushed; }
    return p;
}
} // namespace

SpherePair Resolve99(const PairInput& in) noexcept {
    // fn_8003A7B0 (interpreter-verified): the overlap test and the depth use the full 3-D centre
    // distance, the direction is the horizontal one; the first side moves by dir * 0.49 * depth,
    // the second by the (ungated) first-side vector times 0.51 * depth with the opposite sign.
    SpherePair p;
    p.second_side_exact = true;
    const Sep s = Separation(in);
    const float r = in.dims1.a + in.dims2.a;
    if (!(s.dist2 < r * r)) return p;
    p.reacted = true;
    float len;
    const Vec3 dir = HorizontalDir(s, len);
    const float dist = s.dist2 > 0.0f ? std::sqrt(s.dist2) : 0.0f;
    const float depth = r - dist;
    const float k = depth * 0.49f, k2 = depth * 0.51f;
    const Vec3 d1{dir.x * k, 0.0f, dir.z * k};
    p = Finish(p, in, d1, {-(d1.x * k2), -(d1.y * k2), -(d1.z * k2)});
    if (p.applied2) { p.has_table2 = true; p.table2 = {-dir.x * k2, -dir.y * k2, -dir.z * k2}; }
    return p;
}

SpherePair Resolve912(const PairInput& in) noexcept {
    SpherePair p;
    const float A = in.dims1.a, a = in.dims2.a, b = in.dims2.b;
    const float x = in.center2.x - in.center1.x, y = -(in.center2.y - in.center1.y), z = in.center2.z - in.center1.z;
    const float rho = Hyp(x, z);
    const float f6 = y + b;
    const float f30 = a == 2.0f * b ? 0.5f * (f6 - rho - a) : (4.0f * a * b * b + 2.0f * a * b * f6 - rho * a * a) / (a * a - 4.0f * b * b);
    if (!(rho <= A + a && -(A + b) <= y && y <= A - b)) {
        // Otherwise fn_800351F0 (0x80035A38..0x80035AA8) also reacts when the distance from the point (rho, y) to
        // the foot (f30, yseg) on the segment is below A, f30 > 0 and |yseg| < b, with
        // yseg = -2b (f30 - a) / a - b (interpreter fit, see docs).
        const float yseg = (-(2.0f * b) * (f30 - a)) / a - b;
        const float dr = std::fabs(f30 - rho), dy = std::fabs(yseg - y);
        const float dist = std::sqrt(dr * dr + dy * dy);
        if (!(dist < A && f30 > 0.0f && std::fabs(yseg) < b)) return p;
    }
    const float py = -(in.previous2.y - in.previous1.y);
    if (py < -(A + b)) {
        // Vertical push path (0x80035B90..): the pair separates along Y by y + (A + b) - 0.05; flags 0x01 only.
        const float dy = y + (A + b) - 0.05f;
        p.reacted = true;
        p.flags1 = p.flags2 = 0x01;
        p.applied1 = PushAllowed(in.side1, in.side2);
        p.applied2 = PushAllowed(in.side2, in.side1);
        if (p.applied2) { p.delta2 = {0.0f, dy, 0.0f}; p.flags2 |= kFlagPushed; }
        if (p.applied1) { p.delta1 = {0.0f, -dy, 0.0f}; p.flags1 |= kFlagPushed; }
        return p;
    }
    float ux = 1.0f, uz = 0.0f;
    if (rho * rho > 0.01f) { ux = -x / rho; uz = -z / rho; }
    else {
        const float qx = in.previous2.x - in.previous1.x, qz = in.previous2.z - in.previous1.z, q = Hyp(qx, qz);
        if (q * q > 0.01f) { ux = -qx / q; uz = -qz / q; }
    }
    const float d = rho - 2.0f * f30;
    p.reacted = true;
    p.flags1 = 0x01; p.flags2 = 0x05;
    p.applied1 = PushAllowed(in.side1, in.side2);
    p.applied2 = PushAllowed(in.side2, in.side1);
    if (p.applied2) { p.delta2 = {ux * d, 0.0f, uz * d}; p.flags2 |= kFlagPushed; }
    if (p.applied1) { p.delta1 = {-ux * d, 0.0f, -uz * d}; p.flags1 |= kFlagPushed; }
    return p;
}

SpherePair Resolve90(const PairInput& in) noexcept {
    SpherePair p;
    const Sep s = Separation(in);
    const float r = in.dims1.a + in.dims2.a;
    if (!(s.dist2 < r * r)) return p;
    p.reacted = true;
    Vec3 dir;
    float len;
    if ((in.side2.word4 & 0x10000000u) != 0) {
        len = std::fabs(s.dy);
        dir = s.dy * s.dy < 0.01f ? Vec3{0.0f, 0.0f, 0.1f} : Vec3{0.0f, s.dy / len, 0.0f};
        if (s.dy * s.dy < 0.01f) len = 0.0f;
    } else {
        dir = HorizontalDir(s, len);
        // The depth uses the full 3-D centre distance, the direction is horizontal (interpreter, seed 73).
        len = s.dist2 > 0.0f ? std::sqrt(s.dist2) : 0.0f;
    }
    const float k = (r - len) * 0.49f;
    return Finish(p, in, {dir.x * k, dir.y * k, dir.z * k}, {-dir.x * k, -dir.y * k, -dir.z * k});
}

SpherePair Resolve910(const PairInput& in) noexcept {
    SpherePair p;
    const Sep s = Separation(in);
    const float r = in.dims1.a + in.dims2.a - 0.1f;
    if (!(s.dist2 < r * r)) return p;
    p.reacted = true;
    p.flags1 = kFlagOverlap;
    return p;
}

namespace {
float Dist910(Vec3 a, Vec3 b) noexcept { // fn_800D7218: (x*x + y*y) + z*z, square root only above 0
    const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
    const float xx = dx * dx, yy = dy * dy, zz = dz * dz;
    const float s = zz + (xx + yy);
    return s > 0.0f ? std::sqrt(s) : 0.0f;
}
} // namespace

bool Sweep910(Vec3 cur, Vec3 start, float a_sweep, float a_other, Vec3 c) noexcept {
    const float r = a_sweep + a_other;
    const Vec3 d{cur.x - start.x, cur.y - start.y, cur.z - start.z};
    const float dd = (d.z * d.z) + ((d.x * d.x) + (d.y * d.y));
    if (!(dd != 0.0f)) return false;
    volatile float num_v = (((c.z - cur.z) * d.z) + (((c.x - cur.x) * d.x) + ((c.y - cur.y) * d.y)));
    const float t = num_v / dd;
    const Vec3 out{cur.x + d.x * t, cur.y + d.y * t, cur.z + d.z * t};
    if (!(Dist910(c, out) < r)) return false;
    const float dot = ((cur.z - out.z) * (start.z - out.z)) +
                      (((cur.x - out.x) * (start.x - out.x)) + ((cur.y - out.y) * (start.y - out.y)));
    if (dot < 0.0f) return true;
    if (Dist910(cur, c) < r) return true;
    return Dist910(start, c) < r;
}

CylinderPair Resolve91(const PairInput& in, bool zero_push, int axis_select) noexcept {
    CylinderPair out;
    // fn_80039D48 reads the form-9 centre shifted by -b/+b along the axis picked by the global word
    // at 0x8042C1A0 (0..5 = -X +X -Y +Y -Z +Z); fn_8002FD44 does not shift. A negative axis_select
    // means no shift (earlier host behaviour).
    Vec3 c9 = in.center1;
    if (!zero_push && axis_select >= 0 && axis_select <= 5) {
        const float b = in.dims1.b, sg = (axis_select & 1) ? b : -b;
        (axis_select < 2 ? c9.x : axis_select < 4 ? c9.y : c9.z) += sg;
    }
    const float y9 = c9.y, y1 = in.center2.y;
    const float hx = c9.x - in.center2.x, hz = c9.z - in.center2.z;
    const float h2 = hx * hx + hz * hz;
    const auto gate = [&](bool second) {
        return second ? PushAllowed(in.side2, in.side1) : PushAllowed(in.side1, in.side2);
    };
    if (!zero_push) {
        const float a1 = in.dims1.a, b1 = in.dims1.b, c1 = in.dims1.c, a2 = in.dims2.a, b2 = in.dims2.b;
        const float bot1 = y9 - b1, top1 = y9 + b1, bot2 = y1 - b2, top2 = y1 + b2;
        if (h2 < Sq(c1 + a2) && top2 > bot1 && top2 < 0.6f * bot1 + 0.4f * top1) {
            out.reacted = true;
            out.flags9 = out.flags1 = kFlagOverlap;
            out.applied9 = gate(false);
            // The above/below reports are set whether or not the push is allowed (interpreter, fuzz 41000 f1_15).
            out.flags9 |= kFlagAbove; out.flags1 |= kFlagBelow;
            if (out.applied9) { out.delta9.y = top2 - bot1 - 0.01f; out.flags9 |= kFlagPushed; }
            return out;
        }
        if (h2 < Sq(a1 + a2) && top1 > bot2 && top1 < bot2 + 2.0f) {
            out.reacted = true;
            out.flags9 = out.flags1 = kFlagOverlap;
            out.applied9 = gate(false);
            out.flags9 |= kFlagBelow; out.flags1 |= kFlagAbove;
            if (out.applied9) { out.delta9.y = bot2 + 0.01f - top1; out.flags9 |= kFlagPushed; }
            return out;
        }
        if (h2 < Sq(a1 + a2) && top1 > bot2 && bot1 < top2) {
            // Side contact (interpreter-fitted): the form-9 owner moves along the horizontal direction by
            // half of (a1 + a2 - distance - 0.1); the form-1 owner does not move. Flags 0x04 on both.
            out.reacted = true;
            out.flags9 = out.flags1 = kFlagSide;
            // The form-9 owner also gets the overlap bit whatever the word4 bits say (interpreter, 54-case probe from the
            // damage sweep: form-9 word4 0x08 and form-1 word4 0x04, which skip the contact record, still leave it).
            out.flags9 |= kFlagOverlap;
            Vec3 dir{0.0f, 0.0f, 0.1f};
            float pen = a1 + a2;
            if (h2 >= 0.01f) {
                const float len = std::sqrt(h2);
                dir = {hx / len, 0.0f, hz / len};
                pen = a1 + a2 - len;
            }
            out.applied9 = gate(false);
            if (out.applied9) {
                const float k = 0.5f * (pen - 0.1f);
                out.delta9 = {dir.x * k, 0.0f, dir.z * k};
                out.flags9 |= kFlagPushed;
            }
        }
        return out;
    }
    // fn_8002FD44 (form-1 push byte zero), interpreter-fitted. The form-9 side is a sphere of
    // radius a with vertical extent +-a. Horizontal gate only. A: the sphere floor is inside the
    // cylinder top 20 percent band (bot1 < top2, bot1 > 0.8 top2 + 0.2 bot2): the form-9 owner
    // rises by top2 - bot1. B: the same from below (top1 > bot2, 0.8 top1 + 0.2 bot1 < bot2): the
    // form-1 owner rises by top1 - bot2. Otherwise a vertical overlap gives a side push: the
    // form-9 owner moves dir * 0.45 * penetration, the form-1 owner by -dir * 1.0.
    const float a1 = in.dims1.a, a2 = in.dims2.a, b2 = in.dims2.b;
    if (!(h2 < Sq(a1 + a2))) return out;
    const float bot1 = y9 - a1, top1 = y9 + a1, bot2 = y1 - b2, top2 = y1 + b2;
    if (!(bot1 < top2 && top1 > bot2)) return out;
    out.reacted = true;
    out.flags9 = out.flags1 = kFlagOverlap;
    if (bot1 > 0.8f * top2 + 0.2f * bot2) {
        out.applied9 = gate(false);
        out.flags1 |= kFlagBelow;
        out.flags9 |= kFlagAbove;
        if (out.applied9) { out.delta9.y = top2 - bot1; out.flags9 |= kFlagPushed; }
        return out;
    }
    if (0.8f * top1 + 0.2f * bot1 < bot2) {
        out.applied1 = gate(true);
        out.flags9 |= kFlagBelow;
        out.flags1 |= kFlagAbove;
        if (out.applied1) { out.delta1.y = top1 - bot2; out.flags1 |= kFlagPushed; }
        return out;
    }
    Vec3 dir{0.0f, 0.0f, 0.1f};
    float pen = a1 + a2;
    if (h2 >= 0.01f) {
        const float len = std::sqrt(h2);
        dir = {hx / len, 0.0f, hz / len};
        pen = a1 + a2 - len;
    }
    out.flags9 |= kFlagSide;
    out.flags1 |= kFlagSide;
    out.applied9 = gate(false);
    out.applied1 = gate(true);
    if (out.applied9) { out.delta9 = {dir.x * pen * 0.45f, 0.0f, dir.z * pen * 0.45f}; out.flags9 |= kFlagPushed; }
    if (out.applied1) { out.delta1 = {-dir.x, 0.0f, -dir.z}; out.flags1 |= kFlagPushed; }
    return out;
}


void RecordContact(ContactList& list, const PushSide& self, const PushSide& other,
                   std::int16_t self_slot, std::int16_t other_slot, std::uint32_t other_owner) noexcept {
    if ((self.word4 & 8u) || (other.word4 & 4u)) return;
    list.flags = static_cast<std::uint16_t>(list.flags | kFlagOverlap);
    for (auto& e : list.entries) {
        if (e.other_slot == -1) {
            e = {self_slot, other_slot, other_owner};
            ++list.count;
            return;
        }
    }
}

DamageOutcome ApplyDamage(const DamageInput& in) noexcept {
    DamageOutcome out;
    out.victim_flags = in.victim_flags;
    out.victim_damage_byte = in.victim.damage_byte;
    out.victim_hp = in.victim_hp;
    if (!(in.victim.word4 & 0x400u)) return out;
    const int level = in.attacker.damage_byte & 3;
    const int defense = (in.victim.damage_byte & 0xC) >> 2;
    if (level <= defense) return out;
    if (!(in.kind_mask & in.attacker.damage_byte)) return out;
    const auto team_kind = [](std::uint16_t k) { return k <= 1 || k == 9; };
    if (team_kind(in.victim.kind) && team_kind(in.attacker.kind) && in.same_team) return out;
    if ((in.victim_flags & 0x80) && (in.victim_flags & 0x20)) return out;
    out.damaged = true;
    out.victim_flags = static_cast<std::uint16_t>(in.victim_flags | 0x20);
    out.victim_damage_byte = static_cast<std::uint8_t>(in.victim.damage_byte | 0x10);
    if (in.victim.word4 & 0x20000u) return out;
    const int drop = (in.victim.word4 & 0x800u) ? 1 : in.attacker_strength;
    out.victim_hp = static_cast<std::int16_t>(static_cast<std::uint16_t>(in.victim_hp - drop));
    return out;
}

Contact14 Resolve14(const Input14& in) noexcept {
    // Constants at r2-relative addresses: 0.6, 0.4, 0.01, 2.0 and the face inset 0.001.
    const float reach = in.cylinder.a + in.box.a;  // |x| limit (f30)
    const float depth = in.cylinder.a + in.box.c;  // |z| limit (f29)
    const float a_top = in.cylinder_y + in.cylinder.b, a_bot = in.cylinder_y - in.cylinder.b;
    const float b_top = in.box_y + in.box.b, b_bot = in.box_y - in.box.b;
    const float lx = in.local_x, lz = in.local_z;
    Contact14 c;
    const bool inside = -reach < lx && lx < reach && -depth < lz && lz < depth;
    if (a_bot < b_top && b_top < 0.6f * a_bot + 0.4f * a_top) {
        if (inside) { c.kind = 1; c.lift_y = (b_top - 0.01f) - a_bot; }
        return c;
    }
    if (a_top > b_bot && 2.0f + b_bot > a_top) {
        if (inside) { c.kind = 2; c.lift_y = (0.01f + b_bot) - a_top; }
        return c;
    }
    if (!(a_top > b_bot) || !(b_top > a_bot) || !inside) return c;
    c.kind = 3;
    int region;
    if (reach > depth) {
        const float f1 = lx + reach - depth;
        const float g1 = lx - reach + depth;
        if (-f1 > lz && lz > f1) region = 0;
        else if (!(-g1 < lz) || !(lz < g1)) region = lz < 0 ? 2 : 3;
        else region = 1;
    } else {
        const float f1 = lz + depth - reach;
        const float g1 = lz - depth + reach;
        if (-f1 > lx && lx > f1) region = 2;
        else if (!(-g1 < lx) || !(lx < g1)) region = lx < 0 ? 0 : 1;
        else region = 3;
    }
    c.target_x = lx;
    c.target_z = lz;
    switch (region) {
    case 0: c.target_x = 0.001f - reach; break;
    case 1: c.target_x = reach - 0.001f; break;
    case 2: c.target_z = 0.001f - depth; break;
    default: c.target_z = depth - 0.001f; break;
    }
    return c;
}

Contact11 Resolve11(const Input11& in) noexcept {
    // Constants: 0.7/0.3 landing bands, 0.001 landing inset, 0.01 minimum squared length, 0.45 push scale, 0.1 fallback.
    const float reach = in.dims1.a + in.dims2.a;
    const float dx = in.center1.x - in.center2.x, dz = in.center1.z - in.center2.z;
    const float d2 = dx * dx + dz * dz;
    Contact11 c;
    if (!(d2 < reach * reach)) return c;
    const float top1 = in.center1.y + in.dims1.b, bot1 = in.center1.y - in.dims1.b;
    const float top2 = in.center2.y + in.dims2.b, bot2 = in.center2.y - in.dims2.b;
    if (bot1 < top2 && 0.7f * top2 + 0.3f * bot2 < bot1) {
        c.kind = 1;
        c.lift_y = (top2 - 0.001f) - bot1;
        return c;
    }
    if (bot2 < top1 && 0.7f * top1 + 0.3f * bot1 < bot2) {
        c.kind = 2;
        c.lift_y = (0.001f + top1) - bot2;
        return c;
    }
    if (!(bot1 < top2) || !(top1 > bot2)) return c;
    c.kind = 3;
    const float dist = d2 > 0.0f ? std::sqrt(d2) : d2;
    float pen = reach - dist;
    float nx, nz;
    if (d2 < 0.01f) {
        nx = 0.0f; nz = 0.1f;
    } else {
        nx = dx / dist; nz = dz / dist;
    }
    pen *= 0.45f;
    c.push_x = nx * pen;
    c.push_z = nz * pen;
    c.normal_x = nx;
    c.normal_z = nz;
    return c;
}

} // namespace port::ccl_shapes
