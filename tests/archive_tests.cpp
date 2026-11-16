#include "port/archive.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;
int checks = 0, failures = 0;
void Check(bool value, const char* message) { ++checks; if (!value) { ++failures; std::cerr << "FAIL: " << message << '\n'; } }
void Word(Bytes& bytes, std::uint32_t value) { for (unsigned int shift = 0; shift < 32; shift += 8) bytes.push_back(static_cast<std::uint8_t>(value >> shift)); }
void SetWord(Bytes& bytes, std::size_t at, std::uint32_t value) { for (unsigned int byte = 0; byte < 4; ++byte) bytes.at(at + byte) = static_cast<std::uint8_t>(value >> (byte * 8)); }
void Chunk(Bytes& parent, std::uint32_t type, const Bytes& body) { Word(parent, type); Word(parent, static_cast<std::uint32_t>(body.size())); Word(parent, 0x1400ffff); parent.insert(parent.end(), body.begin(), body.end()); }
struct Writer {
    Bytes bytes{0}; std::size_t control = 0; unsigned int used = 0;
    void Bit(unsigned int bit) { if (used == 8) { control = bytes.size(); bytes.push_back(0); used = 0; } bytes[control] |= static_cast<std::uint8_t>(bit << used); ++used; }
    void Byte(unsigned int byte) { bytes.push_back(static_cast<std::uint8_t>(byte)); }
    void Literal(std::uint8_t byte) { Bit(1); Byte(byte); }
    void Short(unsigned int distance, unsigned int length) { Bit(0); Bit(0); Bit((length - 2) >> 1); Bit((length - 2) & 1); Byte(256 - distance); }
    void Long(unsigned int distance, unsigned int length) { Bit(0); Bit(1); const unsigned int word = ((8192 - distance) << 3) | ((length >= 3 && length <= 9) ? length - 2 : 0); Byte(word); Byte(word >> 8); if (length < 3 || length > 9) Byte(length - 1); }
    void End() { Bit(0); Bit(1); Byte(0); Byte(0); }
    void Pad() { while (bytes.size() % 4) bytes.push_back(0xab); }
};
Writer LiteralStream(const Bytes& value) { Writer writer; for (auto byte : value) writer.Literal(byte); writer.End(); return writer; }
Bytes Fixture(bool two = false, bool empty = false)
{
    Bytes names(256 * 64, 0);
    const std::string first = "AUTHORED.BIN", second = "SECOND.BIN";
    std::copy(first.begin(), first.end(), names.begin() + 2 * 64);
    std::copy(second.begin(), second.end(), names.begin() + 3 * 64);
    Bytes body; Chunk(body, 1, names);
    if (!empty) { auto stream = LiteralStream({'H','E','R','O','E','S'}); stream.Pad(); Chunk(body, 2, stream.bytes); }
    if (two) { auto stream = LiteralStream({4,3,2,1}); stream.Pad(); Chunk(body, 3, stream.bytes); }
    Bytes file; Chunk(file, 0, body); return file;
}
void PutFile(const std::filesystem::path& path, const Bytes& bytes)
{
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary); file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) throw std::runtime_error("Could not write authored archive fixture.");
}
bool Equals(const port::archive::ExpandResult& result, const Bytes& expected) { return result.ok && result.bytes == expected; }
} // namespace

int wmain(int argc, wchar_t* argv[])
{
    using namespace port::archive;
    try {
        std::filesystem::path fixturePath;
        if (argc == 3 && std::wstring(argv[1]) == L"--write-fixture") fixturePath = argv[2];
        else if (argc != 1) throw std::runtime_error("Usage: archive_tests [--write-fixture file.one]");
        const Bytes authored{'A','B','C','D','E','F','G','H','I','J','K'};
        auto stream = LiteralStream(authored);
        Check(Equals(ExpandMemory(stream.bytes.data(), stream.bytes.size()), authored), "Literals reload interleaved controls after eight bits");
        Writer empty; empty.End(); Check(Equals(ExpandMemory(empty.bytes.data(), empty.bytes.size()), {}), "Explicit end marker can represent empty output");
        Writer shortCopy; shortCopy.Literal('A'); shortCopy.Short(1,5); shortCopy.End();
        Check(Equals(ExpandMemory(shortCopy.bytes.data(), shortCopy.bytes.size()), {'A','A','A','A','A','A'}), "Short backreference performs forward overlapping copy");
        Writer longCopy; longCopy.Literal('A'); longCopy.Literal('B'); longCopy.Long(2,9); longCopy.End();
        Check(Equals(ExpandMemory(longCopy.bytes.data(), longCopy.bytes.size()), {'A','B','A','B','A','B','A','B','A','B','A'}), "Long inline-length backreference preserves overlap pattern");
        Writer extended; extended.Literal('X'); extended.Long(1,256); extended.End();
        Check(Equals(ExpandMemory(extended.bytes.data(), extended.bytes.size()), Bytes(257,'X')), "Extended long-copy length supports 256 bytes");
        Writer one; one.Literal('X'); one.Long(1,1); one.End();
        Check(Equals(ExpandMemory(one.bytes.data(), one.bytes.size()), {'X','X'}), "Extended long-copy length supports one byte");
        Writer two; two.Literal('X'); two.Long(1,2); two.End();
        Check(Equals(ExpandMemory(two.bytes.data(), two.bytes.size()), {'X','X','X'}), "Extended long-copy length supports two bytes");
        Writer farShort; Bytes expected;
        for (unsigned int index = 0; index < 256; ++index) { farShort.Literal(static_cast<std::uint8_t>(index)); expected.push_back(static_cast<std::uint8_t>(index)); }
        farShort.Short(256,2); farShort.End(); expected.insert(expected.end(), {0,1});
        Check(Equals(ExpandMemory(farShort.bytes.data(), farShort.bytes.size()), expected), "Short distance reaches 256 bytes");
        Writer farLong; expected.clear();
        for (unsigned int index = 0; index < 8192; ++index) { farLong.Literal(static_cast<std::uint8_t>(index)); expected.push_back(static_cast<std::uint8_t>(index)); }
        farLong.Long(8192,3); farLong.End(); expected.insert(expected.end(), {0,1,2});
        Check(Equals(ExpandMemory(farLong.bytes.data(), farLong.bytes.size()), expected), "Long distance reaches 8192 bytes without pointer arithmetic");
        for (unsigned int literalCount = 2; literalCount <= 4; ++literalCount) {
            auto padded = LiteralStream(Bytes(literalCount, 'P')); const auto used = padded.bytes.size(); padded.Pad();
            const auto result = ExpandMemory(padded.bytes.data(), padded.bytes.size());
            Check(result.ok && result.bytes == Bytes(literalCount,'P') && result.consumed_input == used, "One to three arbitrary alignment bytes remain outside expanded data");
        }
        auto bad = stream.bytes; bad.pop_back(); Check(!ExpandMemory(bad.data(), bad.size()).ok, "Truncated end marker rejected");
        Check(!ExpandMemory(nullptr, 1).ok, "Null compressed input rejected");
        const Bytes literalMissing{1}; Check(!ExpandMemory(literalMissing.data(), literalMissing.size()).ok, "Missing literal byte rejected");
        const Bytes refBeforeOutput{0,255}; Check(!ExpandMemory(refBeforeOutput.data(), refBeforeOutput.size()).ok, "Short backreference before output rejected");
        const Bytes longBeforeOutput{2,255,255}; Check(!ExpandMemory(longBeforeOutput.data(), longBeforeOutput.size()).ok, "Long backreference before output rejected");
        const Bytes missingExtended{2,248,255}; Check(!ExpandMemory(missingExtended.data(), missingExtended.size()).ok, "Missing extended length rejected");
        auto trailing = stream.bytes; trailing.insert(trailing.end(), {1,2,3,4}); Check(!ExpandMemory(trailing.data(), trailing.size()).ok, "More than three trailing bytes rejected");
        Limits small; small.max_output_bytes = 4; const auto limited = ExpandMemory(extended.bytes.data(), extended.bytes.size(), small);
        Check(!limited.ok && limited.bytes.empty(), "Expanded byte budget fails without partial output");
        small = {}; small.max_file_bytes = 1; Check(!ExpandMemory(stream.bytes.data(), stream.bytes.size(), small).ok, "Compressed byte budget enforced");
        small = {}; small.max_output_bytes = 0; Check(!ExpandMemory(stream.bytes.data(), stream.bytes.size(), small).ok, "Zero output budget rejected");
        const auto fixture = Fixture(); const auto index = ReadOneMemory(fixture.data(), fixture.size());
        Check(index.ok && index.entries.size() == 1 && index.entries[0].id == 2 && index.entries[0].name == "AUTHORED.BIN", "ONE wrapper and fixed filename table indexed");
        Check(index.ok && index.entries[0].compressed_offset == 16420 && index.entries[0].compressed_size != 0, "Entry offset refers directly to compressed payload");
        const auto extracted = ExtractOneEntryMemory(fixture.data(), fixture.size(), 2);
        Check(extracted.ok && extracted.bytes == Bytes{'H','E','R','O','E','S'} && extracted.entry.name == "AUTHORED.BIN", "Selected ONE entry expands without skipping twelve payload bytes");
        Check(!ExtractOneEntryMemory(fixture.data(), fixture.size(), 3).ok, "Absent archive entry rejected");
        const auto pair = Fixture(true); const auto second = ExtractOneEntryMemory(pair.data(), pair.size(), 3);
        Check(second.ok && second.bytes == Bytes{4,3,2,1}, "Multiple entry IDs select their own stream");
        const auto noEntries = Fixture(false,true); const auto emptyIndex = ReadOneMemory(noEntries.data(), noEntries.size());
        Check(emptyIndex.ok && emptyIndex.entries.empty(), "Valid empty ONE archive remains empty");
        bad = fixture; bad.pop_back(); Check(!ReadOneMemory(bad.data(), bad.size()).ok, "Truncated ONE chunk rejected");
        bad = fixture; SetWord(bad,0,1); Check(!ReadOneMemory(bad.data(), bad.size()).ok, "Wrong outer wrapper rejected");
        bad = fixture; SetWord(bad,12,2); Check(!ReadOneMemory(bad.data(), bad.size()).ok, "Filename table must precede data entries");
        bad = fixture; SetWord(bad,16408,256); Check(!ReadOneMemory(bad.data(), bad.size()).ok, "Entry ID outside filename table rejected");
        bad = fixture; SetWord(bad,16408,1); Check(!ReadOneMemory(bad.data(), bad.size()).ok, "Reserved data-entry ID rejected");
        bad = pair; const auto secondHeader = static_cast<std::size_t>(index.entries[0].compressed_offset + index.entries[0].compressed_size); SetWord(bad,secondHeader,2);
        Check(!ReadOneMemory(bad.data(), bad.size()).ok, "Duplicate entry ID rejected");
        bad = fixture; for (std::size_t offset = 24+128; offset < 24+192; ++offset) bad[offset] = 'Q';
        Check(!ReadOneMemory(bad.data(), bad.size()).ok, "Unterminated 64-byte active filename rejected");
        bad = fixture; bad[24+128] = 0; Check(!ReadOneMemory(bad.data(), bad.size()).ok, "Empty active filename rejected");
        small = {}; small.max_entries = 1; Check(!ReadOneMemory(pair.data(), pair.size(), small).ok, "Archive entry budget enforced");
        small = {}; small.max_entries = 255; Check(!ReadOneMemory(fixture.data(), fixture.size(), small).ok, "Unsupported archive count limit rejected");
        const auto temp = std::filesystem::temp_directory_path() / ("heroes-authored-archive-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".one");
        PutFile(temp, fixture); Check(ReadOneFile(temp).ok && ExtractOneEntryFile(temp,2).ok, "Binary archive file path indexes and extracts authored data"); std::filesystem::remove(temp);
        Check(!ReadOneFile(temp).ok && !ExtractOneEntryFile(temp,2).ok, "Absent archive file rejected");
        if (!fixturePath.empty()) PutFile(fixturePath,fixture);
        std::cout << "ONE/Expand2 host decoder: " << checks << " checks, " << failures << " failures\n";
        return failures == 0 ? 0 : 1;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
