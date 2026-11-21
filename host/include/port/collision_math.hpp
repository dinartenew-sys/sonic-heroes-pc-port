#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace port::collision_math {

using Vector = std::array<float, 3>;
using Triangle = std::array<Vector, 3>;

// A host validation bound, not a recovered game limit. Keeps the original
// three-factor intersection intermediates within finite float range.
inline constexpr float kMaximumComponentMagnitude = 1.0e10f;

struct QueryResult {
    bool valid_input = false;
    bool hit = false;
    Vector contact{};
    // Original helper writes 1 for a hit and 0x80 for a miss. Zero means the
    // checked host boundary rejected input without invoking the helper.
    std::uint32_t source_bits = 0;
    std::string error;
};

// Executes unchanged reconstructed clDetectLS2T using local native scratch.
// delta is a complete segment displacement, not an endpoint or unit direction.
// The test is one-sided with inclusive triangle/segment boundaries. On a valid
// miss contact remains start; check hit before treating contact as a result.
QueryResult SegmentTriangle(const Vector& start, const Vector& delta, const Triangle& triangle);

// Executes unchanged clDetectLSY2T. The scalar supplies the Y displacement;
// X/Z are exactly zero, matching the original helper's restricted contract.
QueryResult VerticalSegmentTriangle(const Vector& start, float y_delta, const Triangle& triangle);

} // namespace port::collision_math
