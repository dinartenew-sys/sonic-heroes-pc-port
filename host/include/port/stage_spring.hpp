#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace port::stage_spring {
using Point = std::array<float, 3>;
using Angles = std::array<std::int32_t, 3>;
// RenderWare basis rows; a row vector is transformed as x*right+y*up+z*at.
using Basis = std::array<std::array<double, 3>, 3>;
struct Motion { Point before{}, after{}; };
struct Parameters { float power = 5; std::uint16_t no_control_ticks = 0; };
struct Launch { Point velocity{}; std::uint16_t no_control_ticks = 0; };
struct State {
    Point position{};
    Angles angles{};
    Basis basis{};
    float scale_y = 1, scale_xz = 1;
    std::array<std::uint8_t, 3> cooldown{};
    std::uint64_t launches = 0;
};

// Explicit big-endian SET payload, never a host pointer or packed C++ object.
Parameters Decode(const std::array<std::uint8_t, 32>& payload);
bool Valid(const Motion& motion) noexcept;
Basis Orientation(Angles angles) noexcept;
Point TransformVector(const Basis& basis, Point local) noexcept;

// Spring dynamics; the SET task handles group activation. Source
// power/cooldown/deformation/rotation semantics with
// an authored swept foot trigger: local x/z +/-8, local y 0..8.
// Geometry and contact volume are diagnostic policies, not retail shapes.
class Spring final {
public:
    Spring(Point position, Parameters parameters, Angles angles = {});
    std::array<std::optional<Launch>, 3> Step(
        const std::optional<std::array<Motion, 3>>& motions,
        const std::array<bool, 3>& already_launched = {});
    const State& Snapshot() const noexcept { return state_; }
private:
    State state_;
    Parameters parameters_;
    std::uint16_t phase_ = 0;
    float amplitude_ = 0;
};
} // namespace port::stage_spring
