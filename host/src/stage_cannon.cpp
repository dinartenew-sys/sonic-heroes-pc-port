#include "port/stage_cannon.hpp"

#include <cmath>
#include <stdexcept>
#include <utility>

namespace port::stage_cannon {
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
std::int16_t Half(const std::array<std::uint8_t, 32>& p, unsigned index) {
    return static_cast<std::int16_t>((p[2 * index] << 8) | p[2 * index + 1]);
}
std::int32_t ToAngle(std::int16_t degrees) {
    return static_cast<std::int32_t>(kDegreesToAngle * static_cast<float>(degrees)); // fctiwz truncates
}
} // namespace

Parameters Decode(const std::array<std::uint8_t, 32>& payload) {
    Parameters p;
    constexpr unsigned group[3] = {0, 2, 1}; // speed: S (0), power: P (2), fly: F (1)
    for (unsigned role = 0; role < 3; ++role) {
        const unsigned g = group[role] * 4;
        auto& aim = p.aims[role];
        aim.pitch = ToAngle(Half(payload, g));
        aim.yaw = ToAngle(Half(payload, g + 1));
        aim.no_control = Half(payload, g + 2);
        aim.speed = kSpeedBias + kPowerScale * static_cast<float>(Half(payload, g + 3));
    }
    return p;
}

std::int32_t Approach(std::int32_t current, std::int32_t target, std::int32_t step) noexcept {
    const auto cur = static_cast<std::uint32_t>(current) & 0xffffu, tgt = static_cast<std::uint32_t>(target) & 0xffffu;
    const auto diff = static_cast<std::int16_t>(static_cast<std::uint16_t>(tgt - cur));
    if (diff <= step && diff >= -step) return static_cast<std::int32_t>(tgt);
    const auto moved = diff < 0 ? cur - static_cast<std::uint32_t>(step) : cur + static_cast<std::uint32_t>(step);
    return static_cast<std::int32_t>(moved & 0xffffu);
}

Point Direction(std::int32_t pitch, std::int32_t yaw) noexcept {
    double sp, cp, sy, cy;
    SinCos(pitch, sp, cp);
    SinCos(yaw, sy, cy);
    // (0, 1, 0) turned about X (y' = y c - z s, z' = y s + z c), then about Y (x' = x c + z s, z' = z c - x s).
    return {static_cast<float>(sp * sy), static_cast<float>(cp), static_cast<float>(sp * cy)};
}

Cannon::Cannon(Point position, Angles angles, Parameters parameters) : parameters_(parameters) {
    for (float v : position)
        if (!std::isfinite(v)) throw std::invalid_argument("Invalid cannon position");
    for (auto& aim : parameters_.aims) {
        if (!std::isfinite(aim.speed) || std::fabs(aim.speed) > kMaxSpeed)
            throw std::invalid_argument("Cannon speed exceeds the host launch limit");
        if (aim.no_control < 0) aim.no_control = 0;
    }
    state_.position = position;
    state_.rest_yaw = angles[1];
    state_.yaw = -angles[1];
}

Point Cannon::Pivot() const noexcept {
    return {state_.position[0], state_.position[1] + kPivotHeight, state_.position[2]};
}

Point Cannon::Tip() const noexcept {
    const auto d = Direction(state_.pitch, state_.yaw);
    const auto pivot = Pivot();
    return {pivot[0] + kBarrelLength * d[0], pivot[1] + kBarrelLength * d[1], pivot[2] + kBarrelLength * d[2]};
}

Frame Cannon::Step(const std::array<Point, 3>& feet, std::uint8_t leader) {
    if (leader >= 3) throw std::invalid_argument("Invalid cannon leader role");
    for (const auto& p : feet)
        for (float v : p)
            if (!std::isfinite(v)) throw std::invalid_argument("Invalid cannon query position");
    Frame out;
    switch (state_.phase) {
    case Phase::Idle: {
        state_.pitch = Approach(state_.pitch, 0, kAimStep);
        state_.yaw = Approach(state_.yaw, state_.rest_yaw, kAimStep);
        if (state_.wait > 0) { --state_.wait; break; }
        const auto& f = feet[leader];
        const float dx = f[0] - state_.position[0], dy = f[1] - state_.position[1], dz = f[2] - state_.position[2];
        if (dz * dz + (dx * dx + dy * dy) > kCatchReachSquared) break;
        state_.formation = leader;
        state_.queue = {leader, static_cast<std::uint8_t>((leader + 1) % 3), static_cast<std::uint8_t>((leader + 2) % 3)};
        if (state_.queue[1] > state_.queue[2]) std::swap(state_.queue[1], state_.queue[2]);
        state_.queued = 3;
        state_.phase = Phase::Aim;
        out.caught = {true, true, true};
        ++state_.catches;
        break;
    }
    case Phase::Aim: {
        const auto& aim = parameters_.aims[state_.formation];
        const auto pitch = state_.pitch, yaw = state_.yaw;
        state_.pitch = Approach(state_.pitch, aim.pitch, kAimStep);
        state_.yaw = Approach(state_.yaw, aim.yaw, kAimStep);
        if (state_.pitch == pitch && state_.yaw == yaw) state_.phase = Phase::Fire;
        break;
    }
    case Phase::Fire: {
        const auto& aim = parameters_.aims[state_.formation];
        const auto role = state_.queue[0];
        state_.queue = {state_.queue[1], state_.queue[2], 0};
        --state_.queued;
        const auto d = Direction(state_.pitch, state_.yaw);
        out.shots[role] = Shot{Tip(), {{aim.speed * d[0], aim.speed * d[1], aim.speed * d[2]},
                                       static_cast<std::uint16_t>(aim.no_control)}};
        ++state_.launches;
        state_.wait = kRefireWait;
        if (state_.queued == 0) state_.phase = Phase::Idle;
        break;
    }
    }
    return out;
}
} // namespace port::stage_cannon
