#include "port/stage_spring.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

// Semantic adaptation of Jovinull/sonicheroes, MIT, copyright (c) 2026
// Jovinull, commit 2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208:
// spring_object.inc and spring_runtime.inc. See docs/STAGE_SPRINGS.md.
namespace port::stage_spring {
namespace {
bool Finite(const Point& p) noexcept {
    return std::all_of(p.begin(), p.end(), [](float x) { return std::isfinite(x); });
}
bool Contact(const Motion& m, const Point& p) noexcept {
    // Continuous segment/slab intersection, including tangency and endpoints.
    // Double differences also bound extreme but finite input coordinates.
    double enter = 0, leave = 1;
    constexpr double lower[] = {-8, 0, -8}, upper[] = {8, 8, 8};
    for (unsigned axis = 0; axis < 3; ++axis) {
        const double start = static_cast<double>(m.before[axis]) - p[axis];
        const double delta = static_cast<double>(m.after[axis]) - m.before[axis];
        if (delta == 0) {
            if (start < lower[axis] || start > upper[axis]) return false;
        } else {
            const double a = (lower[axis] - start) / delta, b = (upper[axis] - start) / delta;
            enter = (std::max)(enter, (std::min)(a, b));
            leave = (std::min)(leave, (std::max)(a, b));
            if (enter > leave) return false;
        }
    }
    return true;
}
} // namespace

Parameters Decode(const std::array<std::uint8_t, 32>& p) {
    const std::uint32_t bits = (std::uint32_t(p[0]) << 24) | (std::uint32_t(p[1]) << 16) |
                               (std::uint32_t(p[2]) << 8) | p[3];
    float power;
    static_assert(sizeof(power) == sizeof(bits));
    std::memcpy(&power, &bits, sizeof(power));
    const auto ticks = static_cast<std::uint16_t>((p[4] << 8) | p[5]);
    // The editor clamps these ranges. Runtime imports reject corrupt settings
    // instead of silently editing the user's serialized bytes.
    if (!std::isfinite(power) || power < -5 || power > 10 || ticks > 0x7fff)
        throw std::invalid_argument("Invalid spring power or no-control time");
    return {power, ticks};
}
bool Valid(const Motion& motion) noexcept { return Finite(motion.before) && Finite(motion.after); }
Spring::Spring(Point position, Parameters parameters) : parameters_(parameters) {
    if (!Finite(position) || !std::isfinite(parameters.power) || parameters.power < -5 ||
        parameters.power > 10 || parameters.no_control_ticks > 0x7fff)
        throw std::invalid_argument("Invalid upright spring");
    state_.position = position;
}
std::array<std::optional<Launch>, 3> Spring::Step(
    const std::optional<std::array<Motion, 3>>& motions, const std::array<bool, 3>& already_launched) {
    if (motions)
        for (const auto& motion : *motions)
            if (!Valid(motion)) throw std::invalid_argument("Invalid spring contact motion");
    std::array<std::optional<Launch>, 3> result;
    for (unsigned role = 0; role < 3; ++role) {
        if (motions && !already_launched[role] && state_.cooldown[role] == 0 &&
            Contact((*motions)[role], state_.position)) {
            result[role] = Launch{5 + parameters_.power, parameters_.no_control_ticks};
            state_.cooldown[role] = 9;
            phase_ = 0;
            amplitude_ = .5f;
            ++state_.launches;
        }
    }
    if (amplitude_ != 0) {
        phase_ = static_cast<std::uint16_t>(phase_ + 0x800);
        amplitude_ *= .987f;
        if (std::abs(amplitude_) <= .001f) {
            amplitude_ = 0;
            state_.scale_y = state_.scale_xz = 1;
        } else {
            const float wave = amplitude_ * static_cast<float>(std::sin(phase_ * (6.2831853071795864769 / 65536)));
            state_.scale_y = 1 + wave;
            state_.scale_xz = 1 - wave;
        }
    }
    // Source decrements after launch: a fresh hit is observed as eight.
    for (auto& ticks : state_.cooldown) if (ticks) --ticks;
    return result;
}
} // namespace port::stage_spring
