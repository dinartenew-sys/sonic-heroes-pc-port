#pragma once

#include "port/set_runtime.hpp"
#include "port/stage_camera.hpp"
#include "port/stage_ground.hpp"
#include "port/stage_death.hpp"
#include "port/stage_locator.hpp"
#include "port/stage_object_solids.hpp"
#include "port/stage_team.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

// Forward-declared: the engine headers use names (near) that <windows.h> defines as macros.
namespace port::stage_ccl_frame { class Shadow; }

namespace port::stage_session {
// Host results state, not the original results screen: the frame a member reached the goal ring and the
// team's ring count then. After it, the session keeps running objects but gives the team neutral input.
struct StageClear {
    std::uint64_t frame = 0; // Stage frame (generator frame number) of the reach.
    unsigned member = 0;     // Role that touched the ring.
    unsigned rings = 0;      // Team ring count at the clear.
    set_runtime::SlotId slot = 0;
};
// Host death and restart, not the original death sequence (no animation, lives or fade): on a death the
// ring count returns to zero and the team restarts at the latest passed checkpoint, else the stage start.
enum class DeathCause : std::uint8_t { Surface, Void, Enemy };
struct StageDeath {
    std::uint64_t frame = 0;  // Stage frame (generator frame number) of the death.
    unsigned member = 0;      // Role that crossed the death surface or touched the enemy (void: 0).
    DeathCause cause = DeathCause::Surface;
    std::uint32_t polygon = 0; // Death surface polygon, for DeathCause::Surface.
    std::optional<set_runtime::SlotId> checkpoint; // Post restarted at; empty means the stage start.
};
struct StageHurt {
    std::uint64_t frame = 0; // Stage frame of the hit.
    unsigned member = 0;     // Role knocked back.
    unsigned rings = 0;      // Rings lost.
};
struct SummaryData {
    int stage_id = 0;
    std::uint8_t team = 0, leader_history_head = 0;
    set_runtime::Vec3 leader_position;
    stage_team::State formation{};
    std::optional<stage_camera::View> camera;
    set_runtime::SpringFrame springs;
    set_runtime::RingFrame rings;
    set_runtime::SwitchFrame switches;
    set_runtime::GoalFrame goal;
    std::optional<StageClear> clear; // Set once, on the frame the goal ring is reached.
    set_runtime::CheckpointFrame checkpoints;
    set_runtime::JumpPanelFrame jump_panels;
    set_runtime::DashPanelFrame dash_panels;
    set_runtime::DashRingFrame dash_rings;
    set_runtime::CannonFrame cannons;
    set_runtime::BalloonFrame balloons;
    set_runtime::ItemBoxFrame item_boxes;
    set_runtime::SignalFrame signals;
    set_runtime::SetCollisionFrame set_collisions;
    set_runtime::RuinFrame ruins;
    std::uint64_t ruin_solids = 0;   // moving-solid boxes of present ruins after this frame
    std::uint64_t ruin_overflow = 0; // ruin boxes refused by a full solid world, summed over frames
    std::uint64_t volume_records = 0;           // volume records in the session engine world this frame
    std::uint64_t volume_unmodelled_frames = 0; // live pitched/rolled volumes, summed over frames
    std::uint64_t object_records = 0;           // unrotated wall and solid item box records in that world this frame
    std::uint64_t engine_overflow = 0;          // records refused by a full engine world, summed over frames
    std::uint64_t host_solids = 0;              // rotated walls and signals in the host push-out world this frame
    std::uint64_t host_overflow = 0;            // host solids refused by a full world, summed over frames
    std::uint64_t host_pushes = 0;              // members moved by the host push-out, summed over frames
    set_runtime::FormGateFrame form_gates;
    set_runtime::BreakableFrame breakables;
    set_runtime::EnemyFrame enemies;
    // Host damage policy (stage_enemy.hpp): ring-losing hits, rings lost by them and the protection left.
    std::uint64_t hurts = 0, rings_lost = 0;
    unsigned protection = 0;
    std::optional<StageHurt> last_hurt;
    std::uint64_t deaths = 0;
    std::optional<StageDeath> last_death;
    std::size_t death_polygons = 0; // Accepted death surface polygons (EnableDeathSurfaces), 0 when off.
    std::optional<stage_team::BreakableTarget> target;
    std::uint64_t ccl_engine_frames = 0; // frames the opt-in pair engine wrote back (EnableCclEngine)
    std::uint64_t frames = 0, requests = 0, creations = 0, retirements = 0, object_execs = 0;
    std::size_t imported_slots = 0, live_objects = 0; // Live after the last frame, before shutdown.
    bool shutdown_clean = false;
};

// One fresh single-team action stage. Owns the task tree and the SET context
// for the lifetime of the host's frame loop.
class Session final {
public:
    static std::unique_ptr<Session> Open(const std::filesystem::path& prefix, std::uint8_t team,
                                         bool control_team = false,
                                         const std::filesystem::path& ground_path = {},
                                         bool follow_camera = false, bool diagnostic_target = false);
    // Publish one complete translating-solid interval before team movement.
    // Omitted objects remain stationary; invalid batches reject the tick.
    void Tick(const input::PadStatus& normalized = {}, const std::vector<stage_solids::Update>& solids = {});
    stage_solids::Id AddSolid(stage_solids::Vector position, stage_solids::Vector half_extent);
    // Attach a bounded host-authored pose sequence to the stage task lifecycle.
    // Each pose is published before Team movement; the cursor advances in Exec.
    void TrackSolid(stage_solids::Id id, std::vector<stage_solids::Vector> positions);
    bool RemoveSolid(stage_solids::Id id);
    const stage_solids::World& Solids() const noexcept { return solids_; }
    // ADR-0001: after each team Step, run the pair engine once over the three team bodies and `world`'s records
    // and write the result back. Bodies get object ids team*3+1..+3 (a host choice; retail player ids are
    // 1..6). Phase 3: a session with stage ground enables it at Open with an empty session-owned world and
    // kDefaultCclBody, so team members push each other; this call replaces that world. Refused (returns
    // false) without a team or while the team has a legacy SetCclWorld world. `world` must outlive the
    // session. Synthetic, not retail parity.
    static constexpr ccl_shapes::PushSide kDefaultCclBody{0, 1, 0, 0};
    bool EnableCclEngine(const stage_ccl::World& world, ccl_shapes::PushSide body);
    // Stops the per-frame engine run (returns whether it was running), e.g. for the legacy SetCclWorld path.
    bool DisableCclEngine() noexcept;
    bool CclEngineEnabled() const noexcept { return ccl_frame_ != nullptr; }
    // Opt-in death surfaces from the stage's death collision file (Seaside Hill: s01_xx.cl). Requires a
    // terrain session; call before the first Tick. Without it only the void test causes a death.
    void EnableDeathSurfaces(const std::filesystem::path& path);
    void Close();
    ~Session();
    const SummaryData& Summary() const noexcept { return summary_; }
    const stage_ground::Ground* Ground() const noexcept { return ground_.get(); }
    // Host diagnostics (route probe), not game behaviour: the team's control yaw, and a restart at an arbitrary
    // point facing `yaw` that is not a death (rings, posts and counters are kept). Teleport requires a terrain
    // session before shutdown and throws, leaving the team unchanged, where the point has no support.
    std::optional<std::int32_t> ControlYaw() const noexcept;
    void Teleport(float x, float y, float z, std::int32_t yaw);
private:
    struct SolidTrack { stage_solids::Id id = 0; tasks::TaskHandle task; };
    Session() = default;
    SummaryData summary_;
    std::unique_ptr<stage_ground::Ground> ground_;
    stage_solids::World solids_; // Outlives the team's borrowed collision world.
    std::vector<stage_solids::Update> track_updates_, published_updates_;
    std::vector<SolidTrack> solid_tracks_;
    // Present ruins' boxes as host translating solids (stage_ruin.hpp), published before the next team step.
    struct RuinSolid { set_runtime::SlotId slot = 0; std::array<stage_solids::Id, 2> ids{}; };
    std::vector<RuinSolid> ruin_solids_;
    std::vector<stage_solids::Update> ruin_updates_;
    void SyncRuinSolids();
    std::optional<stage_team::Team> team_;
    std::optional<stage_locator::Start> start_;
    std::unique_ptr<stage_death::Surfaces> death_;
    void Die(DeathCause cause, unsigned member, std::uint32_t polygon);
    std::optional<stage_camera::Follow> camera_;
    stage_ccl::World default_ccl_world_; // Empty; the default engine world until EnableCclEngine replaces it.
    std::unique_ptr<stage_ccl_frame::Shadow> ccl_frame_;
    const stage_ccl::World* ccl_world_ = nullptr; // The world ccl_frame_ reads.
    // Host approximation for rotated walls and signals (port::stage_object_solids); used only with the
    // session-owned engine world, after its write-back.
    stage_object_solids::World host_solids_;
    void PushOutOfHostSolids();
    void HurtByEnemies();
    std::unique_ptr<set_runtime::StageSetRuntime> set_;
    tasks::TaskRuntime tasks_; // Destroy tasks before their stage.
};
} // namespace port::stage_session
