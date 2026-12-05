#pragma once

#include "port/stage_spring.hpp"

#include <array>
#include <cstdint>
#include <optional>

// The goal ring (SET object id 0x1B, TObjGoalring). Source observations from the pinned reconstruction
// (src/rel/goal_ring_ctor.cpp, goal_ring_check_reached.cpp) and the revision-0 stage01D module data
// (goalRingCclInfo, .data 0x4FC4): one form-0 sphere record, radius 20, centre (0,0,0) from the placement,
// owner kind 5; the ring starts in state 1 and its reach check sets state 2 for the first counting player.
// Host simplification, not retail parity: contact is the member body sphere (feet + kBodyRadius, radius
// kBodyRadius) swept along its resolved frame motion against the ring sphere, instead of the CCL hit list.
namespace port::stage_goal {
using Point = stage_spring::Point;
using Motion = stage_spring::Motion;
inline constexpr float kRingRadius = 20.0f; // goalRingCclInfo dims[0], form 0
inline constexpr std::uint16_t kObjectId = 0x1B;

// Earliest fraction in [0,1] at which a sphere centred `lift` above the motion's points touches a sphere of
// total radius `reach` around `centre`; already overlapping counts as 0. Shared by host sphere contacts.
std::optional<double> SphereContact(const Motion& motion, Point centre, double lift, double reach) noexcept;

enum class State : std::uint8_t { Waiting = 1, Reached = 2 }; // TObjGoalring::state values used here
struct Reach { unsigned member = 0; double fraction = 0; };

class Ring final {
public:
    // body_radius: the member sphere's radius, its centre that far above the feet.
    Ring(Point position, float body_radius);
    // Plain ring only: the first member to touch it (earliest along its motion, lower role on ties) reaches
    // the goal once; later frames return nothing.
    std::optional<Reach> Step(const std::array<Motion, 3>& motions);
    State Current() const noexcept { return state_; }
    const Point& Position() const noexcept { return position_; }
private:
    Point position_{};
    float body_radius_ = 0;
    State state_ = State::Waiting;
};
} // namespace port::stage_goal
