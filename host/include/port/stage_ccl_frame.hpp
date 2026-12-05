#pragma once

#include "port/ccl_engine.hpp"
#include "port/stage_ccl.hpp"
#include "port/stage_team.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

// ADR-0001 phase 1: shadow adapter. Runs the opt-in pair engine over the three team bodies and a
// stage_ccl::World's records and REPORTS what the engine would do. It never writes to Team:
// callers pass feet positions in and read ShadowResult out. Synthetic interpreter-derived
// expectations, not retail parity. Run resolves the team bodies one at a time against the
// records (the legacy World semantics, no team-versus-team pairs); RunTeam puts all three bodies
// and the records in one engine frame, so the bodies also push each other (9/9), which the legacy
// World never does. All bodies are kind body.kind with object id 0: a kind-0 owner with id 1 or
// more has its 9/0 push redirected to a table object (fn_800308F0), reported as ShadowResult::redirect_delta.
//
// ADR-0001 phase 2: SetBodyIds gives the bodies real object ids (records then follow the largest id), and
// WriteBack(Team&) runs one RunTeam frame on the team's feet and applies the results through
// Team::ApplyCollision. Host interpretation, not verified against the retail game: the 0x802AD0D0 table object
// of a player id is the player itself, so a redirected 9/0 push moves the body like any other push. The engine
// is rebuilt every frame, so hit lists do not persist between frames.
namespace port::stage_ccl_frame {

struct ShadowResult {
    ccl_shapes::Vec3 position{}; // engine form-9 centre after the frame
    std::uint16_t flags = 0;     // owner flag halfword
    std::uint16_t hit_count = 0;
    bool moved = false;
    std::size_t unmodelled_calls = 0;       // unmodelled handler calls involving this body
    std::size_t frame_unmodelled_calls = 0; // all unmodelled calls of the frame (record-record pairs included)
    ccl_shapes::Vec3 table_delta{};          // every table-object write (object id >= 1): mirrored pushes + redirects
    ccl_shapes::Vec3 redirect_delta{};       // redirected 9/0 pushes only, not in `position`
    std::size_t table_pushes = 0;
    std::int16_t hp = 0;                     // owner +6 after the frame (damage, SetDamage)
};

// Opt-in damage (default: none, as the engine Config default). The kind mask is the table the reference reads at
// 0x80241370 (by victim kind); same_team stands for fn_800419BC on two object ids. Attack (+4) and hit points (+6)
// are given to every body and every record owner.
struct DamageSetup {
    std::array<std::uint8_t, 12> kind_mask{};
    std::function<bool(std::uint32_t, std::uint32_t)> same_team;
    std::int16_t body_attack = 0, body_hp = 0, record_attack = 0, record_hp = 0;
};

class Shadow final {
public:
    Shadow(const stage_ccl::World& world, ccl_shapes::PushSide body, float radius);
    // `feet` and `previous_feet` are the Team's foot positions; the form-9 centre is one radius above.
    std::array<ShadowResult, 3> Run(const std::array<ccl_shapes::Vec3, 3>& feet,
                                    const std::array<ccl_shapes::Vec3, 3>& previous_feet);
    std::array<ShadowResult, 3> RunTeam(const std::array<ccl_shapes::Vec3, 3>& feet,
                                        const std::array<ccl_shapes::Vec3, 3>& previous_feet);
    // Object ids of the three bodies (default 0). Records get ids from max(ids) + 1.
    void SetBodyIds(const std::array<std::uint32_t, 3>& ids) noexcept { ids_ = ids; }
    void SetDamage(DamageSetup damage) { damage_ = std::move(damage); }
    // Hit points of the record owners after the last Run/RunTeam frame (World order; Run keeps the last body's frame).
    const std::vector<std::int16_t>& RecordHp() const noexcept { return record_hp_; }
    // Opt-in write-back: one RunTeam frame from the team's feet and previous feet, applied to the team.
    // Refuses (returns false, changes nothing) while the team has a legacy SetCclWorld world, so the two paths
    // never both run. `out`, when given, receives the frame's results.
    bool WriteBack(stage_team::Team& team, std::array<ShadowResult, 3>* out = nullptr);
private:
    // One engine frame with bodies [first, first + count) and every record.
    void RunBodies(std::size_t first, std::size_t count, const std::array<ccl_shapes::Vec3, 3>& feet,
                   const std::array<ccl_shapes::Vec3, 3>& previous_feet, std::array<ShadowResult, 3>& out);
    const stage_ccl::World& world_;
    ccl_shapes::PushSide body_;
    float radius_;
    std::array<std::uint32_t, 3> ids_{};
    DamageSetup damage_;
    std::vector<std::int16_t> record_hp_;
};

} // namespace port::stage_ccl_frame
