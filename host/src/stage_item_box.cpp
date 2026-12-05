#include "port/stage_item_box.hpp"
#include "port/stage_goal.hpp"

#include <cmath>
#include <stdexcept>

// Item box parameters, sphere and item table: pinned revision-0 stage01D module data and Jovinull/sonicheroes
// src/rel/item_box_*.cpp, MIT, copyright (c) 2026 Jovinull, commit c1a87472d74ce6a82051d9340e4c4f1e32276c53.
namespace port::stage_item_box {
Parameters Decode(const std::array<std::uint8_t, 32>& payload) {
    Parameters p;
    const auto index = static_cast<std::int8_t>(payload[0]);
    p.index = static_cast<std::uint8_t>(index < 0 ? 0 : index >= int(kItemKinds) ? kItemKinds - 1 : index);
    // itemBoxIcons: index 0 is -1 (no item), index i is item i.
    p.item = p.index == 0 ? Item::None : static_cast<Item>(p.index);
    p.solid = payload[1] == 0;
    return p;
}

Box::Box(Point position, Parameters parameters, float body_radius)
    : position_(position), parameters_(parameters), body_radius_(body_radius) {
    for (float v : position) if (!std::isfinite(v)) throw std::invalid_argument("Invalid item box position");
    if (parameters.index >= kItemKinds ||
        parameters.item != (parameters.index == 0 ? Item::None : static_cast<Item>(parameters.index)))
        throw std::invalid_argument("Invalid item box parameters");
    if (!std::isfinite(body_radius) || body_radius < 0 || body_radius > 100)
        throw std::invalid_argument("Invalid item box body radius");
}

std::optional<Open> Box::Step(const std::array<Motion, 3>& motions) {
    for (const auto& motion : motions)
        if (!stage_spring::Valid(motion)) throw std::invalid_argument("Invalid item box contact motion");
    if (open_) return std::nullopt;
    std::optional<double> first;
    Open out;
    out.item = parameters_.item;
    for (unsigned role = 0; role < 3; ++role) {
        const auto t = stage_goal::SphereContact(motions[role], Centre(), body_radius_, double(kRadius) + body_radius_);
        if (!t) continue;
        if (!first || *t < *first) { first = t; out.member = role; }
    }
    if (!first) return std::nullopt;
    open_ = true;
    return out;
}
} // namespace port::stage_item_box
