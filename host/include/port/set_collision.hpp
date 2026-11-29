#pragma once

#include "port/set_layout.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace port::set_collision {
// TObjSetCollision's editor shape selector. The pinned source's clamp bounds
// the serialized value to 0..3; the string table next to the four label arrays
// lists SPHERE, CYLINDER, RECTANGLE and CYLINDER XZ in that order. That order
// is corroborating evidence, not a recovered array: the label pointers are
// resolved by REL relocations at load time.
enum class Shape : std::uint8_t { Sphere = 0, Cylinder = 1, Rectangle = 2, CylinderXz = 3 };
const char* ShapeName(Shape shape) noexcept;
inline constexpr std::size_t kShapeCount = 4;

struct Parameters {
    Shape shape = Shape::Sphere;
    float size_x = 0, size_y = 0, size_z = 0;
};

// Explicit big-endian SET settings payload, never a host pointer or packed C++
// object. The four leading words are shape, SizeX, SizeY and SizeZ. The source
// guard bounds the shape to 0..3 and each size to 0..1000; runtime imports
// reject corrupt settings instead of silently editing serialized bytes.
Parameters Decode(const std::array<std::uint8_t, 32>& payload);

struct Placement {
    std::size_t slot = 0;
    std::array<float, 3> position{};
    std::array<std::int32_t, 3> rotation{}; // Original integer angles, not degrees.
    Parameters parameters{};
};

// Read-only inventory of ID-80 records in one decoded layout. This does not
// instantiate an object, execute collision or interpret the shape sizes as a
// collision response; those meanings need the unrecovered constructor.
struct Inventory {
    std::size_t placements = 0, missing_settings = 0, invalid_settings = 0;
    std::array<std::size_t, kShapeCount> shapes{};
    std::vector<Placement> volumes;
};
Inventory Inspect(const set_layout::Layout& layout);
} // namespace port::set_collision
