#include "port/collision.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace port::collision {
namespace {
[[noreturn]] void Fail(const char* message) { throw std::runtime_error(message); }
std::uint16_t Half(const std::uint8_t* p) { return static_cast<std::uint16_t>((static_cast<std::uint32_t>(p[0]) << 8) | p[1]); }
std::uint32_t Word(const std::uint8_t* p) { return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16) | (static_cast<std::uint32_t>(p[2]) << 8) | p[3]; }
float Float(const std::uint8_t* p) {
    static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559, "Collision float32 format");
    const auto bits = Word(p); float value; std::memcpy(&value, &bits, 4);
    if (!std::isfinite(value)) { Fail("Collision resource contains a non-finite float."); } return value;
}
std::array<float, 3> Vector(const std::uint8_t* p) { return {Float(p), Float(p + 4), Float(p + 8)}; }
struct Range { std::uint64_t begin = 0, end = 0; };
bool Overlap(Range first, Range second) { return first.begin < first.end && second.begin < second.end && first.begin < second.end && second.begin < first.end; }
Range Table(std::uint32_t offset, std::uint16_t count, std::uint32_t stride, std::size_t bytes) {
    const std::uint64_t end = static_cast<std::uint64_t>(offset) + static_cast<std::uint64_t>(count) * stride;
    if (offset < 40 || offset % 4 || end > bytes) { Fail("Collision table offset, alignment or extent is invalid."); }
    return {offset, end};
}
Resource Read(const std::uint8_t* bytes, std::size_t size, Limits limits) {
    if (limits.max_positions > 65535 || limits.max_polygons > 65535 || limits.max_nodes == 0 || limits.max_nodes > 65535) {
        Fail("Collision count limits exceed the serialized range.");
    }
    if (!bytes || size < 40 || size > limits.max_file_bytes) { Fail("Collision input is absent, truncated or over its byte budget."); }
    Resource result; auto& header = result.header;
    header.file_size = Word(bytes); header.node_offset = Word(bytes + 4);
    header.polygon_offset = Word(bytes + 8); header.position_offset = Word(bytes + 12);
    header.root_center = Vector(bytes + 16); header.root_length = Float(bytes + 28);
    header.max_depth = Half(bytes + 32); header.polygon_count = Half(bytes + 34);
    header.position_count = Half(bytes + 36); header.node_count = Half(bytes + 38);
    if (header.file_size != size || header.root_length <= 0 || header.max_depth > 15 || header.node_count == 0 ||
        header.position_count > limits.max_positions || header.polygon_count > limits.max_polygons || header.node_count > limits.max_nodes) {
        Fail("Collision header length, root metadata or declared counts are invalid.");
    }
    const auto nodeTable = Table(header.node_offset, header.node_count, 32, size);
    const auto polyTable = Table(header.polygon_offset, header.polygon_count, 32, size);
    const auto positionTable = Table(header.position_offset, header.position_count, 12, size);
    if (Overlap(nodeTable, polyTable) || Overlap(nodeTable, positionTable) || Overlap(polyTable, positionTable)) {
        Fail("Collision fixed tables overlap.");
    }
    result.positions.reserve(header.position_count); result.polygons.reserve(header.polygon_count); result.nodes.reserve(header.node_count);
    for (std::size_t index = 0; index < header.position_count; ++index) {
        const auto position = Vector(bytes + header.position_offset + index * 12);
        if (index == 0) { result.bounds_min = result.bounds_max = position; }
        for (std::size_t axis = 0; axis < 3; ++axis) {
            result.bounds_min[axis] = (std::min)(result.bounds_min[axis], position[axis]);
            result.bounds_max[axis] = (std::max)(result.bounds_max[axis], position[axis]);
        }
        result.positions.push_back(position);
    }
    for (std::size_t index = 0; index < header.polygon_count; ++index) {
        const auto* record = bytes + header.polygon_offset + index * 32; Polygon polygon;
        for (std::size_t corner = 0; corner < 3; ++corner) {
            polygon.indices[corner] = Half(record + corner * 2); polygon.neighbors[corner] = Half(record + 6 + corner * 2);
            if (polygon.indices[corner] >= header.position_count ||
                (polygon.neighbors[corner] != 0xffffu && polygon.neighbors[corner] >= header.polygon_count)) {
                Fail("Collision polygon position or neighbor index is out of range.");
            }
        }
        polygon.normal = Vector(record + 12); polygon.attribute = Word(record + 24); polygon.group = Half(record + 28);
        std::copy_n(record + 30, 2, polygon.reserved.begin()); result.polygons.push_back(polygon);
    }
    std::vector<bool> referenced(header.polygon_count, false);
    for (std::size_t index = 0; index < header.node_count; ++index) {
        const auto* record = bytes + header.node_offset + index * 32; Node node;
        node.number = Half(record); node.parent = Half(record + 2); node.first_child = Half(record + 4);
        for (std::size_t neighbor = 0; neighbor < 4; ++neighbor) {
            node.neighbors[neighbor] = Half(record + 6 + neighbor * 2);
            if (node.neighbors[neighbor] >= header.node_count) { Fail("Collision node neighbor index is invalid."); }
        }
        node.reference_count = Half(record + 14); node.raw_reference_word = Word(record + 16);
        node.grid_x = Half(record + 20); node.grid_z = Half(record + 22); node.depth = record[24];
        std::copy_n(record + 25, 7, node.reserved.begin());
        if (node.number != index || node.parent >= header.node_count || node.depth > header.max_depth ||
            (node.first_child != 0 && static_cast<std::uint32_t>(node.first_child) + 3 >= header.node_count)) {
            Fail("Collision node number, parent, depth or child range is invalid.");
        }
        if (node.reference_count > limits.max_references - result.reference_occurrences) { Fail("Collision polygon-reference budget exceeded."); }
        Range list;
        if (node.reference_count >= 3) {
            list = {node.raw_reference_word, static_cast<std::uint64_t>(node.raw_reference_word) + node.reference_count * 2ull};
            if (list.begin < 40 || list.begin % 2 || list.end > size || Overlap(list, nodeTable) || Overlap(list, polyTable) || Overlap(list, positionTable)) {
                Fail("Collision external reference list overlaps a fixed table or exceeds its input.");
            }
        }
        node.references.reserve(node.reference_count);
        for (std::size_t ref = 0; ref < node.reference_count; ++ref) {
            const auto polygon = node.reference_count < 3 ? static_cast<std::uint16_t>((node.raw_reference_word >> (ref * 16)) & 0x7fffu) :
                Half(bytes + static_cast<std::size_t>(list.begin) + ref * 2);
            if (polygon >= header.polygon_count) { Fail("Collision node polygon reference is invalid."); }
            if (!referenced[polygon]) { referenced[polygon] = true; ++result.referenced_polygon_count; }
            node.references.push_back(polygon);
        }
        result.reference_occurrences += node.reference_count;
        result.deepest_node = (std::max)(result.deepest_node, node.depth); result.nodes.push_back(std::move(node));
    }
    if (result.nodes[0].parent != 0 || result.nodes[0].depth != 0) { Fail("Collision root node metadata is invalid."); }
    std::vector<bool> visited(header.node_count, false); std::vector<std::uint16_t> pending{0};
    std::size_t visitedCount = 0;
    while (!pending.empty()) {
        const auto index = pending.back(); pending.pop_back();
        if (visited[index]) { Fail("Collision child graph contains a cycle or shared branch."); }
        visited[index] = true; ++visitedCount; const auto& node = result.nodes[index];
        if (node.first_child == 0) { continue; }
        for (std::uint16_t child = 0; child < 4; ++child) {
            const auto next = static_cast<std::uint16_t>(node.first_child + child);
            if (result.nodes[next].parent != index || result.nodes[next].depth != static_cast<unsigned int>(node.depth) + 1) {
                Fail("Collision child parent or depth disagrees with its branch.");
            }
            pending.push_back(next);
        }
    }
    if (visitedCount != result.nodes.size()) { Fail("Collision node table contains unreachable branches."); }
    result.raw_bytes.assign(bytes, bytes + size); return result;
}
} // namespace
ReadResult ReadMemory(const std::uint8_t* bytes, std::size_t size, Limits limits) {
    try { return {true, Read(bytes, size, limits), {}}; }
    catch (const std::exception& error) { return {false, {}, error.what()}; }
}
ReadResult ReadFile(const std::filesystem::path& path, Limits limits) {
    try {
        std::error_code error; const auto size = std::filesystem::file_size(path, error);
        if (error || size < 40 || size > limits.max_file_bytes || size > (std::numeric_limits<std::size_t>::max)()) { Fail("Collision file is absent, truncated or over its byte budget."); }
        std::ifstream input(path, std::ios::binary); if (!input) { Fail("Collision file could not be opened."); }
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
        input.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!input || input.gcount() != static_cast<std::streamsize>(bytes.size()) || input.peek() != std::char_traits<char>::eof()) { Fail("Collision file changed or could not be read completely."); }
        return ReadMemory(bytes.data(), bytes.size(), limits);
    } catch (const std::exception& error) { return {false, {}, error.what()}; }
}
model::Model MakePreviewModel(const Resource& resource) {
    if (resource.positions.empty() || resource.positions.size() > 65535 || resource.polygons.empty() || resource.polygons.size() > 65535) { Fail("Collision diagnostic needs bounded nonempty geometry."); }
    model::Model model; model.vertices.reserve(resource.polygons.size() * 3); model.indices.reserve(resource.polygons.size() * 3);
    for (const auto& polygon : resource.polygons) {
        const std::uint32_t colorBits = polygon.attribute * 2654435761u + polygon.group * 2246822519u;
        for (auto index : polygon.indices) {
            if (index >= resource.positions.size()) { Fail("Collision diagnostic polygon index is invalid."); }
            model::Vertex vertex; vertex.position = resource.positions[index];
            for (std::size_t axis = 0; axis < 3; ++axis) {
                if (!std::isfinite(vertex.position[axis])) { Fail("Collision diagnostic position is non-finite."); }
                vertex.color[axis] = .25f + ((colorBits >> (axis * 8)) & 255u) / 340.0f;
                if (model.vertices.empty()) { model.bounds_min[axis] = model.bounds_max[axis] = vertex.position[axis]; }
                else {
                    model.bounds_min[axis] = (std::min)(model.bounds_min[axis], vertex.position[axis]);
                    model.bounds_max[axis] = (std::max)(model.bounds_max[axis], vertex.position[axis]);
                }
            }
            model.indices.push_back(static_cast<std::uint32_t>(model.vertices.size())); model.vertices.push_back(vertex);
        }
    }
    model.materials.emplace_back(); model.meshes.push_back({0, static_cast<std::uint32_t>(model.indices.size()), 0}); return model;
}
} // namespace port::collision
