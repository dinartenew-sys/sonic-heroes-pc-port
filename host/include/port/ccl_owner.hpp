#pragma once

#include "port/ccl_shapes.hpp"
#include "port/stage_ccl.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

// Collision-owner (C_COLLI) lifecycle of SET-placed objects, mirrored from
// 0x8003C200 Init, 0x8003BC38 Entry, 0x8003BE78 ClearInfo, 0x80021384 CalcRange
// and the frame reset in 0x800215A8. Lifecycle numbers are synthetic
// interpreter observations (scripts/probe_set_ownership.py), not retail parity.
// Opt-in: nothing here is connected to Team unless the caller exports the
// registry into a stage_ccl::World and passes that to Team::SetCclWorld.
namespace port::ccl_owner {

inline constexpr int kKindCount = 10; // Entry registers kinds 0..9; larger kinds are cleared only
inline constexpr std::array<std::uint16_t, kKindCount> kListCap = {16, 128, 128, 128, 256, 128, 128, 128, 256, 16};
inline constexpr std::size_t kMaxShapes = 16; // host limit; the reference allocates count*0x30 bytes
inline constexpr std::uint16_t kFlagOwnsShapes = 0x8000; // set by Init: record array is a private copy
inline constexpr std::uint16_t kFlagKindExtra = 0x0040;  // set by Init for kinds 2, 3, 7
inline constexpr std::uint16_t kEntryClearedFlags = 0x013F;
inline constexpr std::uint32_t kWord4WorldSpace = 0x20;
inline constexpr std::uint32_t kWord4AddOffset = 0x8000;
inline constexpr std::uint32_t kWord4SkipPair = 0x10; // static reading of the pair loops

struct Shape { // one 0x30-byte CCL_INFO record
    std::uint8_t form = 0, push_byte = 0, damage_byte = 0;
    std::uint32_t word4 = 0;
    ccl_shapes::Vec3 center{};
    ccl_shapes::Dims dims{};
    std::uint16_t angle_x = 0, angle_y = 0, angle_z = 0; // record +0x24/+0x28/+0x2C, 65536 per turn
    int reactor_refs = 0;                                 // shared reactor refcount (+0x20); host model only
};

struct Pose {
    ccl_shapes::Vec3 position{}, previous{};
    std::uint16_t angle_x = 0, angle_y = 0, angle_z = 0; // owner +0x6C/+0x70/+0x74
};

class Owner final {
public:
    // Returns 0 or -1 (count 0 or above kMaxShapes, the reference's allocation failure value).
    int Init(const Shape* shapes, std::size_t count, std::uint8_t kind) noexcept;
    void ClearInfo() noexcept; // hit count 0, flags &= ~0x13F, shape byte3 bit 0x10 cleared
    // Frees the record array when Init made it; returns whether a reactor reached 0.
    int Free() noexcept;
    std::uint16_t kind() const noexcept { return kind_; }
    std::uint16_t flags() const noexcept { return flags_; }
    std::uint16_t hit_count() const noexcept { return hit_count_; }
    float range() const noexcept { return range_; }
    std::size_t shape_count() const noexcept { return count_; }
    const Shape& shape(std::size_t i) const noexcept { return shapes_[i]; }
    Pose pose;
    void set_flag_bits(std::uint16_t bits) noexcept { flags_ = static_cast<std::uint16_t>(flags_ | bits); }
    void set_hit_count(std::uint16_t n) noexcept { hit_count_ = n; }
    // Host-model overrides for replaying a captured owner state (tests, probes): Init derives both
    // values itself, so these replace flags (+8) and range (+0xC) afterwards.
    void ForceFlags(std::uint16_t flags) noexcept { flags_ = flags; }
    void ForceRange(float range) noexcept { range_ = range; }
    // Pair handlers edit a record's damage byte (+3) in place; the range is not recomputed.
    void SetDamageByte(std::size_t i, std::uint8_t value) noexcept { shapes_[i].damage_byte = value; }
    // 9/10 stores word4 bit 0x40000000 into the sweeping record on its first call.
    void SetWord4(std::size_t i, std::uint32_t value) noexcept { shapes_[i].word4 = value; }
    // The reference re-runs CalcRange after SetCollisionParameter edits shapes.
    void EditShape(std::size_t i, const Shape& s) noexcept;
private:
    void CalcRange() noexcept;
    std::uint16_t kind_ = 0, hit_count_ = 0, flags_ = 0;
    std::size_t count_ = 0;
    float range_ = 0;
    std::array<Shape, kMaxShapes> shapes_{};
};

// Per-kind lists rebuilt every frame (non-owning). Pointers are valid for the
// frame only: the reference never unregisters on destruction either.
class Registry final {
public:
    // Clears the shapes' pair state and appends to the kind's list unless the cap is reached
    // or the kind is above 9 (cleared only). Returns whether the owner was listed.
    bool Entry(Owner& owner) noexcept;
    // Frame reset: saved2/3 keep the previous kind 2 and 3 counts, then all lists empty.
    void BeginFrame() noexcept;
    const std::vector<Owner*>& List(int kind) const noexcept { return lists_[static_cast<std::size_t>(kind)]; }
    std::size_t Count(int kind) const noexcept { return lists_[static_cast<std::size_t>(kind)].size(); }
    std::size_t Saved2() const noexcept { return saved2_; }
    std::size_t Saved3() const noexcept { return saved3_; }
private:
    std::array<std::vector<Owner*>, kKindCount> lists_{};
    std::size_t saved2_ = 0, saved3_ = 0;
};

// SET object pose follow, as in the bobsleigh volume Exec: while the game runs
// and the parent is alive, previous = position, pose copied from the parent,
// then Entry; otherwise ClearInfo.
bool UpdateFromParent(Owner& owner, Registry& registry, bool running, const Pose* parent) noexcept;

struct ExportStats {
    std::size_t added = 0, skipped_pair_bit = 0, skipped_tilt = 0, skipped_form = 0, rejected = 0;
};
// Appends the records of the listed owners of the kinds in `kind_mask` (bit k = kind k)
// to `world`: world centre = owner position + centre rotated by the owner yaw (word4 0x20
// raw, 0x8000 added unrotated); yaw = owner yaw (unless 0x20/0x8000) + record yaw.
// Owners or records with X/Z tilt are skipped (not modelled). `exclude` is skipped.
ExportStats ExportToWorld(const Registry& registry, std::uint32_t kind_mask, const Owner* exclude,
                          stage_ccl::World& world) noexcept;
} // namespace port::ccl_owner
