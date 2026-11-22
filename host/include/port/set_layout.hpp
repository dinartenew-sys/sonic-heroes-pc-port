#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace port::set_layout {
constexpr std::size_t kSlotCount = 2048;
constexpr std::size_t kSlotBytes = 0x30;
constexpr std::size_t kMiscOffset = 0x18000;
constexpr std::size_t kMiscRecordBytes = 0x24;

struct Limits {
    std::size_t max_file_bytes = 4u * 1024u * 1024u;
    std::size_t max_objects = kSlotCount;
    std::size_t max_misc_records = 65536;
};
struct MiscRecord {
    std::array<std::uint8_t, 4> header{};
    std::array<std::uint8_t, 32> bytes{};
};
struct Object {
    std::uint32_t slot_index = 0;
    std::array<float, 3> position{};
    std::array<std::int32_t, 3> rotation{}; // Original integer angles, not degrees.
    // Serialized groups at 0x18, 0x1c, 0x20, 0x24; meanings remain unimplemented.
    std::array<std::array<std::uint8_t, 4>, 4> raw_groups{};
    std::uint8_t list = 0, type = 0, communication_id = 0, range = 0;
    std::uint16_t object_id = 0; // Big-endian list/type pair, not a behavior class.
    std::uint32_t misc_index = 0; // Zero means no misc record is referenced.
    std::uint64_t misc_payload_offset = 0;
};
struct Layout {
    std::uint64_t input_bytes = 0;
    // All slots remain available, including inactive slots with opaque bytes.
    std::vector<std::array<std::uint8_t, kSlotBytes>> raw_slots;
    // Only active slots, in original slot order. No stop-at-first-empty rule.
    std::vector<Object> objects;
    std::vector<MiscRecord> misc_records;
};
struct ReadResult { bool ok = false; Layout layout; std::string error; };

// The stage loader consumes the raw slot table using its own condition-bit
// filter. Only the static inspector projects nonzero list/type into objects.
enum class Projection { Objects, RawSlots };

// New host reader for the fixed-capacity GameCube SET serialization. This does
// not instantiate game objects, interpret condition bits or run object behavior.
ReadResult ReadMemory(const std::uint8_t* bytes, std::size_t size, Limits limits = {},
                      Projection projection = Projection::Objects);
ReadResult ReadFile(const std::filesystem::path& path, Limits limits = {},
                    Projection projection = Projection::Objects);
} // namespace port::set_layout
