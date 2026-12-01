#include "port/ccl_shapes.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>

namespace {
using port::ccl_shapes::RecordView;
unsigned checks = 0;
void Check(bool value, const char* message) {
    ++checks;
    if (!value) throw std::runtime_error(message);
}

bool Both(const RecordView& a, const RecordView& b) {
    return port::ccl_shapes::Form9Form9Overlap(a, b) &&
           port::ccl_shapes::Form9Form0Overlap(a, b);
}
bool Neither(const RecordView& a, const RecordView& b) {
    return !port::ccl_shapes::Form9Form9Overlap(a, b) &&
           !port::ccl_shapes::Form9Form0Overlap(a, b);
}

void PredicatePairs() {
    const RecordView origin{{0, 0, 0}, {1, 100, -200}};
    const RecordView coincident{{0, 0, 0}, {3, -400, 500}};
    Check(Both(origin, coincident), "Coincident centers overlap");

    for (unsigned axis = 0; axis < 3; ++axis) {
        auto tangent = coincident;
        tangent.center[axis] = 4;
        Check(Neither(origin, tangent), "Exact tangency is excluded");
        tangent.center[axis] = std::nextafter(4.0f, 0.0f);
        Check(Both(origin, tangent), "A representable point inside tangency overlaps");
        tangent.center[axis] = std::nextafter(4.0f, 5.0f);
        Check(Neither(origin, tangent), "A representable point outside tangency misses");
    }

    const RecordView diagonal{{1.5f, 2.0f, 0.0f}, {2, 0, 0}};
    const RecordView diagonalTarget{{0, 0, 0}, {1, 2000, 3000}};
    Check(Both(diagonal, diagonalTarget), "Three-dimensional distance uses all center axes");

    auto altered = diagonalTarget;
    altered.dimensions[1] = -1.0e20f;
    altered.dimensions[2] = 1.0e20f;
    Check(Both(diagonal, altered), "Dimensions one and two do not affect the predicate");

    const RecordView distant{{100000, -100000, 100000}, {5, 0, 0}};
    const RecordView distantNear{{100006, -100000, 100000}, {1, 0, 0}};
    Check(Neither(distant, distantNear), "Large-coordinate tangency remains strict");
}
}

int main() {
    try {
        PredicatePairs();
        std::cout << "Original CCL form-9 overlap predicates: " << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
