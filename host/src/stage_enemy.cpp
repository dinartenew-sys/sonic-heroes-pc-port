#include "port/stage_enemy.hpp"
#include "port/stage_goal.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace port::stage_enemy {
namespace {
std::uint8_t Clamp(std::uint8_t raw, int count) noexcept {
    const int v = static_cast<std::int8_t>(raw); // signed editor bytes
    return static_cast<std::uint8_t>(std::clamp(v, 0, count - 1));
}
} // namespace

Parameters DecodePawn(const std::array<std::uint8_t, 32>& p) noexcept {
    Parameters out;
    out.kind = Kind::Pawn;
    out.move = Clamp(p[0], 7);
    out.type = Clamp(p[1], 8);
    out.weapon = Clamp(p[2], 7);
    out.shield = Clamp(p[3], 4);
    return out;
}

Parameters DecodeSearcher(const std::array<std::uint8_t, 32>& p) noexcept {
    Parameters out;
    out.kind = Kind::Searcher;
    out.type = Clamp(p[0], 2);
    out.move = Clamp(p[2], 4);
    out.weapon = Clamp(p[3], 7);
    return out;
}

stage_spring::Launch Knockback(const Point& centre, const Point& feet) noexcept {
    const float dx = feet[0] - centre[0], dz = feet[2] - centre[2];
    const float length = std::hypot(dx, dz);
    stage_spring::Launch out;
    if (std::isfinite(length) && length > 1e-4f)
        out.velocity = {kKnockSpeed * dx / length, kKnockLift, kKnockSpeed * dz / length};
    else out.velocity = {0, kKnockLift, -kKnockSpeed};
    out.no_control_ticks = kKnockNoControl;
    return out;
}

unsigned Score(const Parameters& p) noexcept {
    if (p.kind == Kind::Searcher) return p.weapon == 6 ? 200 : 100;
    return p.type == 2 || p.type == 3 ? 400 : 200;
}

Enemy::Enemy(Point position, Parameters parameters, float body_radius)
    : position_(position), parameters_(parameters), body_radius_(body_radius) {
    for (float v : position) if (!std::isfinite(v)) throw std::invalid_argument("Invalid enemy position");
    if (!std::isfinite(body_radius) || body_radius < 0 || body_radius > 100)
        throw std::invalid_argument("Invalid enemy body radius");
}

Contact Enemy::Step(const std::array<Motion, 3>& motions, const std::array<bool, 3>& attacking) {
    for (const auto& motion : motions)
        if (!stage_spring::Valid(motion)) throw std::invalid_argument("Invalid enemy contact motion");
    Contact out;
    if (defeated_) return out;
    std::optional<double> first;
    unsigned member = 0;
    std::array<bool, 3> touching{};
    for (unsigned role = 0; role < 3; ++role) {
        const auto t = stage_goal::SphereContact(motions[role], Centre(), body_radius_, double(kRadius) + body_radius_);
        if (!t) continue;
        touching[role] = true;
        if (attacking[role] && (!first || *t < *first)) { first = t; member = role; }
    }
    if (first) {
        defeated_ = true;
        out.defeated_by = member;
        touching[member] = false;
    }
    out.touched = touching;
    return out;
}
} // namespace port::stage_enemy
