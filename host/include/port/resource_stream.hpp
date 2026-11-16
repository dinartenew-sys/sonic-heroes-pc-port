#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace port::resource {

struct Limits {
    std::size_t max_bytes = 256u * 1024u * 1024u;
    std::size_t max_chunks = 65536;
};

struct ChunkInfo {
    std::uint64_t header_offset = 0;
    std::uint32_t type = 0;
    std::uint32_t payload_size = 0;
    std::uint32_t version = 0;
    std::uint32_t build = 0;
    bool is_complex = false;
};

struct Inspection {
    bool ok = false;
    std::uint64_t input_bytes = 0;
    std::vector<ChunkInfo> chunks;
    std::string error;
};

struct FindResult {
    bool ok = false;
    bool found = false;
    ChunkInfo chunk;
    std::int32_t source_error = 0;
    std::string error;
};

// Top-level RenderWare chunks only: does not decompress or decode payloads.
// Input is borrowed for this call. Invalid input never returns a partial list.
Inspection InspectMemory(const std::uint8_t* bytes, std::size_t size, Limits limits = {});
Inspection InspectFile(const std::filesystem::path& path, Limits limits = {});

// Runs the reconstructed find/version policy after validating all chunk bounds.
// A missing type is ok=true/found=false. An unsupported version is a failure;
// source_error may also record the original function's nonfatal old-version warning.
FindResult FindFirstMemory(const std::uint8_t* bytes, std::size_t size,
                          std::uint32_t type, Limits limits = {});

} // namespace port::resource
