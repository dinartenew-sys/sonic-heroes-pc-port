#include "port/native_world.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// These fixtures are authored from the public serialized-format contract.
// They contain no original game bytes and deliberately exercise attribute
// indexing independently of the decoder's output vertex deduplication.
namespace {
using Bytes = std::vector<std::uint8_t>;
using Corner = std::array<std::uint32_t, 3>; // position, color, UV indices
using Labels = std::array<std::uint32_t, 3>;
int checks = 0, failures = 0;

void Check(bool value, const std::string& message)
{
    ++checks;
    if (!value) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
void Append(Bytes& output, const Bytes& bytes) { output.insert(output.end(), bytes.begin(), bytes.end()); }
void LE32(Bytes& output, std::uint32_t value)
{
    for (unsigned int shift = 0; shift != 32; shift += 8) output.push_back(static_cast<std::uint8_t>(value >> shift));
}
void BE16(Bytes& output, std::uint32_t value)
{
    output.push_back(static_cast<std::uint8_t>(value >> 8)); output.push_back(static_cast<std::uint8_t>(value));
}
void BE32(Bytes& output, std::uint32_t value)
{
    for (int shift = 24; shift >= 0; shift -= 8) output.push_back(static_cast<std::uint8_t>(value >> shift));
}
void F32(Bytes& output, float value, bool bigEndian = false)
{
    std::uint32_t bits = 0; std::memcpy(&bits, &value, sizeof(bits));
    if (bigEndian) BE32(output, bits); else LE32(output, bits);
}
void SetLE32(Bytes& output, std::size_t at, std::uint32_t value)
{
    for (unsigned int byte = 0; byte != 4; ++byte) output.at(at + byte) = static_cast<std::uint8_t>(value >> (byte * 8));
}
void SetBE16(Bytes& output, std::size_t at, std::uint32_t value)
{
    output.at(at) = static_cast<std::uint8_t>(value >> 8); output.at(at + 1) = static_cast<std::uint8_t>(value);
}
void SetBE32(Bytes& output, std::size_t at, std::uint32_t value)
{
    for (unsigned int byte = 0; byte != 4; ++byte) output.at(at + byte) = static_cast<std::uint8_t>(value >> (24 - byte * 8));
}
std::uint32_t ReadLE32(const Bytes& input, std::size_t at)
{
    return input.at(at) | static_cast<std::uint32_t>(input.at(at + 1)) << 8 |
        static_cast<std::uint32_t>(input.at(at + 2)) << 16 | static_cast<std::uint32_t>(input.at(at + 3)) << 24;
}
std::uint32_t ReadBE32(const Bytes& input, std::size_t at)
{
    return static_cast<std::uint32_t>(input.at(at)) << 24 | static_cast<std::uint32_t>(input.at(at + 1)) << 16 |
        static_cast<std::uint32_t>(input.at(at + 2)) << 8 | input.at(at + 3);
}
void Align(Bytes& output, std::size_t alignment) { while (output.size() % alignment != 0) output.push_back(0); }
void Chunk(Bytes& output, std::uint32_t type, const Bytes& body)
{
    LE32(output, type); LE32(output, static_cast<std::uint32_t>(body.size())); LE32(output, 0x1004ffff); Append(output, body);
}
std::size_t Path(const Bytes& bytes, std::initializer_list<std::uint32_t> path)
{
    std::size_t begin = 0, end = bytes.size();
    for (const auto type : path) {
        bool found = false;
        for (std::size_t at = begin; at + 12 <= end; at += 12 + ReadLE32(bytes, at + 4)) {
            if (ReadLE32(bytes, at) == type) { begin = at + 12; end = begin + ReadLE32(bytes, at + 4); found = true; break; }
        }
        if (!found) throw std::runtime_error("Authored native-world fixture path absent.");
    }
    return begin;
}
std::array<float, 3> Position(std::uint32_t index)
{
    const auto reduced = index % 13;
    return {static_cast<float>(index), static_cast<float>(reduced * reduced % 13), static_cast<float>((index + 2) % 3)};
}
std::array<float, 2> UV(std::uint32_t index) { return {static_cast<float>(index) / 4.0f, -static_cast<float>(index) / 8.0f}; }
std::array<std::uint8_t, 4> Color(std::uint32_t index)
{
    return {static_cast<std::uint8_t>(23 + index % 201), static_cast<std::uint8_t>(255 - index % 201),
        static_cast<std::uint8_t>(77 + index % 99), static_cast<std::uint8_t>(128 + index % 100)};
}
Corner C(std::uint32_t index) { return {index, index, index}; }
struct Primitive { std::uint8_t opcode; std::vector<Corner> corners; };
struct Mesh { std::uint32_t material; std::vector<Primitive> primitives; };
struct Spec {
    std::uint32_t positions = 5, colors = 5, uvs = 5;
    std::array<std::uint8_t, 3> index_types{{2, 2, 2}};
    std::array<std::uint8_t, 3> strides{{12, 4, 8}};
    std::vector<Mesh> meshes{{0, {{0x98, {C(0), C(1), C(2), C(3)}}}}};
    std::uint32_t material_base = 0, material_count = 1;
    std::uint32_t declared_triangles = (std::numeric_limits<std::uint32_t>::max)();
    bool empty = false;
};
std::uint32_t CandidateTriangles(const Spec& spec)
{
    if (spec.empty) return 0;
    std::uint32_t count = 0;
    for (const auto& mesh : spec.meshes) for (const auto& primitive : mesh.primitives) {
        const auto vertices = static_cast<std::uint32_t>(primitive.corners.size());
        count += primitive.opcode == 0x90 ? vertices / 3 : vertices - 2;
    }
    return spec.declared_triangles == (std::numeric_limits<std::uint32_t>::max)() ? count : spec.declared_triangles;
}
std::uint32_t CornerCount(const Mesh& mesh)
{
    std::uint32_t count = 0;
    for (const auto& primitive : mesh.primitives) count += static_cast<std::uint32_t>(primitive.corners.size());
    return count;
}
Bytes NativeStruct(const Spec& spec)
{
    Bytes data;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> ranges;
    for (const auto& mesh : spec.meshes) {
        const auto start = static_cast<std::uint32_t>(data.size());
        data.push_back(0); // legal NOP before the first primitive
        for (const auto& primitive : mesh.primitives) {
            data.push_back(primitive.opcode); BE16(data, static_cast<std::uint32_t>(primitive.corners.size()));
            for (const auto& corner : primitive.corners) for (std::size_t attribute = 0; attribute != 3; ++attribute) {
                if (spec.index_types[attribute] == 2) data.push_back(static_cast<std::uint8_t>(corner[attribute]));
                else BE16(data, corner[attribute]);
            }
            data.push_back(0); // legal NOP between primitives
        }
        Align(data, 32); ranges.push_back({start, static_cast<std::uint32_t>(data.size()) - start});
    }
    std::array<std::uint32_t, 3> offsets{};
    for (std::size_t attribute = 0; attribute != 3; ++attribute) {
        offsets[attribute] = static_cast<std::uint32_t>(data.size());
        const auto count = attribute == 0 ? spec.positions : (attribute == 1 ? spec.colors : spec.uvs);
        for (std::uint32_t index = 0; index != count; ++index) {
            const auto start = data.size();
            if (attribute == 0) for (const auto value : Position(index)) F32(data, value, true);
            else if (attribute == 1) for (const auto value : Color(index)) data.push_back(value);
            else for (const auto value : UV(index)) F32(data, value, true);
            while (data.size() - start < spec.strides[attribute]) data.push_back(0xff); // poison stride padding
        }
        Align(data, 32);
    }
    Bytes native;
    LE32(native, 6); // native-data platform, distinct from texture platform IDs
    LE32(native, 12 + 8 * 3 + static_cast<std::uint32_t>(ranges.size()) * 8);
    LE32(native, static_cast<std::uint32_t>(data.size()));
    BE16(native, 0x1234); BE16(native, 0xabcd); BE32(native, 0x89abcdef); BE32(native, 3);
    constexpr std::array<std::uint8_t, 3> attributes{{9, 11, 13}};
    for (std::size_t attribute = 0; attribute != 3; ++attribute) {
        BE32(native, offsets[attribute]); native.push_back(attributes[attribute]); native.push_back(spec.strides[attribute]);
        native.push_back(spec.index_types[attribute]); native.push_back(0);
    }
    for (const auto& range : ranges) { BE32(native, range.first); BE32(native, range.second); }
    Append(native, data); return native;
}
Bytes Leaf(const Spec& spec)
{
    Bytes structure;
    LE32(structure, spec.material_base); LE32(structure, CandidateTriangles(spec)); LE32(structure, spec.empty ? 0 : spec.positions);
    for (const float value : {100000.0f, 100000.0f, 100000.0f, -100.0f, -100.0f, -100.0f}) F32(structure, value);
    LE32(structure, 0); LE32(structure, 0);
    Bytes extension, binMesh;
    LE32(binMesh, 1); LE32(binMesh, spec.empty ? 0 : static_cast<std::uint32_t>(spec.meshes.size()));
    std::uint32_t total = 0; if (!spec.empty) for (const auto& mesh : spec.meshes) total += CornerCount(mesh);
    LE32(binMesh, total);
    if (!spec.empty) for (const auto& mesh : spec.meshes) { LE32(binMesh, CornerCount(mesh)); LE32(binMesh, mesh.material); }
    Chunk(extension, 0x50e, binMesh);
    if (!spec.empty) {
        Bytes nativePlugin; Chunk(nativePlugin, 1, NativeStruct(spec)); Chunk(extension, 0x510, nativePlugin);
    }
    Bytes leaf; Chunk(leaf, 1, structure); Chunk(leaf, 3, extension); return leaf;
}
Bytes String(const std::string& text)
{
    Bytes result(text.begin(), text.end()); result.push_back(0); Align(result, 4); return result;
}
Bytes Material(std::uint32_t index)
{
    Bytes structure; LE32(structure, 0); structure.insert(structure.end(), {static_cast<std::uint8_t>(255 - index), 224, 192, 255});
    LE32(structure, 0); LE32(structure, 1); F32(structure, 1); F32(structure, 1); F32(structure, 1);
    Bytes texture, settings; LE32(settings, 0x1101); Chunk(texture, 1, settings);
    Chunk(texture, 2, String(index == 0 ? "authored_rgba_test" : "authored_native_surface_" + std::to_string(index))); Chunk(texture, 2, String("")); Chunk(texture, 3, {});
    Bytes result; Chunk(result, 1, structure); Chunk(result, 6, texture); Chunk(result, 3, {}); return result;
}
Bytes Fixture(const Spec& left = {}, const Spec* right = nullptr)
{
    const auto materialCount = right ? (std::max)(left.material_count, right->material_count) : left.material_count;
    Bytes materialHeader; LE32(materialHeader, materialCount);
    for (std::uint32_t index = 0; index != materialCount; ++index) LE32(materialHeader, 0xffffffffu);
    Bytes materials; Chunk(materials, 1, materialHeader);
    for (std::uint32_t index = 0; index != materialCount; ++index) Chunk(materials, 7, Material(index));
    Bytes worldHeader; LE32(worldHeader, right ? 0 : 1);
    F32(worldHeader, -7); F32(worldHeader, 8); F32(worldHeader, -9);
    LE32(worldHeader, CandidateTriangles(left) + (right ? CandidateTriangles(*right) : 0));
    LE32(worldHeader, (left.empty ? 0 : left.positions) + (right && !right->empty ? right->positions : 0));
    LE32(worldHeader, right ? 1 : 0); LE32(worldHeader, right ? 2 : 1); LE32(worldHeader, 0); LE32(worldHeader, 0x4101000d);
    for (const float value : {100000.0f, 100000.0f, 100000.0f, -100.0f, -100.0f, -100.0f}) F32(worldHeader, value);
    Bytes world; Chunk(world, 1, worldHeader); Chunk(world, 8, materials);
    if (right) {
        Bytes planeHeader; LE32(planeHeader, 0); F32(planeHeader, 0); LE32(planeHeader, 1); LE32(planeHeader, 1); F32(planeHeader, 0); F32(planeHeader, 0);
        Bytes plane; Chunk(plane, 1, planeHeader); Chunk(plane, 9, Leaf(left)); Chunk(plane, 9, Leaf(*right)); Chunk(world, 10, plane);
    } else Chunk(world, 9, Leaf(left));
    Chunk(world, 3, {}); Bytes result; Chunk(result, 11, world); return result;
}
struct Locations {
    std::size_t world, leaf, bin_mesh, native, descriptor, ranges, data;
    explicit Locations(const Bytes& fixture)
        : world(Path(fixture, {11, 1})), leaf(Path(fixture, {11, 9, 1})),
          bin_mesh(Path(fixture, {11, 9, 3, 0x50e})), native(Path(fixture, {11, 9, 3, 0x510, 1})),
          descriptor(native + 24), ranges(descriptor + 24), data(native + 12 + ReadLE32(fixture, native + 4)) {}
    std::size_t Array(const Bytes& fixture, std::size_t attribute) const { return data + ReadBE32(fixture, descriptor + attribute * 8); }
    std::size_t Command(const Bytes& fixture, std::size_t mesh = 0) const { return data + ReadBE32(fixture, ranges + mesh * 8) + 1; }
};
port::native_world::DecodeResult Decode(const Bytes& bytes, port::native_world::Limits limits = {})
{
    return port::native_world::DecodeMemory(bytes.data(), bytes.size(), limits);
}
void Reject(const Bytes& bytes, const std::string& message, port::native_world::Limits limits = {})
{
    const auto result = Decode(bytes, limits);
    Check(!result.ok, message);
    Check(!result.error.empty(), message + " reports a reason");
    Check(result.model.vertices.empty() && result.model.indices.empty() && result.model.meshes.empty() && result.model.materials.empty(),
        message + " returns no partial model");
}
bool Near(float actual, float expected) { return std::abs(actual - expected) < 0.00001f; }
bool Attributes(const port::model::Vertex& vertex, const Corner& corner)
{
    const auto position = Position(corner[0]); const auto uv = UV(corner[2]); const auto color = Color(corner[1]);
    for (std::size_t axis = 0; axis != 3; ++axis) if (!Near(vertex.position[axis], position[axis])) return false;
    for (std::size_t axis = 0; axis != 2; ++axis) if (!Near(vertex.uv[axis], uv[axis])) return false;
    for (std::size_t channel = 0; channel != 4; ++channel) if (!Near(vertex.color[channel], color[channel] / 255.0f)) return false;
    return true;
}
std::vector<Labels> TriangleLabels(const port::model::Model& model)
{
    std::vector<Labels> result;
    if (model.indices.size() % 3 != 0) throw std::runtime_error("Decoder returned an incomplete output triangle.");
    for (std::size_t at = 0; at != model.indices.size(); at += 3) {
        Labels labels{};
        for (std::size_t vertex = 0; vertex != 3; ++vertex) labels[vertex] = static_cast<std::uint32_t>(model.vertices.at(model.indices.at(at + vertex)).position[0]);
        // A cyclic rotation preserves a triangle's winding. This comparison
        // permits either conventional strip-emission formula without accepting
        // a reversed face.
        std::rotate(labels.begin(), std::min_element(labels.begin(), labels.end()), labels.end());
        result.push_back(labels);
    }
    return result;
}
void PutFile(const std::filesystem::path& path, const Bytes& bytes)
{
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary); file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) throw std::runtime_error("Could not write authored native-world fixture.");
}
struct TemporaryFile {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("authored-native-world-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bsp");
    ~TemporaryFile() { std::error_code ignored; std::filesystem::remove(path, ignored); }
};
} // namespace

int wmain(int argc, wchar_t* argv[])
{
    using namespace port::native_world;
    try {
        std::filesystem::path fixturePath;
        if (argc == 3 && std::wstring(argv[1]) == L"--write-fixture") fixturePath = argv[2];
        else if (argc != 1) throw std::runtime_error("Usage: native_world_tests [--write-fixture world.bsp]");

        const auto fixture = Fixture(); const Locations at(fixture); const auto decoded = Decode(fixture);
        Check(decoded.ok, "Authored native world decoded"); if (!decoded.ok) throw std::runtime_error(decoded.error);
        Check(decoded.flags == 0x4101000d && decoded.plane_count == 0 && decoded.sector_count == 1 && decoded.populated_sector_count == 1,
            "World native flags and sector counts retained");
        Check(decoded.declared_vertices == 5 && decoded.declared_triangles == 2 && decoded.display_list_count == 1 && decoded.primitive_count == 1,
            "Declared geometry and display-list counters retained separately");
        Check(decoded.emitted_triangles == 2 && decoded.degenerate_triangles == 0, "Native emitted and degenerate triangle counters correct");
        Check(TriangleLabels(decoded.model) == std::vector<Labels>{{0, 1, 2}, {1, 3, 2}}, "Triangle strip alternates winding");
        Check(decoded.native_headers.size() == 1 && decoded.native_headers[0].unknown1 == 0x1234 &&
            decoded.native_headers[0].mesh_index == 0xabcd && decoded.native_headers[0].unknown2 == 0x89abcdef,
            "Opaque native header fields preserved without signed truncation");
        Check(decoded.inverse_world_origin == std::array<float, 3>{-7, 8, -9} && decoded.model.vertices[0].position == Position(0),
            "Stored positions remain independent of inverse world origin metadata");
        Check(decoded.model.materials.size() == 1 && decoded.model.materials[0].texture_name == "authored_rgba_test",
            "Authored world material texture reference retained");
        Check(Attributes(decoded.model.vertices.at(decoded.model.indices.at(2)), C(2)), "BE position/UV and RGBA8 values decoded");

        Spec mixed; mixed.material_count = 3; mixed.material_base = 1;
        mixed.meshes = {{0, {{0x90, {{0, 2, 3}, {1, 0, 1}, {2, 1, 0}}}, {0xa0, {C(0), C(2), C(3), C(4)}}}},
                        {1, {{0x98, {C(0), C(1), C(3), C(4)}}}}};
        const auto mixedBytes = Fixture(mixed); const auto multi = Decode(mixedBytes);
        Check(multi.ok, "Multiple mesh windows, primitive types and NOP padding decoded");
        if (multi.ok) {
            Check(TriangleLabels(multi.model) == std::vector<Labels>{{0, 1, 2}, {0, 2, 3}, {0, 3, 4}, {0, 1, 3}, {1, 4, 3}},
                "Triangle list, fan and strip produce authored winding");
            Check(multi.display_list_count == 2 && multi.primitive_count == 3 && multi.emitted_triangles == 5,
                "Display-list and primitive counters describe distinct levels");
            Check(multi.model.meshes.size() == 2 && multi.model.meshes[0].material_index == 1 && multi.model.meshes[1].material_index == 2,
                "Material-window base applied to native mesh materials");
            Check(Attributes(multi.model.vertices.at(multi.model.indices.at(0)), {0, 2, 3}) &&
                Attributes(multi.model.vertices.at(multi.model.indices.at(1)), {1, 0, 1}) &&
                Attributes(multi.model.vertices.at(multi.model.indices.at(2)), {2, 1, 0}),
                "Each GX corner addresses position, color and UV independently");
        }

        Spec padded; padded.strides = {20, 8, 12}; padded.index_types = {2, 3, 2};
        const auto paddedResult = Decode(Fixture(padded)); Check(paddedResult.ok, "Mixed index widths and padded attribute strides decoded");
        if (paddedResult.ok) for (std::uint32_t index = 0; index != 4; ++index) {
            const auto found = std::find_if(paddedResult.model.vertices.begin(), paddedResult.model.vertices.end(),
                [index](const auto& vertex) { return Attributes(vertex, C(index)); });
            Check(found != paddedResult.model.vertices.end(), "Stride poison bytes do not contaminate attribute " + std::to_string(index));
        }

        Spec degenerate; degenerate.meshes = {{0, {{0x98, {C(0), C(1), C(2), C(2), C(3), C(4)}}}}};
        const auto stripped = Decode(Fixture(degenerate)); Check(stripped.ok, "Strip with repeated-index degenerates decoded");
        if (stripped.ok) {
            Check(stripped.emitted_triangles == 2 && stripped.degenerate_triangles == 2, "Repeated-index triangles dropped and counted");
            Check(TriangleLabels(stripped.model) == std::vector<Labels>{{0, 1, 2}, {2, 4, 3}}, "Strip parity advances across dropped degenerate triangles");
        }

        Spec high; high.positions = high.colors = high.uvs = 33001; high.index_types = {3, 3, 3};
        high.meshes = {{0, {{0x90, {{32768, 32770, 32800}, {32769, 32771, 32801}, {33000, 33000, 33000}}}}}};
        const auto highResult = Decode(Fixture(high)); Check(highResult.ok, "Unsigned BE16 position/color/UV indices above 32767 decoded");
        if (highResult.ok) {
            Check(TriangleLabels(highResult.model) == std::vector<Labels>{{32768, 32769, 33000}}, "High position indices remain unsigned");
            Check(Attributes(highResult.model.vertices.at(highResult.model.indices.at(0)), {32768, 32770, 32800}),
                "High color and UV indices remain unsigned");
        }
        Spec longPrimitive; longPrimitive.positions = longPrimitive.colors = longPrimitive.uvs = 300;
        longPrimitive.index_types = {3, 3, 3}; longPrimitive.meshes = {{0, {{0x98, {}}}}};
        for (std::uint32_t index = 0; index != 300; ++index) longPrimitive.meshes[0].primitives[0].corners.push_back(C(index));
        const auto longBytes = Fixture(longPrimitive); const auto longResult = Decode(longBytes);
        Check(longResult.ok, "GX command vertex count consumes both BE16 count bytes");
        if (longResult.ok) Check(longResult.emitted_triangles == 298 && TriangleLabels(longResult.model).back() == Labels{297, 299, 298},
            "Command with 300 vertices is complete and retains strip parity");

        Spec empty; empty.empty = true; Spec populated;
        const auto planeBytes = Fixture(empty, &populated); const auto planeResult = Decode(planeBytes);
        Check(planeResult.ok && planeResult.plane_count == 1 && planeResult.sector_count == 2 && planeResult.populated_sector_count == 1 &&
            planeResult.native_headers.size() == 1 && planeResult.emitted_triangles == 2,
            "Plane traversal preserves empty leaves without demanding native data");
        Spec declared; declared.declared_triangles = 9; const auto declaredResult = Decode(Fixture(declared));
        Check(declaredResult.ok && declaredResult.declared_triangles == 9 && declaredResult.emitted_triangles == 2,
            "Declared triangle metadata is distinct from optimized primitive output");

        auto bad = fixture; bad.pop_back(); Reject(bad, "Truncated world rejected");
        Check(!DecodeMemory(nullptr, fixture.size()).ok && !DecodeMemory(fixture.data(), 0).ok, "Null and empty native inputs rejected");
        bad = fixture; SetLE32(bad, 0, 16); Reject(bad, "Non-world root rejected");
        bad = fixture; SetLE32(bad, at.world + 36, 0x4001000d); Reject(bad, "Portable world cannot masquerade as native layout");
        for (const std::uint32_t family : {0x02000000u, 0x03000000u, 0x04000000u, 0x08000000u}) {
            bad = fixture; SetLE32(bad, at.world + 36, 0x4001000du | family); Reject(bad, "Other native-family flags rejected explicitly");
        }
        bad = fixture; SetLE32(bad, at.world + 36, 0x4101001d); Reject(bad, "Native normal streams rejected explicitly");
        bad = fixture; SetLE32(bad, at.world + 36, 0x4102000d); Reject(bad, "Secondary native UV streams rejected explicitly");
        bad = fixture; SetLE32(bad, at.world + 16, 3); Reject(bad, "World and leaf declared triangle totals must agree");
        bad = fixture; SetLE32(bad, at.world + 20, 6); Reject(bad, "World and leaf declared vertex totals must agree");
        bad = fixture; SetLE32(bad, at.native, 5); Reject(bad, "Unsupported native-data platform rejected");
        bad = fixture; SetLE32(bad, at.native + 4, ReadLE32(bad, at.native + 4) + 1); Reject(bad, "Native header length mismatch rejected");
        bad = fixture; SetLE32(bad, at.native + 8, 0xffffffffu); Reject(bad, "Native data length cannot escape struct bounds");
        bad = fixture; SetLE32(bad, at.native + 8, ReadLE32(bad, at.native + 8) - 1); Reject(bad, "Undeclared native data tail rejected");
        bad = fixture; SetBE32(bad, at.native + 20, 0xffffffffu); Reject(bad, "Descriptor count bounded before allocation");
        bad = fixture; SetBE32(bad, at.descriptor, 0xffffffffu); Reject(bad, "Attribute data offset outside blob rejected");
        bad = fixture; SetBE32(bad, at.descriptor, 1); Reject(bad, "Attribute array cannot start inside a display list");
        bad = fixture; SetBE32(bad, at.descriptor + 8, ReadBE32(bad, at.descriptor)); Reject(bad, "Ambiguous shared attribute-array starts rejected");
        bad = fixture; bad[at.descriptor + 8 + 4] = 9; Reject(bad, "Duplicate position declaration rejected");
        bad = fixture; bad[at.descriptor + 4] = 10; Reject(bad, "Unimplemented normal declaration rejected explicitly");
        for (const auto& item : std::array<std::pair<std::size_t, std::uint8_t>, 3>{{
            {0u, static_cast<std::uint8_t>(11)}, {1u, static_cast<std::uint8_t>(3)}, {2u, static_cast<std::uint8_t>(7)}}}) {
            bad = fixture; bad[at.descriptor + item.first * 8 + 5] = item.second; Reject(bad, "Attribute stride smaller than component width rejected");
        }
        bad = fixture; bad[at.descriptor + 6] = 1; Reject(bad, "Direct attributes outside indexed subset rejected");
        bad = fixture; bad[at.descriptor + 7] = 1; Reject(bad, "Unimplemented descriptor format byte rejected");
        bad = fixture; SetBE32(bad, at.ranges, ReadLE32(bad, at.native + 8)); Reject(bad, "Display-list offset outside blob rejected");
        bad = fixture; SetBE32(bad, at.ranges + 4, 0xffffffffu); Reject(bad, "Display-list size overflow rejected");
        bad = mixedBytes; const Locations mixedAt(bad); SetBE32(bad, mixedAt.ranges + 8, ReadBE32(bad, mixedAt.ranges));
        Reject(bad, "Overlapping display-list ranges rejected");
        bad = fixture; SetBE32(bad, at.ranges + 4, 2); Reject(bad, "Truncated display-list command header rejected");
        for (const std::uint8_t opcode : {static_cast<std::uint8_t>(0x99), static_cast<std::uint8_t>(0xa8), static_cast<std::uint8_t>(0xff)}) {
            bad = fixture; bad[at.Command(bad)] = opcode; Reject(bad, "Unsupported opcode or nonzero VAT rejected");
        }
        bad = fixture; SetBE16(bad, at.Command(bad) + 1, 0xffff); Reject(bad, "Display-list corner count cannot overrun command window");
        bad = fixture; SetBE16(bad, at.Command(bad) + 1, 2); Reject(bad, "Strip with fewer than three vertices rejected");
        bad = fixture; bad[at.Command(bad)] = 0x90; Reject(bad, "Triangle-list corner count must be divisible by three");
        bad = fixture; bad[at.Command(bad) + 3] = 255; Reject(bad, "Position index outside attribute window rejected");
        bad = fixture; bad[at.Command(bad) + 4] = 255; Reject(bad, "Color index outside attribute window rejected");
        bad = fixture; bad[at.Command(bad) + 5] = 255; Reject(bad, "UV index outside attribute window rejected");
        bad = fixture; SetBE32(bad, at.Array(bad, 0), 0x7f800000); Reject(bad, "Nonfinite BE position rejected");
        bad = fixture; SetBE32(bad, at.Array(bad, 2), 0x7fc00000); Reject(bad, "Nonfinite BE UV rejected");
        bad = fixture; SetLE32(bad, at.bin_mesh + 16, 1); Reject(bad, "Native mesh material outside world table rejected");
        bad = fixture; SetLE32(bad, at.leaf, 0xffffffffu); Reject(bad, "Material-window base cannot overflow into table");
        bad = fixture; SetLE32(bad, at.leaf + 12, 0x7f800000); Reject(bad, "Nonfinite sector bounds rejected");

        Limits limits; limits.max_file_bytes = fixture.size() - 1; Reject(fixture, "Input byte budget enforced", limits);
        limits = {}; limits.max_vertices = 4; Reject(fixture, "Declared vertex budget enforced", limits);
        limits = {}; limits.max_triangles = 1; Reject(fixture, "Triangle budget enforced", limits);
        Spec underdeclared; underdeclared.declared_triangles = 1;
        limits = {}; limits.max_triangles = 1; Reject(Fixture(underdeclared), "Native candidate-triangle budget independent of declared total", limits);
        Spec degenerateBudget = degenerate; degenerateBudget.declared_triangles = 2;
        limits = {}; limits.max_triangles = 3; Reject(Fixture(degenerateBudget), "Dropped connectors consume candidate-triangle budget", limits);
        limits = {}; limits.max_sectors = 1; Reject(planeBytes, "Sector budget enforced", limits);
        limits = {}; limits.max_planes = 0; Reject(planeBytes, "Plane budget enforced", limits);
        limits = {}; limits.max_materials = 2; Reject(mixedBytes, "Material budget enforced", limits);
        limits = {}; limits.max_display_lists = 1; Reject(mixedBytes, "Aggregate display-list budget enforced", limits);
        limits = {}; limits.max_primitives = 2; Reject(mixedBytes, "Aggregate primitive budget enforced", limits);
        limits = {}; limits.max_primitive_vertices = 299; Reject(longBytes, "Per-command vertex budget enforced", limits);
        Spec split; split.meshes = {{0, {{0x90, {{0, 0, 0}, {1, 1, 1}, {2, 2, 2}, {0, 3, 3}, {1, 4, 4}, {3, 0, 0}}}}}};
        const auto splitBytes = Fixture(split); Check(Decode(splitBytes).ok, "Attribute seams may produce more vertices than declared positions");
        limits = {}; limits.max_vertices = 5; Reject(splitBytes, "Expanded attribute-tuple vertex budget enforced", limits);

        TemporaryFile temporary; PutFile(temporary.path, fixture);
        Check(DecodeFile(temporary.path).ok, "Native file API decodes authored fixture");
        limits = {}; limits.max_file_bytes = fixture.size() - 1;
        Check(!DecodeFile(temporary.path, limits).ok, "Native file API enforces byte budget before read");
        std::filesystem::remove(temporary.path); Check(!DecodeFile(temporary.path).ok, "Absent native world file rejected");
        if (!fixturePath.empty()) PutFile(fixturePath, fixture);
        std::cout << "Native RWWorld host decoder: " << checks << " checks, " << failures << " failures\n";
        return failures == 0 ? 0 : 1;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
