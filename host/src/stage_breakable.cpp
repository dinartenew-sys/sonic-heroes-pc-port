#include "port/stage_breakable.hpp"

#include <cmath>
#include <stdexcept>

// Breakable wall record, timer and score: pinned revision-0 stage01D module data and Jovinull/sonicheroes
// src/rel/s01_koware_*.cpp and src/game/fn_8001FAE0.cpp, MIT, copyright (c) 2026 Jovinull, commit
// c1a87472d74ce6a82051d9340e4c4f1e32276c53.
namespace port::stage_breakable {
Wall::Wall(Point position, Angles angles, float body_radius)
    : position_(position), angles_(angles), basis_(stage_spring::Orientation(angles)), body_radius_(body_radius) {
    for (float v : position) if (!std::isfinite(v)) throw std::invalid_argument("Invalid breakable wall position");
    if (!std::isfinite(body_radius) || body_radius < 0 || body_radius > 100)
        throw std::invalid_argument("Invalid breakable wall body radius");
}

Point Wall::Local(const Point& feet) const noexcept {
    const double d[3] = {double(feet[0]) - position_[0], double(feet[1]) + body_radius_ - position_[1],
                         double(feet[2]) - position_[2]};
    Point out{};
    for (unsigned axis = 0; axis < 3; ++axis)
        out[axis] = static_cast<float>(d[0] * basis_[axis][0] + d[1] * basis_[axis][1] + d[2] * basis_[axis][2]);
    out[1] -= kCentreY;
    return out;
}

std::optional<unsigned> Wall::Step(const std::array<Motion, 3>& motions, const std::array<bool, 3>& attacking) {
    for (const auto& motion : motions)
        if (!stage_spring::Valid(motion)) throw std::invalid_argument("Invalid breakable wall contact motion");
    if (phase_ == Phase::Broken) {
        if (timer_-- < 0) phase_ = Phase::Ended; // Old value below zero, as the source tests it.
        return std::nullopt;
    }
    if (phase_ != Phase::Standing) return std::nullopt;
    const float grown = kHalfExtent + body_radius_;
    const std::array<float, 3> half{grown, grown, grown};
    std::optional<double> first;
    unsigned member = 0;
    for (unsigned role = 0; role < 3; ++role) {
        if (!attacking[role]) continue;
        const auto t = stage_form_gate::SweptBoxEntry(Local(motions[role].before), Local(motions[role].after), half);
        if (t && (!first || *t < *first)) { first = t; member = role; }
    }
    if (!first) return std::nullopt;
    phase_ = Phase::Broken;
    timer_ = kEndFrames;
    return member;
}
} // namespace port::stage_breakable
