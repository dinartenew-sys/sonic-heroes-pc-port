#include "port/resource_stream.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <limits>
#include <mutex>
#include <system_error>

#pragma push_macro("NULL")
#undef NULL
#include "game/rw_stream_chunk.h"
#pragma pop_macro("NULL")

#if !defined(_WIN32) || !(defined(_M_IX86) || defined(_M_X64))
#error The stream adapter requires a little-endian Windows x86 or x64 target.
#endif
static_assert(sizeof(u32) == 4, "RenderWare chunk headers contain 32-bit words");

// Host-only opaque stream. The unchanged header units use read/skip functions,
// not retail RwStream fields; this deliberately does not pretend to be its ABI.
struct RwStream {
    const std::uint8_t* bytes;
    std::size_t size;
    std::size_t position = 0;
    bool failed = false;
};

extern "C" s32 fn_80192F38(RwStream*, u32, u32*, u32*);

namespace {
std::mutex g_parserMutex;
RwError g_lastError = {};

port::resource::ChunkInfo LastChunk(std::size_t offset)
{
    return {static_cast<std::uint64_t>(offset), lbl_80290400.type,
            lbl_80290400.size, lbl_80290400.version, lbl_80290400.build,
            lbl_80290400.unk10 != 0};
}

port::resource::Inspection InspectUnlocked(const std::uint8_t* bytes, std::size_t size,
                                          port::resource::Limits limits)
{
    port::resource::Inspection result;
    result.input_bytes = static_cast<std::uint64_t>(size);
    auto fail = [&result](const char* error) {
        result.chunks.clear();
        result.error = error;
        return result;
    };
    if (!bytes || size == 0) return fail("Resource is empty or its input pointer is null.");
    if (size > limits.max_bytes || size > (std::numeric_limits<u32>::max)())
        return fail("Resource exceeds the configured byte limit.");
    if (limits.max_chunks == 0) return fail("Chunk limit must be nonzero.");

    RwStream stream{bytes, size};
    g_lastError = {};
    while (stream.position < size) {
        if (result.chunks.size() == limits.max_chunks)
            return fail("Resource exceeds the configured chunk limit.");
        const std::size_t offset = stream.position;
        u32 type = 0, payloadSize = 0, version = 0, build = 0;
        if (!fn_80192D88(&stream, &type, &payloadSize, &version, &build) || stream.failed)
            return fail("Resource has a truncated chunk header.");
        if (static_cast<std::size_t>(payloadSize) > size - stream.position)
            return fail("Chunk payload exceeds the remaining input.");
        result.chunks.push_back(LastChunk(offset));
        if (!fn_80197D70(&stream, payloadSize) || stream.failed)
            return fail("Chunk payload cannot be skipped safely.");
    }
    result.ok = true;
    return result;
}
} // namespace

extern "C" {

// Bounded host read and skip replace the platform/engine stream services.
u32 fn_801979AC(RwStream* stream, void* buffer, u32 length)
{
    if (!stream || stream->position > stream->size || (!buffer && length != 0)) {
        if (stream) stream->failed = true;
        return 0;
    }
    const std::size_t count = (std::min)(static_cast<std::size_t>(length),
                                       stream->size - stream->position);
    if (count != 0) std::memcpy(buffer, stream->bytes + stream->position, count);
    stream->position += count;
    if (count != length) stream->failed = true;
    return static_cast<u32>(count);
}

u32 fn_80197D70(RwStream* stream, u32 length)
{
    if (!stream || stream->position > stream->size ||
        static_cast<std::size_t>(length) > stream->size - stream->position) {
        if (stream) stream->failed = true;
        return 0;
    }
    stream->position += length;
    return 1;
}

// RenderWare header words are serialized little-endian. Retail's unconditional
// byte swap is appropriate on GameCube; Windows x86 and x64 have the required order.
void* fn_80193270(void* memory, unsigned int) { return memory; }

// Metadata inspection needs a local error sink, not a running RenderWare engine.
s32 fn_8019408C(s32 code, ...) { return code; }
RwError* fn_80193FE8(RwError* error)
{
    if (error) g_lastError = *error;
    return error;
}
} // extern "C"

namespace port::resource {

Inspection InspectMemory(const std::uint8_t* bytes, std::size_t size, Limits limits)
{
    const std::lock_guard<std::mutex> lock(g_parserMutex);
    return InspectUnlocked(bytes, size, limits);
}

Inspection InspectFile(const std::filesystem::path& path, Limits limits)
{
    std::error_code error;
    const std::uintmax_t size = std::filesystem::file_size(path, error);
    if (error) return {false, 0, {}, "Resource file size could not be read."};
    if (size == 0 || size > limits.max_bytes || size > (std::numeric_limits<u32>::max)())
        return {false, static_cast<std::uint64_t>(size), {}, "Resource file size is outside configured bounds."};
    std::ifstream file(path, std::ios::binary);
    if (!file) return {false, static_cast<std::uint64_t>(size), {}, "Resource file could not be opened."};
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (file.gcount() != static_cast<std::streamsize>(bytes.size()) || !file)
        return {false, static_cast<std::uint64_t>(size), {}, "Resource file changed or could not be read completely."};
    if (file.peek() != std::char_traits<char>::eof())
        return {false, static_cast<std::uint64_t>(size), {}, "Resource file grew during inspection."};
    return InspectMemory(bytes.data(), bytes.size(), limits);
}

FindResult FindFirstMemory(const std::uint8_t* bytes, std::size_t size,
                          std::uint32_t type, Limits limits)
{
    const std::lock_guard<std::mutex> lock(g_parserMutex);
    const Inspection inspection = InspectUnlocked(bytes, size, limits);
    if (!inspection.ok) return {false, false, {}, 0, inspection.error};
    const bool present = std::any_of(inspection.chunks.begin(), inspection.chunks.end(),
                                    [type](const ChunkInfo& chunk) { return chunk.type == type; });
    RwStream stream{bytes, size};
    u32 payloadSize = 0, version = 0;
    g_lastError = {};
    const s32 found = fn_80192F38(&stream, type, &payloadSize, &version);
    if (!present) return {true, false, {}, 0, {}};
    if (!found || stream.failed || stream.position < 12 ||
        static_cast<std::size_t>(payloadSize) > size - stream.position)
        return {false, false, {}, g_lastError.errorCode, "Reconstructed find rejected the requested chunk version or bounds."};
    return {true, true, LastChunk(stream.position - 12), g_lastError.errorCode, {}};
}

} // namespace port::resource
