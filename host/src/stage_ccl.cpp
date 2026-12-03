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
    for (std::size_t i = 0; i < count_; ++i) {
        const Record& r = records_[i];
        const Dims mine{radius, 0, 0};
        if (r.form == 9 || r.form == 0 || r.form == 10 || r.form == 1) {
            // Centre-based pairs: both owners in world space. Only the form-9
            // body's own delta is applied; the partner is a fixed record.
            PairInput in;
            in.center1 = pos; in.center2 = r.position;
            in.dims1 = mine; in.dims2 = r.dims;
            in.side1 = body; in.side2 = r.side;
            if (r.form == 1) {
                const auto c = Resolve91(in, r.side.push_byte == 0);
                out.reacted |= c.reacted;
                out.unmodelled |= c.unmodelled;
                out.flags = static_cast<std::uint16_t>(out.flags | c.flags9);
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
            out.flags = static_cast<std::uint16_t>(out.flags | c.flags1);
            if (c.applied1) {
                pos.x += c.delta1.x; pos.y += c.delta1.y; pos.z += c.delta1.z;
                out.moved = true;
            }
            continue;
        }
        // Local-frame partners: form-9 centre relative to the partner origin.
        LocalInput in;
        in.form9 = mine; in.partner = r.dims;
        in.position = {pos.x - r.position.x, pos.y - r.position.y, pos.z - r.position.z};
        in.previous = {previous.x - r.position.x, previous.y - r.position.y, previous.z - r.position.z};
        in.receiver = body; in.other = r.side;
        const Contact c = r.form == 7 ? Resolve97(in, r.side.word4) : ResolveLocal(r.form, in);
        out.reacted |= c.reacted;
        out.unmodelled |= c.unmodelled;
        out.flags = static_cast<std::uint16_t>(out.flags | c.form9_flags);
        if (c.moved) {
            pos = {c.position.x + r.position.x, c.position.y + r.position.y, c.position.z + r.position.z};
            out.moved = true;
        }
    }
    out.position = pos;
    return out;
}
} // namespace port::stage_ccl
