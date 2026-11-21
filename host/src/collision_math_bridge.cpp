#include "port/collision_math.hpp"

#include <cmath>
#include <cstddef>
#include <limits>

#ifndef PORT_COLLISION_SOURCE
#error Define PORT_COLLISION_SOURCE as the pinned upstream src/game/calc_colli.cpp path
#endif

// Compile the complete unchanged pinned translation unit in its own namespace.
// Its only __declspec uses are four CodeWarrior section decorations, verified
// by the source pin; suppress them only for this include. No Windows/CRT header
// is processed while the compatibility macro is active.
#pragma push_macro("__declspec")
#pragma push_macro("__fabs")
#pragma push_macro("fn_801991B4")
#pragma push_macro("NULL")
#pragma push_macro("TRUE")
#pragma push_macro("FALSE")
#pragma push_macro("TYPES_H")
#pragma push_macro("Subtract")
#pragma push_macro("Cross")
#pragma push_macro("Scale")
#pragma push_macro("Add")
#pragma push_macro("Dot")
#undef __declspec
#undef __fabs
#undef fn_801991B4
#undef NULL
#undef TRUE
#undef FALSE
#undef TYPES_H
#define __declspec(section_decoration)
#define __fabs port_collision_math_host_fabs
#define fn_801991B4 port_collision_math_host_vector_length
#pragma warning(push)
// MSVC cannot prove clDetectS2T's coliVec initialization. That sphere routine
// is unexposed and unexecuted here; preserve its source and scope the warning
// accommodation to the original include, keeping /W4 /WX on host code.
#pragma warning(disable: 4701)
namespace port::collision_math::original {
#include PORT_COLLISION_SOURCE
#pragma warning(pop)

// Genuine host math contracts for the full translation unit's two externals.
// The exposed segment helpers never call either adapter. The length adapter
// does not reproduce the original RenderWare table square root.
extern "C" f64 port_collision_math_host_fabs(f64 value) {
    return std::fabs(value);
}
extern "C" f32 port_collision_math_host_vector_length(RwV3d* value) {
    const double x = value->x, y = value->y, z = value->z;
    return static_cast<float>(std::sqrt(x * x + y * y + z * z));
}
} // namespace port::collision_math::original
#pragma pop_macro("Dot")
#pragma pop_macro("Add")
#pragma pop_macro("Scale")
#pragma pop_macro("Cross")
#pragma pop_macro("Subtract")
#pragma pop_macro("TYPES_H")
#pragma pop_macro("FALSE")
#pragma pop_macro("TRUE")
#pragma pop_macro("NULL")
#pragma pop_macro("fn_801991B4")
#pragma pop_macro("__fabs")
#pragma pop_macro("__declspec")

namespace port::collision_math {
namespace {
static_assert(sizeof(original::RwV3d) == 12 && alignof(original::RwV3d) == 4);
static_assert(offsetof(original::RwV3d, x) == 0 && offsetof(original::RwV3d, y) == 4 &&
              offsetof(original::RwV3d, z) == 8);
static_assert(sizeof(original::f32) == 4 && sizeof(original::f64) == 8 &&
              sizeof(original::u32) == 4 && sizeof(original::s32) == 4);
static_assert(std::numeric_limits<float>::is_iec559 && std::numeric_limits<float>::digits == 24);

bool Valid(const Vector& vector) noexcept {
    for (const float component : vector)
        if (!std::isfinite(component) || std::fabs(component) > kMaximumComponentMagnitude) return false;
    return true;
}
original::RwV3d Native(const Vector& vector) noexcept {
    return {vector[0], vector[1], vector[2]};
}
QueryResult Query(const Vector& start, const Vector& delta, const Triangle& triangle, bool vertical) {
    QueryResult result;
    if (!Valid(start) || !Valid(delta) || !Valid(triangle[0]) || !Valid(triangle[1]) || !Valid(triangle[2])) {
        result.error = "Segment/triangle input must be finite and within the host component magnitude bound";
        return result;
    }
    const auto nativeStart = Native(start), nativeDelta = Native(delta);
    original::RwV3d scratch[3] = {Native(triangle[0]), Native(triangle[1]), Native(triangle[2])};
    auto answer = nativeStart;
    original::u32 bits = 0x80;
    const auto hit = vertical ? original::clDetectLSY2T(&nativeStart, &nativeDelta, scratch, &answer, &bits) :
                                original::clDetectLS2T(&nativeStart, &nativeDelta, scratch, &answer, &bits);
    result.valid_input = true;
    result.hit = hit != 0;
    result.contact = {answer.x, answer.y, answer.z};
    result.source_bits = bits;
    return result;
}
} // namespace

QueryResult SegmentTriangle(const Vector& start, const Vector& delta, const Triangle& triangle) {
    return Query(start, delta, triangle, false);
}
QueryResult VerticalSegmentTriangle(const Vector& start, float y_delta, const Triangle& triangle) {
    return Query(start, Vector{0, y_delta, 0}, triangle, true);
}
} // namespace port::collision_math
