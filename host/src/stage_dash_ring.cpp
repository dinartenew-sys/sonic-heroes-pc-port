#include "port/stage_dash_ring.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

// Dash ring parameters, trigger and launch: pinned revision-0 stage01D module code and data and
// Jovinull/sonicheroes src/rel/dash_ring_edit.cpp and src/game/fn_800E0710.cpp, MIT, copyright (c) 2026
// Jovinull, commit c1a87472d74ce6a82051d9340e4c4f1e32276c53.
namespace port::stage_dash_ring {
namespace {
void SinCos(std::int32_t angle, double& s, double& c) {
    const auto a = static_cast<std::uint32_t>(angle) & 0xffffu;
    if ((a & 0x3fffu) == 0) {
        constexpr double ss[] = {0, 1, 0, -1}, cc[] = {1, 0, -1, 0};
        s = ss[a >> 14]; c = cc[a >> 14];
    } else {
        const double r = a * (6.2831853071795864769 / 65536);
        s = std::sin(r); c = std::cos(r);
    }
}
} // namespace

Parameters Decode(const std::array<std::uint8_t, 32>& payload) {
    const std::uint32_t bits = (std::uint32_t(payload[0]) << 24) | (std::uint32_t(payload[1]) << 16) |
                               (std::uint32_t(payload[2]) << 8) | payload[3];
    float power;
    std::memcpy(&power, &bits, 4);
    if (!std::isfinite(power)) throw std::invalid_argument("Invalid dash ring power");
    const auto time = static_cast<std::int16_t>((payload[4] << 8) | payload[5]);
    Parameters p;
    p.speed = kBias + std::clamp(power, kMinPower, kMaxPower);
    p.time = static_cast<std::uint16_t>(time < 0 ? 0 : time);
    return p;
}

Ring::Ring(Point position, Angles angles, Parameters parameters) {
    for (float v : position)
        if (!std::isfinite(v)) throw std::invalid_argument("Invalid dash ring position");
    if (!std::isfinite(parameters.speed) || parameters.speed < kBias + kMinPower || parameters.speed > kMaxSpeed ||
        parameters.time > 0x7fff)
        throw std::invalid_argument("Invalid dash ring parameters");
    state_.position = position;
    state_.angles = angles;
    // Rows: each local axis turned about Z, then X, then Y (RenderWare row vectors, appended).
    double sx, cx, sy, cy, sz, cz;
    SinCos(angles[0], sx, cx);
    SinCos(angles[1], sy, cy);
    SinCos(angles[2], sz, cz);
    for (unsigned axis = 0; axis < 3; ++axis) {
        double x = axis == 0, y = axis == 1, z = axis == 2;
        const double zx = x * cz - y * sz, zy = x * sz + y * cz;
        x = zx; y = zy;
        const double xy = y * cx - z * sx, xz = y * sx + z * cx;
        y = xy; z = xz;
        rows_[axis] = {x * cy + z * sy, y, z * cy - x * sy};
    }
    const auto action = stage_spring::Orientation({0, angles[1] - 0x4000, 0});
    launch_.velocity = stage_spring::TransformVector(
        action, {static_cast<float>(parameters.speed * cx), static_cast<float>(parameters.speed * sx), 0});
    launch_.no_control_ticks = parameters.time;
}

Point Ring::Local(Point world) const noexcept {
    Point local{};
    for (unsigned axis = 0; axis < 3; ++axis) {
        double sum = 0;
        for (unsigned c = 0; c < 3; ++c)
            sum += (static_cast<double>(world[c]) - state_.position[c]) * rows_[axis][c];
        local[axis] = static_cast<float>(sum);
    }
    return local;
}

bool Ring::Inside(Point world) const noexcept {
    const auto p = Local(world);
    return p[0] * p[0] + p[1] * p[1] <= kRadius * kRadius && p[2] >= kBack && p[2] <= kFront;
}

std::array<std::optional<stage_spring::Launch>, 3> Ring::Step(const std::array<Point, 3>& feet,
                                                              const std::array<bool, 3>& already) {
    for (const auto& p : feet)
        for (float v : p)
            if (!std::isfinite(v)) throw std::invalid_argument("Invalid dash ring query position");
    std::array<std::optional<stage_spring::Launch>, 3> out;
    for (unsigned role = 0; role < 3; ++role) {
        if (state_.wait[role] > 0 || already[role] || !Inside(feet[role])) continue;
        out[role] = launch_;
        state_.wait[role] = kWaitFrames;
        ++state_.launches;
    }
    // After the trigger, as the ring's Exec does: a member launched this frame waits three more frames.
    for (auto& wait : state_.wait) if (wait > 0) --wait;
    return out;
}
} // namespace port::stage_dash_ring
