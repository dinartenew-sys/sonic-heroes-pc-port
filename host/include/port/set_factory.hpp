#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

// SET record -> object entry lookup, mirrored from fn_800595BC (0x80059AAC..0x80059B28;
// the same loop repeats at 0x80059C5C and 0x8005A17C). Lifecycle numbers are synthetic
// interpreter observations (scripts/probe_set_factory.py), not retail parity. The
// retail entry tables live in the stage RELs and are not loaded here; callers supply
// entries. Opt-in: nothing in Team calls this.
namespace port::set_factory {

inline constexpr std::uint32_t kRecordFlagsCleared = 0x08000040; // record +0x18 bits cleared before the lookup

struct Entry { // ObjectEntry: halfword +0x1C is the SET object ID, +0xC the create hook
    std::uint16_t id = 0;
    std::function<void()> create;
};

// Index of the first entry whose id equals the record's halfword +0x28, or -1.
// The reference then calls create through list[index]; for -1 it reads the word before
// the list (undefined host-side, so Spawn does nothing and reports -1).
inline int Lookup(const std::vector<Entry>& entries, std::uint16_t record_id) noexcept {
    for (std::size_t i = 0; i < entries.size(); ++i)
        if (entries[i].id == record_id) return static_cast<int>(i);
    return -1;
}

inline std::uint32_t ClearedRecordFlags(std::uint32_t flags) noexcept { return flags & ~kRecordFlagsCleared; }

// Applies the flag clear, finds the entry and invokes its create hook. Returns the index.
inline int Spawn(const std::vector<Entry>& entries, std::uint16_t record_id, std::uint32_t& record_flags) {
    record_flags = ClearedRecordFlags(record_flags);
    const int idx = Lookup(entries, record_id);
    if (idx >= 0 && entries[static_cast<std::size_t>(idx)].create) entries[static_cast<std::size_t>(idx)].create();
    return idx;
}
} // namespace port::set_factory
