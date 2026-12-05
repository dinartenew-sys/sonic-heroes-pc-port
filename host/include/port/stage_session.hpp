#pragma once

#include "port/set_runtime.hpp"
#include "port/stage_camera.hpp"
#include "port/stage_ground.hpp"
#include "port/stage_team.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

// Forward-declared: the engine headers use names (near) that <windows.h> defines as macros.
namespace port::stage_ccl_frame { class Shadow; }

namespace port::stage_session {
struct SummaryData {
    int stage_id = 0;
    std::uint8_t team = 0, leader_history_head = 0;
    set_runtime::Vec3 leader_position;
    stage_team::State formation{};
    std::optional<stage_camera::View> camera;
    set_runtime::SpringFrame springs;
    set_runtime::RingFrame rings;
    set_runtime::SwitchFrame switches;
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
    void Close();
    ~Session();
    const SummaryData& Summary() const noexcept { return summary_; }
    const stage_ground::Ground* Ground() const noexcept { return ground_.get(); }
private:
    struct SolidTrack { stage_solids::Id id = 0; tasks::TaskHandle task; };
    Session() = default;
    SummaryData summary_;
    std::unique_ptr<stage_ground::Ground> ground_;
    stage_solids::World solids_; // Outlives the team's borrowed collision world.
    std::vector<stage_solids::Update> track_updates_, published_updates_;
    std::vector<SolidTrack> solid_tracks_;
    std::optional<stage_team::Team> team_;
    std::optional<stage_camera::Follow> camera_;
    stage_ccl::World default_ccl_world_; // Empty; the default engine world until EnableCclEngine replaces it.
    std::unique_ptr<stage_ccl_frame::Shadow> ccl_frame_;
    std::unique_ptr<set_runtime::StageSetRuntime> set_;
    tasks::TaskRuntime tasks_; // Destroy tasks before their stage.
};
} // namespace port::stage_session
