#pragma once

#include "port/stage_spring.hpp"

#include <array>
#include <cstdint>
#include <optional>

// Item balloon, SET id 0x19 (TObjItembaloon, "ITEMBALOON OBJECT"). Source observations (src/rel/itembaloon_*.cpp,
// itempanel_effect_all.cpp; stage01D itembaloonCclInfo, itemBoxIcons, the ItempanelInstance constructor's item
// switch, still assembly):
// - Parameters "cf": the item in byte 0 and a size offset (f32 at 4); size = 1 + offset. The collision is one
//   sphere of radius 12 * size centred on the placement.
// - itembaloonPlayer: every member touching the balloon is bounced straight up at speed 2 (fn_800E0CC8 with
//   angle (0, 0x4000 - yaw, 0) turns (0, 2, 0) about Y only), unless invincible or in some formation states.
//   The first hit gives its item to the team (itemBoxIcons[item]; index 0 gives none); the balloon then ends.
// - Item kinds (ItempanelInstance): 0 one ring, 1 five, 2 ten, 3 twenty, 4 barrier, 5 addChallenge (presumably
//   the extra life), 6 speed up (900 frames), 7 team blast gauge, 8 invincibility (1260 frames), 9-11 level
//   up for the speed, power and fly member, 12 an unnamed team flag (bit 8).
// Host simplifications, not retail parity: contact is the member body sphere swept along its frame motion (not
// the CCL hit list); the earliest contact takes the item (lower role on ties); every touching member bounces
// (invincibility and formation exceptions are not modelled; no control lock); only ring items change host
// state, other items are recorded only; the burst effect, shaking and sound are not modelled.
namespace port::stage_balloon {
inline constexpr std::uint16_t kObjectId = 0x19;
inline constexpr float kBaseRadius = 12, kSizeBias = 1, kBounceSpeed = 2; // ccl dims[0]; rodata 0x970, 0x98C
inline constexpr float kMaxSize = 20;
inline constexpr unsigned kItemKinds = 13;
using Point = stage_spring::Point;
using Motion = stage_spring::Motion;

// Item kinds after itemBoxIcons; -1 is no item.
enum class Item : std::int8_t {
    None = -1, Ring1, Ring5, Ring10, Ring20, Barrier, Challenge, SpeedUp, TeamBlast, Invincible,
    LevelSpeed, LevelPower, LevelFly, TeamFlag8,
};
// Rings an item adds to the team count (0 for items without a ring amount).
unsigned RingAmount(Item item) noexcept;

struct Parameters { std::uint8_t index = 0; Item item = Item::None; float size = kSizeBias; };
// Explicit big-endian SET payload; balloon item indexes above 12 and invalid sizes are rejected.
Parameters Decode(const std::array<std::uint8_t, 32>& payload);

struct Burst {
    unsigned member = 0;                 // Earliest contact: the item goes to this member's team.
    std::array<bool, 3> bounced{};       // Every member touching on the burst frame.
    Item item = Item::None;
};

class Balloon final {
public:
    // body_radius: the member sphere's radius, its centre that far above the feet.
    Balloon(Point position, Parameters parameters, float body_radius);
    // The first frame any member touches it, the balloon bursts; later frames return nothing.
    std::optional<Burst> Step(const std::array<Motion, 3>& motions);
    bool IsBurst() const noexcept { return burst_; }
    float Radius() const noexcept { return kBaseRadius * parameters_.size; }
    const Point& Position() const noexcept { return position_; }
    const Parameters& Settings() const noexcept { return parameters_; }
    static stage_spring::Launch Bounce() noexcept { return {{0, kBounceSpeed, 0}, 0}; }
private:
    Point position_{};
    Parameters parameters_;
    float body_radius_ = 0;
    bool burst_ = false;
};
} // namespace port::stage_balloon
