#pragma once

#include "port/ccl_shapes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

namespace port::stage_ccl {
// Host-authored world of form-0/1/2/3/4/6/7/8/9/10/11 records, upright and
// unrotated, at fixed world positions. This connects the synthetic-expectation
// pair responses of port::ccl_shapes to a Team body; it is not a recovered SET or
// object factory and not retail parity. Not implemented: 9/5, 9/12, 9/13,
// rotated or tilted partners, rotating platforms, crush policy, material mapping.
struct Record {
    int form = 2;               // partner form (0,1,2,3,4,6,7,8,9,10,11)
    ccl_shapes::Vec3 position{};
    ccl_shapes::Dims dims{};
    ccl_shapes::PushSide side{}; // partner owner kind, push/damage bytes, word4
};
struct Result {
    bool reacted = false, moved = false, unmodelled = false;
    ccl_shapes::Vec3 position{};  // corrected form-9 centre
    std::uint16_t flags = 0;      // OR of the form-9 owner flag halfwords
};
class World final {
public:
    static constexpr std::size_t capacity = 32;
    // Returns false when full or the record has a non-finite value or unsupported form.
    bool Add(const Record& record) noexcept;
    std::size_t Size() const noexcept { return count_; }
    // Form-9 body: centre `center`, previous centre `previous`, radius `radius`.
    // Records are applied in insertion order against the running position.
    Result Resolve(ccl_shapes::Vec3 center, ccl_shapes::Vec3 previous, float radius,
                   const ccl_shapes::PushSide& body) const noexcept;
private:
    std::array<Record, capacity> records_{};
    std::size_t count_ = 0;
};
} // namespace port::stage_ccl
