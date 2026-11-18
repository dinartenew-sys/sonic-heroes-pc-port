#include "port/set_layout.hpp"

#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;
int checks = 0, failures = 0;
void Check(bool condition, const char* message)
{
    ++checks;
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
void Word(Bytes& bytes, std::size_t offset, std::uint32_t value)
{
    for (std::size_t part = 0; part < 4; ++part) { bytes[offset + part] = static_cast<std::uint8_t>(value >> ((3 - part) * 8)); }
}
void Float(Bytes& bytes, std::size_t offset, float value)
{
    std::uint32_t word; std::memcpy(&word, &value, sizeof(word)); Word(bytes, offset, word);
}
constexpr std::size_t First = 499 * port::set_layout::kSlotBytes;
constexpr std::size_t Last = 2047 * port::set_layout::kSlotBytes;
Bytes Fixture()
{
    using namespace port::set_layout;
    Bytes bytes(kMiscOffset + 3 * kMiscRecordBytes, 0);
    // Inactive data is deliberately opaque and not a sentinel for later slots.
    Word(bytes, 0, 0x7fc00000); Word(bytes, 0x2c, 0xffffffffu);
    Float(bytes, First, -123.25f); Float(bytes, First + 4, 12.5f); Float(bytes, First + 8, 1000.125f);
    Word(bytes, First + 0x0c, 0xffff8000u); Word(bytes, First + 0x10, 65536); Word(bytes, First + 0x14, 0x80000000u);
    for (std::size_t index = 0; index < 16; ++index) { bytes[First + 0x18 + index] = static_cast<std::uint8_t>(0xe0 + index); }
    bytes[First + 0x28] = 0; bytes[First + 0x29] = 3;
    bytes[First + 0x2a] = 0x91; bytes[First + 0x2b] = 0xfe; Word(bytes, First + 0x2c, 1);
    Float(bytes, Last, 7); Float(bytes, Last + 4, -9); Float(bytes, Last + 8, .5f);
    bytes[Last + 0x28] = 2; bytes[Last + 0x29] = 0; Word(bytes, Last + 0x2c, 2);
    for (std::size_t record = 0; record < 3; ++record) {
        for (std::size_t index = 0; index < kMiscRecordBytes; ++index) {
            bytes[kMiscOffset + record * kMiscRecordBytes + index] = static_cast<std::uint8_t>(record * 50 + index);
        }
    }
    return bytes;
}
void PutFile(const std::filesystem::path& path, const Bytes& bytes)
{
    if (!path.parent_path().empty()) { std::filesystem::create_directories(path.parent_path()); }
    std::ofstream file(path, std::ios::binary);
    if (!file || !file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
        throw std::runtime_error("Could not write authored SET fixture.");
    }
}
struct TemporaryFile {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("heroes-authored-set-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
    ~TemporaryFile() { std::error_code error; std::filesystem::remove(path, error); }
};
} // namespace

int wmain(int argc, wchar_t* argv[])
{
    using namespace port::set_layout;
    try {
        std::filesystem::path output;
        if (argc == 3 && std::wstring(argv[1]) == L"--write-fixture") { output = argv[2]; }
        else if (argc != 1) { throw std::runtime_error("Usage: set_layout_tests [--write-fixture file.bin]"); }
        const auto bytes = Fixture();
        const auto result = ReadMemory(bytes.data(), bytes.size());
        Check(result.ok, "Authored fixed-capacity SET parsed");
        if (!result.ok) { throw std::runtime_error(result.error); }
        const auto& layout = result.layout;
        const auto& first = layout.objects[0];
        Check(layout.input_bytes == bytes.size() && layout.raw_slots.size() == 2048, "All fixed slots and input length retained");
        Check(layout.objects.size() == 2 && first.slot_index == 499 && layout.objects[1].slot_index == 2047, "Sparse slots do not terminate at first unused entry");
        Check(first.position == std::array<float,3>{-123.25f,12.5f,1000.125f}, "Positions decode big-endian float32");
        Check(first.rotation == std::array<std::int32_t,3>{-32768,65536,(std::numeric_limits<std::int32_t>::min)()}, "Signed angles preserved without degree conversion");
        Check(first.list == 0 && first.type == 3 && first.object_id == 3, "List-zero/type-nonzero is active");
        Check(layout.objects[1].list == 2 && layout.objects[1].type == 0 && layout.objects[1].object_id == 0x0200, "List-nonzero/type-zero is active");
        Check(first.communication_id == 0x91 && first.range == 0xfe, "Communication and range bytes preserved");
        bool rawGroups = true;
        for (std::size_t group = 0; group < 4; ++group) for (std::size_t index = 0; index < 4; ++index) {
            rawGroups = rawGroups && first.raw_groups[group][index] == static_cast<std::uint8_t>(0xe0 + group * 4 + index);
        }
        Check(rawGroups, "All four raw groups retained including editor-skipped groups");
        Check(layout.raw_slots[0][0] == 0x7f && layout.raw_slots[0][1] == 0xc0 && layout.raw_slots[0][0x2c] == 0xff,
              "Inactive slot garbage preserved without semantic position/misc validation");
        Check(layout.misc_records.size() == 3 && layout.misc_records[0].header[0] == 0 && layout.misc_records[0].bytes[31] == 35,
              "Unreferenced misc record zero retained");
        Check(first.misc_index == 1 && first.misc_payload_offset == kMiscOffset + kMiscRecordBytes + 4,
              "Nonzero misc index resolves past four-byte record header");
        Check(layout.objects[1].misc_index == 2 && layout.objects[1].misc_payload_offset == kMiscOffset + 2 * kMiscRecordBytes + 4,
              "Last complete misc record can be referenced");
        Check(layout.misc_records[2].header == std::array<std::uint8_t,4>{100,101,102,103} && layout.misc_records[2].bytes[31] == 135,
              "Opaque misc header and all32 settings bytes preserved");
        auto altered = bytes; Word(altered, First + 0x2c, 0);
        const auto noMisc = ReadMemory(altered.data(), altered.size());
        Check(noMisc.ok && noMisc.layout.objects[0].misc_index == 0 && noMisc.layout.objects[0].misc_payload_offset == 0,
              "Zero misc index has no referenced payload");
        const Bytes empty(kMiscOffset, 0);
        const auto emptyResult = ReadMemory(empty.data(), empty.size());
        Check(emptyResult.ok && emptyResult.layout.objects.empty() && emptyResult.layout.raw_slots.size() == 2048 && emptyResult.layout.misc_records.empty(),
              "Complete table-only empty SET is valid");
        Limits limit; limit.max_misc_records = 0;
        Check(ReadMemory(empty.data(), empty.size(), limit).ok, "Zero misc budget allows a table-only layout");
        Check(!ReadMemory(nullptr, bytes.size()).ok, "Null input rejected");
        Check(!ReadMemory(bytes.data(), 0).ok, "Empty input rejected");
        Check(!ReadMemory(bytes.data(), kMiscOffset - 1).ok, "Incomplete fixed slot table rejected");
        altered = bytes; altered.pop_back();
        Check(!ReadMemory(altered.data(), altered.size()).ok, "Partial misc record rejected");
        altered = bytes; altered.push_back(0);
        Check(!ReadMemory(altered.data(), altered.size()).ok, "Unexplained misc tail byte rejected");
        altered = bytes; Word(altered, First, 0x7fc00000u);
        Check(!ReadMemory(altered.data(), altered.size()).ok, "Active NaN position rejected");
        altered = bytes; Word(altered, First + 4, 0x7f800000u);
        Check(!ReadMemory(altered.data(), altered.size()).ok, "Active infinite position rejected");
        altered = bytes; Word(altered, Last + 0x2c, 3);
        const auto outOfBounds = ReadMemory(altered.data(), altered.size());
        Check(!outOfBounds.ok && outOfBounds.layout.objects.empty() && outOfBounds.layout.raw_slots.empty() && outOfBounds.layout.misc_records.empty(),
              "Late invalid misc index fails without partial layout");
        altered = bytes; Word(altered, First + 0x2c, 0xffffffffu);
        Check(!ReadMemory(altered.data(), altered.size()).ok, "Negative serialized misc index cannot wrap");
        altered = bytes; Word(altered, First + 0x2c, 0x80000000u);
        Check(!ReadMemory(altered.data(), altered.size()).ok, "Signed-large misc index cannot wrap");
        altered = bytes; Word(altered, First + 0x2c, 0x40000001u);
        Check(!ReadMemory(altered.data(), altered.size()).ok, "Misc multiplication uses widened arithmetic");
        limit = {}; limit.max_file_bytes = bytes.size() - 1;
        Check(!ReadMemory(bytes.data(), bytes.size(), limit).ok, "Input byte budget enforced");
        limit = {}; limit.max_objects = 1;
        Check(!ReadMemory(bytes.data(), bytes.size(), limit).ok, "Active-object budget enforced across sparse slots");
        limit = {}; limit.max_misc_records = 2;
        Check(!ReadMemory(bytes.data(), bytes.size(), limit).ok, "Misc-record budget enforced before allocation");
        limit = {}; limit.max_objects = 0;
        Check(!ReadMemory(bytes.data(), bytes.size(), limit).ok, "Invalid zero object limit rejected");
        limit = {}; limit.max_objects = 2049;
        Check(!ReadMemory(bytes.data(), bytes.size(), limit).ok, "Object limit cannot imply another slot-table shape");
        limit = {}; limit.max_misc_records = 65537;
        Check(!ReadMemory(bytes.data(), bytes.size(), limit).ok, "Excessive misc limit rejected");
        TemporaryFile temporary; PutFile(temporary.path, bytes);
        const auto fromFile = ReadFile(temporary.path);
        Check(fromFile.ok && fromFile.layout.objects.size() == 2 && fromFile.layout.objects[1].slot_index == 2047,
              "Binary file reader consumes authored fixture");
        std::filesystem::remove(temporary.path);
        Check(!ReadFile(temporary.path).ok, "Absent file rejected");
        if (!output.empty()) { PutFile(output, bytes); }
        std::cout << "GameCube SET layout reader: " << checks << " checks, " << failures << " failures\n";
        return failures == 0 ? 0 : 1;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
