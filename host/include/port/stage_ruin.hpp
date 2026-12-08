#pragma once

#include "port/stage_spring.hpp"

#include <array>
#include <cstdint>
#include <optional>

// Seaside Hill moving ruins (SET 0x105, "S01 MOVE ISEKI") and their trigger (0x108, "S01 COLLI FOR ISEKI").
// Source observations (upstream src/rel/o_s01_ciseki.cpp, s01_move_iseki_*.cpp; stage01D ctor 0x87B18,
// Exec 0x869E4, collision templates .data 0xAEF4, constants .data 0xAD78..0xADA4):
// - Trigger: a box record of half extents (x, y, z) from its "FFFc" parameters. While any collision touches it,
//   Exec sets the communication value 1 on every 0x105, 0x106 and 0x107 record of its group (SET byte 0x2A).
//   The value is stored with the SET record, so it outlives both objects; nothing in game mode clears it.
// - Ruin parameters: kind (s8 at payload 0, clamped 0..2), start height (f32 at 4), acceleration (f32 at 8).
//   The ruin starts at (placement x, start height, placement z). Without a communication value it kills
//   itself; with value 0 it waits. With a nonzero value it rises when its placement is above the start
//   (state 2), else it sinks (state 4).
// - Rising, per frame: y += last frame's speed; for the first 15 frames speed += acceleration, then
//   speed *= 0.94 with a floor of 1.5; speed is cut so y never passes the placement height. On reaching it the
//   ruin settles (state 3 damps the sway, state 5 sets the record's condition bit 0x10000, so a ruin that comes
//   back into range starts at its placement).
// - Sinking (state 4, Exec 0x87538), per frame: y += last frame's speed; speed -= 0.05 (rodata 0x1608), starting
//   from 0; speed is cut so y never passes below the placement height. On reaching it the ruin takes state 5.
// - Kinds 0 and 1 register two box records (form 4, push 0xFF, damage 0x0C) relative to the ruin position:
//   kind 0 (0,100,0) half (26,100,26) and (0,-50,0) half (25,50,25); kind 1 (0,175,0) half (76,25,76) and
//   (0,25,0) half (38,125,38). Kind 2 has no collision.
// Host simplifications, not retail parity: the sway (x and z wobble of 0.25..0.6 units, .data 0xAD80/0xAD8C),
// water effects and models are omitted; a ruin without a
// communication value stays in range but is absent rather than killing itself; boxes are axis aligned (the
// placements in the first water gap are unrotated) and the second record's word4 0x282002 is not modelled;
// the trigger tests member body spheres against its box centred on the placement.
namespace port::stage_ruin {
inline constexpr std::uint16_t kRuinId = 0x105, kTriggerId = 0x108;
inline constexpr unsigned kAccelerateFrames = 15;
inline constexpr float kDecay = 0.94f, kMinSpeed = 1.5f, kSinkAcceleration = 0.05f;
using Point = stage_spring::Point;

struct Parameters { std::int8_t kind = 0; float start_y = 0, acceleration = 0; };
// Throws std::invalid_argument for a non-finite height or acceleration.
Parameters Decode(const std::array<std::uint8_t, 32>& payload);

struct TriggerParameters { float half_x = 0, half_y = 0, half_z = 0; std::int8_t type = 0; };
TriggerParameters DecodeTrigger(const std::array<std::uint8_t, 32>& payload);

struct Box { Point centre{}, half{}; };
enum class Phase : std::uint8_t { Absent, Rising, Settled, Sinking };
struct State {
    Phase phase = Phase::Absent;
    float y = 0, speed = 0, last_speed = 0;
    unsigned frames = 0; // Rising or sinking frames so far.
};

class Ruin final {
public:
    // `settled`: the record's condition bit 0x10000 (the ruin already reached its placement).
    Ruin(Point placement, Parameters parameters, bool settled);
    // One Exec frame; `signalled` is the group's communication value being nonzero. Returns true on the frame
    // the ruin settles (the caller records condition bit 0x10000).
    bool Step(bool signalled) noexcept;
    const State& Snapshot() const noexcept { return state_; }
    const Parameters& Settings() const noexcept { return parameters_; }
    Point Position() const noexcept { return {placement_[0], state_.y, placement_[2]}; }
    // Collision boxes at the current position; none while absent or for kind 2.
    std::array<std::optional<Box>, 2> Boxes() const noexcept;
private:
    Point placement_{};
    Parameters parameters_;
    State state_;
};

class Trigger final {
public:
    Trigger(Point placement, TriggerParameters parameters, std::uint8_t group);
    // True when a body sphere (centre, radius) of any member touches the box.
    bool Touched(const std::array<Point, 3>& centres, float radius) const noexcept;
    std::uint8_t Group() const noexcept { return group_; }
    const Point& Position() const noexcept { return placement_; }
    const TriggerParameters& Settings() const noexcept { return parameters_; }
private:
    Point placement_{};
    TriggerParameters parameters_;
    std::uint8_t group_ = 0;
};
} // namespace port::stage_ruin
