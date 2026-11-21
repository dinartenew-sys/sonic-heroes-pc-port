#include "port/collision_query.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <exception>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

// All geometry, metadata and expectations in this file are authored. No game
// resource is read or embedded. These are tests of the explicit host policy.
namespace {
using port::collision::Polygon;
using port::collision::Resource;
using port::collision_math::Triangle;
using port::collision_math::Vector;
using port::collision_query::Limits;
using port::collision_query::QueryResult;
using port::collision_query::Segment;
constexpr Triangle kFloor{{{{0, 0, 0}}, {{0, 0, 2}}, {{2, 0, 0}}}};
constexpr Triangle kXWall{{{{0, 0, 0}}, {{0, 2, 0}}, {{0, 0, 2}}}};
constexpr Triangle kZWall{{{{0, 0, 0}}, {{2, 0, 0}}, {{0, 2, 0}}}};
int checks = 0, failures = 0, groups = 0;

void Check(bool value, const std::string& message) {
    ++checks;
    if (!value) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}

bool Near(const Vector& actual, const Vector& expected) {
    for (std::size_t axis = 0; axis < actual.size(); ++axis)
        if (!std::isfinite(actual[axis]) || std::fabs(actual[axis] - expected[axis]) > 0.00001f) return false;
    return true;
}

bool Same(const Polygon& first, const Polygon& second) {
    return first.indices == second.indices && first.neighbors == second.neighbors &&
           std::memcmp(first.normal.data(), second.normal.data(), sizeof(float) * 3) == 0 &&
           first.attribute == second.attribute && first.group == second.group && first.reserved == second.reserved;
}

bool Same(const Resource& first, const Resource& second) {
    const auto& a = first.header; const auto& b = second.header;
    if (a.file_size != b.file_size || a.node_offset != b.node_offset || a.polygon_offset != b.polygon_offset ||
        a.position_offset != b.position_offset || a.root_center != b.root_center || a.root_length != b.root_length ||
        a.max_depth != b.max_depth || a.polygon_count != b.polygon_count || a.position_count != b.position_count ||
        a.node_count != b.node_count || first.positions != second.positions || first.polygons.size() != second.polygons.size() ||
        first.nodes.size() != second.nodes.size() || first.raw_bytes != second.raw_bytes || first.bounds_min != second.bounds_min ||
        first.bounds_max != second.bounds_max || first.reference_occurrences != second.reference_occurrences ||
        first.referenced_polygon_count != second.referenced_polygon_count || first.deepest_node != second.deepest_node) return false;
    for (std::size_t index = 0; index < first.polygons.size(); ++index)
        if (!Same(first.polygons[index], second.polygons[index])) return false;
    for (std::size_t index = 0; index < first.nodes.size(); ++index) {
        const auto& x = first.nodes[index]; const auto& y = second.nodes[index];
        if (x.number != y.number || x.parent != y.parent || x.first_child != y.first_child || x.neighbors != y.neighbors ||
            x.reference_count != y.reference_count || x.raw_reference_word != y.raw_reference_word || x.grid_x != y.grid_x ||
            x.grid_z != y.grid_z || x.depth != y.depth || x.reserved != y.reserved || x.references != y.references) return false;
    }
    return true;
}

void Counts(Resource& resource) {
    resource.header.position_count = static_cast<std::uint16_t>(resource.positions.size());
    resource.header.polygon_count = static_cast<std::uint16_t>(resource.polygons.size());
}

void Add(Resource& resource, const Triangle& triangle) {
    Polygon polygon;
    for (std::size_t corner = 0; corner < triangle.size(); ++corner) {
        polygon.indices[corner] = static_cast<std::uint16_t>(resource.positions.size());
        resource.positions.push_back(triangle[corner]);
    }
    polygon.neighbors = {0xffff, 0xffff, 0xffff};
    polygon.normal = {0.25f, -0.5f, 0.75f};
    polygon.attribute = 0xfedcba98u; polygon.group = 0xf123;
    polygon.reserved = {0x8a, 0x5b};
    resource.polygons.push_back(polygon);
    Counts(resource);
}

Resource One(const Triangle& triangle = kFloor) {
    Resource resource;
    Add(resource, triangle);
    return resource;
}

Triangle Raised(float height) {
    auto triangle = kFloor;
    for (auto& vertex : triangle) vertex[1] = height;
    return triangle;
}

QueryResult Query(const std::string& name, const Resource& resource, const Vector& start, const Vector& delta, Limits limits = {}) {
    const auto savedResource = resource; const auto savedStart = start; const auto savedDelta = delta;
    const auto result = Segment(resource, start, delta, limits);
    Check(Same(resource, savedResource), name + ": every caller resource field is unchanged");
    Check(std::memcmp(start.data(), savedStart.data(), sizeof(float) * 3) == 0, name + ": caller start unchanged");
    Check(std::memcmp(delta.data(), savedDelta.data(), sizeof(float) * 3) == 0, name + ": caller displacement unchanged");
    return result;
}

void Valid(const std::string& name, const QueryResult& result, std::size_t tested) {
    Check(result.ok && result.error.empty(), name + ": succeeds without error");
    Check(result.tested_polygons == tested, name + ": every polygon was tested");
}

void Hit(const std::string& name, const QueryResult& result, const Resource& resource,
         std::size_t polygon, const Vector& contact, double fraction) {
    Valid(name, result, resource.polygons.size());
    Check(result.hit && result.source_bits == 1, name + ": hit and source bits");
    Check(result.polygon_index == polygon, name + ": expected stored polygon index");
    Check(Same(result.polygon, resource.polygons[polygon]), name + ": complete original polygon metadata preserved");
    Check(Near(result.contact, contact), name + ": expected contact");
    Check(std::isfinite(result.fraction) && std::fabs(result.fraction - fraction) < 0.000001,
          name + ": expected double segment fraction");
}

void Miss(const std::string& name, const QueryResult& result, std::size_t tested, const Vector& start) {
    Valid(name, result, tested);
    Check(!result.hit && result.source_bits == (tested == 0 ? 0u : 0x80u), name + ": miss source bits");
    Check(result.contact == start && result.fraction == 0, name + ": miss retains start and zero fraction");
}

void Invalid(const std::string& name, const QueryResult& result) {
    Check(!result.ok && !result.hit && !result.error.empty(), name + ": rejects input with no partial hit");
    Check(result.source_bits == 0 && result.tested_polygons == 0 && result.polygon_index == 0 && result.fraction == 0 &&
          result.contact == Vector{} && Same(result.polygon, Polygon{}), name + ": failure outputs reset");
}

void NearestAndMetadata() {
    Resource resource = One(Raised(-2));
    Add(resource, Raised(2)); Add(resource, Raised(0));
    resource.polygons[1].neighbors = {0, 2, 0xffff};
    resource.polygons[1].attribute = 0xffffffffu; resource.polygons[1].group = 0xffff;
    const Vector start{0.5f, 4, 0.5f}, delta{0, -8, 0};
    Hit("nearest stored after farther", Query("nearest stored after farther", resource, start, delta), resource, 1, {0.5f, 2, 0.5f}, 0.25);
    std::swap(resource.polygons[0], resource.polygons[1]);
    Hit("nearest stored before farther", Query("nearest stored before farther", resource, start, delta), resource, 0, {0.5f, 2, 0.5f}, 0.25);
    Resource tied = One(); Add(tied, kFloor);
    tied.polygons[1].attribute = 1; tied.polygons[1].group = 2;
    const auto first = Query("exact fraction tie", tied, {0.5f, 1, 0.5f}, {0, -2, 0});
    Hit("exact fraction tie", first, tied, 0, {0.5f, 0, 0.5f}, 0.5);
    const auto again = Query("repeat tied query", tied, {0.5f, 1, 0.5f}, {0, -2, 0});
    Check(first.polygon_index == again.polygon_index && first.contact == again.contact && first.fraction == again.fraction,
          "repeated tied query is deterministic");
    Miss("intervening miss", Query("intervening miss", tied, {4, 1, 4}, {0, -2, 0}), 2, {4, 1, 4});
    Hit("retained prior result", first, tied, 0, {0.5f, 0, 0.5f}, 0.5);
    Resource roundedTie = One(); Add(roundedTie, Raised(1));
    Hit("float-resolution contact tie", Query("float-resolution contact tie", roundedTie, {0.5f, 1.0e8f, 0.5f}, {0, -1.0e8f, 0}),
        roundedTie, 0, {0.5f, 0, 0.5f}, 1);
}

void AxesAndBoundaries() {
    auto resource = One();
    Hit("dominant Y three-axis", Query("dominant Y three-axis", resource, {-0.25f, 1, 0.25f}, {1.5f, -2, 0.5f}),
        resource, 0, {0.5f, 0, 0.5f}, 0.5);
    resource = One(kXWall);
    Hit("dominant X wall", Query("dominant X wall", resource, {1, 0.5f, 0.5f}, {-2, 0, 0}), resource, 0, {0, 0.5f, 0.5f}, 0.5);
    resource = One(kZWall);
    Hit("dominant Z wall", Query("dominant Z wall", resource, {0.5f, 0.5f, 1}, {0, 0, -2}), resource, 0, {0.5f, 0.5f, 0}, 0.5);
    resource = One();
    Hit("segment start t0", Query("segment start t0", resource, {0.5f, 0, 0.5f}, {0, -1, 0}), resource, 0, {0.5f, 0, 0.5f}, 0);
    Hit("segment end t1", Query("segment end t1", resource, {0.5f, 1, 0.5f}, {0, -1, 0}), resource, 0, {0.5f, 0, 0.5f}, 1);
    Hit("triangle edge", Query("triangle edge", resource, {1, 1, 1}, {0, -2, 0}), resource, 0, {1, 0, 1}, 0.5);
    Hit("triangle vertex", Query("triangle vertex", resource, {0, 1, 0}, {0, -2, 0}), resource, 0, {0, 0, 0}, 0.5);
    Miss("beyond endpoint", Query("beyond endpoint", resource, {0.5f, 2, 0.5f}, {0, -1, 0}), 1, {0.5f, 2, 0.5f});
    Miss("before start", Query("before start", resource, {0.5f, -1, 0.5f}, {0, -1, 0}), 1, {0.5f, -1, 0.5f});
    Miss("delta is displacement", Query("delta is displacement", resource, {0.5f, 2, 0.5f}, {0.5f, 0, 0.5f}), 1, {0.5f, 2, 0.5f});
}

void WindingAndDegenerates() {
    auto resource = One();
    Miss("backface", Query("backface", resource, {0.5f, -1, 0.5f}, {0, 2, 0}), 1, {0.5f, -1, 0.5f});
    std::swap(resource.polygons[0].indices[1], resource.polygons[0].indices[2]);
    Miss("reversed above", Query("reversed above", resource, {0.5f, 1, 0.5f}, {0, -2, 0}), 1, {0.5f, 1, 0.5f});
    Hit("reversed below", Query("reversed below", resource, {0.5f, -1, 0.5f}, {0, 2, 0}), resource, 0, {0.5f, 0, 0.5f}, 0.5);
    resource = One();
    Miss("zero displacement on floor", Query("zero displacement on floor", resource, {0.5f, 0, 0.5f}, {0, 0, 0}), 1, {0.5f, 0, 0.5f});
    Miss("parallel", Query("parallel", resource, {0.5f, 1, 0.5f}, {1, 0, 0}), 1, {0.5f, 1, 0.5f});
    Miss("coplanar", Query("coplanar", resource, {0.5f, 0, 0.5f}, {1, 0, 0}), 1, {0.5f, 0, 0.5f});
    resource = One(Triangle{{{{0, 0, 0}}, {{1, 0, 0}}, {{2, 0, 0}}}});
    Add(resource, Triangle{{{{0, 0, 0}}, {{0, 0, 0}}, {{0, 0, 0}}}});
    Miss("degenerate polygons tested", Query("degenerate polygons tested", resource, {0.5f, 1, 0}, {0, -2, 0}), 2, {0.5f, 1, 0});
    const Resource empty;
    Miss("empty geometry", Query("empty geometry", empty, {1, 2, 3}, {0, -1, 0}), 0, {1, 2, 3});
}

void TreeAndOpaqueMetadataIgnored() {
    auto resource = One(Raised(-2)); Add(resource, Raised(2));
    resource.header.node_count = 1; resource.nodes.resize(1);
    resource.nodes[0].references = {0, 0, 0, 0}; resource.nodes[0].reference_count = 4;
    resource.nodes[0].raw_reference_word = 0xabcdef12u;
    resource.reference_occurrences = 4; resource.referenced_polygon_count = 1;
    resource.raw_bytes = {0x12, 0x34, 0x56};
    resource.bounds_min = {-99, -99, -99}; resource.bounds_max = {99, 99, 99};
    Hit("unreferenced nearer polygon included", Query("unreferenced nearer polygon included", resource, {0.5f, 4, 0.5f}, {0, -8, 0}),
        resource, 1, {0.5f, 2, 0.5f}, 0.25);
    resource.nodes[0].references = {65535}; resource.nodes[0].number = 65535; resource.nodes[0].first_child = 65535;
    resource.nodes[0].reference_count = 65535; resource.nodes[0].depth = 255;
    // This policy does not consume, traverse, repair or validate spatial data.
    Hit("spatial metadata deliberately ignored", Query("spatial metadata deliberately ignored", resource, {0.5f, 4, 0.5f}, {0, -8, 0}),
        resource, 1, {0.5f, 2, 0.5f}, 0.25);
    resource.polygons[1].normal = {1.0e30f, -1.0e30f, 0};
    resource.polygons[1].attribute = 0; resource.polygons[1].group = 0;
    Hit("opaque normal and surface values never filter", Query("opaque normal and surface values never filter", resource, {0.5f, 4, 0.5f}, {0, -8, 0}),
        resource, 1, {0.5f, 2, 0.5f}, 0.25);
}

void EndpointRounding() {
    // Float contact at the endpoint rounds to 0.14f. Its double ratio against
    // 0.01f + 0.13f exceeds one although the original internal float t is one.
    Triangle wall = kXWall;
    for (auto& vertex : wall) vertex[0] = 0.14f;
    std::swap(wall[1], wall[2]);
    auto resource = One(wall);
    const Vector start{0.01f, 0.5f, 0.5f}, delta{0.13f, 0, 0};
    const auto result = Query("rounded endpoint", resource, start, delta);
    const double rawFraction = (static_cast<double>(0.14f) - static_cast<double>(start[0])) / static_cast<double>(delta[0]);
    Check(rawFraction > 1, "authored endpoint demonstrates double fraction roundoff beyond one");
    Hit("rounded endpoint", result, resource, 0, {0.14f, 0.5f, 0.5f}, 1);
    Check(result.contact[0] == 0.14f && result.fraction == 1, "endpoint clamp preserves original float contact exactly");
    auto negativeWall = kXWall;
    for (auto& vertex : negativeWall) vertex[0] = -0.14f;
    auto negative = One(negativeWall);
    Hit("negative rounded endpoint", Query("negative rounded endpoint", negative, {-0.01f, 0.5f, 0.5f}, {-0.13f, 0, 0}),
        negative, 0, {-0.14f, 0.5f, 0.5f}, 1);
    // No generic epsilon admits geometry after the segment: this plane is far
    // enough beyond to make the original primitive miss.
    for (auto& vertex : wall) vertex[0] = 0.1401f;
    resource = One(wall);
    Miss("after rounded endpoint", Query("after rounded endpoint", resource, start, delta), 1, start);
}

void InvalidGeometryAndBudgets() {
    const Vector start{0.5f, 1, 0.5f}, delta{0, -2, 0};
    auto resource = One(); Add(resource, Raised(-2));
    for (std::size_t corner = 0; corner < 3; ++corner) {
        auto bad = resource; bad.polygons[1].indices[corner] = 6;
        Invalid("later invalid position index " + std::to_string(corner), Segment(bad, start, delta));
        bad = resource; bad.polygons[1].neighbors[corner] = 2;
        Invalid("later invalid neighbor " + std::to_string(corner), Segment(bad, start, delta));
    }
    auto bad = resource; --bad.header.position_count; Invalid("position header mismatch", Segment(bad, start, delta));
    bad = resource; --bad.header.polygon_count; Invalid("polygon header mismatch", Segment(bad, start, delta));
    bad = resource; bad.positions.clear(); bad.header.position_count = 0; Invalid("polygons lack positions", Segment(bad, start, delta));
    bad = resource; bad.positions.resize(65536); Invalid("position table exceeds range", Segment(bad, start, delta));
    bad = resource; bad.polygons.resize(65536); Invalid("polygon table exceeds range", Segment(bad, start, delta));
    Limits limits; limits.max_polygons = 1; Invalid("polygon budget", Segment(resource, start, delta, limits));
    limits.max_polygons = 2; Hit("exact polygon budget", Query("exact polygon budget", resource, start, delta, limits), resource, 0, {0.5f, 0, 0.5f}, 0.5);
    limits.max_polygons = 65536; Invalid("unsupported polygon budget", Segment(resource, start, delta, limits));
    limits.max_polygons = (std::numeric_limits<std::size_t>::max)(); Invalid("huge polygon budget", Segment(resource, start, delta, limits));
    limits.max_polygons = 0; Invalid("zero budget nonempty", Segment(resource, start, delta, limits));
    Miss("zero budget empty", Segment(Resource{}, start, delta, limits), 0, start);
    bad = {}; bad.positions.push_back({0, 0, 0}); Counts(bad);
    Miss("positions without polygons", Segment(bad, start, delta), 0, start);
}

void InvalidFloats() {
    const Vector start{0.5f, 1, 0.5f}, delta{0, -2, 0};
    const float infinity = (std::numeric_limits<float>::infinity)();
    const float over = std::nextafter(port::collision_math::kMaximumComponentMagnitude, infinity);
    const std::array<float, 5> invalid{{(std::numeric_limits<float>::quiet_NaN)(), infinity, -infinity, over, -over}};
    for (std::size_t value = 0; value < invalid.size(); ++value) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            const auto suffix = std::to_string(value) + "/" + std::to_string(axis);
            auto badStart = start; badStart[axis] = invalid[value];
            Invalid("invalid start " + suffix, Segment(One(), badStart, delta));
            auto badDelta = delta; badDelta[axis] = invalid[value];
            Invalid("invalid displacement " + suffix, Segment(One(), start, badDelta));
            auto bad = One(); Add(bad, Raised(-2)); bad.positions[5][axis] = invalid[value];
            Invalid("later invalid position " + suffix, Segment(bad, start, delta));
            bad = One(); bad.positions.push_back({0, 0, 0}); bad.positions.back()[axis] = invalid[value]; Counts(bad);
            Invalid("unreferenced invalid position " + suffix, Segment(bad, start, delta));
            bad.polygons.clear(); Counts(bad);
            Invalid("empty polygon table still validates positions " + suffix, Segment(bad, start, delta));
            if (value < 3) {
                bad = One(); Add(bad, Raised(-2)); bad.polygons[1].normal[axis] = invalid[value];
                Invalid("later nonfinite stored normal " + suffix, Segment(bad, start, delta));
            }
        }
    }
    auto resource = One(); resource.positions.push_back({port::collision_math::kMaximumComponentMagnitude, 0, 0}); Counts(resource);
    Hit("inclusive position bound", Query("inclusive position bound", resource, start, delta), resource, 0, {0.5f, 0, 0.5f}, 0.5);
    const Vector boundStart{-port::collision_math::kMaximumComponentMagnitude, 1, 0.5f};
    Miss("inclusive start bound", Query("inclusive start bound", resource, boundStart, delta), 1, boundStart);
}

void FullUnsignedRange() {
    auto resource = One();
    auto backface = resource.polygons[0]; std::swap(backface.indices[1], backface.indices[2]);
    resource.polygons.assign(65535, backface); resource.polygons.back() = One().polygons[0];
    resource.polygons.back().attribute = 0xffffffffu; resource.polygons.back().group = 0xffff;
    resource.positions.resize(65535, {1, 2, 3}); Counts(resource);
    const auto result = Query("full unsigned geometry range", resource, {0.5f, 1, 0.5f}, {0, -2, 0});
    Hit("full unsigned geometry range", result, resource, 65534, {0.5f, 0, 0.5f}, 0.5);
    Check(result.tested_polygons == 65535, "unsigned maximum polygon budget is inclusive and exhaustive");
}

void Run(const char* name, void (*test)()) {
    ++groups; const auto before = failures;
    try { test(); }
    catch (const std::exception& error) { Check(false, std::string(name) + ": unexpected exception: " + error.what()); }
    catch (...) { Check(false, std::string(name) + ": unexpected nonstandard exception"); }
    std::cout << (failures == before ? "PASS: " : "FAIL: ") << name << '\n';
}
} // namespace

int main() {
    Run("nearest contact, exact ties and retained metadata", NearestAndMetadata);
    Run("independent axes and inclusive segment boundaries", AxesAndBoundaries);
    Run("one-sided winding and valid degenerate misses", WindingAndDegenerates);
    Run("all stored polygons and opaque spatial/surface metadata", TreeAndOpaqueMetadataIgnored);
    Run("contact-derived endpoint roundoff without geometric epsilon", EndpointRounding);
    Run("complete geometry preflight and bounded budgets", InvalidGeometryAndBudgets);
    Run("nonfinite inputs and host magnitude bounds", InvalidFloats);
    Run("inclusive unsigned geometry range", FullUnsignedRange);
    std::cout << "Collision host segment policy: " << groups << " groups, " << checks << " checks, " << failures << " failures.\n";
    std::cout << "Executed original segment/triangle primitive under authored exhaustive host policy; no original tree or physics claim.\n";
    return failures == 0 ? 0 : 1;
}
