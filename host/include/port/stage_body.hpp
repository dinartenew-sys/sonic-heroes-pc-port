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
    struct Segment { Vector center{}; bool wall = false, ceiling = false; };
    Vector center{};
    unsigned contacts = 0;
    bool wall = false, ceiling = false, limited = false;
    Vector wall_normal{}; // Unit winding normal of the first wall contact's triangle; zero without one.
    // Resolved straight portions, including contact/depenetration endpoints.
    // Consumers can stop at earlier support without tracing a shortcut through
    // the corner of a slide. At most one portion per solver iteration.
    std::array<Segment,8> path{};
    unsigned path_count = 0;
};

// Walkable triangles remain owned by point-foot support. Other triangles block two-sided, or, when the ground
// has SetOneSidedBodies(true), one-sided: a triangle is skipped while the sphere centre at the start of the pass is behind its plane (winding normal), as the player
// moving-sphere callback fn_800E59D0 accepts a polygon only when the tested point is not behind it (dot >= 0,
// docs/CHECKPOINT_2026-12-01.md). Its 0.25 squared-distance bypass and the tested point's offset are not
// modelled; the sphere centre stands in. Finite work: at most eight contact/slide iterations.
Motion Move(const stage_ground::Ground& ground, const Vector& center, const Vector& delta,
            float radius, bool slide = true);
} // namespace port::stage_body
