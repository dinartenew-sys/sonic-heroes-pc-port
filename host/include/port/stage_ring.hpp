#pragma once

#include "port/stage_spring.hpp"

#include <array>
#include <cstdint>
#include <optional>

namespace port::stage_ring {
using Point = stage_spring::Point;
using Angles = stage_spring::Angles;
using Motion = stage_spring::Motion;
using Bitmap = std::array<std::uint32_t, 4>;
inline constexpr unsigned kMaxRings = 127;
struct Parameters { unsigned kind = 0, count = 1; float length = 0, radius = 0; };
struct Pickup { unsigned index = 0, member = 0; double fraction = 0; };
struct Pickups { std::array<Pickup, kMaxRings> values{}; unsigned count = 0; };

// Stationary kinds 0..3. Zero count becomes one, as in the original constructor.
// Kind 4 (scattered/moving rings) requires a different runtime.
Parameters Decode(const std::array<std::uint8_t, 32>& payload);
class Group final {
public:
    Group(Point origin, Angles angles, Parameters parameters, Bitmap collected = {});
    Pickups Step(const std::optional<std::array<Motion, 3>>& motions);
    unsigned Count() const noexcept { return count_; }
    unsigned Remaining() const noexcept;
    bool Collected(unsigned index) const noexcept;
    const Bitmap& Storage() const noexcept { return collected_; }
    const std::array<Point, kMaxRings>& Positions() const noexcept { return positions_; }
private:
    unsigned count_ = 0;
    Bitmap collected_{};
    std::array<Point, kMaxRings> positions_{};
};
struct Counter {
    unsigned rings = 0;
    std::uint64_t collected = 0;
    std::array<std::uint64_t, 3> members{};
    void Credit(const Pickups& pickups) noexcept;
    // Item rings (balloons, boxes): the displayed count saturates at 999.
    void Add(unsigned amount) noexcept;
};
} // namespace port::stage_ring
