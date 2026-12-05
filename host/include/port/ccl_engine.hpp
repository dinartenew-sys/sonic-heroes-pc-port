#pragma once

#include "port/ccl_pairs.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <unordered_map>

// Opt-in frame engine: drives the decoded pair loops (port::ccl_pairs) into the decoded form-9
// handlers (port::ccl_shapes) over a port::ccl_owner::Registry. Default off: nothing in Team
// or stage code calls it; a caller has to construct an Engine, bind its owners and call
// RunFrame. Expectations come from scripts/probe_pair_engine.py (the real fn_800215A8 with
// the real dispatcher and handlers in the Gekko interpreter on synthetic scenes): synthetic
// interpreter numbers, not retail parity. Handlers outside the form-9 family are counted as
// unmodelled and change nothing.
namespace port::ccl_engine {

// Per-owner state the reference keeps next to the collision owner (+2 hit count and +8 flags
// live in ccl_owner::Owner; +4 attack, +6 hit points, +0x78 object id and the inline 8-entry
// hit list live here).
struct Body {
    std::int16_t attack = 0, hp = 0;
    std::uint32_t object_id = 0;
    std::uint32_t handle = 0; // 1-based bind order; stands for the owner pointer in hit-list entries
    ccl_shapes::ContactList contacts; // flags/count are synchronised with the owner after every pair
    std::size_t unmodelled_calls = 0; // unmodelled handler calls this owner took part in (never reset by the engine)
    // Writes to the object at 0x802AD0D0[object_id - 1] (+0x48..0x50) for owners with object id >= 1. The engine
    // has no such object; it sums the writes here for the caller. Never reset by the engine.
    // table_delta: every write. Most handlers mirror a push there and also add it to the owner's own position
    // (e.g. 0x8003AE24, 0x8003A4C8), so the engine adds every position change of an owner with id >= 1.
    // redirect_delta / table_pushes: only the 9/0 pushes of fn_800308F0 (0x80030F98..0x80031034) for kind-0
    // owners, which go to the table object instead of the owner's position.
    ccl_shapes::Vec3 table_delta{};
    ccl_shapes::Vec3 redirect_delta{};
    std::size_t table_pushes = 0;
};

struct Config {
    ccl_pairs::SkipTable skip = ccl_pairs::kObservedSkipTable;
    // Kind table at 0x80241370 (indexed by the victim's kind), values supplied by the caller.
    std::array<std::uint8_t, 12> damage_kind_mask{};
    // fn_800419BC team lookup on the two object ids.
    std::function<bool(std::uint32_t, std::uint32_t)> same_team;
    std::function<bool(std::uint32_t id)> player_special;
    // Records the L1 target stores through the stale pointer (object id outside 1..6) in
    // TargetLists::stale instead of ignoring them.
    bool record_stale_target_stores = true;
    // Global word at 0x8042C1A0 read by fn_80039D48 (0..5 = shift the form-9 centre by -X +X -Y +Y -Z +Z
    // by dimension b; negative = no shift). 0 is the value in the zeroed interpreter memory image the
    // golden was generated with. Its runtime meaning in the retail game is not identified.
    int form91_axis_select = 0;
    bool trace = false; // one stderr line per modelled handler call (debugging)
};

struct Stats {
    std::size_t record_pairs = 0;      // pairs handed over by the loops
    std::size_t handler_calls = 0;     // routed handler calls (a pair can have two)
    std::size_t modelled_calls = 0;    // calls executed by a decoded handler
    std::size_t unmodelled_calls = 0;  // calls skipped: handler or branch not decoded
    std::size_t unrouted_pairs = 0;    // pairs whose forms make no handler call
    std::size_t reactions = 0;
    std::map<std::uint32_t, std::size_t> unmodelled_by_handler;
};

class Engine final {
public:
    explicit Engine(Config config);
    // Returns the body of `owner`, creating it on first use. Pointers stay valid until Unbind/Clear.
    Body& Bind(const ccl_owner::Owner& owner);
    Body* Find(const ccl_owner::Owner& owner);
    void Clear() noexcept { bodies_.clear(); }
    // Frees the 8-entry hit list of a body (the owner's hit count and flag bit 0x01 are the
    // caller's / ClearInfo's business).
    static void ResetContacts(Body& body) noexcept;
    // One pass of fn_800215A8's loops L1..L6 with handler dispatch. Owners must be in the
    // registry (Entry called) and bound.
    Stats RunFrame(ccl_owner::Registry& registry);
    const ccl_pairs::TargetLists& targets() const noexcept { return targets_; }
    const Config& config() const noexcept { return config_; }

private:
    void HandlePair(ccl_owner::Owner& a, std::size_t ia, ccl_owner::Owner& b, std::size_t ib, Stats& stats);
    Config config_;
    ccl_pairs::TargetLists targets_;
    std::unordered_map<const ccl_owner::Owner*, Body> bodies_;
};

} // namespace port::ccl_engine
