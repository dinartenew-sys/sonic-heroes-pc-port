#include "port/set_communication.hpp"

#include <mutex>
#include <stdexcept>
#include <type_traits>

#ifndef PORT_SET_COMMUNICATION_SOURCE
#error Define PORT_SET_COMMUNICATION_SOURCE as the pinned original communication rebuild source path
#endif

// Compile the complete unchanged C++ source with its original C-linkage
// boundary. Restore all scalar-header macros; uniquely name the actual arena
// and function so this unit cannot bind to unrelated game globals.
#pragma push_macro("TYPES_H")
#pragma push_macro("NULL")
#pragma push_macro("TRUE")
#pragma push_macro("FALSE")
#pragma push_macro("ASM")
#pragma push_macro("DECL_SECT")
#pragma push_macro("lbl_802D63A0")
#pragma push_macro("RebuildCommunicateIdList__10TObjSetGenFUc")
#undef TYPES_H
#undef NULL
#undef TRUE
#undef FALSE
#undef ASM
#undef DECL_SECT
#undef lbl_802D63A0
#undef RebuildCommunicateIdList__10TObjSetGenFUc
#define lbl_802D63A0 port_set_communication_native_records
#define RebuildCommunicateIdList__10TObjSetGenFUc port_set_communication_original_rebuild
namespace port::set_communication::original {
#include PORT_SET_COMMUNICATION_SOURCE
} // namespace port::set_communication::original
#pragma pop_macro("RebuildCommunicateIdList__10TObjSetGenFUc")
#pragma pop_macro("lbl_802D63A0")
#pragma pop_macro("DECL_SECT")
#pragma pop_macro("ASM")
#pragma pop_macro("FALSE")
#pragma pop_macro("TRUE")
#pragma pop_macro("NULL")
#pragma pop_macro("TYPES_H")

namespace port::set_communication {
namespace original {
// This exact C array matches the original declaration. It is actual owned
// native storage, not a substituted pointer or a view of serialized bytes.
extern "C" { SetObject80059434 port_set_communication_native_records[0x800]{}; }
} // namespace original
namespace {
using NativeEntry = original::SetObject80059434;
using NativeGenerator = original::SetGen80059434;
static_assert(sizeof(original::u32) == 4 && sizeof(original::u8) == 1);
static_assert(std::is_standard_layout_v<NativeEntry> && std::is_standard_layout_v<NativeGenerator>);
static_assert(alignof(NativeEntry) == alignof(NativeEntry*));
static_assert(offsetof(NativeEntry, flags) == 0x18 && offsetof(NativeEntry, communicateId) == 0x2a);
// The live arena uses native links. File records are decoded before entering it.
static_assert(sizeof(NativeEntry) == (sizeof(void*) == 4 ? 0x40 : 0x50));
static_assert(offsetof(NativeEntry, prev) == (sizeof(void*) == 4 ? 0x34 : 0x38));
static_assert(offsetof(NativeEntry, next) == offsetof(NativeEntry, prev) + sizeof(NativeEntry*));
static_assert(offsetof(NativeGenerator, heads) == 0x30);
static_assert(offsetof(NativeGenerator, tails) == 0x30 + sizeof(NativeGenerator::heads));
static_assert(sizeof(NativeGenerator) == offsetof(NativeGenerator, tails) + sizeof(NativeGenerator::tails));
static_assert(std::extent_v<decltype(original::port_set_communication_native_records)> == kEntryCount);
static_assert(std::extent_v<decltype(original::SetGen80059434::heads)> == 256 &&
              std::extent_v<decltype(original::SetGen80059434::tails)> == 256);
static_assert(kEntryCount < kNoSlot);
std::mutex arenaMutex;

std::uint16_t Slot(const NativeEntry* entry) {
    if (!entry) return kNoSlot;
    const auto address = reinterpret_cast<std::uintptr_t>(entry);
    const auto base = reinterpret_cast<std::uintptr_t>(original::port_set_communication_native_records);
    // Integer range/alignment checks precede all dereferences. Do not subtract
    // or order a potentially foreign pointer as a C++ array pointer.
    if (address < base || address - base >= sizeof(original::port_set_communication_native_records) ||
        (address - base) % sizeof(NativeEntry) != 0)
        throw std::runtime_error("Original communication list returned a foreign or misaligned pointer.");
    return static_cast<std::uint16_t>((address - base) / sizeof(NativeEntry));
}
} // namespace

Result Rebuild(const RuntimeTable& runtime, std::uint8_t requested_id) {
    try {
        Result result;
        result.entries.reserve(kEntryCount);
        // Hold the lock through reset, original execution, checked traversal
        // and snapshot copying. No native arena address outlives this scope.
        const std::lock_guard<std::mutex> lock(arenaMutex);
        original::SetGen80059434 generator{};
        std::size_t eligible = 0;
        for (std::size_t i = 0; i < kEntryCount; ++i) {
            auto& native = original::port_set_communication_native_records[i];
            native = {};
            native.flags = runtime[i].condition_flags;
            native.communicateId = runtime[i].communication_id;
            if ((native.flags & 1u) != 0 && native.communicateId == requested_id) ++eligible;
        }
        original::port_set_communication_original_rebuild(&generator, requested_id);
        result.head = Slot(generator.heads[requested_id]);
        result.tail = Slot(generator.tails[requested_id]);
        if ((result.head == kNoSlot) != (result.tail == kNoSlot))
            throw std::runtime_error("Original communication list has inconsistent empty endpoints.");
        std::array<bool, kEntryCount> visited{};
        std::uint16_t previous = kNoSlot;
        for (const auto* cursor = generator.heads[requested_id]; cursor;) {
            const auto slot = Slot(cursor); // Validate before reading this record.
            if (visited[slot] || result.entries.size() >= kEntryCount)
                throw std::runtime_error("Original communication list contains a cycle or exceeds its table.");
            visited[slot] = true;
            const auto prev = Slot(cursor->prev), next = Slot(cursor->next);
            if (prev != previous || (previous != kNoSlot && previous >= slot) ||
                (cursor->flags & 1u) == 0 || cursor->communicateId != requested_id ||
                (next != kNoSlot && Slot(original::port_set_communication_native_records[next].prev) != slot))
                throw std::runtime_error("Original communication list order, membership or reverse link is inconsistent.");
            result.entries.push_back({slot, prev, next});
            previous = slot;
            cursor = cursor->next;
        }
        if (result.entries.size() != eligible || previous != result.tail)
            throw std::runtime_error("Original communication list coverage or tail is inconsistent.");
        result.ok = true;
        return result;
    } catch (const std::exception& error) { return {false, kNoSlot, kNoSlot, {}, error.what()}; }
}
} // namespace port::set_communication
