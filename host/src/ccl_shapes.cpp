#include "port/ccl_shapes.hpp"

namespace port::ccl_shapes {
namespace {
bool Overlap(const RecordView& first, const RecordView& second) noexcept {
    // Keep the operation order and single-precision rounding of the verified
    // PPC predicate. Volatile temporaries prevent wider intermediate values
    // on 32-bit x86 builds from changing strict tangency decisions.
    volatile float dx = first.center[0] - second.center[0];
    volatile float dy = first.center[1] - second.center[1];
    volatile float dz = first.center[2] - second.center[2];
    volatile float dx2 = dx * dx;
    volatile float dy2 = dy * dy;
    volatile float dz2 = dz * dz;
    volatile float xy = dx2 + dy2;
    volatile float distance2 = dz2 + xy;
    volatile float radius = first.dimensions[0] + second.dimensions[0];
    volatile float radius2 = radius * radius;
    return distance2 < radius2;
}
}

bool Form9Form9Overlap(const RecordView& first, const RecordView& second) noexcept {
    return Overlap(first, second);
}

bool Form9Form0Overlap(const RecordView& first, const RecordView& second) noexcept {
    return Overlap(first, second);
}

} // namespace port::ccl_shapes
