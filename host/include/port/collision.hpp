#pragma once

#include "port/model.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace port::collision {
struct Limits {
    std::size_t max_file_bytes = 64u * 1024u * 1024u;
    std::size_t max_positions = 65535, max_polygons = 65535, max_nodes = 65535;
    std::size_t max_references = 1024u * 1024u;
};
struct Header {
    std::uint32_t file_size = 0, node_offset = 0, polygon_offset = 0, position_offset = 0;
    std::array<float, 3> root_center{};
    float root_length = 0;
    std::uint16_t max_depth = 0, polygon_count = 0, position_count = 0, node_count = 0;
};
struct Polygon {
    std::array<std::uint16_t, 3> indices{}, neighbors{};
    std::array<float, 3> normal{};
    std::uint32_t attribute = 0;
    std::uint16_t group = 0;
    std::array<std::uint8_t, 2> reserved{};
};
struct Node {
    std::uint16_t number = 0, parent = 0, first_child = 0;
    std::array<std::uint16_t, 4> neighbors{};
    std::uint16_t reference_count = 0;
    std::uint32_t raw_reference_word = 0;
    std::uint16_t grid_x = 0, grid_z = 0;
    std::uint8_t depth = 0;
    std::array<std::uint8_t, 7> reserved{};
    std::vector<std::uint16_t> references;
};
struct Resource {
    Header header;
    std::vector<std::array<float, 3>> positions;
    std::vector<Polygon> polygons;
    std::vector<Node> nodes;
    // Retain every original byte, including opaque list padding and reserved
    // words. Full dumps contain original data and must remain local.
    std::vector<std::uint8_t> raw_bytes;
    std::array<float, 3> bounds_min{}, bounds_max{};
    std::size_t reference_occurrences = 0, referenced_polygon_count = 0;
    std::uint8_t deepest_node = 0;
};
struct ReadResult { bool ok = false; Resource resource; std::string error; };

// Bounded big-endian serialization reader. No original collision queries,
// surface responses, native pointers or object registration are executed.
ReadResult ReadMemory(const std::uint8_t* bytes, std::size_t size, Limits limits = {});
ReadResult ReadFile(const std::filesystem::path& path, Limits limits = {});

// Raw-position triangle diagnostic, with authored colors derived from opaque
// attribute/group values. Does not implement original materials or collision.
// Throws on invalid caller-created resource geometry.
model::Model MakePreviewModel(const Resource& resource);
} // namespace port::collision
