#pragma once

#include "port/model.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace port::world {

struct Limits {
    std::size_t max_file_bytes = 256u * 1024u * 1024u;
    std::size_t max_vertices = 1u * 1024u * 1024u;
    std::size_t max_triangles = 1u * 1024u * 1024u;
    std::size_t max_sectors = 65536;
    std::size_t max_planes = 65536;
    std::size_t max_materials = 65536;
};
struct Sector {
    std::uint32_t first_vertex = 0, vertex_count = 0;
    std::uint32_t first_index = 0, index_count = 0;
    std::uint32_t material_window_base = 0;
    std::array<float, 3> bounds_min{}, bounds_max{};
};
struct DecodeResult {
    bool ok = false;
    model::Model model;
    std::uint32_t flags = 0, plane_count = 0;
    std::array<float, 3> inverse_world_origin{};
    std::array<float, 3> declared_bounds_min{}, declared_bounds_max{};
    std::vector<Sector> sectors; // includes valid empty leaves
    std::string error;
};

// New bounded host reader for standard non-native RWWorld BSP sectors.
// Serialized positions are preserved; origin metadata is exposed separately.
// This creates static preview geometry, not the original world/sector engine.
DecodeResult DecodeWorldMemory(const std::uint8_t* bytes, std::size_t size, Limits limits = {});
DecodeResult DecodeWorldFile(const std::filesystem::path& path, Limits limits = {});

} // namespace port::world
