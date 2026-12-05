#include "port/stage_session.hpp"
#include "port/stage_ccl_frame.hpp"
#include "port/stage_locator.hpp"
#include "game/storyTable.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <string>
#include <utility>

namespace port::stage_session {
namespace {
namespace sr = set_runtime;
constexpr std::size_t kMaxTrackFrames = 4096;

class SolidTrackTask final : public tasks::TaskObject {
public:
    SolidTrackTask(stage_solids::Id id, std::vector<stage_solids::Vector> positions,
                   std::vector<stage_solids::Update>& pending)
        : TaskObject("StageSolidTrack"), id_(id), positions_(std::move(positions)), pending_(&pending) {}
protected:
    void PrePhysics() override {
        if (next_ >= positions_.size()) return;
        pending_->push_back({id_, positions_[next_]});
        staged_ = true;
    }
    void Exec() override {
        if (!staged_) return;
        ++next_;
        staged_ = false;
    }
private:
    stage_solids::Id id_;
    std::vector<stage_solids::Vector> positions_;
    std::vector<stage_solids::Update>* pending_;
    std::size_t next_ = 0;
    bool staged_ = false;
};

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
    stage->track_updates_.reserve(stage_solids::World::capacity);
    stage->published_updates_.reserve(stage_solids::World::capacity * 2);
    stage->solid_tracks_.reserve(stage_solids::World::capacity);
    stage->summary_.stage_id = id;
    stage->summary_.team = team;
    stage->summary_.leader_position = {start->x, start->y, start->z};
    sr::RangeInputs inputs;
    if (control_team) {
        if (!ground_path.empty()) {
            auto decoded = collision::ReadFile(ground_path);
            if (!decoded.ok) throw std::runtime_error("Loading stage ground: " + decoded.error);
            stage->ground_ = std::make_unique<stage_ground::Ground>(std::move(decoded.resource));
            stage->ground_->SetOneSidedBodies(true); // fn_800E59D0 facing test for stage walls
        }
        stage->team_.emplace(*start, stage->ground_.get(), team, &stage->solids_);
        stage->start_ = *start;
        // ADR-0001 phase 3: terrain sessions run the pair engine by default (team bodies only until stage objects
        // contribute records). Host convenience, not a parity claim; DisableCclEngine turns it off.
        if (stage->ground_) stage->EnableCclEngine(stage->default_ccl_world_, kDefaultCclBody);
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
    config.enable_goal = stage->ground_ != nullptr;
    config.goal_body_radius = stage_team::Team::kBodyRadius;
    config.enable_checkpoint = stage->ground_ != nullptr;
    config.checkpoint_body_radius = stage_team::Team::kBodyRadius;
    config.enable_jump_panel = stage->ground_ != nullptr;
    config.enable_cannon = stage->ground_ != nullptr;
    config.enable_balloon = stage->ground_ != nullptr;
    config.balloon_body_radius = stage_team::Team::kBodyRadius;
    config.enable_item_box = stage->ground_ != nullptr;
    config.item_box_body_radius = stage_team::Team::kBodyRadius;
    config.enable_signal = stage->ground_ != nullptr;
    config.enable_set_collision = stage->ground_ != nullptr;
    config.enable_form_gate = stage->ground_ != nullptr;
    config.form_gate_body_radius = stage_team::Team::kBodyRadius;
    config.enable_breakable = stage->ground_ != nullptr;
    config.breakable_body_radius = stage_team::Team::kBodyRadius;
    config.enable_enemy = stage->ground_ != nullptr;
    config.enemy_body_radius = stage_team::Team::kBodyRadius;
    config.enable_dash_panel = stage->ground_ != nullptr;
    config.enable_dash_ring = stage->ground_ != nullptr;
    config.enable_ruins = stage->ground_ != nullptr;
    config.ruin_body_radius = stage_team::Team::kBodyRadius;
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

void Session::TrackSolid(stage_solids::Id id, std::vector<stage_solids::Vector> positions) {
    if (summary_.shutdown_clean || !ground_)
        throw std::logic_error("Solid tracking requires an active terrain stage");
    if (!solids_.Find(id)) throw std::invalid_argument("Solid tracking requires a live object identity");
    if (positions.empty() || positions.size() > kMaxTrackFrames)
        throw std::invalid_argument("Solid track must contain between 1 and 4096 poses");
    for (const auto& position : positions)
        for (const float coordinate : position)
            if (!std::isfinite(coordinate) || std::abs(coordinate) > 100000)
                throw std::invalid_argument("Solid track coordinates must be finite and within 100000 units");

    const auto existing = std::find_if(solid_tracks_.begin(), solid_tracks_.end(),
        [id](const SolidTrack& track) { return track.id == id; });
    if (existing == solid_tracks_.end() && solid_tracks_.size() == stage_solids::World::capacity)
        throw std::length_error("Solid track capacity exhausted");

    const auto created = tasks_.Spawn<SolidTrackTask>(tasks_.Root(tasks::RootId::L05), id,
                                                       std::move(positions), track_updates_);
    Check(created.status, "Creating solid pose-track task");
    if (existing != solid_tracks_.end()) {
        const auto destroyed = tasks_.DestroySubtree(existing->task);
        if (!destroyed) {
            (void)tasks_.DestroySubtree(created.handle);
            Check(destroyed, "Replacing solid pose-track task");
        }
        existing->task = created.handle;
    } else {
        solid_tracks_.push_back({id, created.handle});
    }
}

bool Session::RemoveSolid(stage_solids::Id id) {
    if (summary_.shutdown_clean) throw std::logic_error("Solid removal after shutdown");
    const auto track = std::find_if(solid_tracks_.begin(), solid_tracks_.end(),
        [id](const SolidTrack& value) { return value.id == id; });
    if (track != solid_tracks_.end()) {
        Check(tasks_.DestroySubtree(track->task), "Removing solid pose-track task");
        solid_tracks_.erase(track);
    }
    return solids_.Erase(id);
}

Session::~Session() = default;

bool Session::EnableCclEngine(const stage_ccl::World& world, ccl_shapes::PushSide body) {
    if (!team_ || team_->HasCclWorld()) return false;
    ccl_frame_ = std::make_unique<stage_ccl_frame::Shadow>(world, body, stage_team::Team::kBodyRadius);
    ccl_world_ = &world;
    const std::uint32_t base = static_cast<std::uint32_t>(summary_.team) * 3u;
    ccl_frame_->SetBodyIds({base + 1, base + 2, base + 3});
    return true;
}

void Session::EnableDeathSurfaces(const std::filesystem::path& path) {
    if (summary_.shutdown_clean || !ground_ || summary_.frames != 0)
        throw std::logic_error("Death surfaces require a fresh terrain stage");
    auto decoded = collision::ReadFile(path);
    if (!decoded.ok) throw std::runtime_error("Loading stage death surfaces: " + decoded.error);
    death_ = std::make_unique<stage_death::Surfaces>(std::move(decoded.resource));
    summary_.death_polygons = death_->Accepted();
}

void Session::Die(DeathCause cause, unsigned member, std::uint32_t polygon) {
    // Restart at the latest passed post, facing its yaw, else at the original start locator. The post's
    // editor parameter (save kind) is recorded by the checkpoint but not interpreted here.
    auto locator = *start_;
    std::optional<sr::SlotId> post;
    if (const auto& latest = summary_.checkpoints.latest) {
        const auto& save = latest->save;
        locator.x = save.position[0]; locator.y = save.position[1]; locator.z = save.position[2];
        locator.yaw = save.yaw;
        locator.state = 0; // Neutral start: an airborne post over a floor keeps its height.
        post = latest->slot;
    }
    team_->Restart(locator);
    Check(set_->ResetRingCount(), "Resetting the ring count");
    ++summary_.deaths;
    summary_.last_death = StageDeath{summary_.frames + 1, member, cause, polygon, post};
}

std::optional<std::int32_t> Session::ControlYaw() const noexcept {
    if (!team_) return std::nullopt;
    return team_->ControlYaw();
}

void Session::Teleport(float x, float y, float z, std::int32_t yaw) {
    if (summary_.shutdown_clean || !team_ || !ground_) throw std::logic_error("Teleport requires a live terrain stage");
    auto locator = *start_;
    locator.x = x; locator.y = y; locator.z = z; locator.yaw = yaw;
    locator.state = 0;
    team_->Restart(locator);
    summary_.formation = team_->Snapshot();
    summary_.leader_position = summary_.formation.positions[summary_.formation.leader];
}

void Session::HurtByEnemies() {
    // Host damage policy (stage_enemy.hpp). The lowest touching role takes the hit; nothing happens after the
    // clear, during protection, or on a frame that already restarted the team.
    if (summary_.protection) --summary_.protection;
    if (summary_.clear || summary_.protection) return;
    if (summary_.last_death && summary_.last_death->frame == summary_.frames + 1) return;
    const auto& state = team_->Snapshot();
    for (unsigned role = 0; role < 3; ++role) {
        const auto& centre = summary_.enemies.touched_centre[role];
        if (!summary_.enemies.touched[role] || !centre || state.held[role]) continue;
        const unsigned rings = summary_.rings.counter.rings;
        if (!rings) { Die(DeathCause::Enemy, role, 0); return; }
        Check(set_->ResetRingCount(), "Resetting the ring count");
        summary_.rings.counter.rings = 0;
        const auto& p = state.positions[role];
        team_->LaunchSpring(role, stage_enemy::Knockback(*centre, {p.x, p.y, p.z}));
        ++summary_.hurts;
        summary_.rings_lost += rings;
        summary_.last_hurt = StageHurt{summary_.frames + 1, role, rings};
        summary_.protection = stage_enemy::kHurtFrames;
        return;
    }
}

void Session::SyncRuinSolids() {
    // Each present ruin's boxes become translating solids at their new centres from the next frame; a ruin that
    // left range (or a box refused by a full world) has none.
    std::vector<RuinSolid> kept;
    kept.reserve(summary_.ruins.live.size());
    summary_.ruin_solids = 0;
    for (const auto& r : summary_.ruins.live) {
        if (!r.boxes[0]) continue;
        auto found = std::find_if(ruin_solids_.begin(), ruin_solids_.end(),
                                  [&](const RuinSolid& s) { return s.slot == r.slot; });
        RuinSolid solid{r.slot, {}};
        if (found != ruin_solids_.end()) {
            solid = *found;
            found->slot = static_cast<set_runtime::SlotId>(-1); // taken
        }
        for (unsigned i = 0; i < 2; ++i) {
            if (!r.boxes[i]) continue;
            const auto& b = *r.boxes[i];
            const stage_solids::Vector centre{b.centre[0], b.centre[1], b.centre[2]};
            if (solid.ids[i]) {
                ruin_updates_.push_back({solid.ids[i], centre});
                ++summary_.ruin_solids;
                continue;
            }
            try {
                solid.ids[i] = solids_.Insert(centre, {b.half[0], b.half[1], b.half[2]});
                ++summary_.ruin_solids;
            } catch (const std::length_error&) { ++summary_.ruin_overflow; }
        }
        kept.push_back(solid);
    }
    for (const auto& old : ruin_solids_) {
        if (old.slot == static_cast<set_runtime::SlotId>(-1)) continue;
        for (auto id : old.ids) if (id) solids_.Erase(id);
    }
    ruin_solids_ = std::move(kept);
}

void Session::PushOutOfHostSolids() {
    // Host approximation after the engine's write-back: each member's body sphere leaves the rotated walls and
    // signals; its flags join the engine's for this frame (overlap, and above when pushed up).
    const float radius = stage_team::Team::kBodyRadius;
    for (std::size_t role = 0; role < 3; ++role) {
        const auto& state = team_->Snapshot();
        if (state.held[role]) continue;
        const auto& feet = state.positions[role];
        const auto r = host_solids_.Resolve({feet.x, feet.y + radius, feet.z}, radius);
        if (!r.moved) continue;
        stage_team::Team::CollisionResult c;
        c.moved = c.reacted = true;
        c.flags = static_cast<std::uint16_t>(state.ccl_flags[role] | ccl_shapes::kFlagOverlap |
                                             (r.above ? ccl_shapes::kFlagAbove : 0));
        c.feet = {r.position.x, r.position.y - radius, r.position.z};
        team_->ApplyCollision(role, c);
        ++summary_.host_pushes;
    }
}

bool Session::DisableCclEngine() noexcept {
    const bool was = ccl_frame_ != nullptr;
    ccl_frame_.reset();
    ccl_world_ = nullptr;
    return was;
}

void Session::Tick(const input::PadStatus& normalized, const std::vector<stage_solids::Update>& solids) {
    if (summary_.shutdown_clean) throw std::logic_error("Stage frame after shutdown");
    if (solids.size() > stage_solids::World::capacity)
        throw std::invalid_argument("Too many solid updates");
    track_updates_.clear();
    const auto pre_physics = tasks_.Run(tasks::Pass::PrePhysics);
    Check(pre_physics.status, "Running pre-physics stage tasks");
    if (!pre_physics.timing_available) throw std::runtime_error("Stage pre-physics timing unavailable");
    published_updates_.clear();
    published_updates_.insert(published_updates_.end(), solids.begin(), solids.end());
    published_updates_.insert(published_updates_.end(), track_updates_.begin(), track_updates_.end());
    published_updates_.insert(published_updates_.end(), ruin_updates_.begin(), ruin_updates_.end());
    ruin_updates_.clear();
    solids_.Publish(published_updates_);
    sr::Query<std::uint8_t> history;
    if (team_) {
        const auto before = team_->Snapshot();
        // Host results state: after the clear the team gets no player input (no original results screen).
        team_->Step(summary_.clear ? input::PadStatus{} : normalized);
        // Once per frame after the team (the only collision owner here) has moved, as fn_800215A8 runs.
        if (ccl_frame_ && ccl_frame_->WriteBack(*team_)) {
            ++summary_.ccl_engine_frames;
            if (ccl_world_ == &default_ccl_world_ && host_solids_.Size()) PushOutOfHostSolids();
        }
        bool restarted = team_->Snapshot().void_recoveries != before.void_recoveries;
        if (ground_ && !summary_.clear) {
            // A void recovery is a death too; it restarts at the latest checkpoint rather than the spawn.
            if (restarted) Die(DeathCause::Void, 0, 0);
            else if (death_) {
                // Host follower policy: only the leader's crossing is a death; a follower that crosses a death
                // surface is set down beside the leader (the retail rule for fallen teammates is unread).
                const auto leader = team_->Snapshot().leader;
                const auto after = team_->Snapshot().positions;
                auto only = [&](unsigned role) {
                    auto moved = before.positions;
                    moved[role] = after[role];
                    return death_->Crossed(before.positions, moved);
                };
                if (const auto hit = only(leader)) {
                    Die(DeathCause::Surface, hit->member, hit->polygon);
                    restarted = true;
                } else {
                    for (unsigned role = 0; role < 3; ++role)
                        if (role != leader && only(role)) team_->Rescue(role);
                }
            }
        }
        const auto& state = team_->Snapshot();
        if (ground_) {
            std::array<stage_spring::Motion, 3> motions;
            std::array<stage_checkpoint::Point, 3> feet;
            for (unsigned role = 0; role < 3; ++role) {
                const auto& p = state.positions[role];
                // Void recovery and restarts move to spawn positions, not swept travel.
                // Handoffs keep every member's position, so their normal
                // motion is recorded on the handoff tick.
                const auto& old = restarted ? p : before.positions[role];
                motions[role] = {{old.x,old.y,old.z}, {p.x,p.y,p.z}};
                feet[role] = {p.x, p.y, p.z};
            }
            Check(set_->SetSpringMotions(motions), "Recording spring contact motion");
            Check(set_->SetRingMotions(motions), "Recording ring contact motion");
            Check(set_->SetSwitchMotions(motions), "Recording switch contact motion");
            Check(set_->SetGoalMotions(motions), "Recording goal contact motion");
            Check(set_->SetBalloonMotions(motions), "Recording item balloon contact motion");
            Check(set_->SetItemBoxMotions(motions), "Recording item box contact motion");
            Check(set_->SetCheckpointFeet(feet), "Recording checkpoint positions");
            Check(set_->SetJumpPanelFeet(feet), "Recording jump panel positions");
            Check(set_->SetDashPanelFeet(feet), "Recording dash panel positions");
            Check(set_->SetDashRingFeet(feet), "Recording dash ring positions");
            Check(set_->SetCannonTeam(feet, team_->Snapshot().leader), "Recording cannon team");
            Check(set_->SetFormGateLeader(motions[state.leader], state.leader), "Recording form gate leader");
            // Host attack policy: the leader during a speed dash or power strike, including one a wall
            // contact ended this tick (a dash pressed against a breakable wall).
            std::array<bool, 3> attacking{};
            attacking[state.leader] = state.attacked || state.action == stage_team::Action::SpeedDash ||
                                      state.action == stage_team::Action::PowerStrike;
            Check(set_->SetBreakableMotions(motions, attacking), "Recording breakable wall contact");
            Check(set_->SetEnemyMotions(motions, attacking), "Recording enemy contact");
            std::array<stage_ruin::Point, 3> centres;
            for (unsigned role = 0; role < 3; ++role)
                centres[role] = {feet[role][0], feet[role][1] + stage_team::Team::kBodyRadius, feet[role][2]};
            Check(set_->SetRuinCentres(centres), "Recording ruin trigger contact");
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
        auto panels = set_->ObserveJumpPanels();
        Check(panels.status, "Reading jump panels");
        // A member a spring launched this frame keeps the spring impulse (host order: springs first).
        for (unsigned role = 0; role < 3; ++role)
            if (panels.value.launches[role] && !summary_.springs.launches[role])
                team_->LaunchSpring(role, panels.value.launches[role]->impulse);
        summary_.jump_panels = std::move(panels.value);
        auto rings_launch = set_->ObserveDashRings();
        Check(rings_launch.status, "Reading dash rings");
        // A member a spring or jump panel launched this frame keeps that launch (host order).
        for (unsigned role = 0; role < 3; ++role)
            if (rings_launch.value.launches[role] && !summary_.springs.launches[role] &&
                !summary_.jump_panels.launches[role])
                team_->LaunchDashRing(role, rings_launch.value.launches[role]->impulse);
        summary_.dash_rings = std::move(rings_launch.value);
        auto dashes = set_->ObserveDashPanels();
        Check(dashes.status, "Reading dash panels");
        // A member a spring or jump panel launched this frame, or a held member, is not dashed.
        for (unsigned role = 0; role < 3; ++role)
            if (dashes.value.launches[role] && !summary_.springs.launches[role] &&
                !summary_.jump_panels.launches[role] && !summary_.dash_rings.launches[role] &&
                !team_->Snapshot().held[role])
                team_->DashPanel(role, dashes.value.launches[role]->impulse);
        summary_.dash_panels = std::move(dashes.value);
        auto cannons = set_->ObserveCannons();
        Check(cannons.status, "Reading cannons");
        // A caught member is held at the barrel pivot; a fired member leaves from the barrel tip.
        for (unsigned role = 0; role < 3; ++role) {
            if (const auto& c = cannons.value.caught[role]) team_->Hold(role, {c->pivot[0], c->pivot[1], c->pivot[2]});
            if (const auto& s = cannons.value.shots[role])
                team_->LaunchCannon(role, {s->shot.origin[0], s->shot.origin[1], s->shot.origin[2]}, s->shot.launch);
        }
        summary_.cannons = std::move(cannons.value);
        auto balloons = set_->ObserveBalloons();
        Check(balloons.status, "Reading item balloons");
        // A burst bounces each touching member up unless a spring, panel or cannon moved it this frame.
        for (unsigned role = 0; role < 3; ++role)
            if (balloons.value.bounces[role] && !summary_.springs.launches[role] && !summary_.jump_panels.launches[role] &&
                !summary_.dash_panels.launches[role] && !summary_.dash_rings.launches[role] &&
                !summary_.cannons.caught[role] && !summary_.cannons.shots[role] && !team_->Snapshot().held[role])
                team_->LaunchSpring(role, stage_balloon::Balloon::Bounce());
        summary_.balloons = std::move(balloons.value);
        auto boxes = set_->ObserveItemBoxes();
        Check(boxes.status, "Reading item boxes");
        summary_.item_boxes = std::move(boxes.value);
        auto signals = set_->ObserveSignals();
        Check(signals.status, "Reading signals");
        summary_.signals = std::move(signals.value);
        auto volumes = set_->ObserveSetCollisions();
        Check(volumes.status, "Reading collision volumes");
        // The session-owned engine world holds the live volumes' records (from the next frame's engine run); a
        // world given to EnableCclEngine is the caller's and is left alone.
        summary_.volume_records = 0;
        if (ccl_world_ == &default_ccl_world_) {
            default_ccl_world_.Clear();
            for (const auto& v : volumes.value.live) {
                if (!v.record) { ++summary_.volume_unmodelled_frames; continue; }
                if (default_ccl_world_.Add(*v.record)) ++summary_.volume_records;
                else ++summary_.engine_overflow;
            }
        }
        summary_.set_collisions = std::move(volumes.value);
        auto ruins = set_->ObserveRuins();
        Check(ruins.status, "Reading moving ruins");
        summary_.ruins = std::move(ruins.value);
        SyncRuinSolids();
        auto gates = set_->ObserveFormGates();
        Check(gates.status, "Reading form gates");
        // The leader passing a gate sets the formation; a held team (cannon) changes nothing.
        if (gates.value.request && !team_->AnyHeld()) team_->SetLeader(*gates.value.request);
        summary_.form_gates = std::move(gates.value);
        auto walls = set_->ObserveBreakables();
        Check(walls.status, "Reading breakable walls");
        summary_.breakables = std::move(walls.value);
        auto enemies = set_->ObserveEnemies();
        Check(enemies.status, "Reading enemies");
        summary_.enemies = std::move(enemies.value);
        // Standing walls, closed solid item boxes and signals are solid from the next frame: unrotated walls and
        // boxes in the engine world, rotated walls and signals in the host push-out world.
        summary_.object_records = 0;
        summary_.host_solids = 0;
        host_solids_.Clear();
        if (ccl_world_ == &default_ccl_world_) {
            const auto engine = [&](const stage_ccl::Record& r) {
                if (default_ccl_world_.Add(r)) ++summary_.object_records;
                else ++summary_.engine_overflow;
            };
            const auto host = [&](const auto& solid) {
                if (host_solids_.Add(solid)) ++summary_.host_solids;
                else ++summary_.host_overflow;
            };
            for (const auto& w : summary_.breakables.live) {
                if (w.phase != stage_breakable::Phase::Standing) continue;
                if (stage_object_solids::Upright(w.angles)) engine(stage_object_solids::WallRecord(w.position));
                else host(stage_object_solids::WallBox(w.position, w.angles));
            }
            for (const auto& b : summary_.item_boxes.live)
                if (b.parameters.solid && !b.open) engine(stage_object_solids::BoxRecord(b.position));
            for (const auto& s : summary_.signals.live) {
                const auto& c = s.capsule;
                host(stage_object_solids::Capsule{{c.centre[0], c.centre[1], c.centre[2]},
                                                  {c.axis[0], c.axis[1], c.axis[2]}, c.radius, c.half_length});
            }
        }
        auto rings = set_->ObserveRings();
        Check(rings.status, "Reading ring pickups");
        summary_.rings = std::move(rings.value);
        auto switches = set_->ObserveSwitches();
        Check(switches.status, "Reading stage switches");
        summary_.switches = std::move(switches.value);
        auto goal = set_->ObserveGoal();
        Check(goal.status, "Reading goal ring");
        summary_.goal = std::move(goal.value);
        if (!summary_.clear && summary_.goal.reached) {
            const auto& reach = *summary_.goal.reached;
            summary_.clear = StageClear{reach.generator_frame, reach.member, summary_.rings.counter.rings, reach.slot};
        }
        auto checkpoints = set_->ObserveCheckpoints();
        Check(checkpoints.status, "Reading checkpoints");
        summary_.checkpoints = std::move(checkpoints.value);
        HurtByEnemies();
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
