#include "port/stage_checkpoint.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

// Checkpoint constants and state values: pinned revision-0 stage01D module data (.rodata 0x288-0x294,
// .data 0x14CC) and Jovinull/sonicheroes src/rel/checkpoint_*.cpp, MIT, copyright (c) 2026 Jovinull,
// commit c1a87472d74ce6a82051d9340e4c4f1e32276c53.
namespace port::stage_checkpoint {
std::int16_t DecodeKind(const std::array<std::uint8_t, 32>& payload) noexcept {
    const auto raw = static_cast<std::int16_t>(static_cast<std::uint16_t>(payload[0] << 8 | payload[1]));
    return raw < 0 ? std::int16_t{0} : raw;
}

Post::Post(Point position, std::int32_t yaw, std::int16_t kind, float body_radius, bool passed)
    : position_(position), yaw_(yaw), kind_(kind), body_radius_(body_radius),
      state_(passed ? State::AlreadyPassed : State::Waiting) {
    for (float v : position) if (!std::isfinite(v)) throw std::invalid_argument("Invalid checkpoint position");
    if (!std::isfinite(body_radius) || body_radius < 0 || body_radius > 100)
        throw std::invalid_argument("Invalid checkpoint body radius");
    if (kind < 0) throw std::invalid_argument("Invalid checkpoint parameter");
}

std::optional<Pass> Post::Step(const std::array<Point, 3>& feet) {
    for (const auto& p : feet)
        for (float v : p) if (!std::isfinite(v)) throw std::invalid_argument("Invalid checkpoint member position");
    if (state_ != State::Waiting) return std::nullopt;
    // The source sums z*z + (x*x + y*y) in single precision without fused multiply-add.
    const float cx = position_[0], cy = position_[1] + kStarHeight + kPassHeight, cz = position_[2];
    for (unsigned role = 0; role < 3; ++role) {
        const volatile float dx = feet[role][0] - cx;
        const volatile float dy = feet[role][1] + body_radius_ - cy;
        const volatile float dz = feet[role][2] - cz;
        const volatile float xx = dx * dx, yy = dy * dy, zz = dz * dz;
        const volatile float xy = xx + yy;
        const volatile float sum = zz + xy;
        if (sum > kPassReach2) continue;
        state_ = State::Passed;
        return Pass{role, Restart()};
    }
    return std::nullopt;
}
} // namespace port::stage_checkpoint
