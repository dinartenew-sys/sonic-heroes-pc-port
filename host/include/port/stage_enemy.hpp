#pragma once

#include "port/stage_spring.hpp"

#include <array>
#include <cstdint>
#include <optional>

// Seaside Hill enemies: Egg Pawn (TObjEnemyPawn, SET id 0x1510, "PAWN OBJECT", registered by stage01D pawnRegister)
// and searcher (TObjEnemySearcher, SET id 0x1500, "SEARCHER OBJECT"). Source observations:
// - Pawn settings "ccccssffffi": move type (0..6; WANDER, RUN, FALL, WARP, FLYER, IDLE, ...), kind (0..7;
//   MASSPRO:FREE ... MASSPRO2:STAND), weapon (0..6; NO WEAPON, LANCE, SHOTS, M-GUN 90/120/150/180), shield (0..3;
//   NO SHIELD, CONCRETE, SOLID, SPIKE) (pawn_edit.cpp clamps; labels from the stage01D string table).
// - Pawn score (pawn_add_score.cpp): 400 for kinds 2 and 3, else 200; the stronger variant (+0x38C) adds 100.
//   A destroyed pawn removes itself (pawn_md_destroy.cpp, Signal bit 1).
// - Searcher settings "ccccssssffffss": quality, shadow type, move type (WAIT, WALK, WANDER, IDLE) and weapon type
//   (NONE, NEEDLE, SHOT, MGUN, LASER, BOMB, SEARCHLIGHT). Score (searcher_score.cpp): 200 for the searchlight
//   kind (6), else 100.
// Host simplifications, not retail parity: the enemy base (TObjEnemy, CheckDamage2 at 0x800A3F60 and the
// constructors) is assembly only, so hit points, damage, collision records and every behaviour are not
// modelled. A host enemy stands still at its placement with a host-chosen hit sphere (radius kRadius, centred
// kCentreY up); the team leader defeats it during a speed dash or power strike when its body sphere, swept along
// its frame motion, touches that sphere (earliest contact wins, lower role on ties); the placement then ends for
// good. Any other touch is only counted (no damage, ring loss or knock-back). Shields, weapons, movement, the
// pawn variant (taken as 0), effects, sound and graphics are not modelled. The enemy is not solid.
namespace port::stage_enemy {
inline constexpr std::uint16_t kPawnId = 0x1510, kSearcherId = 0x1500;
inline constexpr float kRadius = 8, kCentreY = 8; // host choice, not source data
using Point = stage_spring::Point;
using Motion = stage_spring::Motion;

enum class Kind : std::uint8_t { Pawn, Searcher };
struct Parameters {
    Kind kind = Kind::Pawn;
    std::uint8_t move = 0, type = 0, weapon = 0, shield = 0; // type: pawn kind or searcher quality
};
// Explicit SET payload bytes 0..3, clamped as the editors do (searcher limits: the label counts 2, 3, 4, 7).
Parameters DecodePawn(const std::array<std::uint8_t, 32>& payload) noexcept;
Parameters DecodeSearcher(const std::array<std::uint8_t, 32>& payload) noexcept;
unsigned Score(const Parameters& parameters) noexcept;

struct Contact {
    std::optional<unsigned> defeated_by; // member whose attack defeated the enemy this frame
    std::array<bool, 3> touched{};       // members touching it without defeating it
};

class Enemy final {
public:
    Enemy(Point position, Parameters parameters, float body_radius);
    // One frame of member motions; `attacking` marks members whose attack may defeat the enemy.
    Contact Step(const std::array<Motion, 3>& motions, const std::array<bool, 3>& attacking);
    bool Defeated() const noexcept { return defeated_; }
    const Point& Position() const noexcept { return position_; }
    Point Centre() const noexcept { return {position_[0], position_[1] + kCentreY, position_[2]}; }
    const Parameters& Settings() const noexcept { return parameters_; }
private:
    Point position_{};
    Parameters parameters_;
    float body_radius_ = 0;
    bool defeated_ = false;
};
} // namespace port::stage_enemy
