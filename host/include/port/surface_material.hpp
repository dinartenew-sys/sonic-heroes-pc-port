#pragma once

#include <cstdint>

namespace port::surface_material {
// The reference stores no material enum: POLYDATA +0x18 is an opaque bit
// field and each query applies its own mask. Every predicate below was run as
// the real DOL callback in the Gekko interpreter on synthetic words
// (scripts/probe_material_mapping.py, tests/data/material_mapping_expectations.txt).
// Bit NAMES are static reading of the callers, not interpreter output.
// No friction/slip, slope-slide or ice consumer has been found for any bit.
inline constexpr std::uint32_t kWater = 0x2u;          // fn_80056C50 query; water octree hit forces 0x2
inline constexpr std::uint32_t kBarrier = 0x8000u;     // rejected by body and support callbacks
inline constexpr std::uint32_t kSphereReject2 = 0x80u; // fn_801354A4 rejects 0x8080 (meaning unnamed)
inline constexpr std::uint32_t kDeath = 0x10000u;      // fn_80056C38 query on the death octree
inline constexpr std::uint32_t kTriangleJump = 0x80000u; // required by fn_8007DC44

constexpr bool IsDeath(std::uint32_t a) noexcept { return (a & kDeath) != 0; }
constexpr bool IsWater(std::uint32_t a) noexcept { return (a & kWater) != 0; }
// fn_80089490 and fn_8008FDF4: same mask.
constexpr bool AcceptSupport(std::uint32_t a) noexcept { return (a & (kBarrier | kWater)) == 0; }
constexpr bool AcceptNotWater(std::uint32_t a) noexcept { return (a & kWater) == 0; }  // fn_8008FE08
constexpr bool AcceptSphere(std::uint32_t a) noexcept { return (a & (kBarrier | kSphereReject2)) == 0; } // fn_801354A4
constexpr bool AcceptTriangleJump(std::uint32_t a) noexcept {   // fn_8007DC44
    return (a & (kBarrier | 0x4000u | kWater)) == 0 && (a & kTriangleJump) != 0;
}
constexpr bool AcceptBody(std::uint32_t a) noexcept { return (a & kBarrier) == 0; }      // fn_800EBAF4

struct Material {
    bool water = false, death = false, barrier = false, triangle_jump = false;
};
constexpr Material Classify(std::uint32_t a) noexcept {
    return {IsWater(a), IsDeath(a), (a & kBarrier) != 0, (a & kTriangleJump) != 0};
}
} // namespace port::surface_material
