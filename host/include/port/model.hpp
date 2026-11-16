#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace port::model {

struct Limits {
    std::size_t max_file_bytes = 256u * 1024u * 1024u;
    std::size_t max_vertices = 1u * 1024u * 1024u;
    std::size_t max_triangles = 1u * 1024u * 1024u;
    std::size_t max_frames = 65536;
    std::size_t max_geometries = 65536;
    std::size_t max_materials = 65536;
    std::size_t max_atomics = 65536;
};

struct Vertex {
    std::array<float, 3> position{};
    std::array<float, 2> uv{};
    std::array<float, 4> color{{1, 1, 1, 1}};
};
struct Material {
    std::array<std::uint8_t, 4> color{{255, 255, 255, 255}};
    std::string texture_name;
    std::string mask_name;
    std::uint32_t filter_addressing = 0;
};
struct Mesh {
    std::uint32_t first_index = 0;
    std::uint32_t index_count = 0;
    std::uint32_t material_index = 0;
};
struct Model {
    // Atomic frame-world transforms are already applied. Indices are global.
    std::vector<Vertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<Mesh> meshes;
    std::vector<Material> materials;
    std::array<float, 3> bounds_min{};
    std::array<float, 3> bounds_max{};
    std::uint32_t frame_count = 0;
    std::uint32_t geometry_count = 0;
    std::uint32_t atomic_count = 0;
};
struct DecodeResult {
    bool ok = false;
    Model model;
    std::string error;
};

// Bounded standard (non-native), one-morph-target DFF clump reader. This is
// new host code using the reconstructed chunk reader at container boundaries.
// It returns static unlit geometry; skinning, native GX and plugin behavior
// are not implemented. Unsupported structures fail without partial output.
DecodeResult DecodeDffMemory(const std::uint8_t* bytes, std::size_t size, Limits limits = {});
DecodeResult DecodeDffFile(const std::filesystem::path& path, Limits limits = {});

} // namespace port::model
