#include "port/stage_balloon.hpp"
#include "port/stage_goal.hpp"

#include <cmath>
#include <cstring>
#include <stdexcept>

// Item balloon parameters, sphere and item table: pinned revision-0 stage01D module data and Jovinull/sonicheroes
// src/rel/itembaloon_*.cpp, MIT, copyright (c) 2026 Jovinull, commit c1a87472d74ce6a82051d9340e4c4f1e32276c53.
namespace port::stage_balloon {
unsigned RingAmount(Item item) noexcept {
    switch (item) {
    case Item::Ring1: return 1;
    case Item::Ring5: return 5;
    case Item::Ring10: return 10;
    case Item::Ring20: return 20;
    default: return 0;
    }
}

Parameters Decode(const std::array<std::uint8_t, 32>& payload) {
    Parameters p;
    p.index = payload[0];
    if (p.index >= kItemKinds) throw std::invalid_argument("Item balloon item out of range");
    // itemBoxIcons: index 0 is -1 (no item), index i is item i.
    p.item = p.index == 0 ? Item::None : static_cast<Item>(p.index);
    const std::uint32_t bits = (std::uint32_t(payload[4]) << 24) | (std::uint32_t(payload[5]) << 16) |
                               (std::uint32_t(payload[6]) << 8) | payload[7];
    float offset;
    std::memcpy(&offset, &bits, sizeof(offset));
    p.size = kSizeBias + offset;
    if (!std::isfinite(p.size) || p.size <= 0 || p.size > kMaxSize)
        throw std::invalid_argument("Item balloon size outside the host limit");
    return p;
}

Balloon::Balloon(Point position, Parameters parameters, float body_radius)
    : position_(position), parameters_(parameters), body_radius_(body_radius) {
    for (float v : position) if (!std::isfinite(v)) throw std::invalid_argument("Invalid item balloon position");
    if (!std::isfinite(parameters.size) || parameters.size <= 0 || parameters.size > kMaxSize ||
        static_cast<int>(parameters.item) < -1 || static_cast<int>(parameters.item) >= int(kItemKinds))
        throw std::invalid_argument("Invalid item balloon parameters");
    if (!std::isfinite(body_radius) || body_radius < 0 || body_radius > 100)
        throw std::invalid_argument("Invalid item balloon body radius");
}

std::optional<Burst> Balloon::Step(const std::array<Motion, 3>& motions) {
    for (const auto& motion : motions)
        if (!stage_spring::Valid(motion)) throw std::invalid_argument("Invalid item balloon contact motion");
    if (burst_) return std::nullopt;
    std::optional<double> first;
    Burst out;
    out.item = parameters_.item;
    for (unsigned role = 0; role < 3; ++role) {
        const auto t = stage_goal::SphereContact(motions[role], position_, body_radius_, double(Radius()) + body_radius_);
        if (!t) continue;
        out.bounced[role] = true;
        if (!first || *t < *first) { first = t; out.member = role; }
    }
    if (!first) return std::nullopt;
    burst_ = true;
    return out;
}
} // namespace port::stage_balloon
