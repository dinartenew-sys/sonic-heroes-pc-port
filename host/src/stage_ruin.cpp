#include "port/stage_ruin.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

// Moving ruins and their trigger: pinned revision-0 stage01D module code and data, and Jovinull/sonicheroes
// src/rel/o_s01_ciseki.cpp and src/rel/s01_move_iseki_*.cpp, MIT, copyright (c) 2026 Jovinull, commit
// c1a87472d74ce6a82051d9340e4c4f1e32276c53.
namespace port::stage_ruin {
namespace {
float Float(const std::array<std::uint8_t, 32>& p, std::size_t at) {
    const std::uint32_t bits = (std::uint32_t(p[at]) << 24) | (std::uint32_t(p[at + 1]) << 16) |
                               (std::uint32_t(p[at + 2]) << 8) | p[at + 3];
    float v;
    std::memcpy(&v, &bits, 4);
    if (!std::isfinite(v)) throw std::invalid_argument("Invalid ruin parameter");
    return v;
}
bool Finite(const Point& p) noexcept { return std::isfinite(p[0]) && std::isfinite(p[1]) && std::isfinite(p[2]); }

// Records per kind: centre offset and half extents (stage01D .data 0xAEF4 + kind * 96).
struct Template { Point centre, half; };
constexpr Template kTemplates[2][2] = {
    {{{0, 100, 0}, {26, 100, 26}}, {{0, -50, 0}, {25, 50, 25}}},
    {{{0, 175, 0}, {76, 25, 76}}, {{0, 25, 0}, {38, 125, 38}}},
};
} // namespace

Parameters Decode(const std::array<std::uint8_t, 32>& payload) {
    Parameters p;
    p.kind = static_cast<std::int8_t>(std::clamp<int>(static_cast<std::int8_t>(payload[0]), 0, 2));
    p.start_y = Float(payload, 4);
    p.acceleration = Float(payload, 8);
    return p;
}

TriggerParameters DecodeTrigger(const std::array<std::uint8_t, 32>& payload) {
    TriggerParameters p;
    p.half_x = (std::max)(0.0f, Float(payload, 0));
    p.half_y = (std::max)(0.0f, Float(payload, 4));
    p.half_z = (std::max)(0.0f, Float(payload, 8));
    p.type = static_cast<std::int8_t>(std::clamp<int>(static_cast<std::int8_t>(payload[12]), 0, 1));
    return p;
}

Ruin::Ruin(Point placement, Parameters parameters, bool settled) : placement_(placement), parameters_(parameters) {
    if (!Finite(placement) || !std::isfinite(parameters.start_y) || !std::isfinite(parameters.acceleration) ||
        parameters.kind < 0 || parameters.kind > 2)
        throw std::invalid_argument("Invalid ruin");
    state_.y = parameters.start_y;
    if (settled) {
        state_.phase = Phase::Settled;
        state_.y = placement[1];
    }
}

bool Ruin::Step(bool signalled) noexcept {
    switch (state_.phase) {
    case Phase::Absent:
        if (!signalled) return false;
        state_ = {placement_[1] < parameters_.start_y ? Phase::Sinking : Phase::Rising, parameters_.start_y, 0, 0, 0};
        return false;
    case Phase::Sinking:
        state_.last_speed = state_.speed;
        state_.y += state_.last_speed;
        state_.speed -= kSinkAcceleration;
        if (state_.y + state_.speed < placement_[1]) state_.speed = placement_[1] - state_.y;
        ++state_.frames;
        if (state_.y == placement_[1]) {
            state_.phase = Phase::Settled;
            state_.speed = state_.last_speed = 0;
            return true;
        }
        return false;
    case Phase::Rising: {
        state_.last_speed = state_.speed;
        state_.y += state_.last_speed;
        if (state_.frames < kAccelerateFrames) state_.speed += parameters_.acceleration;
        else {
            state_.speed *= kDecay;
            if (state_.speed < kMinSpeed) state_.speed = kMinSpeed;
        }
        if (state_.y + state_.speed > placement_[1]) state_.speed = placement_[1] - state_.y;
        ++state_.frames;
        if (state_.y == placement_[1]) {
            state_.phase = Phase::Settled;
            state_.speed = state_.last_speed = 0;
            return true;
        }
        return false;
    }
    case Phase::Settled: return false;
    }
    return false;
}

std::array<std::optional<Box>, 2> Ruin::Boxes() const noexcept {
    std::array<std::optional<Box>, 2> out;
    if (state_.phase == Phase::Absent || parameters_.kind == 2) return out;
    const Point at = Position();
    for (unsigned i = 0; i < 2; ++i) {
        const auto& t = kTemplates[parameters_.kind][i];
        out[i] = Box{{at[0] + t.centre[0], at[1] + t.centre[1], at[2] + t.centre[2]}, t.half};
    }
    return out;
}

Trigger::Trigger(Point placement, TriggerParameters parameters, std::uint8_t group)
    : placement_(placement), parameters_(parameters), group_(group) {
    if (!Finite(placement) || !std::isfinite(parameters.half_x) || !std::isfinite(parameters.half_y) ||
        !std::isfinite(parameters.half_z) || parameters.half_x < 0 || parameters.half_y < 0 || parameters.half_z < 0)
        throw std::invalid_argument("Invalid ruin trigger");
}

bool Trigger::Touched(const std::array<Point, 3>& centres, float radius) const noexcept {
    const float half[3] = {parameters_.half_x, parameters_.half_y, parameters_.half_z};
    for (const auto& c : centres) {
        float d2 = 0;
        for (unsigned i = 0; i < 3; ++i) {
            const float d = std::fabs(c[i] - placement_[i]) - half[i];
            if (d > 0) d2 += d * d;
        }
        if (d2 <= radius * radius) return true;
    }
    return false;
}
} // namespace port::stage_ruin
