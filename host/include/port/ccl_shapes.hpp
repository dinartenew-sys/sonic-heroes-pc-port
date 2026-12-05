#pragma once

#include <array>
#include <cstdint>

namespace port::ccl_shapes {

struct RecordView {
    std::array<float, 3> center{};
    std::array<float, 3> dimensions{};
};

// Reproduces only the verified narrow-phase predicates for original form 9/9
// and form 9/0 record pairs. Both read dimension[0] as a radial extent, compare
// the three-dimensional center distance strictly against the summed extents, and
// ignore dimensions[1] and [2]. This does not dispatch forms or resolve hits.
bool Form9Form9Overlap(const RecordView& first, const RecordView& second) noexcept;
bool Form9Form0Overlap(const RecordView& first, const RecordView& second) noexcept;

// ---------------------------------------------------------------------------
// Form-9 pair responses (docs/COLLISION_SHAPES.md). Everything below is a
// synthetic-interpreter expectation of the reference pair handlers, not retail
// parity. Handlers 9/5, 9/12 and 9/13 are deliberately absent: no record of
// form 12 or 13 exists in the reference data and 9/5 is not exactly decoded.
// Positions are 32-bit floats and all serialized words are passed as explicit
// fixed-width integers; no pointer-width structure is read from a record.

struct Vec3 {
    float x = 0, y = 0, z = 0;
};
struct Dims {
    float a = 0, b = 0, c = 0; // record dimensions +0x14, +0x18, +0x1C
};

// Radial reach of one record about its centre, as CalcRange (0x80021384) sums it: form 0 a, form 8 a+b,
// forms 1/2/3/10/11 sqrt(a^2+b^2), every other form sqrt(a^2+b^2+c^2) (probe_set_ownership.py goldens).
float RecordReach(int form, const Dims& dims) noexcept;

// Owner flag halfword (+8). Names are working names.
inline constexpr std::uint16_t kFlagOverlap = 0x01;
inline constexpr std::uint16_t kFlagBelow = 0x02;  // the other body is above this owner
inline constexpr std::uint16_t kFlagSide = 0x04;
inline constexpr std::uint16_t kFlagAbove = 0x08;  // this owner stands on the other body
inline constexpr std::uint16_t kFlagPushed = 0x10; // the push passed the gating

// Gating byte tables at 0x80241358 and 0x80241364, indexed by owner kind.
inline constexpr std::array<std::uint8_t, 12> kPushTable1{0x01, 0x00, 0x02, 0x02, 0x04, 0x04,
                                                           0x08, 0x08, 0xFF, 0x02, 0x00, 0x00};
inline constexpr std::array<std::uint8_t, 12> kPushTable2{0x10, 0xFF, 0x20, 0x20, 0x40, 0x40,
                                                           0x80, 0x80, 0x00, 0x80, 0x00, 0x00};

// One side of a pair. kind is the owner halfword at +0; push_byte (+2),
// damage_byte (+3) and word4 (+4) belong to this side's record.
struct PushSide {
    std::uint16_t kind = 0;
    std::uint8_t push_byte = 0, damage_byte = 0;
    std::uint32_t word4 = 0;
};
// True when `receiver` may be moved by `other`: table1[receiver kind] & other
// push byte is non-zero; the 0x4000 pair rule (both word4 carry 0x4000 and the
// other damage byte has 0x10) does not block; table2[other kind] & receiver
// push byte is zero. A kind of 12 or more is outside both tables and refuses.
bool PushAllowed(const PushSide& receiver, const PushSide& other) noexcept;

// Result of a local-frame response. position is the form-9 centre in the
// partner frame after the push. `unmodelled` marks a branch the documentation
// does not yet pin down exactly; nothing is moved there.
struct Contact {
    bool reacted = false;
    bool moved = false;
    bool unmodelled = false;
    Vec3 position{};
    std::uint16_t form9_flags = 0, partner_flags = 0;
    // Interpreter-verified: the partner receives the opposite of the (ungated) form-9 move
    // when the partner-side push gate passes; position is the delta in the partner frame.
    bool partner_moved = false;
    Vec3 partner_delta{};
    // 9/4 swept side push: the x-face and z-face tests are independent, so a segment through the slab corner fires both
    // and fn_8003B7C8/fn_8003B97C run twice (interpreter, fuzz f4_37); the later z face decides the position.
    bool repeat = false;
};
struct LocalInput {
    Dims form9{}, partner{};
    Vec3 position{}, previous{}; // form-9 centre and previous centre in the partner frame
    PushSide receiver{}, other{}; // form-9 owner/record, partner owner/record
    bool yawed = false;           // the partner frame is turned about Y (set by the caller)
    std::uint16_t owner_flags = 0; // form-9 owner flag halfword before the call (9/5 head bump reads bit 0x08)
    float yaw_sin = 0.0f, yaw_cos = 1.0f; // 9/4: sine and cosine of the frame yaw; the mode-0 world x shift of -b9 turns with the frame
    int axis_mode = 0;             // global word 0x8042C1A0 (0..5): 9/6 axis permutation; other values are unmodelled
};
// Partner forms 2, 3, 4, 6, 7, 8 and 11 against an upright partner at the frame
// origin (tilt is not modelled; yaw for forms 2, 3, 7, 8 and 11; form 6 ignores yaw).
// Exact parts: 9/2, 9/3 (including partner word4 0x04000000 and 0x08000000), 9/8 (full, including word4
// 0x04000000, 0x10000000 and both together), 9/6 (mode words 0..5 as a permuted and mirrored mode-0 frame; partner yaw and owner yaw are ignored) and 9/4 (mode word 0, record flag bits clear; 9/4 also
// with partner word4 0x04000000 or 0x10000000 in the swept side-push branch), 9/7 box
// and edge variants (yawed frames use the game sine table in the host engine; a world-space form-9 record's previous point is its offset plus the owner step), 9/11 cap contact and the wall contact (upright and yawed frames).
// 9/4 also models frames turned by owner yaw plus record yaw (game sine table, mode word 0), including quarter-turn totals (0x4000, 0xC000, 0x2000+0x2000); only exact boundary ties differ.
// Not implemented (unmodelled): 9/6 with a mode word outside 0..5; yawed 9/4 with another mode word.
// 9/2 also covers the mid-plane band (|y| <= 0.1 when b9 + b is near 3): +z by 0.1 * (t - |y|), no partner push.
// 9/6 sets Contact.repeat when two swept faces (z and y) fire in one call, so the contact is recorded twice.
// Tie rules fitted to the interpreter: 9/4 top landing and 9/6 first branch are strict,
// 9/11 cap is inclusive. 9/8 halves each move when both sides move. For forms 4 and 6 the
// caller passes the owner position (not the record centre) as the form-9 centre.
Contact ResolveLocal(int partner_form, const LocalInput& input) noexcept;
Contact Resolve92(const LocalInput& input) noexcept;
Contact Resolve93(const LocalInput& input) noexcept;
Contact Resolve94(const LocalInput& input) noexcept;
Contact Resolve96(const LocalInput& input) noexcept;
Contact Resolve97(const LocalInput& input, std::uint32_t partner_word4) noexcept;
Contact Resolve98(const LocalInput& input) noexcept;
Contact Resolve911(const LocalInput& input) noexcept;
Contact Resolve915(const LocalInput& input) noexcept; // swept flat slab (landing, head bump, side push), upright unyawed untilted partner
Contact Resolve913(const LocalInput& input) noexcept; // one-sided swept slab, upright unyawed partner

// 1/4 and 4/1 (fn_800298AC): a form-1 cylinder (+0x14 radius, +0x18 half height) against a form-4 box in the box frame
// (frame yaw = box owner yaw + box record yaw). Synthetic-interpreter expectation. kind 0: no contact; 1: the cylinder
// lands on the box top (lift_y moves it up); 2: its head meets the box bottom (lift_y moves it down); 3: side contact,
// the cylinder is pushed to the nearest face (target_x/target_z in the box frame; the y position is kept).
struct Input14 {
    Dims cylinder{}, box{};
    float cylinder_y = 0, box_y = 0; // world heights of the two record centres
    float local_x = 0, local_z = 0;  // cylinder centre minus box centre, in the box frame
};
struct Contact14 {
    int kind = 0;
    float lift_y = 0, target_x = 0, target_z = 0;
};
Contact14 Resolve14(const Input14& input) noexcept;

// 1/1 (fn_8002A55C): two form-1 cylinders (+0x14 radius, +0x18 half height) at their world record centres.
// Synthetic-interpreter expectation. kind 0: no contact; 1: record 1 lands on record 2 (owner 1 moves up by lift_y);
// 2: record 2 lands on record 1 (owner 2 moves up by lift_y); 3: side contact, owner 1 moves by (push_x, push_z)
// and owner 2 by minus the unscaled normal.
struct Input11 {
    Dims dims1{}, dims2{};
    Vec3 center1{}, center2{};
};
struct Contact11 {
    int kind = 0;
    float lift_y = 0, push_x = 0, push_z = 0; // owner 1 side push (scaled normal)
    float normal_x = 0, normal_z = 0;        // owner 2 side push is minus the unscaled normal
};
Contact11 Resolve11(const Input11& input) noexcept;

// Centre-based pairs (both owners world-space, no frame). Deltas are applied to
// the owners by the caller; `applied` records whether the gating let that side move.
struct SpherePair {
    bool reacted = false;
    Vec3 delta1{}, delta2{};
    bool applied1 = false, applied2 = false;
    std::uint16_t flags1 = 0, flags2 = 0;
    bool unmodelled = false;
    bool second_side_exact = true; // false: 9/9 second-side scale is not reconciled
    // 9/9 only: the second side's table-object write (0x8003AF48..0x8003AF94) is -(dir * 0.51 * depth),
    // without the 0.49 * depth factor of its own push; set when applied2.
    bool has_table2 = false;
    Vec3 table2{};
};
struct PairInput {
    Vec3 center1{}, center2{};
    Dims dims1{}, dims2{};
    PushSide side1{}, side2{};
    Vec3 previous1{}, previous2{}; // previous record centres (used by 9/12 only)
};
// 9/9: even-ish horizontal push, 0.49 of the penetration on each side.
SpherePair Resolve99(const PairInput& input) noexcept;
// 9/12 fn_800351F0 (form-9 record first = reference frame, form-12 record second), any yaw (the result is yaw-invariant), tilt unmodelled:
// contact segment from (rho 0, +b) to (rho a, -b), mirror push of rho - 2*f30 along the horizontal direction.
// The reaction gate is the plain box test or the distance-to-segment test (foot (f30, yseg) closer than A with f30 > 0 and |yseg| < b); the vertical push path (previous local height below -(A + b)) is modelled too.
SpherePair Resolve912(const PairInput& input) noexcept;
// 9/0: symmetric 0.49 push; a vertical direction when form-0 word4 has 0x10000000.
SpherePair Resolve90(const PairInput& input) noexcept;
// 9/10: measured trigger only (a + a9 - 0.1 radius); sets 0x01, moves nothing.
SpherePair Resolve910(const PairInput& input) noexcept;
// 9/10 as fn_800282DC does it (interpreter-verified, synthetic): a swept-sphere segment test.
// `cur` is the sweeping owner's position (+0x60), `start` the segment start (first-frame value
// (cur.x + 0.001, cur.y, cur.z) or the sweeping record's centre once word4 0x40000000 is set),
// `a_sweep`/`a_other` the records' 0x14 dimensions, `center` the other record's world centre.
// Hit when the line through start and cur passes closer than a_sweep + a_other to the centre and
// the closest point lies on the segment or an end point is that close. Moves nothing; a zero
// length segment never hits (the reference divides 0 by 0).
bool Sweep910(Vec3 cur, Vec3 start, float a_sweep, float a_other, Vec3 center) noexcept;
inline constexpr std::uint32_t kWord4SweepStarted = 0x40000000; // set by 9/10 on its first call

// 9/1 against a vertical form-1 cylinder. zero_push false is fn_80039D48 (push&1 variant),
// zero_push true is fn_8002FD44 (form-1 push byte zero); both are fitted to the interpreter
// including the side contact. The caller passes the form-9 OWNER position as center1 (the
// handlers ignore the record centre). axis_select mirrors global 0x8042C1A0 (-1: default).
// Synthetic-interpreter fit, not retail parity.
struct CylinderPair {
    bool reacted = false, unmodelled = false;
    Vec3 delta9{}, delta1{};
    bool applied9 = false, applied1 = false;
    std::uint16_t flags9 = 0, flags1 = 0;
};
CylinderPair Resolve91(const PairInput& input, bool zero_push, int axis_select = -1) noexcept;

// ---------------------------------------------------------------------------
// Contact recording and damage (fn_8003B7C8, fn_8003B97C). The reference has no
// crush rule: pair handlers move owners in place and these two routines are the
// only damage path. Synthetic expectation of an interpreter model; not retail
// parity. The kind table at 0x80241370 is passed in as `kind_mask` by the caller
// (its values are not recorded here); the team lookup fn_800419BC is `same_team`.
struct ContactEntry {
    std::int16_t slot = -1, other_slot = -1; // free when other_slot is -1 (byte 0xFF)
    std::uint32_t other_owner = 0;           // opaque owner id, not a pointer
};
struct ContactList {
    static constexpr int capacity = 8;
    std::array<ContactEntry, capacity> entries{};
    std::uint16_t count = 0;
    std::uint16_t flags = 0; // owner flag halfword (+8)
};
// Records the contact in `list` for owner side `self` against `other`. Skipped
// when self word4 has 0x08 or other word4 has 0x04. The overlap flag is set even
// when the 8-entry list is full (the entry is then dropped).
void RecordContact(ContactList& list, const PushSide& self, const PushSide& other,
                   std::int16_t self_slot, std::int16_t other_slot, std::uint32_t other_owner) noexcept;

struct DamageInput {
    PushSide attacker, victim;       // damage_byte: attack level (&3) / defense ((&0xC)>>2)
    std::uint16_t victim_flags = 0;  // owner flag halfword; 0x20 damaged, 0x80 guard
    std::int16_t victim_hp = 0;
    std::int16_t attacker_strength = 0; // attacker owner +4
    std::uint8_t kind_mask = 0;      // table[victim.kind], 0 when kind >= 12
    bool same_team = false;
};
struct DamageOutcome {
    bool damaged = false;
    std::uint16_t victim_flags = 0;
    std::uint8_t victim_damage_byte = 0;
    std::int16_t victim_hp = 0;
};
// Needs victim word4 0x400, attack level above defense, kind_mask & attacker
// damage byte non-zero, not same-team when both kinds are 0, 1 or 9, and not an
// already damaged guarded (0x80 and 0x20) victim. Then flag 0x20 and damage byte
// 0x10 are set; HP drops by 1 (word4 0x800), by attacker strength, or not at all
// (word4 0x20000). A solid with a zero damage byte never satisfies this.
DamageOutcome ApplyDamage(const DamageInput& input) noexcept;

} // namespace port::ccl_shapes
