#include "port/ccl_pairs.hpp"

#include <algorithm>
#include <utility>

namespace port::ccl_pairs {
namespace {

using ccl_owner::Owner;

float DistanceSquared(const Owner& a, const Owner& b) noexcept {
    const float dx = a.pose.position.x - b.pose.position.x;
    const float dy = a.pose.position.y - b.pose.position.y;
    const float dz = a.pose.position.z - b.pose.position.z;
    return dx * dx + dy * dy + dz * dz;
}

std::uint32_t SkipFor(const SkipTable& table, std::uint16_t kind) noexcept {
    return kind < table.size() ? table[kind] : 0;
}

struct Context {
    std::size_t loop;
    const Options& options;
    const PairCallback& callback;
    TargetLists* targets;
    const Owner* special;
    RunStats stats;
    // Stale store pointer of L1 (stack slot 0x28(r1)).
    bool have_ptr = false, ptr_id11 = false;
    std::size_t ptr_slot = 0, ptr_index = 0;
};

std::uint32_t IdOf(const Context& cx, const Owner& o) {
    return cx.options.object_id ? cx.options.object_id(o) : 0;
}

void AddTarget(Context& cx, const Owner& a, const Owner& b, float d2) {
    if (cx.targets == nullptr) return;
    const std::uint32_t id = IdOf(cx, a);
    if (id < 1 || id > 6) {
        if (cx.options.record_stale_target_stores) {
            cx.targets->stale.push_back({&b, d2, cx.ptr_id11, cx.ptr_slot, cx.ptr_index, cx.have_ptr});
            if (cx.have_ptr) ++cx.ptr_index;
        }
        return;
    }
    const bool id11 = IdOf(cx, b) == 11;
    auto& list = (id11 ? cx.targets->id11 : cx.targets->near)[id - 1];
    if (list.size() >= (id11 ? kIdElevenCap : kNearCap)) return;
    list.push_back({&b, d2});
    cx.have_ptr = true; cx.ptr_id11 = id11; cx.ptr_slot = id - 1; cx.ptr_index = list.size();
}

void TestPair(Context& cx, Owner& a, Owner& b) {
    if ((a.flags() | b.flags()) & kFlagNoPair) return;
    const float d2 = DistanceSquared(a, b);
    // Target collection of L1 runs before and independently of the range test.
    if (cx.loop == 0 && d2 < kTargetRangeSquared && a.kind() == 0 && (b.flags() & kFlagTargetable)) AddTarget(cx, a, b, d2);
    ++cx.stats.owner_pairs_tested;
    const float sum = a.range() + b.range();
    if (!(d2 < sum * sum)) return;
    ++cx.stats.owner_pairs_in_range;
    const std::uint32_t skip_a = SkipFor(cx.options.skip, a.kind()), skip_b = SkipFor(cx.options.skip, b.kind());
    // The 0x20000000 test applies only in L1 (special owner is A, B of kinds 2..5) and in L2 (special owner is B, kind 0).
    const bool special_rule = cx.special != nullptr &&
        ((cx.loop == 0 && &a == cx.special && b.kind() >= 2 && b.kind() <= 5) ||
         (cx.loop == 1 && &b == cx.special && b.kind() == 0));
    for (std::size_t i = 0; i < a.shape_count(); ++i) {
        const std::uint32_t wa = a.shape(i).word4;
        for (std::size_t j = 0; j < b.shape_count(); ++j) {
            const std::uint32_t wb = b.shape(j).word4;
            if ((wb & skip_a) || (wa & skip_b)) continue;
            if ((wa | wb) & kWord4SkipPair) continue;
            if (special_rule && ((wa | wb) & kWord4SpecialSkip)) continue;
            ++cx.stats.record_pairs;
            if (cx.callback) cx.callback(a, i, b, j);
        }
    }
}

const Owner* FindSpecial(const Context& cx, const ccl_owner::Registry& registry) {
    if (cx.loop > 1 || !cx.options.player_special) return nullptr;
    const auto& list = registry.List(0);
    // The scan bound is count - 1: the last kind-0 owner is never examined.
    for (std::size_t i = 0; i + 1 < list.size(); ++i) {
        const std::uint32_t id = IdOf(cx, *list[i]);
        if (id >= 1 && id <= 10 && cx.options.player_special(id)) return list[i];
    }
    return nullptr;
}

} // namespace

void TargetLists::Clear() noexcept {
    for (auto& l : near) l.clear();
    for (auto& l : id11) l.clear();
    stale.clear();
}

RunStats RunLoop(std::size_t loop, const ccl_owner::Registry& registry, const Options& options,
                 const PairCallback& callback, TargetLists* targets) noexcept {
    if (loop >= kLoops.size()) return {};
    const LoopDef& def = kLoops[loop];
    Context cx{loop, options, callback, targets, nullptr, {}};
    cx.special = FindSpecial(cx, registry);
    const auto& outer = registry.List(def.outer_kind);
    if (def.same_list) {
        for (std::size_t i = 0; i < outer.size(); ++i)
            for (std::size_t j = i + 1; j < outer.size(); ++j) TestPair(cx, *outer[i], *outer[j]);
    }
    for (Owner* a : outer)
        for (int k = 0; k < def.inner_count; ++k)
            for (Owner* b : registry.List(def.inner[static_cast<std::size_t>(k)])) TestPair(cx, *a, *b);
    return cx.stats;
}

RunStats RunFrame(const ccl_owner::Registry& registry, const Options& options, const PairCallback& callback,
                  TargetLists* targets) noexcept {
    if (targets != nullptr) targets->Clear();
    RunStats total;
    for (std::size_t l = 0; l < kLoops.size(); ++l) {
        const RunStats s = RunLoop(l, registry, options, callback, targets);
        total.owner_pairs_tested += s.owner_pairs_tested;
        total.owner_pairs_in_range += s.owner_pairs_in_range;
        total.record_pairs += s.record_pairs;
    }
    return total;
}

namespace {
struct RouteRow {
    std::uint8_t a, b;
    std::uint32_t handler;
    bool swapped;
};
// Extracted from fn_80026490 by tracing handler calls for every (form A, form B); the order of rows
// with the same pair is the call order. Pairs not listed make no handler call.
constexpr RouteRow kRoutes[] = {
    {0, 0, 0x800308F0, false},
    {0, 1, 0x8002FD44, false},
    {0, 2, 0x8002EF70, false},
    {0, 3, 0x8002DFE4, false},
    {0, 4, 0x8002D338, false},
    {0, 8, 0x8002C4C4, false},
    {0, 9, 0x800308F0, false},
    {0, 10, 0x800282DC, true},
    {0, 11, 0x8002B11C, false},
    {0, 12, 0x800351F0, false},
    {1, 0, 0x8002FD44, true},
    {1, 1, 0x8002A55C, false},
    {1, 4, 0x800298AC, false},
    {1, 9, 0x8002FD44, true},
    {1, 10, 0x80027C18, true},
    {2, 0, 0x8002EF70, true},
    {2, 9, 0x8002EF70, true},
    {2, 10, 0x80027464, true},
    {3, 0, 0x8002DFE4, true},
    {3, 9, 0x8002DFE4, true},
    {4, 0, 0x8002D338, true},
    {4, 1, 0x800298AC, true},
    {4, 4, 0x80029088, false},
    {4, 8, 0x80028710, false},
    {4, 9, 0x8002D338, true},
    {4, 10, 0x800268EC, true},
    {8, 0, 0x8002C4C4, true},
    {8, 4, 0x80028710, true},
    {8, 9, 0x8002C4C4, true},
    {9, 0, 0x800308F0, false},
    {9, 1, 0x8002FD44, false},
    {9, 2, 0x80037490, false},
    {9, 3, 0x800361FC, false},
    {9, 4, 0x800383A4, false},
    {9, 5, 0x800342CC, false},
    {9, 6, 0x800311CC, false},
    {9, 7, 0x80032ADC, false},
    {9, 8, 0x8002C4C4, false},
    {9, 9, 0x8003A7B0, false},
    {9, 10, 0x800282DC, true},
    {9, 11, 0x8002B11C, false},
    {9, 12, 0x800351F0, false},
    {9, 13, 0x80032510, false},
    {10, 0, 0x800282DC, false},
    {10, 1, 0x80027C18, false},
    {10, 2, 0x80027464, false},
    {10, 4, 0x800268EC, false},
    {10, 9, 0x800282DC, false},
    {11, 0, 0x8002B11C, true},
    {11, 0, 0x800351F0, true},
    {11, 9, 0x8002B11C, true},
    {11, 9, 0x800351F0, true},
    {12, 0, 0x800351F0, true},
    {12, 9, 0x800351F0, true},
};
} // namespace

RouteSet RouteFor(int form_a, int form_b) noexcept {
    RouteSet set;
    for (const RouteRow& r : kRoutes) {
        if (r.a == form_a && r.b == form_b && set.count < 2) set.routes[static_cast<std::size_t>(set.count++)] = {r.handler, r.swapped};
    }
    return set;
}

} // namespace port::ccl_pairs
