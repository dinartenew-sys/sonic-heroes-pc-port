#include "port/character_skin.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace port::character {
namespace {
float ReadFloat(const std::uint8_t* bytes)
{
    const std::uint32_t bits = bytes[0] | (static_cast<std::uint32_t>(bytes[1]) << 8) |
        (static_cast<std::uint32_t>(bytes[2]) << 16) | (static_cast<std::uint32_t>(bytes[3]) << 24);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    if (!std::isfinite(value)) throw std::runtime_error("Skin contains a non-finite value.");
    return value;
}
} // namespace

Skin ParseSkin(const std::uint8_t* data, std::size_t size, std::size_t vertexCount)
{
    if (!data || size < 4 || vertexCount == 0)
        throw std::runtime_error("Skin requires a header and a nonempty geometry.");
    const std::size_t boneCount = data[0];
    const std::size_t usedCount = data[1];
    const std::size_t maxWeights = data[2];
    if (usedCount == 0 || usedCount > boneCount || maxWeights == 0 || maxWeights > 4 || data[3] != 0)
        throw std::runtime_error("Skin header has unsupported bone or influence counts.");

    // Size preflight precedes allocation and pointer arithmetic, including on Win32.
    const std::size_t fixedBytes = 4 + usedCount + 64 * boneCount + 12;
    if (size < fixedBytes || (size - fixedBytes) % 20 != 0 || (size - fixedBytes) / 20 != vertexCount)
        throw std::runtime_error("Skin payload length disagrees with its vertex or bone count.");
    if (!std::all_of(data + size - 12, data + size, [](std::uint8_t b) { return b == 0; }))
        throw std::runtime_error("Skin mesh splitting is unsupported.");

    std::array<bool, 256> palette{};
    for (std::size_t i = 0; i < usedCount; ++i) {
        const auto bone = data[4 + i];
        if (bone >= boneCount || palette[bone])
            throw std::runtime_error("Skin used-bone table has an invalid or repeated index.");
        palette[bone] = true;
    }
    const auto* indices = data + 4 + usedCount;
    const auto* weights = indices + 4 * vertexCount;
    const auto* matrices = weights + 16 * vertexCount;
    Skin skin;
    skin.influences.resize(vertexCount);
    for (auto& influence : skin.influences) {
        double sum = 0;
        for (std::size_t lane = 0; lane < 4; ++lane) {
            const auto bone = *indices++;
            const float weight = ReadFloat(weights);
            weights += 4;
            if (bone >= boneCount || weight < 0 || weight > 1 ||
                (weight > 0 && (!palette[bone] || lane >= maxWeights)))
                throw std::runtime_error("Skin vertex has an invalid bone influence.");
            influence.bones[lane] = bone;
            influence.weights[lane] = weight;
            sum += weight;
        }
        if (std::abs(sum - 1.0) > 0.00001)
            throw std::runtime_error("Skin vertex weights do not sum to one.");
    }
    skin.inverse_bind.resize(boneCount);
    for (auto& matrix : skin.inverse_bind) {
        for (std::size_t row = 0; row < 4; ++row) {
            for (std::size_t column = 0; column < 3; ++column)
                matrix[3 * row + column] = ReadFloat(matrices + 4 * column);
            matrices += 16; // Fourth word holds RenderWare flags or padding.
        }
    }
    return skin;
}

} // namespace port::character
