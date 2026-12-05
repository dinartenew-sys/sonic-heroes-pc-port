#include "port/collision.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <system_error>
#include <vector>

// Every byte below is authored for these tests. No game resource is read,
// embedded, or needed by this executable.
namespace {
using Bytes = std::vector<std::uint8_t>;
using port::collision::Limits;
using port::collision::ReadResult;
constexpr std::size_t HeaderSize = 0x28, NodeSize = 0x20, PolygonSize = 0x20, PositionSize = 0x0c;
int checks = 0, failures = 0;

void Check(bool value, const std::string& message)
{
    ++checks;
    if (!value) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
void U16(Bytes& bytes, std::size_t offset, std::uint16_t value)
{
    bytes.at(offset) = static_cast<std::uint8_t>(value >> 8);
    bytes.at(offset + 1) = static_cast<std::uint8_t>(value);
}
void U32(Bytes& bytes, std::size_t offset, std::uint32_t value)
{
    for (unsigned int i = 0; i != 4; ++i)
        bytes.at(offset + i) = static_cast<std::uint8_t>(value >> (24u - 8u * i));
}
void F32(Bytes& bytes, std::size_t offset, float value)
{
    static_assert(sizeof(float) == 4, "Fixture requires binary32 floats.");
    std::uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(bits));
    U32(bytes, offset, bits);
}
void Position(Bytes& bytes, std::size_t offset, const std::array<float, 3>& value)
{
    for (std::size_t i = 0; i != value.size(); ++i) F32(bytes, offset + i * 4, value[i]);
}
void Header(Bytes& bytes, std::uint32_t nodes, std::uint32_t polygons, std::uint32_t positions,
            std::uint16_t nodeCount, std::uint16_t polygonCount, std::uint16_t positionCount)
{
    U32(bytes, 0, static_cast<std::uint32_t>(bytes.size()));
    U32(bytes, 4, nodes); U32(bytes, 8, polygons); U32(bytes, 12, positions);
    Position(bytes, 16, {1.25f, -2.5f, 3.75f}); F32(bytes, 28, 4.0f);
    U16(bytes, 32, 3); U16(bytes, 34, polygonCount); U16(bytes, 36, positionCount); U16(bytes, 38, nodeCount);
}
void Node(Bytes& bytes, std::size_t offset, std::uint16_t number, std::uint16_t parent,
          std::uint16_t child, std::uint8_t depth, std::uint16_t count, std::uint32_t references)
{
    U16(bytes, offset, number); U16(bytes, offset + 2, parent); U16(bytes, offset + 4, child);
    for (std::size_t i = 0; i != 4; ++i) U16(bytes, offset + 6 + i * 2, static_cast<std::uint16_t>(i));
    U16(bytes, offset + 14, count); U32(bytes, offset + 16, references);
    U16(bytes, offset + 20, static_cast<std::uint16_t>(0x1200u + number));
    U16(bytes, offset + 22, static_cast<std::uint16_t>(0x3400u + number));
    bytes.at(offset + 24) = depth;
    for (std::size_t i = 0; i != 7; ++i) bytes.at(offset + 25 + i) = static_cast<std::uint8_t>(0xa0u + i + number);
}
void Polygon(Bytes& bytes, std::size_t offset, const std::array<std::uint16_t, 3>& indices,
             const std::array<float, 3>& normal, std::uint32_t attribute, std::uint16_t group)
{
    for (std::size_t i = 0; i != 3; ++i) {
        U16(bytes, offset + i * 2, indices[i]); U16(bytes, offset + 6 + i * 2, 0xffff);
    }
    Position(bytes, offset + 12, normal); U32(bytes, offset + 24, attribute); U16(bytes, offset + 28, group);
    bytes.at(offset + 30) = 0x5a; bytes.at(offset + 31) = 0xc3;
}

struct Fixture {
    Bytes bytes;
    std::size_t nodes = 64, polygons = 0, positions = 0;
    std::size_t NodeAt(std::size_t i) const { return nodes + i * NodeSize; }
    std::size_t PolygonAt(std::size_t i) const { return polygons + i * PolygonSize; }
    std::size_t PositionAt(std::size_t i) const { return positions + i * PositionSize; }
};

Bytes StageRamp(bool cameraWall, bool flat = false, bool allTeams = false, bool bodyRoom = false) {
    // At the Seaside Hill locator, y = 10 + (z - 2960) / 8 across both triangles.
    const std::uint16_t polygonCount = bodyRoom ? 6 : cameraWall ? 4 : 2, vertexCount = bodyRoom ? 12 : cameraWall ? 8 : 4;
    const std::uint32_t node = HeaderSize + (cameraWall || bodyRoom ? polygonCount*2 : 0), polygons = node + NodeSize;
    const std::uint32_t vertices = polygons + polygonCount * PolygonSize;
    Bytes bytes(vertices + vertexCount * PositionSize, 0);
    Header(bytes, node, polygons, vertices, 1, polygonCount, vertexCount);
    Position(bytes, 16, {0,10,2960});
    F32(bytes, 28, 256);
    U16(bytes, node + 14, polygonCount);
    U32(bytes, node + 16, cameraWall || bodyRoom ? HeaderSize : 1u << 16);
    Polygon(bytes, polygons, {0,2,1}, {0,1,-.125f}, 0, 0);
    Polygon(bytes, polygons + PolygonSize, {0,3,2}, {0,1,-.125f}, 0, 0);
    Position(bytes, vertices, {-128,flat ? 5.0f : -6.0f,2832});
    Position(bytes, vertices + PositionSize, {128,flat ? 5.0f : -6.0f,2832});
    Position(bytes, vertices + 2 * PositionSize, {128,flat ? 5.0f : 26.0f,3088});
    Position(bytes, vertices + 3 * PositionSize, {-128,flat ? 5.0f : 26.0f,3088});
    if (allTeams) {
        Position(bytes, 16, {0,5,0});
        F32(bytes, 28, 32768);
        Position(bytes, vertices, {-8192,5,-16384});
        Position(bytes, vertices + PositionSize, {8192,5,-16384});
        Position(bytes, vertices + 2 * PositionSize, {8192,5,8192});
        Position(bytes, vertices + 3 * PositionSize, {-8192,5,8192});
    }
    if (cameraWall || bodyRoom) {
        for (std::uint16_t i = 0; i < polygonCount; ++i) U16(bytes, HeaderSize + 2 * i, i);
        Polygon(bytes, polygons + 2 * PolygonSize, {4,5,6}, {0,0,1}, 0, 0);
        Polygon(bytes, polygons + 3 * PolygonSize, {4,6,7}, {0,0,1}, 0, 0);
        const float z = bodyRoom ? 2920.f : 3015.f;
        Position(bytes, vertices + 4 * PositionSize, {-100,0,z});
        Position(bytes, vertices + 5 * PositionSize, {100,0,z});
        Position(bytes, vertices + 6 * PositionSize, {100,90,z});
        Position(bytes, vertices + 7 * PositionSize, {-100,90,z});
    }
    if (bodyRoom) {
        Polygon(bytes, polygons + 4 * PolygonSize, {8,9,10}, {0,-1,0}, 0, 0);
        Polygon(bytes, polygons + 5 * PolygonSize, {8,10,11}, {0,-1,0}, 0, 0);
        Position(bytes, vertices + 8 * PositionSize, {-128,65,2832});
        Position(bytes, vertices + 9 * PositionSize, {128,65,2832});
        Position(bytes, vertices + 10 * PositionSize, {128,65,3088});
        Position(bytes, vertices + 11 * PositionSize, {-128,65,3088});
    }
    return bytes;
}

Bytes SurfaceFixture(bool room, bool excluded = true) {
    constexpr std::uint16_t count=6, verticesCount=12;
    const std::uint32_t node=HeaderSize+count*2, polygons=node+NodeSize;
    const std::uint32_t vertices=polygons+count*PolygonSize;
    Bytes bytes = room ? StageRamp(false,true,false,true) : Bytes(vertices+verticesCount*PositionSize,0);
    if (!room) {
        Header(bytes,node,polygons,vertices,1,count,verticesCount);
        Position(bytes,16,{0,5,0}); F32(bytes,28,32768);
        U16(bytes,node+14,count); U32(bytes,node+16,HeaderSize);
        for (std::uint16_t i=0;i<count;++i) U16(bytes,HeaderSize+i*2,i);
        for (std::uint16_t plane=0;plane<3;++plane) {
            const float y=5.f+10.f*plane;
            const std::uint16_t v=plane*4;
            const std::uint32_t attribute=plane==0?0x40000000u:plane==1?2u:0x8000u;
            Polygon(bytes,polygons+plane*2*PolygonSize,{v,static_cast<std::uint16_t>(v+2),static_cast<std::uint16_t>(v+1)},
                    {0,1,0},attribute,0x8123);
            Polygon(bytes,polygons+(plane*2+1)*PolygonSize,{v,static_cast<std::uint16_t>(v+3),static_cast<std::uint16_t>(v+2)},
                    {0,1,0},attribute,0x8123);
            Position(bytes,vertices+v*PositionSize,{-8192,y,-16384});
            Position(bytes,vertices+(v+1)*PositionSize,{8192,y,-16384});
            Position(bytes,vertices+(v+2)*PositionSize,{8192,y,8192});
            Position(bytes,vertices+(v+3)*PositionSize,{-8192,y,8192});
        }
    } else {
        for (unsigned i=0;i<count;++i) {
            U32(bytes,polygons+i*PolygonSize+24,i<2?0x40000000u:excluded?0x8000u:0u);
            U16(bytes,polygons+i*PolygonSize+28,0x8123);
        }
        // A low wall still blocks a ground dash, but leaves the elevated
        // ceiling-crossing camera sight line clear for all three members.
        F32(bytes,vertices+6*PositionSize+4,20.f);
        F32(bytes,vertices+7*PositionSize+4,20.f);
    }
    return bytes;
}

// Four vertical walls with the death attribute 0x10000 at x = +-60 and z = 2900 / 3020, around the Seaside Hill
// locator. Synthetic death-surface fixture for the stage session; not original data.
Bytes DeathBox() {
    constexpr std::uint16_t count = 8, verticesCount = 16;
    const std::uint32_t node = HeaderSize + count * 2, polygons = node + NodeSize;
    const std::uint32_t vertices = polygons + count * PolygonSize;
    Bytes bytes(vertices + verticesCount * PositionSize, 0);
    Header(bytes, node, polygons, vertices, 1, count, verticesCount);
    Position(bytes, 16, {0, 5, 2960}); F32(bytes, 28, 32768);
    U16(bytes, node + 14, count); U32(bytes, node + 16, HeaderSize);
    for (std::uint16_t i = 0; i < count; ++i) U16(bytes, HeaderSize + i * 2, i);
    const std::array<std::array<std::array<float, 3>, 2>, 4> walls{{
        {{{-60, 0, 2900}, {-60, 0, 3020}}}, {{{60, 0, 2900}, {60, 0, 3020}}},
        {{{-60, 0, 2900}, {60, 0, 2900}}}, {{{-60, 0, 3020}, {60, 0, 3020}}}}};
    for (std::uint16_t w = 0; w < 4; ++w) {
        const auto& a = walls[w][0];
        const auto& b = walls[w][1];
        const std::array<float, 3> normal = a[0] == b[0] ? std::array<float, 3>{1, 0, 0} : std::array<float, 3>{0, 0, 1};
        const std::uint16_t v = w * 4;
        Position(bytes, vertices + v * PositionSize, {a[0], -1000, a[2]});
        Position(bytes, vertices + (v + 1) * PositionSize, {b[0], -1000, b[2]});
        Position(bytes, vertices + (v + 2) * PositionSize, {b[0], 1000, b[2]});
        Position(bytes, vertices + (v + 3) * PositionSize, {a[0], 1000, a[2]});
        Polygon(bytes, polygons + w * 2 * PolygonSize, {v, static_cast<std::uint16_t>(v + 1), static_cast<std::uint16_t>(v + 2)},
                normal, 0x10000u, 0);
        Polygon(bytes, polygons + (w * 2 + 1) * PolygonSize,
                {v, static_cast<std::uint16_t>(v + 2), static_cast<std::uint16_t>(v + 3)}, normal, 0x10000u, 0);
    }
    return bytes;
}

Fixture SmallFixture(bool secondLevel = false)
{
    // Three perpendicular quads: a floor, rear wall and side wall. This gives
    // the GPU smoke test visible coverage from more than one orientation.
    constexpr std::array<std::array<float, 3>, 8> positions{{
        {-4.5f,-1.5f,-3.25f}, {4.5f,-1.5f,-3.25f}, {4.5f,-1.5f,3.25f}, {-4.5f,-1.5f,3.25f},
        {4.5f,3.0f,3.25f}, {-4.5f,3.0f,3.25f}, {4.5f,3.0f,-3.25f}, {-4.5f,3.0f,-3.25f}
    }};
    constexpr std::array<std::array<std::uint16_t, 3>, 6> indices{{
        {0,2,1}, {0,3,2}, {3,4,2}, {3,5,4}, {1,4,6}, {1,2,4}
    }};
    constexpr std::array<std::array<float, 3>, 6> normals{{
        {0,1,0}, {0,1,0}, {0,0,-1}, {0,0,-1}, {-1,0,0}, {-1,0,0}
    }};
    constexpr std::array<std::uint32_t, 6> attributes{{0x00000002u,0x00010000u,0x80000001u,0x12345678u,0x00abcdefu,0x00008000u}};
    constexpr std::array<std::uint16_t, 6> groups{{0x1234,0,0x8000,0xabcd,0xffff,1}};
    const std::uint16_t nodeCount = secondLevel ? 9 : 5;
    Fixture out;
    out.polygons = out.nodes + nodeCount * NodeSize;
    out.positions = out.polygons + indices.size() * PolygonSize;
    out.bytes.resize(out.positions + positions.size() * PositionSize, 0x6d);
    Header(out.bytes, static_cast<std::uint32_t>(out.nodes), static_cast<std::uint32_t>(out.polygons),
           static_cast<std::uint32_t>(out.positions), nodeCount, static_cast<std::uint16_t>(indices.size()),
           static_cast<std::uint16_t>(positions.size()));
    // The prefix has opaque padding both before and after the even-aligned
    // external list. Repeated references are deliberate; polygon 5 is unused.
    for (std::size_t i = 0; i != 4; ++i) U16(out.bytes, 44 + i * 2, std::array<std::uint16_t,4>{0,2,2,4}[i]);
    Node(out.bytes, out.NodeAt(0), 0, 0, 1, 0, 0, 0xdeadbeefu);
    Node(out.bytes, out.NodeAt(1), 1, 0, secondLevel ? 5 : 0, 1, 1, 0xcafe8000u);
    Node(out.bytes, out.NodeAt(2), 2, 0, 0, 1, 2, 0x80028001u);
    Node(out.bytes, out.NodeAt(3), 3, 0, 0, 1, 4, 44);
    Node(out.bytes, out.NodeAt(4), 4, 0, 0, 1, 0, 0xffffffffu);
    for (std::uint16_t i = 5; i != nodeCount; ++i) Node(out.bytes, out.NodeAt(i), i, 1, 0, 2, 0, 0x11223344u);
    for (std::size_t i = 0; i != indices.size(); ++i) Polygon(out.bytes, out.PolygonAt(i), indices[i], normals[i], attributes[i], groups[i]);
    U16(out.bytes, out.PolygonAt(0) + 6, 1); U16(out.bytes, out.PolygonAt(1) + 10, 0);
    for (std::size_t i = 0; i != positions.size(); ++i) Position(out.bytes, out.PositionAt(i), positions[i]);
    return out;
}

Fixture EmptyFixture()
{
    Fixture out; out.nodes = HeaderSize; out.polygons = HeaderSize + NodeSize; out.positions = out.polygons;
    out.bytes.resize(out.positions, 0);
    Header(out.bytes, static_cast<std::uint32_t>(out.nodes), static_cast<std::uint32_t>(out.polygons),
           static_cast<std::uint32_t>(out.positions), 1, 0, 0);
    U16(out.bytes, 32, 0); F32(out.bytes, 28, 1);
    Node(out.bytes, out.nodes, 0, 0, 0, 0, 0, 0xfedcba98u);
    for (std::size_t i = 0; i != 4; ++i) U16(out.bytes, out.nodes + 6 + i * 2, 0);
    return out;
}

Fixture UnsignedFixture()
{
    // Counts and IDs straddle 0x8000 independently. Using a signed short for
    // either a position index or an external polygon ID breaks this fixture.
    constexpr std::uint16_t polygonCount = 32770, positionCount = 32771;
    Fixture out; out.nodes = 48; out.polygons = out.nodes + NodeSize;
    out.positions = out.polygons + static_cast<std::size_t>(polygonCount) * PolygonSize;
    out.bytes.resize(out.positions + static_cast<std::size_t>(positionCount) * PositionSize, 0);
    Header(out.bytes, static_cast<std::uint32_t>(out.nodes), static_cast<std::uint32_t>(out.polygons),
           static_cast<std::uint32_t>(out.positions), 1, polygonCount, positionCount);
    U16(out.bytes, 32, 0);
    U16(out.bytes, 40, 32768); U16(out.bytes, 42, 32769); U16(out.bytes, 44, 0);
    Node(out.bytes, out.nodes, 0, 0, 0, 0, 3, 40);
    for (std::size_t i = 0; i != 4; ++i) U16(out.bytes, out.nodes + 6 + i * 2, 0);
    for (std::size_t i = 0; i != polygonCount; ++i)
        Polygon(out.bytes, out.PolygonAt(i), {0,1,2}, {0,1,0}, 0x89abcdefu, 0x8123);
    Polygon(out.bytes, out.PolygonAt(32768), {32768,32769,32770}, {0.25f,-0.5f,0.75f}, 0xfedcba98u, 0xf012);
    U16(out.bytes, out.PolygonAt(0) + 6, 32768); U16(out.bytes, out.PolygonAt(32768) + 8, 32769);
    Position(out.bytes, out.PositionAt(0), {-1,0,0}); Position(out.bytes, out.PositionAt(1), {0,0,1}); Position(out.bytes, out.PositionAt(2), {1,0,0});
    Position(out.bytes, out.PositionAt(32768), {2.25f,3.5f,4.75f});
    Position(out.bytes, out.PositionAt(32769), {-2.25f,3.5f,4.75f});
    Position(out.bytes, out.PositionAt(32770), {2.25f,-3.5f,4.75f});
    return out;
}

ReadResult Read(const Bytes& bytes, Limits limits = {})
{
    return port::collision::ReadMemory(bytes.data(), bytes.size(), limits);
}
bool NoPartialResource(const ReadResult& result)
{
    const auto& resource = result.resource;
    return resource.raw_bytes.empty() && resource.positions.empty() && resource.polygons.empty() && resource.nodes.empty()
        && resource.header.file_size == 0 && resource.reference_occurrences == 0
        && resource.referenced_polygon_count == 0 && resource.deepest_node == 0;
}
void Rejected(const ReadResult& result, const std::string& name)
{
    Check(!result.ok && !result.error.empty(), name + " rejected with a diagnostic");
    Check(NoPartialResource(result), name + " leaves no partial resource");
}
void Bad(const Fixture& fixture, const std::string& name, const std::function<void(Bytes&)>& mutate)
{
    auto bytes = fixture.bytes; mutate(bytes); Rejected(Read(bytes), name);
}
void RelocateToTail(Bytes& bytes, std::size_t offsetField, std::size_t original, std::size_t length, std::size_t padding)
{
    const Bytes table(bytes.begin() + original, bytes.begin() + original + length);
    bytes.resize(bytes.size() + padding, 0x97);
    const auto relocated = static_cast<std::uint32_t>(bytes.size());
    bytes.insert(bytes.end(), table.begin(), table.end());
    U32(bytes, offsetField, relocated); U32(bytes, 0, static_cast<std::uint32_t>(bytes.size()));
}
void Throws(const std::function<void()>& action, const std::string& name)
{
    bool threw = false;
    try { action(); } catch (const std::exception&) { threw = true; }
    Check(threw, name);
}
void PutFile(const std::filesystem::path& path, const Bytes& bytes)
{
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) throw std::runtime_error("Could not open authored collision fixture.");
    if (!bytes.empty()) file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) throw std::runtime_error("Could not write authored collision fixture.");
}
class Scratch {
public:
    Scratch() : directory(std::filesystem::temp_directory_path() /
        ("heroes-authored-collision-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())))
    {
        if (!std::filesystem::create_directory(directory)) throw std::runtime_error("Could not create collision test scratch directory.");
    }
    ~Scratch()
    {
        // Only remove named files created by this test. An unexpected entry
        // prevents directory removal; cleanup never recursively deletes it.
        std::error_code ignored;
        for (const auto& file : files) std::filesystem::remove(file, ignored);
        std::filesystem::remove(directory, ignored);
    }
    std::filesystem::path Named(const std::filesystem::path& name)
    {
        const auto file = directory / name; files.push_back(file); return file;
    }
    std::filesystem::path directory;
private:
    std::vector<std::filesystem::path> files;
};

void TestValid(const Fixture& fixture, const ReadResult& result)
{
    using namespace port::collision;
    Check(result.ok, "Authored floor/wall collision decodes");
    if (!result.ok) throw std::runtime_error(result.error);
    const auto& resource = result.resource;
    Check(result.error.empty(), "Success has no error diagnostic");
    Check(resource.header.file_size == fixture.bytes.size() && resource.header.node_offset == fixture.nodes
          && resource.header.polygon_offset == fixture.polygons && resource.header.position_offset == fixture.positions,
          "Big-endian file length and all fixed-table offsets decode");
    Check(resource.header.root_center == std::array<float,3>{1.25f,-2.5f,3.75f} && resource.header.root_length == 4.0f,
          "Nontrivial big-endian root floats decode");
    Check(resource.header.max_depth == 3 && resource.deepest_node == 1, "Header depth may exceed deepest stored node");
    Check(resource.header.node_count == 5 && resource.header.polygon_count == 6 && resource.header.position_count == 8
          && resource.nodes.size() == 5 && resource.polygons.size() == 6 && resource.positions.size() == 8, "Unsigned header counts retained");
    Check(resource.positions[0] == std::array<float,3>{-4.5f,-1.5f,-3.25f}
          && resource.positions[4] == std::array<float,3>{4.5f,3.0f,3.25f}, "Big-endian positions preserve signs and fractions");
    Check(resource.bounds_min == std::array<float,3>{-4.5f,-1.5f,-3.25f}
          && resource.bounds_max == std::array<float,3>{4.5f,3.0f,3.25f}, "Bounds come from positions outside the root square");
    Check(resource.polygons[0].indices == std::array<std::uint16_t,3>{0,2,1}
          && resource.polygons[4].indices == std::array<std::uint16_t,3>{1,4,6}, "Stored polygon index order retained");
    Check(resource.polygons[0].neighbors == std::array<std::uint16_t,3>{1,0xffff,0xffff}
          && resource.polygons[1].neighbors[2] == 0, "Polygon neighbors and absent sentinel retained");
    Check(resource.polygons[4].normal == std::array<float,3>{-1,0,0}
          && resource.polygons[3].normal == std::array<float,3>{0,0,-1}, "Stored normals decoded independently of geometry");
    Check(resource.polygons[3].attribute == 0x12345678u && resource.polygons[2].attribute == 0x80000001u
          && resource.polygons[3].group == 0xabcd && resource.polygons[4].group == 0xffff, "Opaque 32-bit attributes and unsigned groups retained");
    Check(resource.polygons[0].reserved == std::array<std::uint8_t,2>{0x5a,0xc3}, "Nonzero polygon reserved bytes retained");
    Check(resource.nodes[0].number == 0 && resource.nodes[0].parent == 0 && resource.nodes[0].first_child == 1
          && resource.nodes[3].number == 3 && resource.nodes[3].parent == 0 && resource.nodes[3].depth == 1,
          "Root and four consecutive children retain tree metadata");
    Check(resource.nodes[2].neighbors == std::array<std::uint16_t,4>{0,1,2,3}
          && resource.nodes[2].grid_x == 0x1202 && resource.nodes[2].grid_z == 0x3402, "Node neighbors and big-endian grid coordinates retained");
    Check(resource.nodes[2].reserved == std::array<std::uint8_t,7>{0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,0xa8}, "All seven node reserved bytes retained");
    Check(resource.nodes[0].references.empty() && resource.nodes[4].references.empty()
          && resource.nodes[0].raw_reference_word == 0xdeadbeefu && resource.nodes[4].raw_reference_word == 0xffffffffu,
          "Zero-reference words are opaque, not external offsets");
    Check(resource.nodes[1].reference_count == 1 && resource.nodes[1].raw_reference_word == 0xcafe8000u
          && resource.nodes[1].references == std::vector<std::uint16_t>{0}, "One-reference lower 15 bits ignore marker and upper halfword");
    Check(resource.nodes[2].reference_count == 2 && resource.nodes[2].raw_reference_word == 0x80028001u
          && resource.nodes[2].references == std::vector<std::uint16_t>{1,2}, "Two inline references decode low 15 bits first and remove both markers");
    Check(resource.nodes[3].reference_count == 4 && resource.nodes[3].raw_reference_word == 44
          && resource.nodes[3].references == std::vector<std::uint16_t>{0,2,2,4}, "External big-endian reference list retains order and repetitions");
    Check(resource.reference_occurrences == 7 && resource.referenced_polygon_count == 4,
          "Occurrence and unique counts differ; repeated references and unused polygons are allowed");
    Check(resource.raw_bytes == fixture.bytes && resource.raw_bytes[40] == 0x6d && resource.raw_bytes[63] == 0x6d,
          "Raw byte copy retains every opaque padding and reserved byte");
    auto owned = fixture.bytes; const auto snapshot = Read(owned); owned[40] = 0;
    Check(snapshot.ok && snapshot.resource.raw_bytes[40] == 0x6d, "Raw byte retention owns a copy of input storage");
    auto three = fixture.bytes; U16(three, fixture.NodeAt(3) + 14, 3);
    const auto threeRefs = Read(three);
    Check(threeRefs.ok && threeRefs.resource.nodes[3].references == std::vector<std::uint16_t>{0,2,2}
          && threeRefs.resource.reference_occurrences == 6 && threeRefs.resource.referenced_polygon_count == 3,
          "Exactly three references select the external-list representation");
    auto unusual = fixture.bytes; Position(unusual, fixture.PolygonAt(0) + 12, {0.25f,-0.5f,0.75f});
    const auto storedNormal = Read(unusual);
    Check(storedNormal.ok && storedNormal.resource.polygons[0].normal == std::array<float,3>{0.25f,-0.5f,0.75f},
          "Finite nonunit stored normals remain opaque data");
    const auto deeper = SmallFixture(true); const auto deep = Read(deeper.bytes);
    Check(deep.ok && deep.resource.nodes.size() == 9 && deep.resource.deepest_node == 2
          && deep.resource.nodes[1].first_child == 5 && deep.resource.nodes[8].parent == 1,
          "A second branch level validates without requiring a full balanced tree");
    for (const auto table : std::array<std::array<std::size_t,3>,3>{{
        {4,fixture.nodes,5 * NodeSize}, {8,fixture.polygons,6 * PolygonSize}, {12,fixture.positions,8 * PositionSize}
    }}) {
        auto relocated = fixture.bytes; RelocateToTail(relocated, table[0], table[1], table[2], 0);
        const auto moved = Read(relocated);
        Check(moved.ok && moved.resource.raw_bytes == relocated && moved.resource.reference_occurrences == 7,
              "Fixed table may move to a noncanonical valid offset field " + std::to_string(table[0]));
    }
    auto relocatedList = fixture.bytes; RelocateToTail(relocatedList, fixture.NodeAt(3) + 16, 44, 8, 0);
    const auto movedList = Read(relocatedList);
    Check(movedList.ok && movedList.resource.nodes[3].references == std::vector<std::uint16_t>{0,2,2,4},
          "External lists may occupy any free aligned range, including after fixed tables");
}

void TestMalformed(const Fixture& fixture)
{
    using namespace port::collision;
    Rejected(ReadMemory(nullptr, fixture.bytes.size()), "Null nonempty input");
    Rejected(ReadMemory(nullptr, 0), "Empty null input");
    for (std::size_t size = 0; size != HeaderSize; ++size) {
        const Bytes shortHeader(fixture.bytes.begin(), fixture.bytes.begin() + size);
        Rejected(Read(shortHeader), "Header truncated at byte " + std::to_string(size));
    }
    Bad(fixture, "Declared file too short", [](Bytes& b) { U32(b, 0, static_cast<std::uint32_t>(b.size() - 1)); });
    Bad(fixture, "Declared file too long", [](Bytes& b) { U32(b, 0, static_cast<std::uint32_t>(b.size() + 1)); });
    Bad(fixture, "Trailing undeclared byte", [](Bytes& b) { b.push_back(0x77); });
    Bad(fixture, "Truncated final float", [](Bytes& b) { b.pop_back(); U32(b, 0, static_cast<std::uint32_t>(b.size())); });
    for (const std::size_t field : {4u,8u,12u}) {
        Bad(fixture, "Fixed table overlaps header at field " + std::to_string(field), [field](Bytes& b) { U32(b, field, 36); });
        Bad(fixture, "Unaligned fixed table at field " + std::to_string(field), [field](Bytes& b) { U32(b, field, 66); });
        Bad(fixture, "Huge fixed offset at field " + std::to_string(field), [field](Bytes& b) { U32(b, field, 0xfffffffcu); });
    }
    for (const auto table : std::array<std::array<std::size_t,3>,3>{{
        {4,fixture.nodes,5 * NodeSize}, {8,fixture.polygons,6 * PolygonSize}, {12,fixture.positions,8 * PositionSize}
    }}) {
        Bad(fixture, "Otherwise-valid table is misaligned at field " + std::to_string(table[0]), [table](Bytes& b) {
            RelocateToTail(b, table[0], table[1], table[2], 2);
        });
    }
    Bad(fixture, "Node and polygon table overlap", [&fixture](Bytes& b) { U32(b, 8, static_cast<std::uint32_t>(fixture.nodes + 4)); });
    Bad(fixture, "Polygon and position table overlap", [&fixture](Bytes& b) { U32(b, 12, static_cast<std::uint32_t>(fixture.polygons + 4)); });
    Bad(fixture, "Position and node table overlap", [&fixture](Bytes& b) { U32(b, 12, static_cast<std::uint32_t>(fixture.nodes)); });
    Bad(fixture, "No root node", [](Bytes& b) { U16(b, 38, 0); });
    Bad(fixture, "Inflated node count", [](Bytes& b) { U16(b, 38, 65535); });
    Bad(fixture, "Inflated polygon count", [](Bytes& b) { U16(b, 34, 65535); });
    Bad(fixture, "Inflated position count", [](Bytes& b) { U16(b, 36, 65535); });
    Bad(fixture, "Polygons without positions", [](Bytes& b) { U16(b, 36, 0); });
    Bad(fixture, "Node references without polygons", [](Bytes& b) { U16(b, 34, 0); });
    Bad(fixture, "Header depth beyond supported 16 levels", [](Bytes& b) { U16(b, 32, 16); });
    Bad(fixture, "Header depth below children", [](Bytes& b) { U16(b, 32, 0); });
    for (const std::uint32_t bits : {0x7fc12345u,0x7f800000u,0xff800000u}) {
        for (std::size_t component = 0; component != 3; ++component) {
            const auto suffix = " component " + std::to_string(component) + " bits " + std::to_string(bits);
            Bad(fixture, "Nonfinite root center" + suffix, [component,bits](Bytes& b) { U32(b, 16 + component * 4, bits); });
            Bad(fixture, "Nonfinite position" + suffix, [&fixture,component,bits](Bytes& b) { U32(b, fixture.PositionAt(1) + component * 4, bits); });
            Bad(fixture, "Nonfinite normal" + suffix, [&fixture,component,bits](Bytes& b) { U32(b, fixture.PolygonAt(1) + 12 + component * 4, bits); });
        }
        Bad(fixture, "Nonfinite root length bits " + std::to_string(bits), [bits](Bytes& b) { U32(b, 28, bits); });
    }
    Bad(fixture, "Zero root length", [](Bytes& b) { F32(b, 28, 0); });
    Bad(fixture, "Negative root length", [](Bytes& b) { F32(b, 28, -4); });
    Bad(fixture, "Negative zero root length", [](Bytes& b) { U32(b, 28, 0x80000000u); });
    for (std::size_t corner = 0; corner != 3; ++corner) {
        Bad(fixture, "Position index outside declared array corner " + std::to_string(corner), [&fixture,corner](Bytes& b) { U16(b, fixture.PolygonAt(0) + corner * 2, 8); });
        Bad(fixture, "Polygon neighbor outside table slot " + std::to_string(corner), [&fixture,corner](Bytes& b) { U16(b, fixture.PolygonAt(0) + 6 + corner * 2, 6); });
    }
    Bad(fixture, "Node number disagrees with table index", [&fixture](Bytes& b) { U16(b, fixture.NodeAt(2), 3); });
    Bad(fixture, "Root parent is nonzero", [&fixture](Bytes& b) { U16(b, fixture.NodeAt(0) + 2, 1); });
    Bad(fixture, "Root depth is nonzero", [&fixture](Bytes& b) { b.at(fixture.NodeAt(0) + 24) = 1; });
    Bad(fixture, "Parent index outside table", [&fixture](Bytes& b) { U16(b, fixture.NodeAt(2) + 2, 5); });
    Bad(fixture, "Child parent disagrees with branch", [&fixture](Bytes& b) { U16(b, fixture.NodeAt(2) + 2, 1); });
    Bad(fixture, "Child depth skips a level", [&fixture](Bytes& b) { b.at(fixture.NodeAt(2) + 24) = 2; });
    Bad(fixture, "Stored node depth exceeds supported levels", [&fixture](Bytes& b) { b.at(fixture.NodeAt(2) + 24) = 16; });
    Bad(fixture, "Incomplete four-child group", [&fixture](Bytes& b) { U16(b, fixture.NodeAt(0) + 4, 2); });
    Bad(fixture, "Child group offset outside table", [&fixture](Bytes& b) { U16(b, fixture.NodeAt(0) + 4, 65535); });
    Bad(fixture, "Unreachable nodes after root made a leaf", [&fixture](Bytes& b) { U16(b, fixture.NodeAt(0) + 4, 0); });
    for (std::size_t neighbor = 0; neighbor != 4; ++neighbor) {
        Bad(fixture, "Node neighbor outside table slot " + std::to_string(neighbor), [&fixture,neighbor](Bytes& b) { U16(b, fixture.NodeAt(1) + 6 + neighbor * 2, 5); });
    }
    Bad(fixture, "Node neighbor has no polygon-style sentinel", [&fixture](Bytes& b) { U16(b, fixture.NodeAt(1) + 6, 0xffff); });
    Bad(fixture, "Invalid single inline polygon ID", [&fixture](Bytes& b) { U32(b, fixture.NodeAt(1) + 16, 0x80000006u); });
    Bad(fixture, "Invalid first packed polygon ID", [&fixture](Bytes& b) { U32(b, fixture.NodeAt(2) + 16, 0x80028006u); });
    Bad(fixture, "Invalid second packed polygon ID", [&fixture](Bytes& b) { U32(b, fixture.NodeAt(2) + 16, 0x80068001u); });
    Bad(fixture, "External polygon ID outside table", [](Bytes& b) { U16(b, 44, 6); });
    Bad(fixture, "External polygon ID must not lose high bit", [](Bytes& b) { U16(b, 44, 0x8000); });
    Bad(fixture, "External polygon ID has no absent sentinel", [](Bytes& b) { U16(b, 44, 0xffff); });
    Bad(fixture, "Odd external reference offset", [&fixture](Bytes& b) { U32(b, fixture.NodeAt(3) + 16, 45); });
    Bad(fixture, "Otherwise-valid external list has odd alignment", [&fixture](Bytes& b) {
        RelocateToTail(b, fixture.NodeAt(3) + 16, 44, 8, 1);
    });
    Bad(fixture, "External list overlaps header", [&fixture](Bytes& b) { U32(b, fixture.NodeAt(3) + 16, 36); });
    Bad(fixture, "External list overlaps node table", [&fixture](Bytes& b) { U32(b, fixture.NodeAt(3) + 16, static_cast<std::uint32_t>(fixture.nodes)); });
    Bad(fixture, "External list overlaps polygon table", [&fixture](Bytes& b) { U32(b, fixture.NodeAt(3) + 16, static_cast<std::uint32_t>(fixture.polygons)); });
    Bad(fixture, "External list overlaps position table", [&fixture](Bytes& b) { U32(b, fixture.NodeAt(3) + 16, static_cast<std::uint32_t>(fixture.positions)); });
    Bad(fixture, "External list crosses end of file", [&fixture](Bytes& b) { U32(b, fixture.NodeAt(3) + 16, static_cast<std::uint32_t>(b.size() - 4)); });
    Bad(fixture, "External offset arithmetic cannot wrap", [&fixture](Bytes& b) { U32(b, fixture.NodeAt(3) + 16, 0xfffffffeu); });
    Bad(fixture, "External count exceeds list extent", [&fixture](Bytes& b) { U16(b, fixture.NodeAt(3) + 14, 65535); });
    const auto deep = SmallFixture(true);
    Bad(deep, "Two branches share children", [&deep](Bytes& b) { U16(b, deep.NodeAt(2) + 4, 5); });
    Bad(deep, "Descendant links to an ancestor group", [&deep](Bytes& b) { U16(b, deep.NodeAt(5) + 4, 1); });
    Bad(deep, "Branch makes itself one of its children", [&deep](Bytes& b) { U16(b, deep.NodeAt(1) + 4, 1); });
    Bad(deep, "Second-level nodes become unreachable", [&deep](Bytes& b) { U16(b, deep.NodeAt(1) + 4, 0); });
    Bad(deep, "Branch children exceed declared header depth", [](Bytes& b) { U16(b, 32, 1); });
}

void TestLimits(const Fixture& fixture)
{
    Limits limits;
    limits.max_file_bytes = fixture.bytes.size() - 1; Rejected(Read(fixture.bytes, limits), "File byte budget");
    limits = {}; limits.max_positions = 7; Rejected(Read(fixture.bytes, limits), "Position allocation budget");
    limits = {}; limits.max_polygons = 5; Rejected(Read(fixture.bytes, limits), "Polygon allocation budget");
    limits = {}; limits.max_nodes = 4; Rejected(Read(fixture.bytes, limits), "Node allocation budget");
    limits = {}; limits.max_references = 6; Rejected(Read(fixture.bytes, limits), "Total reference occurrence budget");
    limits = {}; limits.max_file_bytes = fixture.bytes.size(); limits.max_positions = 8;
    limits.max_polygons = 6; limits.max_nodes = 5; limits.max_references = 7;
    Check(Read(fixture.bytes, limits).ok, "Every exact budget boundary is inclusive");
    const auto empty = EmptyFixture(); limits = {}; limits.max_positions = 0; limits.max_polygons = 0; limits.max_references = 0;
    const auto decoded = Read(empty.bytes, limits);
    Check(decoded.ok && decoded.resource.nodes.size() == 1 && decoded.resource.positions.empty()
          && decoded.resource.polygons.empty() && decoded.resource.reference_occurrences == 0,
          "One empty root is a valid resource with zero geometry and reference budgets");
    limits.max_nodes = 0; Rejected(Read(empty.bytes, limits), "Empty resource still needs one node within budget");
    if (decoded.ok) Throws([&decoded] { (void)port::collision::MakePreviewModel(decoded.resource); }, "Empty resource is rejected by preview generation");
}

void TestUnsigned()
{
    const auto fixture = UnsignedFixture(); const auto result = Read(fixture.bytes);
    Check(result.ok, "Authored large resource with unsigned high-bit IDs decodes");
    if (!result.ok) throw std::runtime_error(result.error);
    const auto& resource = result.resource;
    Check(resource.positions.size() == 32771 && resource.polygons.size() == 32770
          && resource.polygons[32768].indices == std::array<std::uint16_t,3>{32768,32769,32770}, "High unsigned position indices retain full range");
    Check(resource.positions[32770] == std::array<float,3>{2.25f,-3.5f,4.75f}
          && resource.polygons[32768].normal == std::array<float,3>{0.25f,-0.5f,0.75f}, "High-index records still decode big-endian floats");
    Check(resource.nodes[0].references == std::vector<std::uint16_t>{32768,32769,0}
          && resource.referenced_polygon_count == 3 && resource.reference_occurrences == 3, "External IDs use all 16 unsigned bits");
    Check(resource.polygons[0].neighbors[0] == 32768 && resource.polygons[32768].neighbors[1] == 32769,
          "High unsigned polygon neighbors are valid ordinary IDs");
    Check(resource.polygons[32768].attribute == 0xfedcba98u && resource.polygons[32768].group == 0xf012,
          "High unsigned attributes and groups survive large tables");
    const auto preview = port::collision::MakePreviewModel(resource);
    Check(preview.vertices.size() == 98310 && preview.indices.size() == 98310
          && preview.vertices[32768u * 3u].position == std::array<float,3>{2.25f,3.5f,4.75f},
          "Preview expands high unsigned indices without sign extension");
    Bad(fixture, "High unsigned position index just outside array", [&fixture](Bytes& b) { U16(b, fixture.PolygonAt(32768), 32771); });
    Bad(fixture, "High unsigned external ID just outside polygon table", [](Bytes& b) { U16(b, 40, 32770); });
}

void TestPreview(const port::collision::Resource& resource)
{
    using port::collision::MakePreviewModel;
    const auto model = MakePreviewModel(resource);
    Check(model.vertices.size() == resource.polygons.size() * 3 && model.indices.size() == resource.polygons.size() * 3,
          "Diagnostic preview expands every polygon, including tree-unreferenced polygons");
    bool exactPositions = true, sequentialIndices = true, finiteColors = true, opaque = true;
    for (std::size_t polygon = 0; polygon != resource.polygons.size(); ++polygon) {
        for (std::size_t corner = 0; corner != 3; ++corner) {
            const auto index = polygon * 3 + corner;
            exactPositions = exactPositions && model.vertices[index].position == resource.positions[resource.polygons[polygon].indices[corner]];
            sequentialIndices = sequentialIndices && model.indices[index] == index;
            for (const auto channel : model.vertices[index].color) finiteColors = finiteColors && std::isfinite(channel) && channel >= 0 && channel <= 1;
            opaque = opaque && model.vertices[index].color[3] == 1;
        }
    }
    Check(exactPositions, "Preview retains raw position axes, order and scale");
    Check(sequentialIndices, "Expanded preview indices address independent triangle vertices");
    Check(finiteColors && opaque, "Authored diagnostic colors are finite opaque normalized RGBA");
    Check(model.bounds_min == resource.bounds_min && model.bounds_max == resource.bounds_max, "Preview preserves geometry bounds");
    bool meshCoverage = model.meshes.size() == 1 && !model.materials.empty();
    if (meshCoverage) meshCoverage = model.meshes[0].first_index == 0 && model.meshes[0].index_count == model.indices.size()
        && model.meshes[0].material_index < model.materials.size();
    Check(meshCoverage, "Preview has a usable material and one complete triangle mesh");
    const auto again = MakePreviewModel(resource);
    bool deterministic = again.vertices.size() == model.vertices.size(), varied = false;
    for (std::size_t i = 0; i != model.vertices.size(); ++i) {
        deterministic = deterministic && again.vertices[i].color == model.vertices[i].color;
        varied = varied || model.vertices[i].color != model.vertices[0].color;
    }
    Check(deterministic && varied, "Diagnostic coloring is deterministic and distinguishes opaque polygon metadata");
    auto attributeChange = resource; attributeChange.polygons[0].attribute ^= 1u;
    const auto attributeColor = MakePreviewModel(attributeChange);
    Check(attributeColor.vertices[0].color != model.vertices[0].color, "Authored color depends on opaque attribute bits");
    auto groupChange = resource; groupChange.polygons[0].group ^= 1u;
    const auto groupColor = MakePreviewModel(groupChange);
    Check(groupColor.vertices[0].color != model.vertices[0].color, "Authored color depends independently on opaque group value");
    auto changed = resource; changed.polygons[0].attribute = 0xffffffffu; changed.polygons[0].group = 0xffff;
    const auto opaqueBits = MakePreviewModel(changed);
    Check(opaqueBits.vertices.size() == model.vertices.size() && opaqueBits.indices == model.indices
          && opaqueBits.vertices[0].position == model.vertices[0].position,
          "Opaque surface bits do not filter triangles or implement original collision behavior");
    port::collision::Resource empty;
    Throws([&empty] { (void)MakePreviewModel(empty); }, "Caller-created empty resource cannot make a preview");
    changed = resource; changed.polygons.clear(); Throws([&changed] { (void)MakePreviewModel(changed); }, "Caller-created resource without polygons is rejected");
    changed = resource; changed.positions.clear(); Throws([&changed] { (void)MakePreviewModel(changed); }, "Caller-created resource without positions is rejected");
    for (std::size_t corner = 0; corner != 3; ++corner) {
        changed = resource; changed.polygons[0].indices[corner] = 0xffff;
        Throws([&changed] { (void)MakePreviewModel(changed); }, "Caller-created invalid preview index corner " + std::to_string(corner));
    }
    for (std::size_t component = 0; component != 3; ++component) {
        changed = resource; changed.positions[0][component] = std::numeric_limits<float>::quiet_NaN();
        Throws([&changed] { (void)MakePreviewModel(changed); }, "Caller-created nonfinite preview position component " + std::to_string(component));
    }
    changed = resource; changed.positions[0][2] = std::numeric_limits<float>::infinity();
    Throws([&changed] { (void)MakePreviewModel(changed); }, "Caller-created infinite preview position is rejected");
    changed = resource; changed.positions.resize(65536);
    Throws([&changed] { (void)MakePreviewModel(changed); }, "Caller-created preview position table exceeds serialized range");
    changed = resource; changed.polygons.resize(65536);
    Throws([&changed] { (void)MakePreviewModel(changed); }, "Caller-created preview polygon table exceeds serialized range");
}

void TestFile(const Fixture& fixture)
{
    using port::collision::ReadFile;
    Scratch scratch;
    const auto valid = scratch.Named(L"authored-\u03bb.cl"); PutFile(valid, fixture.bytes);
    const auto file = ReadFile(valid);
    Check(file.ok && file.resource.raw_bytes == fixture.bytes && file.resource.reference_occurrences == 7,
          "Binary file reader handles an authored collision and Unicode path");
    Limits limits; limits.max_file_bytes = fixture.bytes.size() - 1;
    Rejected(ReadFile(valid, limits), "File reader byte budget");
    limits = {}; limits.max_references = 6; Rejected(ReadFile(valid, limits), "File reader propagates reference budget");
    const auto empty = scratch.Named("empty.cl"); PutFile(empty, {}); Rejected(ReadFile(empty), "Zero-byte collision file");
    const auto shortFile = scratch.Named("short.cl"); PutFile(shortFile, Bytes(fixture.bytes.begin(), fixture.bytes.begin() + 19));
    Rejected(ReadFile(shortFile), "Truncated binary file");
    const auto missing = scratch.directory / "never-created.cl"; Rejected(ReadFile(missing), "Absent collision file");
    Rejected(ReadFile(scratch.directory), "Directory instead of collision file");
    std::filesystem::remove(valid); Rejected(ReadFile(valid), "Previously removed collision file");
}
} // namespace

int wmain(int argc, wchar_t* argv[])
{
    try {
        std::filesystem::path fixturePath;
        if (argc == 3 && std::wstring(argv[1]) == L"--write-death-box") { PutFile(argv[2], DeathBox()); return 0; }
        if (argc==3 && (std::wstring(argv[1])==L"--write-surface-room" || std::wstring(argv[1])==L"--write-surface-solid-room" ||
                       std::wstring(argv[1])==L"--write-surface-support")) {
            PutFile(argv[2],SurfaceFixture(std::wstring(argv[1])!=L"--write-surface-support",
                                          std::wstring(argv[1])!=L"--write-surface-solid-room"));
            return 0;
        }
        if (argc == 3 && (std::wstring(argv[1]) == L"--write-stage-ramp" ||
                          std::wstring(argv[1]) == L"--write-camera-wall" ||
                          std::wstring(argv[1]) == L"--write-camera-floor" ||
                          std::wstring(argv[1]) == L"--write-action-floor" ||
                          std::wstring(argv[1]) == L"--write-body-room")) {
            const auto option = std::wstring(argv[1]);
            PutFile(argv[2], StageRamp(option == L"--write-camera-wall",
                                     option == L"--write-camera-floor" || option == L"--write-body-room",
                                     option == L"--write-action-floor", option == L"--write-body-room"));
            return 0;
        }
        if (argc == 3 && std::wstring(argv[1]) == L"--write-fixture") fixturePath = argv[2];
        else if (argc != 1) throw std::runtime_error("Usage: collision_tests [--write-fixture|--write-stage-ramp|--write-camera-floor|--write-camera-wall|--write-action-floor file.cl]");
        const auto fixture = SmallFixture(); const auto decoded = Read(fixture.bytes);
        TestValid(fixture, decoded); TestMalformed(fixture); TestLimits(fixture);
        TestUnsigned(); TestPreview(decoded.resource); TestFile(fixture);
        if (!fixturePath.empty()) PutFile(fixturePath, fixture.bytes);
        std::cout << "Static collision host decoder: " << checks << " checks, " << failures << " failures\n";
        return failures == 0 ? 0 : 1;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
