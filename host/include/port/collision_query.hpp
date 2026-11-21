#pragma once

#include "port/collision.hpp"
#include "port/collision_math.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace port::collision_query {

struct Limits {
    std::size_t max_polygons = 65535;
};

struct QueryResult {
    bool ok = false;
    bool hit = false;
    // Original primitive's bits for the selected hit, or the last valid miss.
    // Zero means no source bits are retained (empty geometry or any failure).
    std::uint32_t source_bits = 0;
    // On success every stored polygon was tested, including degenerate ones.
    // Failure resets this counter; it is not an execution count on error.
    std::size_t tested_polygons = 0;
    // Only meaningful on a hit. polygon is an unchanged copy of the stored
    // record, including indices, normal, attribute, group and reserved bytes.
    std::size_t polygon_index = 0;
    collision::Polygon polygon{};
    collision_math::Vector contact{};
    double fraction = 0;
    std::string error;
};

// Host-selected exhaustive polygon-table policy, not original tree traversal.
// delta is the full segment displacement, not the endpoint. All stored
// polygons participate regardless of node references or raw surface metadata.
// The original one-sided SegmentTriangle primitive runs on local scratch.
// Nearest contact-derived fraction wins; exact ties choose the lowest index.
// Every geometry record is validated before the first primitive call; a failure
// returns no partial hit. Empty geometry and zero displacement are valid misses.
QueryResult Segment(const collision::Resource& resource,
                    const collision_math::Vector& start,
                    const collision_math::Vector& delta,
                    Limits limits = {});

} // namespace port::collision_query
