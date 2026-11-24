#pragma once

#include "port/stage_spring.hpp"

namespace port::stage_switch {
using Point = stage_spring::Point;
using Angles = stage_spring::Angles;
using Motion = stage_spring::Motion;
struct Parameters {
    unsigned type = 0; // Alternate, touch, once, interlock.
    bool reference = false;
    std::uint8_t reference_id = 0;
    bool sound = false;
};
inline constexpr std::size_t kWorkBytes = 20;
struct Logic { std::int32_t state = 0; bool pressed = false; };
struct State {
    Point position{};
    Angles angles{};
    stage_spring::Basis basis{};
    Parameters parameters;
    Logic logic;
    bool visible = true;
    std::uint64_t transitions = 0;
};
Parameters Decode(const std::array<std::uint8_t, 32>& payload);
// Semantic switchUpdate: query the group's previously published work before
// calling this, then publish the returned state in task order. Blocked collision
// kinds 1/0x13 preserve both state and the previous press edge.
Logic Update(unsigned type, Logic previous, bool contact, bool all_active, bool blocked = false);

class Switch final {
public:
    Switch(Point position, Angles angles, Parameters parameters, std::int32_t restored = 0);
    // Authored oriented foot box, local x/z +/-8, y 0..4. Missing input releases
    // a touch switch. Hidden reference switches use AllActive(reference_id),
    // become visible once, and skip contact on their activation frame.
    void Step(const std::optional<std::array<Motion, 3>>& motions, bool all_active,
              bool reference_active);
    const State& Snapshot() const noexcept { return state_; }
private:
    State state_;
};
} // namespace port::stage_switch
