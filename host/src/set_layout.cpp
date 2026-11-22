#include "port/set_layout.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace port::set_layout {
namespace {
static_assert(kSlotCount * kSlotBytes == kMiscOffset, "SET slot table boundary");
static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559,
              "SET positions require IEEE754 float32");
std::uint32_t BigWord(const std::uint8_t* bytes)
{
    return (static_cast<std::uint32_t>(bytes[0]) << 24) |
           (static_cast<std::uint32_t>(bytes[1]) << 16) |
           (static_cast<std::uint32_t>(bytes[2]) << 8) | bytes[3];
}
std::int32_t BigSigned(const std::uint8_t* bytes)
{
    const auto word = BigWord(bytes); std::int32_t result;
    std::memcpy(&result, &word, sizeof(result)); return result;
}
float BigFloat(const std::uint8_t* bytes)
{
    const auto word = BigWord(bytes); float result;
    std::memcpy(&result, &word, sizeof(result));
    if (!std::isfinite(result)) { throw std::runtime_error("Active SET position contains a non-finite value."); }
    return result;
}
Layout Read(const std::uint8_t* bytes, std::size_t size, Limits limits, Projection projection)
{
    if (limits.max_objects == 0 || limits.max_objects > kSlotCount || limits.max_misc_records > 65536) {
        throw std::runtime_error("SET object or misc-record limits are invalid.");
    }
    if (!bytes || size < kMiscOffset || size > limits.max_file_bytes) {
        throw std::runtime_error("SET input is absent, shorter than the fixed slot table or exceeds its byte budget.");
    }
    const std::size_t tailBytes = size - kMiscOffset;
    if (tailBytes % kMiscRecordBytes != 0) { throw std::runtime_error("SET misc tail contains an incomplete record."); }
    const std::size_t miscCount = tailBytes / kMiscRecordBytes;
    if (miscCount > limits.max_misc_records) { throw std::runtime_error("SET misc-record count exceeds its budget."); }
    Layout result; result.input_bytes = size;
    result.raw_slots.resize(kSlotCount); result.misc_records.resize(miscCount);
    for (std::size_t index = 0; index < miscCount; ++index) {
        const auto* record = bytes + kMiscOffset + index * kMiscRecordBytes;
        std::copy_n(record, 4, result.misc_records[index].header.begin());
        std::copy_n(record + 4, 32, result.misc_records[index].bytes.begin());
    }
    for (std::size_t slot = 0; slot < kSlotCount; ++slot) {
        const auto* record = bytes + slot * kSlotBytes;
        std::copy_n(record, kSlotBytes, result.raw_slots[slot].begin());
        if (projection == Projection::RawSlots) { continue; }
        if (record[0x28] == 0 && record[0x29] == 0) { continue; }
        if (result.objects.size() == limits.max_objects) { throw std::runtime_error("SET active-object count exceeds its budget."); }
        Object object; object.slot_index = static_cast<std::uint32_t>(slot);
        for (std::size_t axis = 0; axis < 3; ++axis) {
            object.position[axis] = BigFloat(record + axis * 4);
            object.rotation[axis] = BigSigned(record + 0x0c + axis * 4);
        }
        for (std::size_t group = 0; group < object.raw_groups.size(); ++group) {
            std::copy_n(record + 0x18 + group * 4, 4, object.raw_groups[group].begin());
        }
        object.list = record[0x28]; object.type = record[0x29];
        object.communication_id = record[0x2a]; object.range = record[0x2b];
        object.object_id = static_cast<std::uint16_t>((static_cast<std::uint16_t>(object.list) << 8) | object.type);
        object.misc_index = BigWord(record + 0x2c);
        if (object.misc_index != 0) {
            // Widen before multiplying: signed-large indices cannot wrap into
            // the slot table or another misc record.
            const std::uint64_t recordStart = static_cast<std::uint64_t>(kMiscOffset) +
                static_cast<std::uint64_t>(object.misc_index) * kMiscRecordBytes;
            if (object.misc_index >= miscCount || recordStart > size || kMiscRecordBytes > size - recordStart) {
                throw std::runtime_error("Active SET misc index is outside the complete misc-record area.");
            }
            object.misc_payload_offset = recordStart + 4;
        }
        result.objects.push_back(std::move(object));
    }
    return result;
}
} // namespace

ReadResult ReadMemory(const std::uint8_t* bytes, std::size_t size, Limits limits, Projection projection)
{
    try { return {true, Read(bytes, size, limits, projection), {}}; }
    catch (const std::exception& error) { return {false, {}, error.what()}; }
}
ReadResult ReadFile(const std::filesystem::path& path, Limits limits, Projection projection)
{
    try {
        std::error_code error; const auto size = std::filesystem::file_size(path, error);
        if (error || size < kMiscOffset || size > limits.max_file_bytes || size > (std::numeric_limits<std::size_t>::max)()) {
            throw std::runtime_error("SET file is absent, shorter than its fixed table or exceeds its byte budget.");
        }
        std::ifstream file(path, std::ios::binary);
        if (!file) { throw std::runtime_error("SET file could not be opened."); }
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
        file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        if (!file || file.gcount() != static_cast<std::streamsize>(bytes.size()) || file.peek() != std::char_traits<char>::eof()) {
            throw std::runtime_error("SET file changed or could not be read completely.");
        }
        return ReadMemory(bytes.data(), bytes.size(), limits, projection);
    } catch (const std::exception& error) { return {false, {}, error.what()}; }
}
} // namespace port::set_layout
