#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace port::texture {

struct Limits {
    std::size_t max_file_bytes = 256u * 1024u * 1024u;
    std::size_t max_pixels = 16u * 1024u * 1024u;
    std::size_t max_textures = 4096;
};

struct Image {
    std::string name;
    std::string mask;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t gx_format = 0;
    std::uint32_t palette_format = 0;
    std::uint32_t mip_levels = 0;
    std::vector<std::uint8_t> rgba;
};

struct DecodeResult {
    bool ok = false;
    Image image;
    std::string error;
};

// Parses a GameCube-native RenderWare TXD and decodes the selected texture's
// base level. Original headers are read through the reconstructed chunk units.
// Unsupported pixel formats and invalid bounds fail without partial pixels.
DecodeResult DecodeTxdMemory(const std::uint8_t* bytes, std::size_t size,
                             std::size_t texture_index = 0, Limits limits = {});
DecodeResult DecodeTxdFile(const std::filesystem::path& path,
                           std::size_t texture_index = 0, Limits limits = {});

// Bounded GX base-level conversion used by the TXD reader and authored tests.
// The byte stream and optional 16-bit palette are in GameCube storage order.
DecodeResult DecodeGxLevel(const std::uint8_t* pixels, std::size_t pixel_bytes,
                          std::uint32_t width, std::uint32_t height,
                          std::uint32_t gx_format,
                          const std::uint8_t* palette = nullptr,
                          std::size_t palette_bytes = 0,
                          std::uint32_t palette_format = 0, Limits limits = {});

} // namespace port::texture
