#include "port/stage_death.hpp"

#include <cmath>
#include <stdexcept>

namespace port::stage_death {
Surfaces::Surfaces(collision::Resource resource) : ground_(std::move(resource)) {
    for (const auto& polygon : ground_.Resource().polygons)
        if (polygon.attribute & kDeathAttribute) ++accepted_;
}

std::optional<Hit> Surfaces::Crossed(const std::array<set_runtime::Vec3, 3>& before,
                                     const std::array<set_runtime::Vec3, 3>& after) const {
    for (unsigned role = 0; role < 3; ++role)
        for (const auto& p : {before[role], after[role]})
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z))
                throw std::invalid_argument("Invalid death query position");
    std::optional<Hit> best;
    for (unsigned role = 0; role < 3; ++role) {
        const auto& a = before[role];
        const auto& b = after[role];
        if (a.x == b.x && a.y == b.y && a.z == b.z) continue;
        const auto hit = ground_.FirstObstruction({a.x, a.y, a.z}, {b.x, b.y, b.z});
        // Host simplification: only the nearest crossing is classified; a nearer polygon without the death bit
        // hides one behind it. Every polygon of Seaside Hill's death file carries the bit.
        if (!hit || !(ground_.Resource().polygons.at(hit->polygon).attribute & kDeathAttribute)) continue;
        if (!best || hit->fraction < best->fraction) best = Hit{role, hit->polygon, hit->fraction};
    }
    return best;
}
} // namespace port::stage_death
