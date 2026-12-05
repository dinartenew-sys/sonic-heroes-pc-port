#include "port/stage_form_gate.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

// Form gate parameters and trigger box: pinned revision-0 stage01D module data and Jovinull/sonicheroes
// src/rel/formgate_*.cpp, MIT, copyright (c) 2026 Jovinull, commit c1a87472d74ce6a82051d9340e4c4f1e32276c53.
namespace port::stage_form_gate {
namespace {
float Float(const std::array<std::uint8_t, 32>& p, unsigned at) noexcept {
    const std::uint32_t bits = (std::uint32_t(p[at]) << 24) | (std::uint32_t(p[at + 1]) << 16) |
                               (std::uint32_t(p[at + 2]) << 8) | p[at + 3];
    float v;
    std::memcpy(&v, &bits, sizeof(v));
    return v;
}
bool ValidParameters(const Parameters& p) noexcept {
    return static_cast<unsigned>(p.kind) <= 2 && std::isfinite(p.width) && std::isfinite(p.height) &&
           kBoxHalfX + p.width > 0 && kBoxHalfX + p.width <= kMaxExtent && std::fabs(p.height) <= kMaxExtent;
}
} // namespace

std::optional<double> SweptBoxEntry(const Point& a, const Point& b, const std::array<float, 3>& half) noexcept {
    double enter = 0, leave = 1;
    for (unsigned axis = 0; axis < 3; ++axis) {
        const double from = a[axis], delta = double(b[axis]) - a[axis];
        if (delta == 0) {
            if (std::fabs(from) > half[axis]) return std::nullopt;
            continue;
        }
        double t0 = (-half[axis] - from) / delta, t1 = (half[axis] - from) / delta;
        if (t0 > t1) std::swap(t0, t1);
        enter = std::max(enter, t0);
        leave = std::min(leave, t1);
        if (enter > leave) return std::nullopt;
    }
    return enter;
}
bool InsideBox(const Point& p, const std::array<float, 3>& half) noexcept {
    return std::fabs(p[0]) <= half[0] && std::fabs(p[1]) <= half[1] && std::fabs(p[2]) <= half[2];
}

unsigned FormationRole(Kind kind) noexcept {
    switch (kind) {
    case Kind::Fly: return 2;
    case Kind::Power: return 1;
    default: return 0;
    }
}

Parameters Decode(const std::array<std::uint8_t, 32>& payload) {
    if (payload[0] > 2) throw std::invalid_argument("Form gate kind out of range");
    Parameters p;
    p.kind = static_cast<Kind>(payload[0]);
    p.width = kWidthScale * Float(payload, 4);
    p.height = Float(payload, 8);
    if (!ValidParameters(p)) throw std::invalid_argument("Form gate size outside the host limit");
    return p;
}

Gate::Gate(Point position, Angles angles, Parameters parameters, float body_radius)
    : position_(position), angles_(angles), basis_(stage_spring::Orientation(angles)), parameters_(parameters),
      body_radius_(body_radius) {
    for (float v : position) if (!std::isfinite(v)) throw std::invalid_argument("Invalid form gate position");
    if (!ValidParameters(parameters)) throw std::invalid_argument("Invalid form gate parameters");
    if (!std::isfinite(body_radius) || body_radius < 0 || body_radius > 100)
        throw std::invalid_argument("Invalid form gate body radius");
}

// Body centre in the trigger box frame: the box centre is the origin.
Point Gate::Local(const Point& feet) const noexcept {
    const double d[3] = {double(feet[0]) - position_[0], double(feet[1]) + body_radius_ - position_[1],
                         double(feet[2]) - position_[2]};
    Point out{};
    for (unsigned axis = 0; axis < 3; ++axis)
        out[axis] = static_cast<float>(d[0] * basis_[axis][0] + d[1] * basis_[axis][1] + d[2] * basis_[axis][2]);
    out[1] -= kBoxCentreY;
    out[2] -= kBoxCentreZ;
    return out;
}

std::optional<unsigned> Gate::Step(const Motion& leader) {
    if (!stage_spring::Valid(leader)) throw std::invalid_argument("Invalid form gate leader motion");
    const Point a = Local(leader.before), b = Local(leader.after);
    const std::array<float, 3> half{HalfWidth() + body_radius_, kBoxHalfY + body_radius_, kBoxHalfZ + body_radius_};
    if (passed_) {
        if (!InsideBox(b, half)) passed_ = false;
        return std::nullopt;
    }
    // Slab test of the swept centre against the grown box.
    if (!SweptBoxEntry(a, b, half)) return std::nullopt;
    passed_ = true;
    ++passes_;
    // A leader that crossed the whole trigger this frame leaves the gate armed again at once.
    if (!InsideBox(b, half)) passed_ = false;
    return FormationRole(parameters_.kind);
}
} // namespace port::stage_form_gate
