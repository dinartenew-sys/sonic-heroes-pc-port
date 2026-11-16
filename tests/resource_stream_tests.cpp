#include "port/resource_stream.hpp"

#include <chrono>
#include <fstream>
#include <iostream>
#include <limits>

namespace {
int g_checks = 0;
int g_failures = 0;

void Check(bool condition, const char* description)
{
    ++g_checks;
    if (!condition) {
        ++g_failures;
        std::cerr << "FAIL: " << description << '\n';
    }
}

void Word(std::vector<std::uint8_t>& data, std::uint32_t value)
{
    for (unsigned int byte = 0; byte < 4; ++byte)
        data.push_back(static_cast<std::uint8_t>((value >> (byte * 8)) & 255));
}

void Header(std::vector<std::uint8_t>& data, std::uint32_t type,
            std::uint32_t length, std::uint32_t library)
{
    Word(data, type);
    Word(data, length);
    Word(data, library);
}

std::vector<std::uint8_t> Single(std::uint32_t type, std::uint32_t library)
{
    std::vector<std::uint8_t> result;
    Header(result, type, 0, library);
    return result;
}
} // namespace

int main()
{
    using namespace port::resource;
    std::vector<std::uint8_t> data;
    Header(data, 16, 3, 0x1400ABCD);
    data.insert(data.end(), {0x7F, 0x80, 0xFF});
    Header(data, 0xDEADBEEF, 0, 0x00000340);
    const auto valid = InspectMemory(data.data(), data.size());
    Check(valid.ok && valid.input_bytes == 27 && valid.chunks.size() == 2,
          "real header units accept two bounded chunks including an unaligned next header");
    if (valid.chunks.size() == 2) {
        Check(valid.chunks[0].type == 16 && valid.chunks[0].payload_size == 3 &&
              valid.chunks[0].header_offset == 0 && valid.chunks[0].is_complex,
              "little-endian words preserve clump type, length, offset and reconstructed classification");
        Check(valid.chunks[0].version == 0x35000 && valid.chunks[0].build == 0xABCD,
              "packed version word decodes to RenderWare 3.5.0.0 and its build number");
        Check(valid.chunks[1].type == 0xDEADBEEF && valid.chunks[1].header_offset == 15 &&
              valid.chunks[1].version == 0x34000 && valid.chunks[1].build == 0 &&
              !valid.chunks[1].is_complex,
              "old-style version and unknown metadata type retain their exact values");
    }
    const auto patchVersion = Single(22, 0x1003BEEF);
    const auto patch = InspectMemory(patchVersion.data(), patchVersion.size());
    Check(patch.ok && patch.chunks[0].version == 0x34003 && patch.chunks[0].build == 0xBEEF,
          "packed patch-version low bits remain visible");

    Check(!InspectMemory(nullptr, 12).ok, "nonempty null input is rejected before access");
    Check(!InspectMemory(nullptr, 0).ok, "empty input is rejected");
    Check(!InspectMemory(data.data(), data.size(), Limits{data.size() - 1, 100}).ok,
          "configured byte limit is enforced");
    const auto countLimit = InspectMemory(data.data(), data.size(), Limits{100, 1});
    Check(!countLimit.ok && countLimit.chunks.empty(),
          "chunk-count limit rejects the whole result rather than returning a partial list");
    Check(!InspectMemory(data.data(), data.size(), Limits{100, 0}).ok,
          "zero chunk capacity is rejected");

    bool shortHeadersRejected = true;
    for (std::size_t size = 1; size < 12; ++size)
        shortHeadersRejected = shortHeadersRejected && !InspectMemory(data.data(), size).ok;
    Check(shortHeadersRejected, "all truncated twelve-byte header lengths fail");
    auto truncated = Single(16, 0x1400FFFF);
    truncated[4] = 1;
    Check(!InspectMemory(truncated.data(), truncated.size()).ok,
          "missing declared payload is rejected");
    truncated[4] = truncated[5] = truncated[6] = truncated[7] = 255;
    Check(!InspectMemory(truncated.data(), truncated.size()).ok,
          "maximum unsigned payload cannot wrap the bounds check");
    auto trailing = data;
    trailing.push_back(0);
    const auto tail = InspectMemory(trailing.data(), trailing.size());
    Check(!tail.ok && tail.chunks.empty(), "truncated trailing header discards earlier metadata");
    if constexpr (sizeof(std::size_t) > sizeof(std::uint32_t)) {
        const std::size_t tooLarge = static_cast<std::size_t>((std::numeric_limits<std::uint32_t>::max)()) + 1;
        Check(!InspectMemory(data.data(), tooLarge, Limits{tooLarge, 1}).ok,
              "memory larger than the source stream size type is rejected before access");
    }

    const auto found = FindFirstMemory(data.data(), data.size(), 0xDEADBEEF);
    Check(found.ok && found.found && found.chunk.header_offset == 15 &&
          found.chunk.version == 0x34000 && found.source_error == 0,
          "unchanged find skips an earlier payload and locates the requested chunk");
    const auto absent = FindFirstMemory(data.data(), data.size(), 999);
    Check(absent.ok && !absent.found && absent.error.empty(),
          "missing chunk is distinct from malformed resource data");
    const auto invalidFind = FindFirstMemory(trailing.data(), trailing.size(), 16);
    Check(!invalidFind.ok && !invalidFind.found,
          "find fails closed when a later sibling has a truncated header");

    const auto old = Single(16, 0x00000300);
    const auto oldFind = FindFirstMemory(old.data(), old.size(), 16);
    Check(!oldFind.ok && !oldFind.found && oldFind.source_error == -2147483644,
          "unchanged find rejects versions below its lower bound");
    const auto newer = Single(16, 0x00000360);
    Check(!FindFirstMemory(newer.data(), newer.size(), 16).ok,
          "unchanged find rejects versions above its upper bound");
    const auto oldest = Single(16, 0x00000310);
    const auto oldestFind = FindFirstMemory(oldest.data(), oldest.size(), 16);
    Check(oldestFind.ok && oldestFind.found && oldestFind.source_error == -2147483644,
          "lower supported version succeeds while retaining the source's nonfatal warning");
    const auto newest = Single(16, 0x00000350);
    Check(FindFirstMemory(newest.data(), newest.size(), 16).ok,
          "upper supported version remains inclusive");

    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto temporary = std::filesystem::temp_directory_path() /
                           ("heroes-resource-stream-test-" + std::to_string(stamp) + ".bin");
    if (std::filesystem::exists(temporary)) {
        Check(false, "synthetic fixture path is unused");
    } else {
        {
            std::ofstream file(temporary, std::ios::binary);
            file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
            Check(static_cast<bool>(file), "synthetic fixture is written in binary mode");
        }
        const auto disk = InspectFile(temporary);
        Check(disk.ok && disk.chunks.size() == 2 && disk.input_bytes == data.size(),
              "bounded binary file reading reaches the actual reconstructed chunk reader");
        Check(!InspectFile(temporary, Limits{1, 10}).ok,
              "file size is checked before loading beyond the byte budget");
        std::filesystem::remove(temporary);
        Check(!InspectFile(temporary).ok, "missing resource file is reported as failure");
    }

    std::cout << "Original RenderWare chunk units + Windows stream adapters: "
              << g_checks << " checks, " << g_failures << " failures\n";
    std::cout << "Metadata only; no payload decoding, game scene or console runtime parity claimed.\n";
    return g_failures == 0 ? 0 : 1;
}
