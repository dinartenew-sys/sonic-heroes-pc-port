#pragma once

#include "port/collision.hpp"
#include "port/set_runtime.hpp"
#include "port/stage_ground.hpp"

#include <array>
#include <cstdint>
#include <optional>

// Stage death surfaces. Source observation: the stage's `sNN_xx.cl` collision file holds the death octree; its
// query callback (fn_80056C38) accepts polygons with attribute bit 0x10000. Seaside Hill's s01_xx.cl has 48
// such polygons, mostly large downward-facing planes. Host simplification, not retail parity: a member dies when
// its feet segment over one tick crosses an accepted polygon (two-sided, stage_ground::FirstObstruction). The
// original query shape, timing and the death sequence itself (animation, lives, fade) are not modelled.
namespace port::stage_death {
inline constexpr std::uint32_t kDeathAttribute = 0x10000;

struct Hit { unsigned member = 0; std::uint32_t polygon = 0; float fraction = 0; };

class Surfaces final {
public:
    explicit Surfaces(collision::Resource resource);
    // Earliest crossing by fraction over all members; ties go to the lower role. Positions are feet.
    std::optional<Hit> Crossed(const std::array<set_runtime::Vec3, 3>& before,
                               const std::array<set_runtime::Vec3, 3>& after) const;
    std::size_t Accepted() const noexcept { return accepted_; }
private:
    stage_ground::Ground ground_;
    std::size_t accepted_ = 0;
};
} // namespace port::stage_death
