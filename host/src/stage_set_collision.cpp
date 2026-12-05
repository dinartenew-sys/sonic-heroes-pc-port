#include "port/stage_set_collision.hpp"

#include <cmath>
#include <cstring>
#include <stdexcept>

// Collision volume templates and constructor choice: pinned revision-0 stage01D module code and data and
// Jovinull/sonicheroes src/rel/set_collision_object.cpp, MIT, copyright (c) 2026 Jovinull, commit
// c1a87472d74ce6a82051d9340e4c4f1e32276c53.
namespace port::set_collision {
const char* ShapeName(Shape shape) noexcept {
    switch (shape) {
    case Shape::Sphere: return "SPHERE";
    case Shape::Cylinder: return "CYLINDER";
    case Shape::Rectangle: return "RECTANGLE";
    case Shape::CylinderXz: return "CYLINDER XZ";
    }
    return "?";
}

Parameters Decode(const std::array<std::uint8_t, 32>& payload) {
    const auto word = [&](unsigned at) {
        return (std::uint32_t(payload[at]) << 24) | (std::uint32_t(payload[at + 1]) << 16) |
               (std::uint32_t(payload[at + 2]) << 8) | payload[at + 3];
    };
    const auto real = [&](unsigned at) { const auto bits = word(at); float f; std::memcpy(&f, &bits, 4); return f; };
    const auto shape = word(0);
    if (shape >= kShapeCount) throw std::invalid_argument("Collision volume shape outside 0..3");
    Parameters p;
    p.shape = static_cast<Shape>(shape);
    p.size_x = real(4); p.size_y = real(8); p.size_z = real(12);
    for (float v : {p.size_x, p.size_y, p.size_z})
        if (!std::isfinite(v) || v < 0 || v > 1000) throw std::invalid_argument("Collision volume size outside 0..1000");
    return p;
}
} // namespace port::set_collision

namespace port::stage_set_collision {
namespace {
constexpr std::array<Template, 6> kTemplates{{
    {0, 0, 0}, {1, 1, 0}, {2, 4, 0}, {3, 3, 0x08000000u}, {4, 3, 0}, {5, 7, 0},
}};
} // namespace

Template Pick(set_collision::Shape shape, const Angles& angles) noexcept {
    auto index = static_cast<unsigned>(shape);
    const bool turned = angles[0] != 0 || angles[1] != 0 || angles[2] != 0;
    if (shape != set_collision::Shape::Sphere && shape != set_collision::Shape::CylinderXz && turned) index += 3;
    return kTemplates[index];
}

Volume::Volume(Point position, Angles angles, Parameters parameters)
    : position_(position), angles_(angles), parameters_(parameters) {
    for (float v : position) if (!std::isfinite(v)) throw std::invalid_argument("Invalid collision volume position");
    if (static_cast<unsigned>(parameters.shape) >= set_collision::kShapeCount)
        throw std::invalid_argument("Invalid collision volume shape");
    for (float v : {parameters.size_x, parameters.size_y, parameters.size_z})
        if (!std::isfinite(v) || v < 0 || v > 1000) throw std::invalid_argument("Invalid collision volume size");
    template_ = Pick(parameters.shape, angles);
    if ((angles[0] & 0xffff) != 0 || (angles[2] & 0xffff) != 0) return; // Pitch or roll: not modelled.
    stage_ccl::Record r;
    r.form = template_.form;
    r.position = {position[0], position[1], position[2]};
    r.dims = {parameters.size_x, parameters.size_y, parameters.size_z};
    r.side = {kOwnerKind, kPushByte, kDamageByte, template_.word4};
    r.yaw = static_cast<std::uint16_t>(angles[1] & 0xffff);
    record_ = r;
}
} // namespace port::stage_set_collision
