#pragma once

#include "port/collision.hpp"
#include "port/stage_surface.hpp"

#include <optional>

namespace port::stage_ground {
struct Contact {
    float y;
    std::uint32_t polygon;
    stage_surface::Surface surface{};
};

struct Obstruction {
    float fraction;
    std::uint32_t polygon;
};
struct Support {
    std::array<float,3> position;
    float fraction;
    std::uint32_t polygon;
    stage_surface::Surface surface{};
};

class Ground {
public:
    explicit Ground(collision::Resource resource);
    const collision::Resource& Resource() const noexcept { return resource_; }
    // Raw metadata and geometric normal for a validated immutable file ID.
    stage_surface::Surface Describe(std::uint32_t polygon) const;
    // Vertical, downward probe. Highest walkable contact wins, then lowest file ID.
    std::optional<Contact> Probe(float x, float y, float z, float rise, float drop) const;
    // Earliest one-sided crossing of walkable support along a complete foot
    // segment, including its endpoints. Upward/outward and tangent travel pass.
    std::optional<Support> SweepSupport(const std::array<float,3>& start,
                                       const std::array<float,3>& end) const;
    // Nearest two-sided segment crossing in (start, end], including triangle edges.
    // Equal contact fractions use the lowest file ID; coplanar travel is unobstructed.
    std::optional<Obstruction> FirstObstruction(const std::array<float, 3>& start,
                                                const std::array<float, 3>& end) const;
    // Host body sweeps (stage_body::Move) treat walls as one-sided when on (fn_800E59D0 facing test). Off by
    // default for authored fixtures of arbitrary winding; stage sessions turn it on for stage files.
    void SetOneSidedBodies(bool on) noexcept { one_sided_bodies_ = on; }
    bool OneSidedBodies() const noexcept { return one_sided_bodies_; }
    // All polygon bounding boxes overlapping this closed X/Z rectangle, in file order.
    std::vector<std::uint32_t> Candidates(float min_x, float min_z, float max_x, float max_z) const;
private:
    bool one_sided_bodies_ = false;
    struct Bounds {
        float x0, z0, x1, z1;
        bool Overlaps(const Bounds& other) const noexcept;
        void Include(const Bounds& other) noexcept;
    };
    struct Face { Bounds bounds; std::uint32_t id; bool walkable; };
    // Preorder layout. An entry's end index skips its entire subtree.
    struct Node { Bounds bounds; std::size_t end, first, count; };
    void Build(std::size_t first, std::size_t count);
    template <typename Visit> void ForOverlaps(const Bounds& query, Visit visit) const;
    collision::Resource resource_;
    std::vector<Face> faces_;
    std::vector<Node> nodes_;
};
} // namespace port::stage_ground
