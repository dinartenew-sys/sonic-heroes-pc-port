#include "port/collision_query.hpp"

#include <cmath>

namespace port::collision_query {
namespace {
using collision_math::Vector;

bool Bounded(const Vector& vector) noexcept {
    for (const float value : vector)
        if (!std::isfinite(value) || std::fabs(value) > collision_math::kMaximumComponentMagnitude) return false;
    return true;
}

QueryResult Failure(const char* error) {
    QueryResult result;
    result.error = error;
    return result;
}

const char* Validate(const collision::Resource& resource, const Vector& start, const Vector& delta, Limits limits) {
    if (limits.max_polygons > 65535)
        return "Collision query polygon budget exceeds the serialized range.";
    if (resource.positions.size() > 65535 || resource.polygons.size() > limits.max_polygons)
        return "Collision query geometry exceeds its position range or polygon budget.";
    if (resource.header.position_count != resource.positions.size() || resource.header.polygon_count != resource.polygons.size())
        return "Collision query geometry counts disagree with its decoded header.";
    if (!Bounded(start) || !Bounded(delta))
        return "Collision query start and displacement must be finite and within the host math bound.";
    for (const auto& position : resource.positions)
        if (!Bounded(position)) return "Collision query position must be finite and within the host math bound.";
    for (const auto& polygon : resource.polygons) {
        for (const auto index : polygon.indices)
            if (index >= resource.positions.size()) return "Collision query polygon position index is invalid.";
        for (const auto neighbor : polygon.neighbors)
            if (neighbor != 0xffffu && neighbor >= resource.polygons.size()) return "Collision query polygon neighbor index is invalid.";
        for (const auto component : polygon.normal)
            if (!std::isfinite(component)) return "Collision query stored polygon normal is non-finite.";
    }
    return nullptr;
}

// Recover the parameter from the largest-magnitude displacement axis.
// The original helper already restricts its internal float t to [0,1]. Its
// rounded float contact can lie just beyond the exact double-precision endpoint.
// Accept that case only when contact equals the rounded float endpoint itself:
// monotonic float multiply/add cannot produce a farther contact for t in [0,1].
// This uses no geometric epsilon and never alters the original contact.
bool Fraction(float start, float delta, float contact, double& fraction) noexcept {
    fraction = (static_cast<double>(contact) - static_cast<double>(start)) / static_cast<double>(delta);
    if (!std::isfinite(fraction) || fraction < 0) return false;
    if (fraction > 1) {
        const float endpoint = start + delta;
        if (contact != endpoint) return false;
        fraction = 1;
    }
    return true;
}
} // namespace

QueryResult Segment(const collision::Resource& resource, const Vector& start, const Vector& delta, Limits limits) {
    if (const auto* error = Validate(resource, start, delta, limits)) return Failure(error);
    QueryResult result;
    result.ok = true;
    result.contact = start;
    std::size_t axis = 0;
    for (std::size_t candidate = 1; candidate < delta.size(); ++candidate)
        if (std::fabs(delta[candidate]) > std::fabs(delta[axis])) axis = candidate;
    for (std::size_t index = 0; index < resource.polygons.size(); ++index) {
        const auto& polygon = resource.polygons[index];
        const collision_math::Triangle triangle{{resource.positions[polygon.indices[0]],
                                                resource.positions[polygon.indices[1]],
                                                resource.positions[polygon.indices[2]]}};
        const auto primitive = collision_math::SegmentTriangle(start, delta, triangle);
        if (!primitive.valid_input || !primitive.error.empty())
            return Failure("Collision query primitive unexpectedly rejected validated geometry.");
        ++result.tested_polygons;
        if (primitive.source_bits != (primitive.hit ? 1u : 0x80u))
            return Failure("Collision query primitive returned unexpected source bits.");
        if (!primitive.hit) {
            if (!result.hit) result.source_bits = primitive.source_bits;
            continue;
        }
        for (const auto component : primitive.contact)
            if (!std::isfinite(component)) return Failure("Collision query primitive returned a non-finite contact.");
        double fraction = 0;
        if (delta[axis] == 0 || !Fraction(start[axis], delta[axis], primitive.contact[axis], fraction))
            return Failure("Collision query primitive contact has no valid segment fraction.");
        if (!result.hit || fraction < result.fraction) {
            result.hit = true;
            result.source_bits = primitive.source_bits;
            result.polygon_index = index;
            result.polygon = polygon;
            result.contact = primitive.contact;
            result.fraction = fraction;
        }
    }
    return result;
}

} // namespace port::collision_query
