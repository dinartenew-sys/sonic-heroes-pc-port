#pragma once

#include "port/model.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace port::native_world {

struct Limits {
    std::size_t max_file_bytes = 256u * 1024u * 1024u;
    std::size_t max_vertices = 1u * 1024u * 1024u;
    std::size_t max_triangles = 1u * 1024u * 1024u;
    std::size_t max_sectors = 65536;
    std::size_t max_planes = 65536;
    std::size_t max_materials = 65536;
    std::size_t max_display_lists = 65536;
    std::size_t max_primitives = 1u * 1024u * 1024u;
    std::size_t max_primitive_vertices = 65535;
};
struct NativeHeader {
    std::uint16_t unknown1 = 0, mesh_index = 0;
    std::uint32_t unknown2 = 0;
};
struct DecodeResult {
    bool ok = false;
    model::Model model;
    std::uint32_t flags = 0, plane_count = 0, sector_count = 0, populated_sector_count = 0;
    std::uint32_t display_list_count = 0, primitive_count = 0;
    std::uint32_t declared_vertices = 0, declared_triangles = 0;
    std::uint32_t emitted_triangles = 0, degenerate_triangles = 0;
    std::array<float, 3> inverse_world_origin{};
    std::array<float, 3> declared_bounds_min{}, declared_bounds_max{};
    std::vector<NativeHeader> native_headers;
    std::string error;
};

// New static-preview reader for the explicitly supported GameCube world subset.
// Position/color/UV arrays remain separate until indexed GX corners are expanded.
// Raw positions are preserved; unsupported native encodings fail without a model.
DecodeResult DecodeMemory(const std::uint8_t* bytes, std::size_t size, Limits limits = {});
DecodeResult DecodeFile(const std::filesystem::path& path, Limits limits = {});

} // namespace port::native_world
