#include "port/stage_spring.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

// Semantic adaptation of Jovinull/sonicheroes, MIT, copyright (c) 2026
// Jovinull, commit c1a87472d74ce6a82051d9340e4c4f1e32276c53:
// spring_object.inc and spring_runtime.inc. See docs/STAGE_SPRINGS.md.
namespace port::stage_spring {
namespace {
bool Finite(const Point& p) noexcept {
    return std::all_of(p.begin(), p.end(), [](float x) { return std::isfinite(x); });
}
bool Contact(const Motion& m, const State& state, double half_width) noexcept {
    // Continuous segment/slab intersection, including tangency and endpoints.
    // Double differences also bound extreme but finite input coordinates.
    double enter = 0, leave = 1;
    const double lower[] = {-half_width, 0, -8}, upper[] = {half_width, 8, 8};
    // A few float ULPs at the box's eight-unit extent retain inclusive faces
    // after rotation, including tiny sin(pi) residuals in world-space motion.
    // Keep this fixed in local units; distant placements must not grow it.
    constexpr double boundary_tolerance = 1e-5;
    for (unsigned axis = 0; axis < 3; ++axis) {
        double start = 0, delta = 0;
        // Transpose is the inverse of this rigid orientation. Subtract in
        // double before rotation to retain distant stage placement precision.
        for (unsigned component = 0; component < 3; ++component) {
            start += (static_cast<double>(m.before[component]) - state.position[component]) * state.basis[axis][component];
            delta += (static_cast<double>(m.after[component]) - m.before[component]) * state.basis[axis][component];
        }
        const double low = lower[axis] - boundary_tolerance, high = upper[axis] + boundary_tolerance;
        if (delta == 0) {
            if (start < low || start > high) return false;
        } else {
            const double a = (low - start) / delta, b = (high - start) / delta;
            enter = (std::max)(enter, (std::min)(a, b));
            leave = (std::min)(leave, (std::max)(a, b));
            if (enter > leave) return false;
        }
    }
    return true;
}
} // namespace

Basis Orientation(Angles angles) noexcept {
    std::array<double,3> sine{}, cosine{};
    for (unsigned axis = 0; axis < 3; ++axis) {
        const auto angle = static_cast<std::uint32_t>(angles[axis]) & 0xffffu;
        if ((angle & 0x3fffu) == 0) {
            constexpr double s[] = {0,1,0,-1}, c[] = {1,0,-1,0};
            sine[axis] = s[angle >> 14]; cosine[axis] = c[angle >> 14];
        } else {
            const double radians = angle * (6.2831853071795864769 / 65536);
            sine[axis] = std::sin(radians); cosine[axis] = std::cos(radians);
        }
    }
    Basis basis{};
    for (unsigned axis = 0; axis < 3; ++axis) {
        double x = axis == 0 ? 1.0 : 0, y = axis == 1 ? 1.0 : 0, z = axis == 2 ? 1.0 : 0;
        // spring_runtime.inc appends Y, X, Z rotations with mode 2. Local
        // +Y is unchanged by the first rotation: yaw spins around the spring
        // axis, while pitch and roll set the launch direction.
        const double yx = x*cosine[1] + z*sine[1], yz = z*cosine[1] - x*sine[1];
        x = yx; z = yz;
        const double xy = y*cosine[0] - z*sine[0], xz = y*sine[0] + z*cosine[0];
        y = xy; z = xz;
        basis[axis] = {x*cosine[2]-y*sine[2], x*sine[2]+y*cosine[2], z};
    }
    return basis;
}
Point TransformVector(const Basis& basis, Point local) noexcept {
    Point world{};
    for (unsigned component = 0; component < 3; ++component)
        world[component] = static_cast<float>(local[0]*basis[0][component] + local[1]*basis[1][component] +
                                               local[2]*basis[2][component]);
    return world;
}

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
Parameters DecodeTriple(const std::array<std::uint8_t, 32>& p) {
    const auto f32 = [&](unsigned o) {
        const std::uint32_t bits = (std::uint32_t(p[o]) << 24) | (std::uint32_t(p[o + 1]) << 16) |
                                   (std::uint32_t(p[o + 2]) << 8) | p[o + 3];
        float v; std::memcpy(&v, &bits, sizeof(v)); return v;
    };
    const float size_a = f32(0), size_b = 1 + f32(4);
    const auto launch = static_cast<std::int16_t>((p[8] << 8) | p[9]);
    if (!std::isfinite(size_a) || size_a < -5 || size_a > 10 || !std::isfinite(size_b) || size_b < 0 ||
        size_b > 16 || launch < 0)
        throw std::invalid_argument("Invalid triple spring size or launch time");
    Parameters out;
    out.power = size_a;
    out.no_control_ticks = static_cast<std::uint16_t>(launch);
    out.half_width = 8 + 4 * size_b;
    out.cooldown = 4;
    out.flight_gravity = kTripleFlightGravity;
    return out;
}
bool Valid(const Motion& motion) noexcept { return Finite(motion.before) && Finite(motion.after); }
Spring::Spring(Point position, Parameters parameters, Angles angles) : parameters_(parameters) {
    if (!Finite(position) || !std::isfinite(parameters.power) || parameters.power < -5 ||
        parameters.power > 10 || parameters.no_control_ticks > 0x7fff || !std::isfinite(parameters.half_width) ||
        parameters.half_width <= 0 || parameters.half_width > 200 || !std::isfinite(parameters.flight_gravity) ||
        parameters.flight_gravity < 0 || parameters.flight_gravity > 1)
        throw std::invalid_argument("Invalid spring");
    state_.position = position;
    state_.angles = angles;
    state_.basis = Orientation(angles);
}
std::array<std::optional<Launch>, 3> Spring::Step(
    const std::optional<std::array<Motion, 3>>& motions, const std::array<bool, 3>& already_launched) {
    if (motions)
        for (const auto& motion : *motions)
            if (!Valid(motion)) throw std::invalid_argument("Invalid spring contact motion");
    std::array<std::optional<Launch>, 3> result;
    for (unsigned role = 0; role < 3; ++role) {
        if (motions && !already_launched[role] && state_.cooldown[role] == 0 &&
            Contact((*motions)[role], state_, parameters_.half_width)) {
            result[role] = Launch{TransformVector(state_.basis,{0,5+parameters_.power,0}), parameters_.no_control_ticks,
                                  parameters_.flight_gravity};
            state_.cooldown[role] = parameters_.cooldown;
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
