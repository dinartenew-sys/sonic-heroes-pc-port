#include "port/stage_session.hpp"
#include "port/stage_locator.hpp"
#include "game/storyTable.h"

#include <stdexcept>
#include <string>

namespace port::stage_session {
namespace {
namespace sr = set_runtime;

int ActionStageId(const std::filesystem::path& prefix) {
    const auto name = prefix.filename().wstring();
    if (name.size() == 3 && (name[0] == L's' || name[0] == L'S') &&
        name[1] >= L'0' && name[1] <= L'9' && name[2] >= L'0' && name[2] <= L'9') {
        const int number = 10 * (name[1] - L'0') + name[2] - L'0';
        const int id = ACTIONSTAGE_OCEAN_01 + number - 1;
        if (id >= ACTIONSTAGE_OCEAN_01 && id <= ACTIONSTAGE_SKYEGG2_14) return id;
    }
    throw std::invalid_argument("A fresh action stage requires a layout prefix s01 through s14");
}
void Check(sr::Status status, const char* action) {
    if (!status) throw std::runtime_error(std::string(action) + ": " + sr::ErrorName(status.error) +
                                         " / " + tasks::ErrorName(status.task_error));
}
void Check(tasks::Status status, const char* action) {
    if (!status) throw std::runtime_error(std::string(action) + ": " + tasks::ErrorName(status.error));
}
} // namespace

std::unique_ptr<Session> Session::Open(const std::filesystem::path& prefix, std::uint8_t team,
                                       bool control_team, const std::filesystem::path& ground_path,
                                       bool follow_camera, bool diagnostic_target) {
    if (follow_camera && !control_team)
        throw std::invalid_argument("Stage follow camera requires a controlled team");
    if (!ground_path.empty() && !control_team)
        throw std::invalid_argument("Stage ground requires a controlled team");
    if (diagnostic_target && ground_path.empty())
        throw std::invalid_argument("Strike target requires a controlled terrain stage");
    const auto id = ActionStageId(prefix);
    const auto start = stage_locator::LookupStart(id, team);
    if (!start) throw std::invalid_argument("Missing start locator for this stage and team");

    auto stage = std::unique_ptr<Session>(new Session());
    stage->summary_.stage_id = id;
    stage->summary_.team = team;
    stage->summary_.leader_position = {start->x, start->y, start->z};
    sr::RangeInputs inputs;
    if (control_team) {
        if (!ground_path.empty()) {
            auto decoded = collision::ReadFile(ground_path);
            if (!decoded.ok) throw std::runtime_error("Loading stage ground: " + decoded.error);
            stage->ground_ = std::make_unique<stage_ground::Ground>(std::move(decoded.resource));
        }
        stage->team_.emplace(*start, stage->ground_.get(), team, &stage->solids_);
        if (diagnostic_target) stage->summary_.target = stage->team_->PlaceStrikeTarget();
        const auto& state = stage->team_->Snapshot();
        if (follow_camera) {
            stage->camera_.emplace(state, stage->ground_.get());
            stage->summary_.camera = stage->camera_->Snapshot();
        }
        stage->summary_.formation = state;
        stage->summary_.leader_position = state.positions[state.leader];
        inputs.teams[0] = {state.leader, {0, 1, 2}};
        for (std::size_t role = 0; role < state.positions.size(); ++role)
            inputs.history[role][0] = state.positions[role];
    } else {
        inputs.history[0][0] = stage->summary_.leader_position;
    }
    const auto paths = sr::StageLayoutPaths(prefix, team, 0);
    Check(paths.status, "Selecting stage layouts");
    sr::Config config;
    config.enable_springs = stage->ground_ != nullptr;
    config.enable_rings = stage->ground_ != nullptr;
    config.enable_switches = stage->ground_ != nullptr;
    auto loaded = sr::StageSetRuntime::LoadStageFiles(paths.value, inputs, config, sr::MissingLayout::EmptyLayer);
    if (!loaded) throw std::runtime_error(std::string("Loading stage layouts: ") +
                                         sr::ErrorName(loaded.status.error) + " " + loaded.detail);
    stage->set_ = std::move(loaded.runtime);
    const auto initial = stage->set_->Snapshot();
    Check(initial.status, "Reading stage import");
    stage->summary_.imported_slots = initial.value.imported_slots;
    Check(stage->tasks_.Initialize(), "Creating stage roots");
    Check(stage->set_->StartGenerator(stage->tasks_), "Starting stage object generation");
    return stage;
}

stage_solids::Id Session::AddSolid(stage_solids::Vector position, stage_solids::Vector half_extent) {
    if (summary_.shutdown_clean || !ground_) throw std::logic_error("Solid requires an active terrain stage");
    return solids_.Insert(position,half_extent);
}

bool Session::RemoveSolid(stage_solids::Id id) {
    if (summary_.shutdown_clean) throw std::logic_error("Solid removal after shutdown");
    return solids_.Erase(id);
}

void Session::Tick(const input::PadStatus& normalized, const std::vector<stage_solids::Update>& solids) {
    if (summary_.shutdown_clean) throw std::logic_error("Stage frame after shutdown");
    solids_.Publish(solids);
    sr::Query<std::uint8_t> history;
    if (team_) {
        const auto before = team_->Snapshot();
        team_->Step(normalized);
        const auto& state = team_->Snapshot();
        if (ground_) {
            std::array<stage_spring::Motion, 3> motions;
            for (unsigned role = 0; role < 3; ++role) {
                const auto& p = state.positions[role];
                // Void recovery restores spawn positions, not swept travel.
                // Handoffs keep every member's position, so their normal
                // motion is recorded on the handoff tick.
                const auto& old = state.void_recoveries != before.void_recoveries
                    ? p : before.positions[role];
                motions[role] = {{old.x,old.y,old.z}, {p.x,p.y,p.z}};
            }
            Check(set_->SetSpringMotions(motions), "Recording spring contact motion");
            Check(set_->SetRingMotions(motions), "Recording ring contact motion");
            Check(set_->SetSwitchMotions(motions), "Recording switch contact motion");
        }
        history = set_->RecordTeamPositions(0, state.leader, state.positions);
        summary_.formation = state;
        summary_.leader_position = state.positions[state.leader];
    } else {
        history = set_->RecordPlayerPosition(0, summary_.leader_position);
    }
    Check(history.status, "Recording stage leader history");
    const auto run = tasks_.Run(tasks::Pass::Exec);
    Check(run.status, "Running stage tasks");
    if (!run.timing_available) throw std::runtime_error("Stage frame timing unavailable");
    if (ground_) {
        auto springs = set_->ObserveSprings();
        Check(springs.status, "Reading spring contacts");
        for (unsigned role = 0; role < 3; ++role)
            if (springs.value.launches[role]) team_->LaunchSpring(role, springs.value.launches[role]->impulse);
        summary_.springs = std::move(springs.value);
        auto rings = set_->ObserveRings();
        Check(rings.status, "Reading ring pickups");
        summary_.rings = std::move(rings.value);
        auto switches = set_->ObserveSwitches();
        Check(switches.status, "Reading stage switches");
        summary_.switches = std::move(switches.value);
        summary_.formation = team_->Snapshot();
    }
    const auto activity = set_->ObserveGenerator();
    Check(activity.status, "Reading stage generation");
    Check(activity.value.status, "Generating stage objects");
    summary_.leader_history_head = history.value;
    summary_.frames = activity.value.frames;
    if (summary_.target) summary_.target->ApplyStrike(summary_.formation, *ground_, summary_.frames);
    summary_.requests = activity.value.requests;
    summary_.creations = activity.value.creations;
    summary_.retirements = activity.value.retirements;
    summary_.object_execs = activity.value.object_execs;
    summary_.live_objects = activity.value.live_objects;
    if (camera_) {
        camera_->Step(summary_.formation);
        summary_.camera = camera_->Snapshot();
    }
}

void Session::Close() {
    if (summary_.shutdown_clean) return;
    Check(tasks_.Shutdown(), "Shutting down stage tasks");
    const auto closed = set_->Snapshot();
    Check(closed.status, "Reading stage shutdown");
    const auto activity = set_->ObserveGenerator();
    Check(activity.status, "Reading final stage ownership");
    if (closed.value.live_tasks || closed.value.reserved_slots || closed.value.fault != sr::Error::None ||
        activity.value.live_objects || activity.value.creations != activity.value.retirements ||
        tasks_.Snapshot().object_count) throw std::runtime_error("Incomplete stage shutdown");
    summary_.shutdown_clean = true;
}
} // namespace port::stage_session
