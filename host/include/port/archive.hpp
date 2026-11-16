#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace port::archive {

struct Limits {
    std::size_t max_file_bytes = 256u * 1024u * 1024u;
    std::size_t max_output_bytes = 128u * 1024u * 1024u;
    std::size_t max_entries = 254;
};
struct Entry {
    std::uint32_t id = 0;
    std::string name;
    std::uint64_t compressed_offset = 0; // byte offset in complete ONE file
    std::uint32_t compressed_size = 0;
    std::uint32_t version = 0;
};
struct IndexResult {
    bool ok = false;
    std::uint64_t input_bytes = 0;
    std::vector<Entry> entries;
    std::string error;
};
struct ExpandResult {
    bool ok = false;
    std::vector<std::uint8_t> bytes;
    std::size_t consumed_input = 0; // includes PRS end marker, excludes alignment bytes
    std::string error;
};
struct ExtractResult {
    bool ok = false;
    Entry entry;
    std::vector<std::uint8_t> bytes;
    std::size_t consumed_input = 0;
    std::string error;
};

// Filename/index chunks use the existing reconstructed RW header reader.
// Compressed data is borrowed only for the call; no original pointers escape.
IndexResult ReadOneMemory(const std::uint8_t* bytes, std::size_t size, Limits limits = {});
IndexResult ReadOneFile(const std::filesystem::path& path, Limits limits = {});
ExtractResult ExtractOneEntryMemory(const std::uint8_t* bytes, std::size_t size,
                                    std::uint32_t id, Limits limits = {});
ExtractResult ExtractOneEntryFile(const std::filesystem::path& path,
                                  std::uint32_t id, Limits limits = {});

// Bounded host implementation of the reconstructed Expand2 bitstream rules.
// Accepts the end marker plus at most three archive-alignment bytes; it never
// executes the original unchecked 32-bit address-arithmetic routine.
ExpandResult ExpandMemory(const std::uint8_t* bytes, std::size_t size, Limits limits = {});

} // namespace port::archive
