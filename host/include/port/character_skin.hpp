#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace port::character {

struct Influence {
    std::array<std::uint8_t, 4> bones{};
    std::array<float, 4> weights{};
};

struct Skin {
    // Four rows of three floats: right, up, at, position. Indexed by bone slot.
    std::vector<std::array<float, 12>> inverse_bind;
    std::vector<Influence> influences;
};

// Standard non-native, unsplit geometry plugin 0x116. Throws std::runtime_error
// on malformed or unsupported payloads. The enclosing geometry owns vertexCount.
Skin ParseSkin(const std::uint8_t* data, std::size_t size, std::size_t vertexCount);

} // namespace port::character
