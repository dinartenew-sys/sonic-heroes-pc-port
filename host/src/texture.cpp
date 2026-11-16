#include "port/texture.hpp"
#include "port/resource_stream.hpp"

#include <algorithm>
#include <array>
#include <fstream>
#include <limits>
#include <system_error>
#include <utility>

namespace port::texture {
namespace {
using Color = std::array<std::uint8_t, 4>;

DecodeResult Failure(const char* message) { return {false, {}, message}; }
std::uint16_t BE16(const std::uint8_t* p) { return static_cast<std::uint16_t>((p[0] << 8) | p[1]); }
std::uint32_t BE32(const std::uint8_t* p)
{
    return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16) |
           (static_cast<std::uint32_t>(p[2]) << 8) | p[3];
}
std::uint8_t Expand3(unsigned int n) { return static_cast<std::uint8_t>((n << 5) | (n << 2) | (n >> 1)); }
std::uint8_t Expand4(unsigned int n) { return static_cast<std::uint8_t>((n << 4) | n); }
std::uint8_t Expand5(unsigned int n) { return static_cast<std::uint8_t>((n << 3) | (n >> 2)); }
std::uint8_t Expand6(unsigned int n) { return static_cast<std::uint8_t>((n << 2) | (n >> 4)); }

Color RGB565(std::uint16_t word)
{
    return {Expand5((word >> 11) & 31), Expand6((word >> 5) & 63), Expand5(word & 31), 255};
}
Color RGB5A3(std::uint16_t word)
{
    if (word & 0x8000) return {Expand5((word >> 10) & 31), Expand5((word >> 5) & 31), Expand5(word & 31), 255};
    return {Expand4((word >> 8) & 15), Expand4((word >> 4) & 15), Expand4(word & 15), Expand3((word >> 12) & 7)};
}
Color PaletteColor(const std::uint8_t* palette, std::uint32_t index, std::uint32_t format)
{
    const auto* entry = palette + static_cast<std::size_t>(index) * 2;
    if (format == 0) return {entry[1], entry[1], entry[1], entry[0]};
    return format == 1 ? RGB565(BE16(entry)) : RGB5A3(BE16(entry));
}

struct Tile { std::uint32_t width, height, bytes; };
bool GetTile(std::uint32_t format, Tile& tile)
{
    switch (format) {
    case 0: case 8: case 14: tile = {8, 8, 32}; return true;
    case 1: case 2: case 9: tile = {8, 4, 32}; return true;
    case 3: case 4: case 5: tile = {4, 4, 32}; return true;
    case 6: tile = {4, 4, 64}; return true;
    default: return false;
    }
}
std::uint64_t LevelBytes(std::uint32_t width, std::uint32_t height, Tile tile)
{
    return ((static_cast<std::uint64_t>(width) + tile.width - 1) / tile.width) *
           ((static_cast<std::uint64_t>(height) + tile.height - 1) / tile.height) * tile.bytes;
}
bool ValidDimensions(std::uint32_t width, std::uint32_t height, Limits limits)
{
    return width != 0 && height != 0 && width <= 4096 && height <= 4096 &&
           static_cast<std::uint64_t>(width) * height <= limits.max_pixels &&
           static_cast<std::uint64_t>(width) * height <= (std::numeric_limits<std::size_t>::max)() / 4;
}
void Store(Image& image, std::uint32_t x, std::uint32_t y, const Color& color)
{
    if (x >= image.width || y >= image.height) return;
    const std::size_t offset = (static_cast<std::size_t>(y) * image.width + x) * 4;
    std::copy(color.begin(), color.end(), image.rgba.begin() + offset);
}

// Independently written GX equations. CMPR interpolation differs from PC BC1.
void CmprTile(Image& image, const std::uint8_t* data, std::uint32_t x, std::uint32_t y)
{
    for (std::uint32_t sub = 0; sub < 4; ++sub) {
        const auto* block = data + sub * 8;
        const auto first = BE16(block), second = BE16(block + 2);
        std::array<Color, 4> colors = {RGB565(first), RGB565(second), {}, {}};
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const int a = colors[0][channel], b = colors[1][channel];
            if (first > second) {
                colors[2][channel] = static_cast<std::uint8_t>((5 * a + 3 * b) / 8);
                colors[3][channel] = static_cast<std::uint8_t>((3 * a + 5 * b) / 8);
            } else {
                const auto midpoint = static_cast<std::uint8_t>(a + (b - a) / 2);
                colors[2][channel] = colors[3][channel] = midpoint;
            }
        }
        colors[2][3] = 255;
        colors[3][3] = first > second ? 255 : 0;
        for (std::uint32_t row = 0; row < 4; ++row) {
            for (std::uint32_t column = 0; column < 4; ++column) {
                const unsigned int code = (block[4 + row] >> (6 - 2 * column)) & 3;
                Store(image, x + (sub % 2) * 4 + column, y + (sub / 2) * 4 + row, colors[code]);
            }
        }
    }
}

std::string Name(const std::uint8_t* bytes)
{
    std::size_t size = 0;
    while (size < 32 && bytes[size] != 0) ++size;
    return std::string(reinterpret_cast<const char*>(bytes), size);
}
bool SupportedVersion(std::uint32_t version) { return version >= 0x31000 && version <= 0x35000; }

DecodeResult DecodeNative(const std::uint8_t* bytes, std::size_t size, Limits limits)
{
    const auto inspection = resource::InspectMemory(bytes, size, {limits.max_file_bytes, limits.max_textures + 2});
    if (!inspection.ok) return {false, {}, inspection.error};
    if (inspection.chunks.empty() || inspection.chunks[0].type != 1 ||
        !SupportedVersion(inspection.chunks[0].version)) return Failure("Native texture has no supported struct chunk.");
    for (std::size_t index = 1; index < inspection.chunks.size(); ++index)
        if (inspection.chunks[index].type != 3) return Failure("Native texture has an unsupported chunk layout.");
    const auto& structure = inspection.chunks[0];
    if (structure.payload_size < 108) return Failure("Native texture struct is shorter than its headers.");
    const auto* header = bytes + static_cast<std::size_t>(structure.header_offset) + 12;
    if (BE32(header) != 6) return Failure("Texture is not GameCube-native platform 6.");
    const auto* raster = header + 88;
    const std::uint32_t rasterFormat = BE32(raster);
    const std::uint32_t width = BE16(raster + 4), height = BE16(raster + 6);
    const std::uint32_t depth = raster[8], mipLevels = raster[9], gx = raster[10], paletteFormat = raster[11];
    if (!ValidDimensions(width, height, limits) || width > 1024 || height > 1024)
        return Failure("Native texture dimensions exceed the GameCube or host limit.");
    Tile tile{};
    if (!GetTile(gx, tile)) return Failure("Unsupported GX texture format.");
    std::uint32_t maximumLevels = 1;
    for (std::uint32_t side = (std::max)(width, height); side > 1; side >>= 1) ++maximumLevels;
    if (mipLevels == 0 || mipLevels > maximumLevels) return Failure("Invalid native texture mip count.");
    const bool paletted = (rasterFormat & 0x6000) != 0;
    std::size_t paletteBytes = 0;
    if (paletted) {
        if ((gx != 8 && gx != 9) || (gx == 8 && depth != 4) || (gx == 9 && depth != 8) || paletteFormat > 2)
            return Failure("Unsupported or inconsistent native palette format.");
        paletteBytes = static_cast<std::size_t>(1u << depth) * 2;
    } else if (gx == 8 || gx == 9) return Failure("Paletted GX pixels have no native palette.");
    const std::size_t structSize = structure.payload_size;
    if (paletteBytes > structSize - 108) return Failure("Native texture palette exceeds the struct.");
    const auto* palette = paletted ? header + 104 : nullptr;
    const std::size_t sizeOffset = 104 + paletteBytes;
    const std::uint32_t pixelBytes = BE32(header + sizeOffset);
    if (pixelBytes != structSize - sizeOffset - 4) return Failure("Native pixel byte count does not match the struct.");
    std::uint64_t expectedBytes = 0;
    std::uint32_t levelWidth = width, levelHeight = height;
    for (std::uint32_t level = 0; level < mipLevels; ++level) {
        expectedBytes += LevelBytes(levelWidth, levelHeight, tile);
        levelWidth = (std::max)(1u, levelWidth / 2);
        levelHeight = (std::max)(1u, levelHeight / 2);
    }
    if (expectedBytes != pixelBytes) return Failure("Native mip-chain size does not match padded GX tiles.");
    auto result = DecodeGxLevel(header + sizeOffset + 4, pixelBytes, width, height, gx,
                                palette, paletteBytes, paletteFormat, limits);
    if (result.ok) {
        result.image.name = Name(header + 24);
        result.image.mask = Name(header + 56);
        result.image.mip_levels = mipLevels;
    }
    return result;
}
} // namespace

DecodeResult DecodeGxLevel(const std::uint8_t* pixels, std::size_t pixelBytes,
                          std::uint32_t width, std::uint32_t height, std::uint32_t format,
                          const std::uint8_t* palette, std::size_t paletteBytes,
                          std::uint32_t paletteFormat, Limits limits)
{
    if (!ValidDimensions(width, height, limits)) return Failure("Invalid or excessive GX image dimensions.");
    Tile tile{};
    if (!GetTile(format, tile)) return Failure("Unsupported GX texture format.");
    const auto requiredBytes = LevelBytes(width, height, tile);
    if (!pixels || requiredBytes > pixelBytes || pixelBytes > limits.max_file_bytes)
        return Failure("GX base level is truncated or exceeds the input limit.");
    if (format == 8 || format == 9) {
        const std::size_t requiredPalette = format == 8 ? 32 : 512;
        if (!palette || paletteBytes < requiredPalette || paletteFormat > 2)
            return Failure("GX palette is absent, truncated or unsupported.");
    }
    Image image;
    image.width = width; image.height = height; image.gx_format = format;
    image.palette_format = paletteFormat; image.mip_levels = 1;
    image.rgba.resize(static_cast<std::size_t>(width) * height * 4);
    std::size_t sourceOffset = 0;
    for (std::uint32_t y = 0; y < height; y += tile.height) {
        for (std::uint32_t x = 0; x < width; x += tile.width) {
            const auto* data = pixels + sourceOffset;
            sourceOffset += tile.bytes;
            if (format == 14) { CmprTile(image, data, x, y); continue; }
            for (std::uint32_t row = 0; row < tile.height; ++row) {
                for (std::uint32_t column = 0; column < tile.width; ++column) {
                    const std::uint32_t index = row * tile.width + column;
                    Color color{};
                    switch (format) {
                    case 0: {
                        const auto intensity = Expand4((data[index / 2] >> ((index % 2 == 0) ? 4 : 0)) & 15);
                        color = {intensity, intensity, intensity, intensity}; break;
                    }
                    case 1: color = {data[index], data[index], data[index], data[index]}; break;
                    case 2: {
                        const auto intensity = Expand4(data[index] & 15);
                        color = {intensity, intensity, intensity, Expand4(data[index] >> 4)}; break;
                    }
                    case 3: color = {data[index * 2 + 1], data[index * 2 + 1], data[index * 2 + 1], data[index * 2]}; break;
                    case 4: color = RGB565(BE16(data + index * 2)); break;
                    case 5: color = RGB5A3(BE16(data + index * 2)); break;
                    case 6: color = {data[index * 2 + 1], data[32 + index * 2], data[33 + index * 2], data[index * 2]}; break;
                    case 8: color = PaletteColor(palette, (data[index / 2] >> ((index % 2 == 0) ? 4 : 0)) & 15, paletteFormat); break;
                    case 9: color = PaletteColor(palette, data[index], paletteFormat); break;
                    default: return Failure("Unsupported GX texture format.");
                    }
                    Store(image, x + column, y + row, color);
                }
            }
        }
    }
    return {true, std::move(image), {}};
}

DecodeResult DecodeTxdMemory(const std::uint8_t* bytes, std::size_t size,
                             std::size_t textureIndex, Limits limits)
{
    if (limits.max_textures == 0 || limits.max_textures > 65536 || size > limits.max_file_bytes)
        return Failure("Invalid texture count or file byte limit.");
    const resource::Limits chunkLimits{limits.max_file_bytes, limits.max_textures + 2};
    const auto top = resource::InspectMemory(bytes, size, chunkLimits);
    if (!top.ok) return {false, {}, top.error};
    if (top.chunks.size() != 1 || top.chunks[0].type != 0x16 || !SupportedVersion(top.chunks[0].version))
        return Failure("Expected one supported RenderWare texture dictionary.");
    const auto* dictionary = bytes + 12;
    const auto contents = resource::InspectMemory(dictionary, top.chunks[0].payload_size, chunkLimits);
    if (!contents.ok) return {false, {}, contents.error};
    if (contents.chunks.empty() || contents.chunks[0].type != 1 || contents.chunks[0].payload_size != 4)
        return Failure("Unsupported texture dictionary struct.");
    const std::uint32_t count = dictionary[12] | (static_cast<std::uint32_t>(dictionary[13]) << 8);
    if (count == 0 || count > limits.max_textures || textureIndex >= count) return Failure("Texture index or dictionary count is outside the supported range.");
    std::size_t seen = 0;
    const resource::ChunkInfo* selected = nullptr;
    for (std::size_t index = 1; index < contents.chunks.size(); ++index) {
        const auto& chunk = contents.chunks[index];
        if (chunk.type == 0x15) {
            if (seen == textureIndex) selected = &chunk;
            ++seen;
        } else if (chunk.type != 3) return Failure("Unsupported texture dictionary child chunk.");
    }
    if (seen != count || !selected) return Failure("Texture dictionary count disagrees with native chunks.");
    return DecodeNative(dictionary + static_cast<std::size_t>(selected->header_offset) + 12,
                         selected->payload_size, limits);
}

DecodeResult DecodeTxdFile(const std::filesystem::path& path, std::size_t textureIndex, Limits limits)
{
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error || size == 0 || size > limits.max_file_bytes || size > (std::numeric_limits<std::size_t>::max)())
        return Failure("Texture dictionary file is absent, empty or exceeds the byte limit.");
    std::ifstream file(path, std::ios::binary);
    if (!file) return Failure("Texture dictionary file could not be opened.");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file || file.gcount() != static_cast<std::streamsize>(bytes.size()) || file.peek() != std::char_traits<char>::eof())
        return Failure("Texture dictionary changed or could not be read completely.");
    return DecodeTxdMemory(bytes.data(), bytes.size(), textureIndex, limits);
}
} // namespace port::texture
