#include "port/collision_math.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <exception>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <utility>

// Every vector and triangle below is authored. These tests do not read game
// resources or assume original traversal, surface attributes or player physics.
namespace {
using port::collision_math::QueryResult;
using port::collision_math::SegmentTriangle;
using port::collision_math::Triangle;
using port::collision_math::Vector;
using port::collision_math::VerticalSegmentTriangle;
constexpr float kContactTolerance = 0.00001f;
constexpr Triangle kFloor{{{{0.0f, 0.0f, 0.0f}}, {{0.0f, 0.0f, 2.0f}}, {{2.0f, 0.0f, 0.0f}}}};
constexpr Triangle kSlope{{{{0.0f, 0.0f, 0.0f}}, {{0.0f, 0.0f, 2.0f}}, {{2.0f, 2.0f, 0.0f}}}};
int checks = 0;
int failures = 0;
int groups = 0;

void Check(bool value, const std::string& message)
{
    ++checks;
    if (!value) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

bool Near(const Vector& actual, const Vector& expected)
{
    for (std::size_t axis = 0; axis < actual.size(); ++axis) {
        if (!std::isfinite(actual[axis]) || std::fabs(actual[axis] - expected[axis]) > kContactTolerance)
            return false;
    }
    return true;
}

bool SameBits(const Vector& first, const Vector& second)
{
    return std::memcmp(first.data(), second.data(), first.size() * sizeof(float)) == 0;
}

bool SameBits(const Triangle& first, const Triangle& second)
{
    for (std::size_t vertex = 0; vertex < first.size(); ++vertex)
        if (!SameBits(first[vertex], second[vertex])) return false;
    return true;
}

std::string Describe(const QueryResult& result)
{
    std::ostringstream out;
    out << " [valid=" << result.valid_input << ", hit=" << result.hit << ", bits=" << result.source_bits
        << ", contact=(" << result.contact[0] << ',' << result.contact[1] << ',' << result.contact[2]
        << "), error=" << result.error << ']';
    return out.str();
}

QueryResult Query(const std::string& name, const Vector& start, const Vector& delta, const Triangle& triangle)
{
    const Vector savedStart = start;
    const Vector savedDelta = delta;
    const Triangle savedTriangle = triangle;
    const auto result = SegmentTriangle(start, delta, triangle);
    Check(SameBits(start, savedStart), name + ": caller start is unchanged");
    Check(SameBits(delta, savedDelta), name + ": caller displacement is unchanged");
    Check(SameBits(triangle, savedTriangle), name + ": caller triangle is unchanged");
    return result;
}

QueryResult VerticalQuery(const std::string& name, const Vector& start, float yDelta, const Triangle& triangle)
{
    const Vector savedStart = start;
    const Triangle savedTriangle = triangle;
    const auto result = VerticalSegmentTriangle(start, yDelta, triangle);
    Check(SameBits(start, savedStart), name + ": caller start is unchanged");
    Check(SameBits(triangle, savedTriangle), name + ": caller triangle is unchanged");
    return result;
}

void ExpectResult(const std::string& name, const QueryResult& result, bool hit, const Vector& expectedContact)
{
    const auto detail = name + Describe(result);
    Check(result.valid_input, detail + ": authored finite input is valid");
    Check(result.hit == hit, detail + ": hit result");
    Check(result.source_bits == (hit ? 1u : 0x80u), detail + ": original result bits");
    Check(Near(result.contact, expectedContact), detail + ": contact (miss preserves start)");
    Check(result.error.empty(), detail + ": valid query has no error");
}

void ExpectHit(const std::string& name, const Vector& start, const Vector& delta,
               const Triangle& triangle, const Vector& expectedContact)
{
    ExpectResult(name, Query(name, start, delta, triangle), true, expectedContact);
}

void ExpectMiss(const std::string& name, const Vector& start, const Vector& delta, const Triangle& triangle)
{
    ExpectResult(name, Query(name, start, delta, triangle), false, start);
}

void ExpectInvalid(const std::string& name, const QueryResult& result)
{
    const auto detail = name + Describe(result);
    Check(!result.valid_input, detail + ": invalid input rejected");
    Check(!result.hit, detail + ": invalid input cannot hit");
    Check(result.source_bits == 0, detail + ": original query is not reported as executed");
    Check(SameBits(result.contact, Vector{}), detail + ": invalid input has zero contact");
    Check(!result.error.empty(), detail + ": rejection explains the invalid input");
}

void InteriorHits()
{
    ExpectHit("floor interior", {0.5f, 1.0f, 0.5f}, {0.0f, -2.0f, 0.0f}, kFloor, {0.5f, 0.0f, 0.5f});
    ExpectHit("three-axis displacement", {-0.25f, 1.0f, 0.25f}, {1.5f, -2.0f, 0.5f}, kFloor, {0.5f, 0.0f, 0.5f});
    ExpectHit("sloped triangle vertical hit", {0.5f, 1.5f, 0.5f}, {0.0f, -2.0f, 0.0f}, kSlope, {0.5f, 0.5f, 0.5f});
    ExpectHit("sloped triangle three-axis hit", {0.0f, 1.5f, 0.25f}, {1.0f, -2.0f, 0.5f}, kSlope, {0.5f, 0.5f, 0.5f});
    const Triangle wall{{{{0.0f, 0.0f, 0.0f}}, {{0.0f, 2.0f, 0.0f}}, {{0.0f, 0.0f, 2.0f}}}};
    ExpectHit("X-facing wall", {1.0f, 0.5f, 0.5f}, {-2.0f, 0.0f, 0.0f}, wall, {0.0f, 0.5f, 0.5f});
    const Triangle translated{{{{-4.0f, 3.0f, -7.0f}}, {{-4.0f, 3.0f, -5.0f}}, {{-2.0f, 3.0f, -7.0f}}}};
    ExpectHit("translated triangle", {-3.5f, 5.0f, -6.5f}, {0.0f, -4.0f, 0.0f}, translated, {-3.5f, 3.0f, -6.5f});
}

void TriangleAndSegmentBoundaries()
{
    ExpectHit("AB edge", {0.0f, 1.0f, 1.0f}, {0.0f, -2.0f, 0.0f}, kFloor, {0.0f, 0.0f, 1.0f});
    ExpectHit("AC edge", {1.0f, 1.0f, 0.0f}, {0.0f, -2.0f, 0.0f}, kFloor, {1.0f, 0.0f, 0.0f});
    ExpectHit("BC edge", {1.0f, 1.0f, 1.0f}, {0.0f, -2.0f, 0.0f}, kFloor, {1.0f, 0.0f, 1.0f});
    for (std::size_t vertex = 0; vertex < kFloor.size(); ++vertex) {
        Vector start = kFloor[vertex];
        start[1] = 1.0f;
        ExpectHit("vertex " + std::to_string(vertex), start, {0.0f, -2.0f, 0.0f}, kFloor, kFloor[vertex]);
    }
    ExpectHit("segment starts on triangle t=0", {0.5f, 0.0f, 0.5f}, {0.0f, -1.0f, 0.0f}, kFloor, {0.5f, 0.0f, 0.5f});
    ExpectHit("segment ends on triangle t=1", {0.5f, 1.0f, 0.5f}, {0.0f, -1.0f, 0.0f}, kFloor, {0.5f, 0.0f, 0.5f});
    ExpectMiss("intersection after segment", {0.5f, 2.0f, 0.5f}, {0.0f, -1.0f, 0.0f}, kFloor);
    ExpectMiss("intersection before segment", {0.5f, -1.0f, 0.5f}, {0.0f, -1.0f, 0.0f}, kFloor);
    ExpectMiss("just outside AB", {-0.01f, 1.0f, 1.0f}, {0.0f, -2.0f, 0.0f}, kFloor);
    ExpectMiss("just outside AC", {1.0f, 1.0f, -0.01f}, {0.0f, -2.0f, 0.0f}, kFloor);
    ExpectMiss("outside BC", {1.01f, 1.0f, 1.01f}, {0.0f, -2.0f, 0.0f}, kFloor);
}

void OneSidedAndDegenerateQueries()
{
    ExpectMiss("backface from below", {0.5f, -1.0f, 0.5f}, {0.0f, 2.0f, 0.0f}, kFloor);
    Triangle reversed = kFloor;
    std::swap(reversed[1], reversed[2]);
    ExpectMiss("reversed winding from above", {0.5f, 1.0f, 0.5f}, {0.0f, -2.0f, 0.0f}, reversed);
    ExpectHit("reversed winding from below", {0.5f, -1.0f, 0.5f}, {0.0f, 2.0f, 0.0f}, reversed, {0.5f, 0.0f, 0.5f});
    ExpectMiss("parallel displaced segment", {0.5f, 1.0f, 0.5f}, {1.0f, 0.0f, 0.0f}, kFloor);
    ExpectMiss("coplanar segment", {0.5f, 0.0f, 0.5f}, {0.5f, 0.0f, 0.0f}, kFloor);
    ExpectMiss("zero displacement", {0.5f, 0.0f, 0.5f}, {0.0f, 0.0f, 0.0f}, kFloor);
    const Triangle collinear{{{{0.0f, 0.0f, 0.0f}}, {{1.0f, 0.0f, 0.0f}}, {{2.0f, 0.0f, 0.0f}}}};
    ExpectMiss("collinear triangle", {0.5f, 1.0f, 0.0f}, {0.0f, -2.0f, 0.0f}, collinear);
    const Triangle collapsed{{{{1.0f, 2.0f, 3.0f}}, {{1.0f, 2.0f, 3.0f}}, {{1.0f, 2.0f, 3.0f}}}};
    ExpectMiss("collapsed triangle", {1.0f, 3.0f, 3.0f}, {0.0f, -2.0f, 0.0f}, collapsed);
    const Triangle tiny{{{{0.0f, 0.0f, 0.0f}}, {{0.0f, 0.0f, 0.001f}}, {{0.001f, 0.0f, 0.0f}}}};
    ExpectMiss("small determinant cutoff", {0.00025f, 1.0f, 0.00025f}, {0.0f, -1.0f, 0.0f}, tiny);
}

void VerticalAgreement()
{
    struct Case {
        const char* name;
        Vector start;
        float delta;
        Triangle triangle;
        bool hit;
        Vector contact;
    };
    const std::array<Case, 8> cases{{
        {"floor", {0.5f, 1.0f, 0.5f}, -2.0f, kFloor, true, {0.5f, 0.0f, 0.5f}},
        {"slope", {0.5f, 1.5f, 0.5f}, -2.0f, kSlope, true, {0.5f, 0.5f, 0.5f}},
        {"edge", {1.0f, 1.0f, 1.0f}, -2.0f, kFloor, true, {1.0f, 0.0f, 1.0f}},
        {"vertex", {0.0f, 1.0f, 0.0f}, -2.0f, kFloor, true, {0.0f, 0.0f, 0.0f}},
        {"t=0", {0.5f, 0.0f, 0.5f}, -1.0f, kFloor, true, {0.5f, 0.0f, 0.5f}},
        {"t=1", {0.5f, 1.0f, 0.5f}, -1.0f, kFloor, true, {0.5f, 0.0f, 0.5f}},
        {"backface", {0.5f, -1.0f, 0.5f}, 2.0f, kFloor, false, {0.5f, -1.0f, 0.5f}},
        {"beyond endpoint", {0.5f, 2.0f, 0.5f}, -1.0f, kFloor, false, {0.5f, 2.0f, 0.5f}}
    }};
    for (const auto& item : cases) {
        const std::string name = std::string("vertical ") + item.name;
        const auto general = Query(name, item.start, {0.0f, item.delta, 0.0f}, item.triangle);
        const auto vertical = VerticalQuery(name, item.start, item.delta, item.triangle);
        ExpectResult(name + " general", general, item.hit, item.contact);
        ExpectResult(name + " specialized", vertical, item.hit, item.contact);
        Check(general.valid_input == vertical.valid_input && general.hit == vertical.hit &&
              general.source_bits == vertical.source_bits && Near(general.contact, vertical.contact),
              name + ": general and Y-specialized results agree");
    }
    const auto zero = VerticalQuery("vertical zero displacement", {0.5f, 0.0f, 0.5f}, 0.0f, kFloor);
    ExpectResult("vertical zero displacement", zero, false, {0.5f, 0.0f, 0.5f});
}

void InvalidInputs()
{
    const float infinity = (std::numeric_limits<float>::infinity)();
    const float overLimit = std::nextafter(port::collision_math::kMaximumComponentMagnitude, infinity);
    const std::array<float, 5> invalidValues{{
        (std::numeric_limits<float>::quiet_NaN)(), infinity, -infinity, overLimit, -overLimit
    }};
    for (std::size_t bad = 0; bad < invalidValues.size(); ++bad) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            const auto suffix = std::to_string(bad) + "/axis " + std::to_string(axis);
            Vector start{{0.5f, 1.0f, 0.5f}};
            start[axis] = invalidValues[bad];
            ExpectInvalid("invalid start " + suffix, Query("invalid start " + suffix, start, {0.0f, -2.0f, 0.0f}, kFloor));
            ExpectInvalid("invalid vertical start " + suffix, VerticalQuery("invalid vertical start " + suffix, start, -2.0f, kFloor));
            Vector delta{{0.0f, -2.0f, 0.0f}};
            delta[axis] = invalidValues[bad];
            ExpectInvalid("invalid displacement " + suffix, Query("invalid displacement " + suffix, {0.5f, 1.0f, 0.5f}, delta, kFloor));
            for (std::size_t vertex = 0; vertex < kFloor.size(); ++vertex) {
                Triangle triangle = kFloor;
                triangle[vertex][axis] = invalidValues[bad];
                const auto name = "invalid triangle " + suffix + "/vertex " + std::to_string(vertex);
                ExpectInvalid(name, Query(name, {0.5f, 1.0f, 0.5f}, {0.0f, -2.0f, 0.0f}, triangle));
                ExpectInvalid(name + " vertical", VerticalQuery(name + " vertical", {0.5f, 1.0f, 0.5f}, -2.0f, triangle));
            }
        }
        const auto name = "invalid vertical displacement " + std::to_string(bad);
        ExpectInvalid(name, VerticalQuery(name, {0.5f, 1.0f, 0.5f}, invalidValues[bad], kFloor));
    }
}

void MagnitudeBoundary()
{
    const float limit = port::collision_math::kMaximumComponentMagnitude;
    Check(std::isfinite(limit) && limit == 1.0e10f, "public input magnitude limit is 1e10");
    for (const float sign : {-1.0f, 1.0f}) {
        const auto name = sign < 0.0f ? "negative inclusive magnitude bound" : "positive inclusive magnitude bound";
        const Vector start{{sign * limit, 1.0f, 0.5f}};
        ExpectResult(name, Query(name, start, {0.0f, -2.0f, 0.0f}, kFloor), false, start);
        ExpectResult(std::string(name) + " vertical", VerticalQuery(name, start, -2.0f, kFloor), false, start);
    }
}

void ScratchAndAliasing()
{
    Vector start{{0.5f, 1.0f, 0.5f}};
    Vector delta{{0.0f, -2.0f, 0.0f}};
    Triangle triangle = kFloor;
    const auto first = Query("retained result", start, delta, triangle);
    ExpectResult("retained result initial", first, true, {0.5f, 0.0f, 0.5f});
    ExpectMiss("intervening miss", {4.0f, 1.0f, 4.0f}, delta, triangle);
    const auto vertical = VerticalQuery("intervening Y query", {0.5f, 1.5f, 0.5f}, -2.0f, kSlope);
    ExpectResult("intervening Y query", vertical, true, {0.5f, 0.5f, 0.5f});
    const auto rejected = Query("intervening rejected query", start, {(std::numeric_limits<float>::infinity)(), 0.0f, 0.0f}, triangle);
    ExpectInvalid("intervening rejected query", rejected);
    ExpectResult("retained result after other calls", first, true, {0.5f, 0.0f, 0.5f});
    ExpectHit("repeat after miss and rejection", start, delta, triangle, {0.5f, 0.0f, 0.5f});
    // start and triangle share actual caller storage. A scratch conversion must
    // not write through either const reference or corrupt later input reads.
    ExpectHit("start aliases triangle vertex", triangle[0], delta, triangle, triangle[0]);
    const auto aliasedVertical = VerticalQuery("Y start aliases triangle vertex", triangle[0], -2.0f, triangle);
    ExpectResult("Y start aliases triangle vertex", aliasedVertical, true, triangle[0]);
}

void Run(const char* name, void (*test)())
{
    ++groups;
    const int before = failures;
    try {
        test();
    } catch (const std::exception& error) {
        Check(false, std::string(name) + ": unexpected exception: " + error.what());
    } catch (...) {
        Check(false, std::string(name) + ": unexpected nonstandard exception");
    }
    std::cout << (failures == before ? "PASS: " : "FAIL: ") << name << '\n';
}
} // namespace

int main()
{
    Run("interior hits and independent axes", InteriorHits);
    Run("triangle and segment boundaries", TriangleAndSegmentBoundaries);
    Run("one-sided winding and degenerate misses", OneSidedAndDegenerateQueries);
    Run("general and vertical query agreement", VerticalAgreement);
    Run("nonfinite and magnitude input rejection", InvalidInputs);
    Run("inclusive magnitude boundary", MagnitudeBoundary);
    Run("caller input and scratch independence", ScratchAndAliasing);
    std::cout << "Collision math: " << groups << " groups, " << checks << " checks, " << failures << " failures.\n";
    std::cout << "Executed authored segment/triangle expectations only; no original traversal, surface response or physics claim.\n";
    return failures == 0 ? 0 : 1;
}
