#include "port/stage_ccl.hpp"

#include <cmath>

namespace port::stage_ccl {
using namespace ccl_shapes;

namespace {
bool Finite(const Vec3& v) noexcept { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
bool SupportedForm(int form) noexcept {
    switch (form) {
    case 0: case 1: case 2: case 3: case 4: case 6: case 7: case 8: case 9: case 10: case 11: return true;
    default: return false;
    }
}
bool YawSupported(int form) noexcept { return form == 2 || form == 3 || form == 8 || form == 11; }
// 16-bit angle units to radians through double, so the result is the same for
// every host float mode; the reference reads a float sine table instead.
void YawSinCos(std::uint16_t yaw, float& s, float& c) noexcept {
    const double t = static_cast<double>(yaw) * (6.283185307179586 / 65536.0);
    s = static_cast<float>(std::sin(t));
    c = static_cast<float>(std::cos(t));
}
Vec3 ToLocal(Vec3 d, float s, float c) noexcept { return {c * d.x - s * d.z, d.y, s * d.x + c * d.z}; }
Vec3 ToWorld(Vec3 d, float s, float c) noexcept { return {c * d.x + s * d.z, d.y, -s * d.x + c * d.z}; }
} // namespace

bool World::Add(const Record& record) noexcept {
    if (count_ >= capacity || !SupportedForm(record.form) || !Finite(record.position) ||
        !std::isfinite(record.dims.a) || !std::isfinite(record.dims.b) || !std::isfinite(record.dims.c))
        return false;
    records_[count_++] = record;
    return true;
}

Result World::Resolve(Vec3 center, Vec3 previous, float radius, const PushSide& body) const noexcept {
    Result out;
    out.position = center;
    if (!Finite(center) || !Finite(previous) || !std::isfinite(radius)) return out;
    Vec3 pos = center;
    // Owner ranges as Init's CalcRange stores them (0x80021384): 1.01 x reach, 25 below 0.1. The pair
    // loop (fn_800215A8) skips a pair unless the centre distance is below the summed ranges.
    const auto owner_range = [](float reach) { return reach < 0.1f ? 25.0f : 1.01f * reach; };
    const float body_range = owner_range(radius);
    for (std::size_t i = 0; i < count_; ++i) {
        const Record& r = records_[i];
        const Dims mine{radius, 0, 0};
        const float sum = body_range + owner_range(RecordReach(r.form, r.dims));
        const float dx = pos.x - r.position.x, dy = pos.y - r.position.y, dz = pos.z - r.position.z;
        if (!(dx * dx + dy * dy + dz * dz < sum * sum)) continue;
        if (r.form == 9 || r.form == 0 || r.form == 10 || r.form == 1) {
            // Centre-based pairs: both owners in world space. Only the form-9
            // body's own delta is applied; the partner is a fixed record.
            PairInput in;
            in.center1 = pos; in.center2 = r.position;
            in.dims1 = mine; in.dims2 = r.dims;
            in.side1 = body; in.side2 = r.side;
            if (r.form == 1) {
                const auto c = Resolve91(in, (r.side.push_byte & 1) == 0);
                out.reacted |= c.reacted;
                out.unmodelled |= c.unmodelled;
                // fn_8003B7C8 records the contact and sets the overlap bit on every reaction; the
                // form-1 handler itself does not return it (interpreter: 17 shadow scenes, 0x15 not 0x14).
                out.flags = static_cast<std::uint16_t>(out.flags | c.flags9 | (c.reacted ? kFlagOverlap : 0));
                if (c.applied9) {
                    pos.x += c.delta9.x; pos.y += c.delta9.y; pos.z += c.delta9.z;
                    out.moved = true;
                }
                continue;
            }
            SpherePair c;
            if (r.form == 9) c = Resolve99(in);
            else if (r.form == 0) c = Resolve90(in);
            else c = Resolve910(in);
            out.reacted |= c.reacted;
            out.flags = static_cast<std::uint16_t>(out.flags | c.flags1 | (c.reacted ? kFlagOverlap : 0));
            if (c.applied1) {
                pos.x += c.delta1.x; pos.y += c.delta1.y; pos.z += c.delta1.z;
                out.moved = true;
            }
            continue;
        }
        // Local-frame partners: form-9 centre relative to the partner origin.
        float ys = 0.0f, yc = 1.0f;
        if (r.yaw != 0) {
            if (!YawSupported(r.form)) { out.unmodelled = true; continue; }
            YawSinCos(r.yaw, ys, yc);
        }
        LocalInput in;
        in.form9 = mine; in.partner = r.dims;
        in.position = {pos.x - r.position.x, pos.y - r.position.y, pos.z - r.position.z};
        in.previous = {previous.x - r.position.x, previous.y - r.position.y, previous.z - r.position.z};
        if (r.yaw != 0) { in.position = ToLocal(in.position, ys, yc); in.previous = ToLocal(in.previous, ys, yc); }
        in.receiver = body; in.other = r.side;
        const Contact c = r.form == 7 ? Resolve97(in, r.side.word4) : ResolveLocal(r.form, in);
        out.reacted |= c.reacted;
        out.unmodelled |= c.unmodelled;
        out.flags = static_cast<std::uint16_t>(out.flags | c.form9_flags | (c.reacted ? kFlagOverlap : 0));
        if (c.moved) {
            const Vec3 back = r.yaw != 0 ? ToWorld(c.position, ys, yc) : c.position;
            pos = {back.x + r.position.x, back.y + r.position.y, back.z + r.position.z};
            out.moved = true;
        }
    }
    out.position = pos;
    return out;
}
} // namespace port::stage_ccl
