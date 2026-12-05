#include "port/stage_signal.hpp"

#include <cmath>
#include <stdexcept>

// Signal parameters, bob and collision record: pinned revision-0 stage01D module code and data and
// Jovinull/sonicheroes src/rel/signal_*.cpp, MIT, copyright (c) 2026 Jovinull, commit
// c1a87472d74ce6a82051d9340e4c4f1e32276c53.
namespace port::stage_signal {
namespace {
void SinCos(std::uint32_t angle, double& s, double& c) {
    const auto a = angle & 0xffffu;
    if ((a & 0x3fffu) == 0) {
        constexpr double ss[] = {0, 1, 0, -1}, cc[] = {1, 0, -1, 0};
        s = ss[a >> 14]; c = cc[a >> 14];
    } else {
        const double r = a * (6.2831853071795864769 / 65536);
        s = std::sin(r); c = std::cos(r);
    }
}
} // namespace

Parameters Decode(const std::array<std::uint8_t, 32>& payload) { return {payload[0]}; }

float Bob(std::uint64_t counter) noexcept {
    double s, c;
    SinCos(static_cast<std::uint32_t>(counter << 8), s, c);
    return static_cast<float>(kBobScale * s);
}

Signal::Signal(Point position, Angles angles, Parameters parameters)
    : base_(position), position_(position), angles_(angles), parameters_(parameters) {
    for (float v : position) if (!std::isfinite(v)) throw std::invalid_argument("Invalid signal position");
}

void Signal::Step(std::uint64_t counter) noexcept {
    position_ = base_;
    position_[1] = base_[1] + Bob(counter);
}

Capsule Signal::Collision() const noexcept {
    // Local centre (0, 0, 2) and axis -x (+y turned 0x4000 about z), turned by the yaw:
    // x' = c*x + s*z, z' = -s*x + c*z (stage_ccl's yaw convention).
    double s, c;
    SinCos(static_cast<std::uint32_t>(angles_[1]), s, c);
    Capsule out;
    out.centre = {static_cast<float>(position_[0] + s * kCentreOffset), position_[1],
                  static_cast<float>(position_[2] + c * kCentreOffset)};
    out.axis = {static_cast<float>(-c), 0, static_cast<float>(s)};
    return out;
}
} // namespace port::stage_signal
