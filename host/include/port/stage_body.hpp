#pragma once

#include "port/collision_math.hpp"
#include "port/stage_ground.hpp"

#include <optional>

namespace port::stage_body {
using collision_math::Vector;
using collision_math::Triangle;

// Authored continuous sphere sweep, separate from the reconstructed primitives.
struct Hit {
    float fraction = 0;
    Vector normal{}; // From triangle toward sphere.
    float penetration = 0;
};
std::optional<Hit> Sweep(const Vector& center, const Vector& delta, float radius, const Triangle& triangle);

struct Motion {
    Vector center{};
    unsigned contacts = 0;
    bool wall = false, ceiling = false, limited = false;
};

// Walkable triangles remain owned by point-foot support. Other triangles are
// two-sided blockers. Finite work: at most eight contact/slide iterations.
Motion Move(const stage_ground::Ground& ground, const Vector& center, const Vector& delta,
            float radius, bool slide = true);
} // namespace port::stage_body
