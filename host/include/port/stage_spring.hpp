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
struct Parameters {
    float power = 5; std::uint16_t no_control_ticks = 0;
    float half_width = 8;       // trigger local x half-extent (host policy)
    std::uint8_t cooldown = 9;  // per-member wait stored at a launch, before the same frame's decrement
    float flight_gravity = 0;   // Launch::gravity (0: team default)
};
// Host policy: tri-spring flights (source action 0x32, whose motion is unported) fall at half the host walking
// gravity, so the source launch speed 5 + size A reaches the block tops Seaside Hill places them under (150
// units at size A 3). Retail gravity is a per-character player parameter that the host does not yet use.
constexpr float kTripleFlightGravity = 0.125f;
constexpr std::uint16_t kTripleObjectId = 0x0002;
// gravity: per-tick fall for the whole flight; 0 keeps the team's walking gravity (host policy).
struct Launch { Point velocity{}; std::uint16_t no_control_ticks = 0; float gravity = 0; };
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
// TObjTriSpring (SET 0x0002, stage01D tri_spring_*.cpp): f32 size A, f32 size B, s16 launch, s8 power index.
// triSpringCheckCollision launches with fn_800E021C at (0, 5 + size A, 0) in the placement frame (yaw + 0x8000,
// which leaves local +Y unchanged), the launch value as the no-control time, and a per-member wait of 4. The
// power index only feeds the all-three-springs reward, which the host omits. Flights use kTripleFlightGravity. The trigger is three springs side
// by side, split at local x = +/-4(1 + size B); the host covers them with half-width 8 + 4(1 + size B) (policy).
Parameters DecodeTriple(const std::array<std::uint8_t, 32>& payload);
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
