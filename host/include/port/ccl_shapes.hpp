#pragma once

#include <array>

namespace port::ccl_shapes {

struct RecordView {
    std::array<float, 3> center{};
    std::array<float, 3> dimensions{};
};

// Reproduces only the verified narrow-phase predicates for original form 9/9
// and form 9/0 record pairs. Both read dimension[0] as a radial extent, compare
// the three-dimensional center distance strictly against the summed extents, and
// ignore dimensions[1] and [2]. This does not dispatch forms or resolve hits.
bool Form9Form9Overlap(const RecordView& first, const RecordView& second) noexcept;
bool Form9Form0Overlap(const RecordView& first, const RecordView& second) noexcept;

} // namespace port::ccl_shapes
