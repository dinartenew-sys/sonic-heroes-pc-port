#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace port::stage_spring {
using Point = std::array<float, 3>;
struct Motion { Point before{}, after{}; };
struct Parameters { float power = 5; std::uint16_t no_control_ticks = 0; };
struct Launch { float speed = 0; std::uint16_t no_control_ticks = 0; };
struct State {
    Point position{};
    float scale_y = 1, scale_xz = 1;
    std::array<std::uint8_t, 3> cooldown{};
    std::uint64_t launches = 0;
};

// Explicit big-endian SET payload, never a host pointer or packed C++ object.
Parameters Decode(const std::array<std::uint8_t, 32>& payload);
bool Valid(const Motion& motion) noexcept;

// Upright, ungrouped spring. Source power/cooldown/deformation semantics with
// an authored swept foot trigger: x/z +/-8, y 0..8 relative to the placement.
// Geometry and contact volume are diagnostic policies, not retail shapes.
class Spring final {
public:
    Spring(Point position, Parameters parameters);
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
