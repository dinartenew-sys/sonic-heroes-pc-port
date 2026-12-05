#include "port/stage_dash_panel.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

// Dash panel parameters, box and dash: pinned revision-0 stage01D module data and Jovinull/sonicheroes
// src/rel/dashpanel_object.cpp, src/rel/obj_box_trigger.cpp and src/game/fn_800E0880.cpp, MIT, copyright (c)
// 2026 Jovinull, commit c1a87472d74ce6a82051d9340e4c4f1e32276c53.
namespace port::stage_dash_panel {
Parameters Decode(const std::array<std::uint8_t, 32>& payload) {
    const std::uint32_t bits = (std::uint32_t(payload[0]) << 24) | (std::uint32_t(payload[1]) << 16) |
                               (std::uint32_t(payload[2]) << 8) | payload[3];
    float power;
    std::memcpy(&power, &bits, 4);
    if (!std::isfinite(power)) throw std::invalid_argument("Invalid dash panel power");
    const auto time = static_cast<std::int16_t>((payload[4] << 8) | payload[5]);
    Parameters p;
    p.speed = kBias + std::clamp(power, kMinPower, kMaxPower);
    p.time = static_cast<std::uint16_t>(time < 0 ? 0 : time);
    return p;
}

Panel::Panel(Point position, Angles angles, Parameters parameters) {
    for (float v : position)
        if (!std::isfinite(v)) throw std::invalid_argument("Invalid dash panel position");
    if (!std::isfinite(parameters.speed) || parameters.speed < kBias + kMinPower || parameters.speed > kMaxSpeed ||
        parameters.time > 0x7fff)
        throw std::invalid_argument("Invalid dash panel parameters");
    state_.position = position;
    state_.angles = angles;
    rows_ = stage_spring::Orientation(angles);
    // Action angles (x, 0x4000 - (yaw - 0x8000), z): the jump panel's Orientation({x, yaw - 0x4000, ...}) with
    // the yaw reversed.
    const auto action = stage_spring::Orientation({angles[0], angles[1] - 0x8000 - 0x4000, angles[2]});
    launch_.velocity = stage_spring::TransformVector(action, {parameters.speed, 0, 0});
    launch_.no_control_ticks = parameters.time;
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
    return std::fabs(p[0]) <= kHalfWidth && std::fabs(p[1]) <= kHalfHeight && std::fabs(p[2]) <= kHalfDepth;
}

std::array<std::optional<stage_spring::Launch>, 3> Panel::Step(const std::array<Point, 3>& feet,
                                                               const std::array<bool, 3>& already) {
    for (const auto& p : feet)
        for (float v : p)
            if (!std::isfinite(v)) throw std::invalid_argument("Invalid dash panel query position");
    std::array<std::optional<stage_spring::Launch>, 3> out;
    for (unsigned role = 0; role < 3; ++role) {
        if (state_.wait[role] > 0 || already[role] || !Inside(feet[role])) continue;
        out[role] = launch_;
        state_.wait[role] = kWaitFrames;
        ++state_.launches;
    }
    // After the trigger, as the panel's Exec does: a member dashed this frame waits three more frames.
    for (auto& wait : state_.wait) if (wait > 0) --wait;
    return out;
}
} // namespace port::stage_dash_panel
