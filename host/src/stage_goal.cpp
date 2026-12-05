#include "port/stage_goal.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

// Goal ring record and state values: pinned revision-0 stage01D module data and Jovinull/sonicheroes
// src/rel/goal_ring_*.cpp, MIT, copyright (c) 2026 Jovinull, commit c1a87472d74ce6a82051d9340e4c4f1e32276c53.
namespace port::stage_goal {
namespace {
// Earliest fraction in [0,1] at which a sphere centred on `before + t*(after-before)` (plus `lift` in y)
// touches a sphere of total radius `reach` around `centre`; already overlapping counts as 0.
std::optional<double> Contact(const Motion& motion, Point centre, double lift, double reach) noexcept {
    double a = 0, b = 0, c = 0;
    std::array<double,3> start{}, delta{};
    for (unsigned axis = 0; axis < 3; ++axis) {
        start[axis] = double(motion.before[axis]) + (axis == 1 ? lift : 0) - centre[axis];
        delta[axis] = double(motion.after[axis]) - motion.before[axis];
        a += delta[axis]*delta[axis]; b += start[axis]*delta[axis]; c += start[axis]*start[axis];
    }
    const double r2 = reach*reach;
    if (c <= r2) return 0;
    if (a == 0 || b >= 0) return std::nullopt;
    const double closest = -b/a;
    double distance = 0;
    for (unsigned axis = 0; axis < 3; ++axis) {
        const double residual = std::fma(closest, delta[axis], start[axis]);
        distance += residual*residual;
    }
    if (distance > r2) return std::nullopt;
    const double entry = (std::max)(0.0, closest - std::sqrt((r2 - distance)/a));
    return entry <= 1 ? std::optional<double>(entry) : std::nullopt;
}
} // namespace

Ring::Ring(Point position, float body_radius) : position_(position), body_radius_(body_radius) {
    for (float v : position) if (!std::isfinite(v)) throw std::invalid_argument("Invalid goal ring position");
    if (!std::isfinite(body_radius) || body_radius < 0 || body_radius > 100)
        throw std::invalid_argument("Invalid goal body radius");
}

std::optional<Reach> Ring::Step(const std::array<Motion, 3>& motions) {
    for (const auto& motion : motions)
        if (!stage_spring::Valid(motion)) throw std::invalid_argument("Invalid goal contact motion");
    if (state_ != State::Waiting) return std::nullopt;
    std::optional<Reach> first;
    for (unsigned role = 0; role < 3; ++role) {
        const auto t = Contact(motions[role], position_, body_radius_, double(kRingRadius) + body_radius_);
        if (t && (!first || *t < first->fraction)) first = Reach{role, *t};
    }
    if (first) state_ = State::Reached;
    return first;
}
} // namespace port::stage_goal
