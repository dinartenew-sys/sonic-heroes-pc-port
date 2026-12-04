#include "port/stage_ground.hpp"
#include "port/collision_math.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace port::stage_ground {
namespace {
bool Bounded(float value) {
    return std::isfinite(value) && std::fabs(value) <= collision_math::kMaximumComponentMagnitude;
}

bool Walkable(const collision_math::Vector& a, const collision_math::Vector& b,
              const collision_math::Vector& c) {
    double u[3], v[3];
    for (std::size_t i = 0; i < 3; ++i) {
        u[i] = static_cast<double>(b[i]) - a[i];
        v[i] = static_cast<double>(c[i]) - a[i];
    }
    const double nx = u[1] * v[2] - u[2] * v[1];
    const double ny = u[2] * v[0] - u[0] * v[2];
    const double nz = u[0] * v[1] - u[1] * v[0];
    // Authored maximum incline of 60 degrees, using the geometric winding.
    return ny > 0 && 3 * ny * ny >= nx * nx + nz * nz;
}
} // namespace

bool Ground::Bounds::Overlaps(const Bounds& b) const noexcept {
    return x0 <= b.x1 && x1 >= b.x0 && z0 <= b.z1 && z1 >= b.z0;
}
void Ground::Bounds::Include(const Bounds& b) noexcept {
    x0 = (std::min)(x0, b.x0); z0 = (std::min)(z0, b.z0);
    x1 = (std::max)(x1, b.x1); z1 = (std::max)(z1, b.z1);
}

Ground::Ground(collision::Resource resource) : resource_(std::move(resource)) {
    if (resource_.polygons.size() != resource_.header.polygon_count ||
        resource_.positions.size() != resource_.header.position_count)
        throw std::invalid_argument("Stage ground counts disagree with the collision geometry.");
    // A caller may supply geometry directly without the file reader's cached
    // bounds. Void recovery must use the same geometry as the support probe.
    if (!resource_.positions.empty()) {
        resource_.bounds_min = resource_.bounds_max = resource_.positions.front();
    }
    for (const auto& position : resource_.positions) {
        for (std::size_t axis = 0; axis < position.size(); ++axis) {
            const float value = position[axis];
            if (!Bounded(value)) throw std::invalid_argument("Stage ground coordinate exceeds the math bound.");
            resource_.bounds_min[axis] = (std::min)(resource_.bounds_min[axis], value);
            resource_.bounds_max[axis] = (std::max)(resource_.bounds_max[axis], value);
        }
    }
    faces_.reserve(resource_.polygons.size());
    for (const auto& polygon : resource_.polygons) {
        for (const auto index : polygon.indices)
            if (index >= resource_.positions.size()) throw std::invalid_argument("Invalid stage ground vertex index.");
        for (const auto neighbor : polygon.neighbors)
            if (neighbor != 0xffff && neighbor >= resource_.polygons.size())
                throw std::invalid_argument("Invalid stage ground neighbor index.");
        for (const auto component : polygon.normal)
            if (!std::isfinite(component)) throw std::invalid_argument("Stage ground normal is not finite.");
        const auto& a = resource_.positions[polygon.indices[0]];
        const auto& b = resource_.positions[polygon.indices[1]];
        const auto& c = resource_.positions[polygon.indices[2]];
        const Bounds bounds{(std::min)({a[0],b[0],c[0]}), (std::min)({a[2],b[2],c[2]}),
                            (std::max)({a[0],b[0],c[0]}), (std::max)({a[2],b[2],c[2]})};
        faces_.push_back({bounds, static_cast<std::uint32_t>(faces_.size()), Walkable(a,b,c)});
    }
    if (!faces_.empty()) Build(0, faces_.size());
}

void Ground::Build(std::size_t first, std::size_t count) {
    Bounds bounds = faces_[first].bounds;
    for (std::size_t i = 1; i < count; ++i) bounds.Include(faces_[first+i].bounds);
    const auto node = nodes_.size();
    nodes_.push_back({bounds, node + 1, first, count});
    if (count <= 8) return;
    const bool splitX = bounds.x1 - bounds.x0 >= bounds.z1 - bounds.z0;
    const auto midpoint = count / 2;
    std::nth_element(faces_.begin() + first, faces_.begin() + first + midpoint,
                     faces_.begin() + first + count, [splitX](const Face& a, const Face& b) {
        const auto& l = a.bounds;
        const auto& r = b.bounds;
        const float lc = splitX ? l.x0 + l.x1 : l.z0 + l.z1;
        const float rc = splitX ? r.x0 + r.x1 : r.z0 + r.z1;
        return lc == rc ? a.id < b.id : lc < rc;
    });
    nodes_[node].count = 0;
    Build(first, midpoint);
    Build(first + midpoint, count - midpoint);
    nodes_[node].end = nodes_.size();
}

template <typename Visit> void Ground::ForOverlaps(const Bounds& query, Visit visit) const {
    for (std::size_t index = 0; index < nodes_.size();) {
        const auto& node = nodes_[index];
        if (!node.bounds.Overlaps(query)) { index = node.end; continue; }
        for (std::size_t i = 0; i < node.count; ++i) {
            const auto& face = faces_[node.first+i];
            if (face.bounds.Overlaps(query)) visit(face);
        }
        ++index;
    }
}

std::vector<std::uint32_t> Ground::Candidates(float x0, float z0, float x1, float z1) const {
    if (!Bounded(x0) || !Bounded(x1) || !Bounded(z0) || !Bounded(z1) || x0 > x1 || z0 > z1)
        throw std::invalid_argument("Invalid stage ground selection bounds.");
    std::vector<std::uint32_t> ids;
    ForOverlaps({x0,z0,x1,z1}, [&](const Face& face) { ids.push_back(face.id); });
    std::sort(ids.begin(), ids.end());
    return ids;
}

std::optional<Obstruction> Ground::FirstObstruction(const collision_math::Vector& start,
                                                    const collision_math::Vector& end) const {
    collision_math::Vector delta{};
    std::size_t axis = 0;
    for (std::size_t i = 0; i < delta.size(); ++i) {
        delta[i] = end[i] - start[i];
        if (!Bounded(start[i]) || !Bounded(end[i]) || !Bounded(delta[i]))
            throw std::invalid_argument("Invalid stage camera sight segment.");
        if (std::fabs(delta[i]) > std::fabs(delta[axis])) axis = i;
    }
    if (delta[axis] == 0) return std::nullopt;
    const Bounds bounds{(std::min)(start[0], end[0]), (std::min)(start[2], end[2]),
                        (std::max)(start[0], end[0]), (std::max)(start[2], end[2])};
    std::optional<Obstruction> nearest;
    double nearestFraction = 1;
    ForOverlaps(bounds, [&](const Face& face) {
        const auto& indices = resource_.polygons[face.id].indices;
        collision_math::Triangle triangle{{resource_.positions[indices[0]],
            resource_.positions[indices[1]], resource_.positions[indices[2]]}};
        auto hit = collision_math::SegmentTriangle(start, delta, triangle);
        if (!hit.hit) {
            std::swap(triangle[1], triangle[2]);
            hit = collision_math::SegmentTriangle(start, delta, triangle);
        }
        if (!hit.hit) return;
        // Recover distance on the dominant axis of the segment. The primitive
        // rounds its contact to float, including a contact exactly at the end.
        const double fraction = (static_cast<double>(hit.contact[axis]) - start[axis]) / delta[axis];
        if (fraction <= 0) return;
        const double bounded = (std::min)(fraction, 1.0);
        if (!nearest || bounded < nearestFraction || (bounded == nearestFraction && face.id < nearest->polygon)) {
            nearestFraction = bounded;
            nearest = Obstruction{static_cast<float>(bounded), face.id};
        }
    });
    return nearest;
}

stage_surface::Surface Ground::Describe(std::uint32_t polygon) const {
    if (polygon >= resource_.polygons.size())
        throw std::invalid_argument("Invalid stage surface polygon ID.");
    const auto& face = resource_.polygons[polygon];
    const auto& a = resource_.positions[face.indices[0]];
    const auto& b = resource_.positions[face.indices[1]];
    const auto& c = resource_.positions[face.indices[2]];
    std::array<double,3> u{}, v{};
    for (unsigned i=0;i<3;++i) {
        u[i] = static_cast<double>(b[i])-a[i];
        v[i] = static_cast<double>(c[i])-a[i];
    }
    const std::array<double,3> n{u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]};
    const double length = std::hypot(n[0],n[1],n[2]);
    stage_surface::Surface result{face.attribute,face.group,{}};
    if (length > 0)
        for (unsigned i=0;i<3;++i) result.normal[i] = static_cast<float>(n[i]/length);
    return result;
}

std::optional<Support> Ground::SweepSupport(const collision_math::Vector& start,
                                           const collision_math::Vector& end) const {
    collision_math::Vector delta{};
    std::size_t axis = 0;
    for (std::size_t i = 0; i < 3; ++i) {
        delta[i] = end[i]-start[i];
        if (!Bounded(start[i]) || !Bounded(end[i]) || !Bounded(delta[i]))
            throw std::invalid_argument("Invalid stage support segment.");
        if (std::abs(delta[i]) > std::abs(delta[axis])) axis = i;
    }
    if (delta[axis] == 0) return std::nullopt;
    const Bounds bounds{(std::min)(start[0],end[0]),(std::min)(start[2],end[2]),
                        (std::max)(start[0],end[0]),(std::max)(start[2],end[2])};
    std::optional<Support> nearest;
    double nearest_fraction = 1;
    ForOverlaps(bounds,[&](const Face& face) {
        if (!face.walkable || !stage_surface::AcceptSupport(resource_.polygons[face.id].attribute)) return;
        const auto& corners = resource_.polygons[face.id].indices;
        const collision_math::Triangle triangle{{resource_.positions[corners[0]],
            resource_.positions[corners[1]],resource_.positions[corners[2]]}};
        std::array<double,3> ab{}, ac{};
        for (unsigned i=0;i<3;++i) { ab[i]=static_cast<double>(triangle[1][i])-triangle[0][i];
                                   ac[i]=static_cast<double>(triangle[2][i])-triangle[0][i]; }
        const std::array<double,3> normal{ab[1]*ac[2]-ab[2]*ac[1],ab[2]*ac[0]-ab[0]*ac[2],ab[0]*ac[1]-ab[1]*ac[0]};
        if (delta[0]*normal[0]+delta[1]*normal[1]+delta[2]*normal[2] >= 0) return;
        const auto hit = collision_math::SegmentTriangle(start,delta,triangle);
        if (!hit.valid_input || !hit.error.empty()) throw std::runtime_error("Stage support primitive failed.");
        if (!hit.hit) return;
        const double fraction = std::clamp((static_cast<double>(hit.contact[axis])-start[axis])/delta[axis],0.0,1.0);
        if (!nearest || fraction < nearest_fraction || (fraction == nearest_fraction && face.id < nearest->polygon)) {
            nearest_fraction = fraction;
            nearest = Support{hit.contact,static_cast<float>(fraction),face.id,Describe(face.id)};
        }
    });
    return nearest;
}

std::optional<Contact> Ground::Probe(float x, float y, float z, float rise, float drop) const {
    const float top = y + rise, bottom = y - drop;
    const float delta = bottom - top;
    if (!Bounded(x) || !Bounded(y) || !Bounded(z) || !Bounded(top) || !Bounded(bottom) ||
        !Bounded(delta) || rise < 0 || drop < 0)
        throw std::invalid_argument("Invalid stage ground probe.");
    std::optional<Contact> closest;
    if (delta == 0) return closest;
    ForOverlaps({x,z,x,z}, [&](const Face& face) {
        if (!face.walkable || !stage_surface::AcceptSupport(resource_.polygons[face.id].attribute)) return;
        const auto& corners = resource_.polygons[face.id].indices;
        const collision_math::Triangle triangle{{resource_.positions[corners[0]],
            resource_.positions[corners[1]], resource_.positions[corners[2]]}};
        const auto hit = collision_math::SegmentTriangle({x,top,z}, {0,delta,0}, triangle);
        if (!hit.valid_input || !hit.error.empty() || (hit.hit && !std::isfinite(hit.contact[1])))
            throw std::runtime_error("Stage ground primitive failed.");
        if (hit.hit && (!closest || hit.contact[1] > closest->y ||
                        (hit.contact[1] == closest->y && face.id < closest->polygon)))
            closest = Contact{hit.contact[1],face.id,Describe(face.id)};
    });
    return closest;
}
} // namespace port::stage_ground
