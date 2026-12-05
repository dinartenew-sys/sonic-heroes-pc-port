#pragma once

#include "port/stage_form_gate.hpp"

#include <array>
#include <cstdint>
#include <optional>

// Seaside Hill breakable wall, SET id 0x104 (s01_koware, "S01 KOWARE", editor id 260, no editor fields). Source
// observations (src/rel/s01_koware_*.cpp; stage01D s01KowareCreate, its Exec at .text 0x85348 and data 0xac2c,
// still assembly):
// - One collision record, owner kind 5: kind byte 0x13, form 4 (box), push 0xFF, damage 0, word4 0x2400,
//   centre (0, 25, 0), half extents 25, 25, 25 in the placement frame.
// - Exec state 1: fn_8001FAE0 looks for a hit against a shape of kind 0xC or 0x10, else 0xE (a hitter whose
//   type names a character or a team leader). On a hit it adds 20 to that player's score
//   (addPlayerScore), spawns the 13 piece models as falling debris, hides the wall, plays sound 0x5004 and goes
//   to state 2 with a timer of 80 (data 0xab20). State 2 counts the timer down; when it runs out the SET
//   record gets flag 0x10000 and the task ends, so the wall does not return.
// Host simplifications, not retail parity: the shapes of kind 0xC/0xE/0x10 are not identified, so a member
// breaks the wall when it is the leader during a speed dash or power strike and its body sphere centre, swept
// along its frame motion, enters the box grown by the body radius (placement's full rotation); the earliest
// contact wins (lower role on ties). A standing wall is solid through port::stage_object_solids (engine record
// when unrotated, host push-out approximation when rotated). Score is recorded only; debris, effects and sound are not modelled.
namespace port::stage_breakable {
inline constexpr std::uint16_t kObjectId = 0x104;
inline constexpr float kHalfExtent = 25, kCentreY = 25; // data 0xac2c record
inline constexpr unsigned kScore = 20;                   // addPlayerScore argument
inline constexpr std::uint8_t kEndFrames = 80;          // data 0xab20
using Point = stage_spring::Point;
using Angles = stage_spring::Angles;
using Motion = stage_spring::Motion;

enum class Phase : std::uint8_t { Standing = 1, Broken = 2, Ended = 3 };

class Wall final {
public:
    // body_radius: the member sphere's radius, its centre that far above the feet.
    Wall(Point position, Angles angles, float body_radius);
    // One frame. `attacking` marks members whose attack may break the wall. Standing: returns the breaking
    // member on the frame of contact. Broken: counts the end timer down (the source tests the value before the
    // decrement for < 0), so the wall becomes Ended on the (kEndFrames + 2)th frame after the break.
    std::optional<unsigned> Step(const std::array<Motion, 3>& motions, const std::array<bool, 3>& attacking);
    Phase State() const noexcept { return phase_; }
    const Point& Position() const noexcept { return position_; }
    const Angles& Rotation() const noexcept { return angles_; }
private:
    Point Local(const Point& feet) const noexcept;
    Point position_{};
    Angles angles_{};
    stage_spring::Basis basis_{};
    float body_radius_ = 0;
    Phase phase_ = Phase::Standing;
    int timer_ = kEndFrames;
};
} // namespace port::stage_breakable
