#pragma once

#include <array>
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

namespace port::scene {
struct Object {
    std::string name;
    std::filesystem::path model_path;
    std::filesystem::path texture_path;
    std::array<float, 3> translation{};
    std::array<float, 3> rotation_degrees{};
    float scale = 1;
};
struct Scene { std::vector<Object> objects; };
struct Limits {
    std::size_t max_file_bytes = 1024u * 1024u;
    std::size_t max_objects = 64;
};
struct LoadResult { bool ok = false; Scene scene; std::string error; };

// Authored host preview manifests, not the game's SET/world resource format.
LoadResult LoadFile(const std::filesystem::path& path, Limits limits = {});

// Uniform scale, then X/Y/Z Euler rotations in degrees, then translation.
// On invalid input or overflow output remains unchanged.
bool TransformPosition(const Object& object, const std::array<float, 3>& input,
                       std::array<float, 3>& output) noexcept;
} // namespace port::scene
