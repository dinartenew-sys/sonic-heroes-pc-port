#pragma once

#include "port/ccl_owner.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

// Pair-loop engine of the collision owners: the six loop functions called in order from
// fn_800215A8 (0x8002461C, 0x8002358C, 0x80022508, 0x80021D9C, 0x80021AF0, 0x80021848),
// which pick owner pairs from the per-kind lists and hand record pairs to the pair
// dispatcher fn_80026490. Iteration order, filters, the special-owner rule and the target
// side lists are synthetic interpreter observations (scripts/probe_pair_loops.py), not
// retail parity. Handler effects are NOT part of this engine: the caller supplies the
// dispatch callback. Opt-in: nothing in Team calls this unless a caller does.
namespace port::ccl_pairs {

struct LoopDef {
    int outer_kind;
    bool same_list;            // pass over pairs (i, j > i) of the outer list, before the cross pass
    std::array<int, 8> inner;  // inner kinds in iteration order
    int inner_count;
};

// L1..L6 in the order fn_800215A8 calls them.
inline constexpr std::array<LoopDef, 6> kLoops = {{
    {0, true, {2, 3, 4, 5, 6, 7, 8, 9}, 8},
    {1, false, {0, 2, 3, 4, 5, 9, 0, 0}, 6},
    {9, true, {2, 3, 4, 5, 6, 7, 0, 0}, 6},
    {3, true, {4, 5, 0, 0, 0, 0, 0, 0}, 2},
    {4, false, {5, 0, 0, 0, 0, 0, 0, 0}, 1},
    {5, true, {0, 0, 0, 0, 0, 0, 0, 0}, 0},
}};

// Word4 skip table at 0x8024137C, indexed by owner kind: a record pair is skipped when
// the other record's word4 intersects the entry of this owner's kind.
using SkipTable = std::array<std::uint32_t, 12>;
inline constexpr SkipTable kObservedSkipTable = {0x40000, 0, 0x80000, 0x80000, 0x100000, 0x100000,
                                                 0x200000, 0x200000, 0, 0x400000, 0, 0};

inline constexpr std::uint16_t kFlagNoPair = 0x0100;     // owner flag: skipped in every pair
inline constexpr std::uint16_t kFlagTargetable = 0x0040; // owner flag: collected in target lists (L1)
inline constexpr std::uint32_t kWord4SkipPair = 0x10;    // record word4: never paired
inline constexpr std::uint32_t kWord4SpecialSkip = 0x20000000; // skipped when the special owner is involved
inline constexpr float kTargetRangeSquared = 160000.0f;  // constant at 0x8042D06C
inline constexpr std::size_t kNearCap = 656, kIdElevenCap = 256, kTargetSlots = 8;

struct TargetEntry {
    const ccl_owner::Owner* owner = nullptr;
    float distance_squared = 0;
};
// Side lists L1 fills for owners with object id 1..6 (slot = id - 1). `near` takes targetable
// owners whose id is not 11, `id11` the ones whose id is 11. Entries past the cap are dropped.
// A kind-0 owner whose object id is outside 1..6 skips the list selection and the cap but still
// reaches the entry store of L1 (0x80024ADC), which writes through the pointer left in a stack
// slot (0x28(r1)) by the previous store of the same L1 call: the entry lands one past the last
// stored entry (and advances that pointer), with no count update, so it is invisible to readers
// that use the counts and is overwritten by the next regular store to that list. When no store
// happened yet in the call the pointer is whatever the stack held (not modelled: valid false).
struct StaleStore {
    const ccl_owner::Owner* owner = nullptr;
    float distance_squared = 0;
    bool id11 = false;       // list family the pointer points into
    std::size_t slot = 0;    // list slot (id - 1 of the owner that did the last regular store)
    std::size_t index = 0;   // entry index the store lands on (may equal the cap: terminator area)
    bool valid = false;
};
struct TargetLists {
    std::array<std::vector<TargetEntry>, kTargetSlots> near, id11;
    std::vector<StaleStore> stale;
    void Clear() noexcept;
};

struct Options {
    SkipTable skip = kObservedSkipTable;
    // Object id (+0x78 in the reference); owners themselves do not carry it in the host model.
    std::function<std::uint32_t(const ccl_owner::Owner&)> object_id;
    // For a kind-0 owner with id 1..10: whether the player of slot id - 1 passes fn_800AB32C
    // (the "special" owner scan of L1/L2). Absent means no special owner.
    std::function<bool(std::uint32_t id)> player_special;
    bool record_stale_target_stores = false; // fill TargetLists::stale (see StaleStore)
};

// Called for every record pair that passes all filters, with owner A the outer owner.
using PairCallback = std::function<void(ccl_owner::Owner& a, std::size_t shape_a,
                                        ccl_owner::Owner& b, std::size_t shape_b)>;

struct RunStats {
    std::size_t owner_pairs_tested = 0, owner_pairs_in_range = 0, record_pairs = 0;
};

// Runs loop `loop` (0..5 for L1..L6). `targets` may be null; only L1 writes it.
RunStats RunLoop(std::size_t loop, const ccl_owner::Registry& registry, const Options& options,
                 const PairCallback& callback, TargetLists* targets) noexcept;
// Runs L1..L6 in frame order; the target lists are cleared first.
RunStats RunFrame(const ccl_owner::Registry& registry, const Options& options, const PairCallback& callback,
                  TargetLists* targets) noexcept;

// Handler routing of fn_80026490 by record form (owner A form, owner B form). Each entry is one
// handler call in order; `swapped` means the call is (B, recB, A, recA). Pairs absent from the
// table make no handler call. Handlers are named by reference address.
struct Route {
    std::uint32_t handler;
    bool swapped;
};
// Returns up to two routes (forms 11 against 0/9 call two handlers); count 0 when none.
struct RouteSet {
    std::array<Route, 2> routes{};
    int count = 0;
};
RouteSet RouteFor(int form_a, int form_b) noexcept;

} // namespace port::ccl_pairs
