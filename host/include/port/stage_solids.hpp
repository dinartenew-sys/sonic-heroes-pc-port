#pragma once

#include "port/stage_body.hpp"
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace port::stage_solids {
using Vector = collision_math::Vector;
using Id = std::uint64_t;
struct Body {
    Id id = 0;
    Vector previous{}, current{}, half_extent{};
};
struct Update { Id id; Vector position; };
struct Interval { float begin = 0, end = 1; };
struct Contact {
    Id id;
    float fraction;
    Vector position, local;
    float time; // Absolute time in the published interval; fraction is query-local.
};
struct Impact { Id id; stage_body::Hit hit; float time; };
enum class Response { Slide, Stop };
struct Motion {
    struct Segment { Vector center; float time; Id object; Vector normal; };
    Vector center{};
    std::array<Segment,8> path{};
    unsigned count=0, contacts=0;
    bool limited=false;
};

// Host-authored translating boxes, not a recovered SET object factory.
// One simulation owner publishes a complete transform interval before queries.
// Rotation and scale changes are not supported.
class World final {
public:
    World() = default;
    World(const World&) = delete;
    World& operator=(const World&) = delete;
    World(World&&) = delete;
    World& operator=(World&&) = delete;
    static constexpr std::size_t capacity = 64;
    Id Insert(Vector position, Vector half_extent);
    bool Erase(Id id) noexcept;
    const Body* Find(Id id) const noexcept;
    // Validates the entire batch before changing any object. Omitted bodies
    // remain stationary this interval; duplicate/stale/foreign IDs are errors.
    void Publish(const std::vector<Update>& updates);
    std::optional<Contact> Support(Vector start, Vector end, Interval interval = {}) const;
    std::optional<Impact> Sweep(Vector center, Vector delta, float radius, Interval interval = {}) const;
    // Stop discards requested momentum on contact while still resolving the
    // contacted object's remaining normal push over the rest of the interval.
    Motion Move(Vector center, Vector delta, float radius, Interval interval = {},
                const stage_ground::Ground* terrain = nullptr, Response response = Response::Slide) const;
    // Frozen-pose body penetration exceeding the solver's .001-unit separation
    // tolerance. This is independent of the contact-work limit and is not a
    // determination of crush damage. Walkable terrain remains foot-owned.
    std::optional<Impact> Overlap(Vector center, float radius, float time = 1,
                                  const stage_ground::Ground* terrain = nullptr) const;
    // Transform a saved local anchor at either end of the published interval.
    std::optional<Vector> Anchor(Id id, Vector local, bool previous = false) const;
    const std::array<std::optional<Body>,capacity>& Bodies() const noexcept { return bodies_; }
private:
    std::optional<Impact> SweepAll(Vector center, Vector delta, float radius, Interval interval,
                                   const stage_ground::Ground* terrain) const;
    std::array<std::optional<Body>,capacity> bodies_{};
};
} // namespace port::stage_solids
