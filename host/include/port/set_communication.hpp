#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace port::set_communication {
inline constexpr std::size_t kEntryCount = 2048;
inline constexpr std::uint16_t kNoSlot = 0xffff;
struct RuntimeEntry {
    std::uint32_t condition_flags = 0;
    std::uint8_t communication_id = 0;
};
using RuntimeTable = std::array<RuntimeEntry, kEntryCount>;
struct Link {
    std::uint16_t slot = kNoSlot, previous = kNoSlot, next = kNoSlot;
};
struct Result {
    bool ok = false;
    std::uint16_t head = kNoSlot, tail = kNoSlot;
    std::vector<Link> entries;
    std::string error;
};

// Execute the unchanged original communication-list rebuild over explicit
// runtime flags/IDs. Membership uses condition_flags & 1, not serialized
// list/type presence. This does not activate, instantiate or spawn objects.
// Calls serialize access to a private real native arena, reset for each call.
// Input and returned value snapshots remain independent; no pointers escape.
Result Rebuild(const RuntimeTable& runtime, std::uint8_t requested_id);
} // namespace port::set_communication
