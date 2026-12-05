#include "port/stage_jump_panel.hpp"

#include <cmath>
#include <cstring>
#include <stdexcept>

namespace port::stage_jump_panel {
namespace {
float BigFloat(const std::uint8_t* p) {
    const std::uint32_t bits = (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) |
                               (std::uint32_t(p[2]) << 8) | p[3];
    float v; std::memcpy(&v, &bits, 4); return v;
}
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
    Parameters p;
    p.speed_h = kBias + BigFloat(payload.data());
    p.speed_v = kBias + BigFloat(payload.data() + 4);
    p.time = static_cast<std::int16_t>((payload[8] << 8) | payload[9]);
    if (!std::isfinite(p.speed_h) || !std::isfinite(p.speed_v))
        throw std::invalid_argument("Invalid jump panel speed");
    return p;
}

Panel::Panel(Point position, Angles angles, Parameters parameters) {
    for (float v : position)
        if (!std::isfinite(v)) throw std::invalid_argument("Invalid jump panel position");
    if (!std::isfinite(parameters.speed_h) || !std::isfinite(parameters.speed_v) ||
        std::hypot(parameters.speed_h, parameters.speed_v) > 15.0f)
        throw std::invalid_argument("Jump panel speed exceeds the host impulse limit");
    state_.position = position;
    state_.angles = {angles[0], angles[1], 0};
    // Matrix rows: X rotation by (x - 0x1200), then Y rotation by yaw (RenderWare row vectors, appended).
    double sx, cx, sy, cy;
    SinCos(angles[0] + kPitchOffset, sx, cx);
    SinCos(angles[1], sy, cy);
    for (unsigned axis = 0; axis < 3; ++axis) {
        double x = axis == 0, y = axis == 1, z = axis == 2;
        const double ry = y * cx - z * sx, rz = y * sx + z * cx;
        y = ry; z = rz;
        rows_[axis] = {x * cy + z * sy, y, z * cy - x * sy};
    }
    const auto action = stage_spring::Orientation({angles[0], angles[1] - 0x4000, 0});
    launch_.velocity = stage_spring::TransformVector(action, {parameters.speed_h, parameters.speed_v, 0});
    launch_.no_control_ticks = static_cast<std::uint16_t>(parameters.time < 0 ? 0 : parameters.time);
    // Host policy: the arc returns to launch height when the jump time ends (gravity 2·vy/time), so the
    // authored time sets the flight's length. Retail launched gravity is unread; host gravity 0.25 would
    // drop a 160-tick panel's team far short of its landing.
    if (launch_.no_control_ticks > 0 && launch_.velocity[1] > 0)
        launch_.gravity = 2 * launch_.velocity[1] / launch_.no_control_ticks;
}

Point Panel::Local(Point world) const noexcept {
    Point local{};
    for (unsigned axis = 0; axis < 3; ++axis) {
        double sum = 0;
        for (unsigned c = 0; c < 3; ++c)
            sum += (static_cast<double>(world[c]) - state_.position[c]) * rows_[axis][c];
        local[axis] = static_cast<float>(sum);
    }
    return local;
}

bool Panel::Inside(Point world) const noexcept {
    const auto p = Local(world);
    return !(p[2] > kFront || p[2] < kBack || std::fabs(p[0]) > kHalfWidth || std::fabs(p[1]) > kHalfHeight);
}

std::array<std::optional<stage_spring::Launch>, 3> Panel::Step(const std::array<Point, 3>& feet,
                                                               const std::array<bool, 3>& already) {
    for (const auto& p : feet)
        for (float v : p)
            if (!std::isfinite(v)) throw std::invalid_argument("Invalid jump panel query position");
    std::array<std::optional<stage_spring::Launch>, 3> out;
    for (unsigned role = 0; role < 3; ++role) {
        if (state_.wait[role] > 0) { --state_.wait[role]; continue; }
        if (already[role] || !Inside(feet[role])) continue;
        out[role] = launch_;
        state_.wait[role] = kWaitFrames;
        ++state_.launches;
    }
    return out;
}
} // namespace port::stage_jump_panel
