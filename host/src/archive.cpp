#include "port/archive.hpp"
#include "port/resource_stream.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace port::archive {
namespace {
[[noreturn]] void Fail(const char* message) { throw std::runtime_error(message); }
bool Version(std::uint32_t version) { return version >= 0x31000 && version <= 0x35000; }

std::vector<std::uint8_t> ReadFile(const std::filesystem::path& path, Limits limits)
{
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error || size == 0 || size > limits.max_file_bytes || size > (std::numeric_limits<std::size_t>::max)())
        Fail("Archive file is absent, empty or exceeds its byte limit.");
    std::ifstream file(path, std::ios::binary);
    if (!file) Fail("Archive file could not be opened.");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file || file.gcount() != static_cast<std::streamsize>(bytes.size()) || file.peek() != std::char_traits<char>::eof())
        Fail("Archive file changed or could not be read completely.");
    return bytes;
}

IndexResult Index(const std::uint8_t* bytes, std::size_t size, Limits limits)
{
    if (limits.max_entries > 254 || limits.max_entries == 0) Fail("Archive entry limit must be between one and 254.");
    if (!bytes || size == 0 || size > limits.max_file_bytes) Fail("Archive input is empty or exceeds its byte limit.");
    const resource::Limits chunkLimits{limits.max_file_bytes, limits.max_entries + 1};
    const auto outer = resource::InspectMemory(bytes, size, chunkLimits);
    if (!outer.ok) throw std::runtime_error(outer.error);
    if (outer.chunks.size() != 1 || outer.chunks[0].type != 0 || !Version(outer.chunks[0].version))
        Fail("Expected one supported ONE archive wrapper.");
    const auto* body = bytes + 12;
    const auto children = resource::InspectMemory(body, outer.chunks[0].payload_size, chunkLimits);
    if (!children.ok) throw std::runtime_error(children.error);
    if (children.chunks.empty() || children.chunks[0].type != 1 || children.chunks[0].payload_size != 256 * 64)
        Fail("ONE archive requires its complete 256-slot filename table first.");
    if (!Version(children.chunks[0].version)) Fail("ONE filename-table version is unsupported.");
    const auto* names = body + 12;
    std::array<bool, 256> present{};
    IndexResult result;
    result.input_bytes = size;
    result.entries.reserve(children.chunks.size() - 1);
    for (std::size_t number = 1; number < children.chunks.size(); ++number) {
        const auto& child = children.chunks[number];
        if (child.type < 2 || child.type > 255 || present[child.type]) Fail("ONE archive entry ID is reserved, duplicated or outside its table.");
        if (!Version(child.version)) Fail("ONE archive entry version is unsupported.");
        if (child.payload_size == 0) Fail("ONE compressed entry has no bitstream.");
        present[child.type] = true;
        const auto* name = names + child.type * 64;
        const auto* end = static_cast<const std::uint8_t*>(std::memchr(name, 0, 64));
        if (!end || end == name) Fail("ONE archive entry name is empty or unterminated.");
        result.entries.push_back({child.type,
            std::string(reinterpret_cast<const char*>(name), static_cast<std::size_t>(end - name)),
            24 + child.header_offset, child.payload_size, child.version});
    }
    result.ok = true;
    return result;
}

class BitStream {
public:
    BitStream(const std::uint8_t* bytes, std::size_t size) : bytes_(bytes), size_(size) { flags_ = Byte(); }
    unsigned int Byte() {
        if (position_ == size_) Fail("Expand2 input is truncated before its end marker.");
        return bytes_[position_++];
    }
    unsigned int Bit() {
        if (remaining_ == 0) { flags_ = Byte(); remaining_ = 8; }
        const unsigned int result = flags_ & 1u; flags_ >>= 1; --remaining_; return result;
    }
    std::size_t Position() const { return position_; }
private:
    const std::uint8_t* bytes_;
    std::size_t size_, position_ = 0;
    unsigned int flags_ = 0, remaining_ = 8;
};

ExpandResult Expand(const std::uint8_t* bytes, std::size_t size, Limits limits)
{
    if (!bytes || size == 0 || size > limits.max_file_bytes) Fail("Expand2 input is empty or exceeds its byte limit.");
    if (limits.max_output_bytes == 0) Fail("Expand2 output limit must be nonzero.");
    BitStream stream(bytes, size);
    ExpandResult result;
    for (;;) {
        if (stream.Bit() != 0) {
            if (result.bytes.size() == limits.max_output_bytes) Fail("Expand2 output exceeds its configured byte limit.");
            result.bytes.push_back(static_cast<std::uint8_t>(stream.Byte()));
            continue;
        }
        std::size_t distance, length;
        if (stream.Bit() != 0) {
            const unsigned int low = stream.Byte();
            const unsigned int high = stream.Byte();
            const unsigned int word = low | high << 8;
            if (word == 0) {
                const std::size_t consumed = stream.Position();
                if (size - consumed > 3 || (size != consumed && size % 4 != 0))
                    Fail("Expand2 has unsupported data after its end marker.");
                result.ok = true; result.consumed_input = consumed; return result;
            }
            distance = 8192u - (word >> 3);
            length = word & 7u;
            length = length == 0 ? stream.Byte() + 1u : length + 2u;
        } else {
            const unsigned int first = stream.Bit();
            const unsigned int second = stream.Bit();
            length = (first << 1 | second) + 2u;
            distance = 256u - stream.Byte();
        }
        if (distance == 0 || distance > result.bytes.size()) Fail("Expand2 backreference precedes its output.");
        if (length > limits.max_output_bytes - result.bytes.size()) Fail("Expand2 output exceeds its configured byte limit.");
        // Deliberately copy forward one byte at a time: overlapping references
        // repeat their newly emitted bytes, unlike memcpy or a fixed snapshot.
        for (std::size_t copied = 0; copied < length; ++copied)
            result.bytes.push_back(result.bytes[result.bytes.size() - distance]);
    }
}
} // namespace

IndexResult ReadOneMemory(const std::uint8_t* bytes, std::size_t size, Limits limits)
{
    try { return Index(bytes, size, limits); }
    catch (const std::exception& error) { return {false, static_cast<std::uint64_t>(size), {}, error.what()}; }
}
IndexResult ReadOneFile(const std::filesystem::path& path, Limits limits)
{
    try { const auto bytes = ReadFile(path, limits); return ReadOneMemory(bytes.data(), bytes.size(), limits); }
    catch (const std::exception& error) { return {false, 0, {}, error.what()}; }
}
ExpandResult ExpandMemory(const std::uint8_t* bytes, std::size_t size, Limits limits)
{
    try { return Expand(bytes, size, limits); }
    catch (const std::exception& error) { return {false, {}, 0, error.what()}; }
}
ExtractResult ExtractOneEntryMemory(const std::uint8_t* bytes, std::size_t size, std::uint32_t id, Limits limits)
{
    const auto index = ReadOneMemory(bytes, size, limits);
    if (!index.ok) return {false, {}, {}, 0, index.error};
    const auto selected = std::find_if(index.entries.begin(), index.entries.end(), [id](const Entry& entry) { return entry.id == id; });
    if (selected == index.entries.end()) return {false, {}, {}, 0, "ONE archive entry ID is absent."};
    auto expanded = ExpandMemory(bytes + static_cast<std::size_t>(selected->compressed_offset), selected->compressed_size, limits);
    if (!expanded.ok) return {false, *selected, {}, 0, expanded.error};
    return {true, *selected, std::move(expanded.bytes), expanded.consumed_input, {}};
}
ExtractResult ExtractOneEntryFile(const std::filesystem::path& path, std::uint32_t id, Limits limits)
{
    try { const auto bytes = ReadFile(path, limits); return ExtractOneEntryMemory(bytes.data(), bytes.size(), id, limits); }
    catch (const std::exception& error) { return {false, {}, {}, 0, error.what()}; }
}
} // namespace port::archive
