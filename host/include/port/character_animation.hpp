#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace port::character {

struct AnimationKey {
    float time;
    std::array<float, 4> rotation; // x, y, z, w
    std::array<float, 3> translation;
};

struct Animation {
    float duration = 0;
    std::vector<std::vector<AnimationKey>> tracks; // HAnim hierarchy node order
};

Animation DecodeAnimation(const std::uint8_t* bytes, std::size_t size);
Animation LoadAnimation(const std::filesystem::path& path);

// Sample a decoded clip at a finite time, clamped to [0, duration].
// Returns local basis rows (right, up, at) followed by translation.
std::vector<std::array<float, 12>> SamplePose(const Animation& clip, float seconds);

} // namespace port::character
