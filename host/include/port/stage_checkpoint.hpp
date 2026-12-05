#pragma once

#include "port/stage_spring.hpp"

#include <array>
#include <cstdint>
#include <optional>

// The checkpoint post (SET object id 0x0E, TObjCheckpoint, "CHECKPOINT OBJECT"). Source observations from the
// pinned reconstruction (src/rel/checkpoint_ctor.cpp, checkpoint_star_check.cpp, checkpoint_edit.cpp) and the
// revision-0 stage01D module data: the star floats checkpointStarOffset (0, 8, 0) above the post; a counting
// player passes when its position is within sqrt(checkpointPassReach = 256) = 16 of the star centre raised by
// checkpointPassHeight = 5; the star then goes from state 1 to 2, the post keeps the player and saves its own
// position (+0x38) with its single editor parameter as the restart; condition bit 0x10000 makes a post start
// passed (star state 3). Host simplifications, not retail parity: the tested point is the member body centre
// (feet + body_radius; the source's fn_8003E2E4 point kind 1 is unresolved), the star does not move, every
// team member counts (the source counts its team's leader and partner slots) and a post is passed once.
namespace port::stage_checkpoint {
using Point = stage_spring::Point;
inline constexpr std::uint16_t kObjectId = 0x0E;
inline constexpr float kStarHeight = 8.0f;  // checkpointStarOffset.y
inline constexpr float kPassHeight = 5.0f;  // checkpointPassHeight
inline constexpr float kPassReach2 = 256.0f; // checkpointPassReach (squared distance)

enum class State : std::uint8_t { Waiting = 1, Passed = 2, AlreadyPassed = 3 }; // the star's state values
struct Save { Point position{}; std::int32_t yaw = 0; std::int16_t kind = 0; };
struct Pass { unsigned member = 0; Save save; };

// The editor parameter: big-endian s16 at payload offset 0, clamped to [0, 32767] as checkpointEditOnChange.
std::int16_t DecodeKind(const std::array<std::uint8_t, 32>& payload) noexcept;

class Post final {
public:
    Post(Point position, std::int32_t yaw, std::int16_t kind, float body_radius, bool passed);
    // Feet after this frame's movement, by role. The lowest role inside the reach passes a waiting post.
    std::optional<Pass> Step(const std::array<Point, 3>& feet);
    State Current() const noexcept { return state_; }
    Save Restart() const noexcept { return {position_, yaw_, kind_}; }
    const Point& Position() const noexcept { return position_; }
private:
    Point position_{};
    std::int32_t yaw_ = 0;
    std::int16_t kind_ = 0;
    float body_radius_ = 0;
    State state_ = State::Waiting;
};
} // namespace port::stage_checkpoint
