#pragma once

#include "port/stage_balloon.hpp"
#include "port/stage_spring.hpp"

#include <array>
#include <cstdint>
#include <optional>

// Item box, SET id 0x18 (TObjItembox, "ITEMBOX OBJECT"). Source observations (src/rel/item_box_ctor.cpp,
// item_box_edit.cpp, item_box_player.cpp; stage01D itemBoxCclInfo at .data 0x3D14, itemBoxIcons at 0x3B88):
// - Parameters "cc": the item index in byte 0 (the editor keeps it within 0..12) and a flag in byte 1. A box with
//   flag 0 is marked solid (collision flag 0x40); flag 1 is not.
// - The collision is one record of kind 0x15, form 0: a sphere of radius 8 centred 9 above the placement.
// - ItemboxPlayer: the first player touching the box opens it. Unless the player is invincible, it is stopped
//   (fn_800AB42C) outside formation modes 5 and 6, and the box's item (itemBoxIcons[item]; index 0 gives none)
//   goes to the player's team once, with a burst effect 12.5 above the box. The box then sounds (0x1033) and
//   ends (state 1 -> 2, frame flag 0x10000, SetEnd).
// Host simplifications, not retail parity: contact is the member body sphere swept along its frame motion (not
// the CCL hit list); the earliest contact opens it (lower role on ties); a closed solid box is an engine record
// (port::stage_object_solids), but the opening member is not stopped, and invincibility and formation exceptions are not modelled; only ring items change host
// state, other items are recorded only; the cage search (type 0x24 within 100), effect, sound and graphics are
// not modelled.
namespace port::stage_item_box {
inline constexpr std::uint16_t kObjectId = 0x18;
inline constexpr float kRadius = 8, kCentreHeight = 9; // itemBoxCclInfo dims[0] and centre y
inline constexpr unsigned kItemKinds = stage_balloon::kItemKinds;
using Point = stage_spring::Point;
using Motion = stage_spring::Motion;
using Item = stage_balloon::Item;

struct Parameters { std::uint8_t index = 0; Item item = Item::None; bool solid = true; };
// Explicit SET payload bytes; the item index is clamped to 0..12 as the editor does.
Parameters Decode(const std::array<std::uint8_t, 32>& payload);

struct Open {
    unsigned member = 0; // Earliest contact: the item goes to this member's team.
    Item item = Item::None;
};

class Box final {
public:
    // body_radius: the member sphere's radius, its centre that far above the feet.
    Box(Point position, Parameters parameters, float body_radius);
    // The first frame any member touches it, the box opens; later frames return nothing.
    std::optional<Open> Step(const std::array<Motion, 3>& motions);
    bool IsOpen() const noexcept { return open_; }
    Point Centre() const noexcept { return {position_[0], position_[1] + kCentreHeight, position_[2]}; }
    const Point& Position() const noexcept { return position_; }
    const Parameters& Settings() const noexcept { return parameters_; }
private:
    Point position_{};
    Parameters parameters_;
    float body_radius_ = 0;
    bool open_ = false;
};
} // namespace port::stage_item_box
