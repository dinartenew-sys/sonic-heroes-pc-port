#pragma once

#include "port/set_communication.hpp"
#include "port/set_layout.hpp"
#include "port/task_runtime.hpp"
#include "port/stage_spring.hpp"
#include "port/stage_ring.hpp"
#include "port/stage_switch.hpp"
#include "port/stage_goal.hpp"
#include "port/stage_checkpoint.hpp"
#include "port/stage_jump_panel.hpp"
#include "port/stage_cannon.hpp"
#include "port/stage_balloon.hpp"
#include "port/stage_form_gate.hpp"
#include "port/stage_breakable.hpp"
#include "port/stage_enemy.hpp"
#include "port/stage_dash_panel.hpp"
#include "port/stage_dash_ring.hpp"
#include "port/stage_item_box.hpp"
#include "port/stage_signal.hpp"
#include "port/stage_ruin.hpp"
#include "port/stage_set_collision.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace port::set_runtime {

using SlotId = std::uint16_t;
inline constexpr std::size_t kSlotCount = set_layout::kSlotCount;
inline constexpr std::size_t kMaxStageLayouts = 3;
inline constexpr std::size_t kStageMiscCapacity = 1023; // The 1,024-entry arena reserves slot zero.
inline constexpr std::size_t kPlayerCount = 8;
inline constexpr std::size_t kHistoryCount = 256;

struct Vec3 { float x = 0, y = 0, z = 0; };
struct Angles { std::int32_t x = 0, y = 0, z = 0; };
struct Placement { Vec3 position; Angles angles; };
struct TeamInput {
    std::uint8_t leader_index = 0;
    std::array<std::uint8_t, 3> members{};
};
// Authored input snapshots, not running players or fabricated game globals.
// The selected history index is uint8_t(head[player] - offset), modulo 256.
struct RangeInputs {
    bool multiplayer = false;
    std::array<TeamInput, 2> teams{};
    std::array<std::uint8_t, kPlayerCount> history_heads{};
    std::array<std::array<Vec3, kHistoryCount>, kPlayerCount> history{};
    Vec3 reference_position; // Source lbl_8042C208, used by Sample2 subtraction.
};
struct SourceGuards {
    bool generator_available = true;
    bool set_buffer_available = true;
};
enum class StageFactory { Unsupported, System1, Sample2, Spring, Ring, Switch, Goal, Checkpoint, JumpPanel, Cannon, Balloon, FormGate, Breakable, DashPanel, DashRing, ItemBox, Signal, SetCollision, Enemy, Ruin, RuinTrigger };
struct GeneratorEvent {
    SlotId slot = 0;
    std::uint16_t object_id = 0;
    StageFactory factory = StageFactory::Unsupported;
    tasks::TaskHandle created;
};
enum class MissingLayout { Fail, EmptyLayer };
struct Config {
    set_layout::Limits layout_limits;
    std::size_t max_work_bytes_per_slot = 1024u * 1024u;
    std::size_t max_total_work_bytes = 16u * 1024u * 1024u;
    std::int32_t destruction_mode = 0; // Source compares exactly with 1.
    SourceGuards source_guards;
    bool enable_springs = false; // Controlled terrain sessions opt in.
    bool enable_rings = false;
    bool enable_switches = false;
    bool enable_goal = false; // Object 0x1B, host contact (stage_goal.hpp).
    float goal_body_radius = 4.0f; // Member sphere radius for goal contact; the team's kBodyRadius.
    bool enable_checkpoint = false; // Object 0x0E, host pass check (stage_checkpoint.hpp).
    float checkpoint_body_radius = 4.0f; // Feet-to-body-centre lift for the pass point.
    bool enable_jump_panel = false; // Object 0x0F, host launch box (stage_jump_panel.hpp).
    bool enable_cannon = false;     // Object 0x10, host cannon (stage_cannon.hpp).
    bool enable_balloon = false;    // Object 0x19, host item balloon (stage_balloon.hpp).
    float balloon_body_radius = 4.0f; // Member sphere radius for balloon contact; the team's kBodyRadius.
    bool enable_form_gate = false;  // Object 0x26, host form gate trigger (stage_form_gate.hpp).
    float form_gate_body_radius = 4.0f; // Leader sphere radius for the gate trigger; the team's kBodyRadius.
    bool enable_breakable = false;  // Object 0x104, host breakable wall (stage_breakable.hpp).
    float breakable_body_radius = 4.0f; // Member sphere radius for wall contact; the team's kBodyRadius.
    bool enable_dash_panel = false; // Object 0x0B, host dash box (stage_dash_panel.hpp).
    bool enable_dash_ring = false;  // Object 0x0C, host dash ring (stage_dash_ring.hpp).
    bool enable_item_box = false;   // Object 0x18, host item box (stage_item_box.hpp).
    bool enable_set_collision = false; // Object 0x50, host collision volume (stage_set_collision.hpp).
    bool enable_signal = false;     // Object 0x25, host signal (stage_signal.hpp); reported, not solid.
    float item_box_body_radius = 4.0f; // Member sphere radius for item box contact; the team's kBodyRadius.
    bool enable_enemy = false;      // Objects 0x1510 (pawn) and 0x1500 (searcher), host enemy (stage_enemy.hpp).
    float enemy_body_radius = 4.0f; // Member sphere radius for enemy contact; the team's kBodyRadius.
    bool enable_ruins = false;      // Objects 0x105 (moving ruin) and 0x108 (its trigger), host (stage_ruin.hpp).
    float ruin_body_radius = 4.0f;  // Member sphere radius for the trigger box; the team's kBodyRadius.
};
enum class Error {
    None, ParseFailure, InvalidConfig, InvalidSlot, InvalidRangeInputs,
    NonFinitePlacement, NotEligible, Occupied, Busy, WrongThread,
    SourceUnavailable, NoBoundObject, AllocationFailure, WorkLimit,
    TaskFailure, CommunicationFailure, RevisionExhausted, InvalidBinding, Faulted,
    StageCapacity, InvalidMiscIndex, InvalidObjectParameters
};
struct Status {
    Error error = Error::None;
    tasks::Error task_error = tasks::Error::None;
    explicit operator bool() const noexcept { return error == Error::None; }
};
template <class T> struct Query {
    Status status;
    T value{};
    explicit operator bool() const noexcept { return static_cast<bool>(status); }
};
struct FactoryResult {
    Status status;
    tasks::TaskHandle handle;
    explicit operator bool() const noexcept { return static_cast<bool>(status); }
};
struct GeneratorFrame {
    Status status;
    std::uint64_t number = 0;
    std::uint8_t delay = 0;
    std::size_t visited = 0, armed = 0, restored = 0;
    std::vector<GeneratorEvent> requests; // Eligible slots in original scan order.
};
// Constant-size observation for the stage frame loop. Object counters include
// every native SET task that has bound to this context.
struct GeneratorActivity {
    Status status;
    std::uint64_t frames = 0, requests = 0, creations = 0, retirements = 0, object_execs = 0;
    std::size_t live_objects = 0;
};
struct Sample2Snapshot {
    Vec3 position;
    Angles angles;
    // Host diagnostic instrumentation; the source discards its local delta.
    std::uint64_t exec_calls = 0;
    std::optional<Vec3> observed_discarded_delta;
};
struct SpringSnapshot {
    SlotId slot = 0;
    stage_spring::State state;
};
struct SpringLaunch {
    SlotId slot = 0;
    stage_spring::Launch impulse;
};
struct SpringFrame {
    std::array<std::optional<SpringLaunch>, 3> launches{};
    std::uint64_t total_launches = 0;
    std::vector<SpringSnapshot> live;
};
struct RingSnapshot { SlotId slot = 0; unsigned index = 0; stage_ring::Point position{}; std::int32_t yaw = 0; };
struct RingFrame {
    stage_ring::Counter counter;
    std::vector<RingSnapshot> live; // Only uncollected substances of active tasks.
};
struct GoalSnapshot { SlotId slot = 0; stage_goal::Point position{}; stage_goal::State state = stage_goal::State::Waiting; };
// The first reach of any goal ring in this runtime; it persists after the task retires.
struct GoalReach { SlotId slot = 0; unsigned member = 0; std::uint64_t generator_frame = 0; };
struct GoalFrame {
    std::optional<GoalReach> reached;
    std::vector<GoalSnapshot> live;
};
struct CheckpointSnapshot {
    SlotId slot = 0;
    stage_checkpoint::Point position{};
    stage_checkpoint::State state = stage_checkpoint::State::Waiting;
};
// The latest post passed in this runtime and its restart; it persists after the task retires.
struct CheckpointPass {
    SlotId slot = 0;
    unsigned member = 0;
    std::uint64_t generator_frame = 0;
    stage_checkpoint::Save save;
};
struct CheckpointFrame {
    std::optional<CheckpointPass> latest;
    std::uint64_t passes = 0;
    std::vector<CheckpointSnapshot> live;
};
struct JumpPanelSnapshot { SlotId slot = 0; stage_jump_panel::State state; };
struct JumpPanelLaunch { SlotId slot = 0; stage_spring::Launch impulse; };
// Launches of this generator frame by role (at most one per role), cleared each frame.
struct JumpPanelFrame {
    std::array<std::optional<JumpPanelLaunch>, 3> launches{};
    std::uint64_t total_launches = 0;
    std::vector<JumpPanelSnapshot> live;
};
struct CannonSnapshot { SlotId slot = 0; stage_cannon::State state; stage_cannon::Parameters settings; };
struct CannonCatch { SlotId slot = 0; stage_cannon::Point pivot{}; };
struct CannonShot { SlotId slot = 0; stage_cannon::Shot shot; };
// Catches and shots of this generator frame by role (one cannon per role per frame), cleared each frame.
struct CannonFrame {
    std::array<std::optional<CannonCatch>, 3> caught{};
    std::array<std::optional<CannonShot>, 3> shots{};
    std::uint64_t total_catches = 0, total_shots = 0;
    std::vector<CannonSnapshot> live;
};
struct BalloonSnapshot { SlotId slot = 0; stage_balloon::Point position{}; stage_balloon::Parameters parameters; bool burst = false; };
struct BalloonBurst {
    SlotId slot = 0; unsigned member = 0; stage_balloon::Item item = stage_balloon::Item::None;
    std::uint64_t generator_frame = 0;
};
// Bursts and bounces of this generator frame (bounces by role, one balloon per role), cleared each frame.
struct BalloonFrame {
    std::vector<BalloonBurst> bursts;
    std::array<std::optional<SlotId>, 3> bounces{};
    std::uint64_t total_bursts = 0, item_rings = 0;
    std::array<std::uint64_t, stage_balloon::kItemKinds> items{}; // Items awarded by kind (recorded only).
    std::vector<BalloonSnapshot> live;
};
struct FormGateSnapshot {
    SlotId slot = 0; stage_form_gate::Point position{}; stage_form_gate::Angles angles{};
    stage_form_gate::Parameters parameters; bool passed = false;
};
struct FormGatePass { SlotId slot = 0; unsigned leader = 0, role = 0; std::uint64_t generator_frame = 0; };
// Passes of this generator frame, cleared each frame. `request` is the first pass's formation role.
struct FormGateFrame {
    std::vector<FormGatePass> passes;
    std::optional<unsigned> request;
    std::uint64_t total_passes = 0;
    std::vector<FormGateSnapshot> live;
};
struct BreakableSnapshot {
    SlotId slot = 0; stage_breakable::Point position{}; stage_breakable::Angles angles{};
    stage_breakable::Phase phase = stage_breakable::Phase::Standing;
};
struct BreakableBreak { SlotId slot = 0; unsigned member = 0; std::uint64_t generator_frame = 0; };
// Breaks of this generator frame, cleared each frame. `score` is the recorded addPlayerScore total.
struct BreakableFrame {
    std::vector<BreakableBreak> breaks;
    std::uint64_t total_breaks = 0, total_ended = 0, score = 0;
    std::vector<BreakableSnapshot> live;
};
struct DashPanelSnapshot { SlotId slot = 0; stage_dash_panel::State state; };
struct DashPanelLaunch { SlotId slot = 0; stage_spring::Launch impulse; };
// Dashes of this generator frame by role (at most one per role), cleared each frame.
struct DashPanelFrame {
    std::array<std::optional<DashPanelLaunch>, 3> launches{};
    std::uint64_t total_launches = 0;
    std::vector<DashPanelSnapshot> live;
};
struct DashRingSnapshot { SlotId slot = 0; stage_dash_ring::State state; };
struct DashRingLaunch { SlotId slot = 0; stage_spring::Launch impulse; };
struct SignalSnapshot {
    SlotId slot = 0; stage_signal::Parameters parameters; stage_signal::Point base{}, position{};
    stage_signal::Capsule capsule;
};
struct SetCollisionSnapshot {
    SlotId slot = 0; stage_set_collision::Point position{}; stage_set_collision::Angles angles{};
    stage_set_collision::Parameters parameters; stage_set_collision::Template chosen;
    std::optional<stage_ccl::Record> record; // Empty when pitched or rolled (not modelled).
};
struct SetCollisionFrame { std::vector<SetCollisionSnapshot> live; };
struct RuinSnapshot {
    SlotId slot = 0; std::uint8_t group = 0; stage_ruin::Point placement{}, position{};
    stage_ruin::Parameters parameters; stage_ruin::State state;
    std::array<std::optional<stage_ruin::Box>, 2> boxes{}; // Empty while absent and for kind 2.
};
struct RuinTriggerSnapshot { SlotId slot = 0; std::uint8_t group = 0; stage_ruin::Point position{}; stage_ruin::TriggerParameters parameters; };
struct RuinFrame {
    std::vector<RuinSnapshot> live;
    std::vector<RuinTriggerSnapshot> triggers;
    std::array<bool, 256> signalled{}; // Communication value per SET group (byte 0x2A), kept for the stage.
    std::uint64_t signals = 0, settled = 0; // Groups signalled and ruins settled, in total.
};
struct SignalFrame { std::uint64_t steps = 0; std::vector<SignalSnapshot> live; };
struct ItemBoxSnapshot { SlotId slot = 0; stage_item_box::Point position{}; stage_item_box::Parameters parameters; bool open = false; };
struct ItemBoxOpen {
    SlotId slot = 0; unsigned member = 0; stage_item_box::Item item = stage_item_box::Item::None;
    std::uint64_t generator_frame = 0;
};
// Boxes opened in this generator frame (cleared each frame) and running totals.
struct EnemySnapshot { SlotId slot = 0; stage_enemy::Point position{}; stage_enemy::Parameters parameters; };
struct EnemyDefeat {
    SlotId slot = 0; unsigned member = 0; stage_enemy::Kind kind = stage_enemy::Kind::Pawn; unsigned score = 0;
    std::uint64_t generator_frame = 0;
};
// Defeats and touching members of this generator frame (cleared each frame) and running totals.
struct EnemyFrame {
    std::vector<EnemyDefeat> defeats;
    std::array<bool, 3> touched{};
    std::array<std::optional<stage_enemy::Point>, 3> touched_centre; // hit centre of the first enemy each member touched
    std::uint64_t total_defeats = 0, score = 0, touch_frames = 0; // touch_frames: member-frames of plain touches
    std::vector<EnemySnapshot> live;
};
struct ItemBoxFrame {
    std::vector<ItemBoxOpen> opened;
    std::uint64_t total_opened = 0, item_rings = 0;
    std::array<std::uint64_t, stage_item_box::kItemKinds> items{}; // Items awarded by kind (recorded only).
    std::vector<ItemBoxSnapshot> live;
};
// Launches of this generator frame by role (at most one per role), cleared each frame.
struct DashRingFrame {
    std::array<std::optional<DashRingLaunch>, 3> launches{};
    std::uint64_t total_launches = 0;
    std::vector<DashRingSnapshot> live;
};
struct GroupState { bool all_set = false, all_active = false, none_active = true; };
struct SwitchSnapshot { SlotId slot = 0; std::uint8_t group = 0; stage_switch::State state; };
struct SwitchFrame { std::vector<SwitchSnapshot> live; }; // Includes hidden reference switches.
struct StageOrigin {
    std::size_t layout_index = 0; // Position in the ordered input file list.
    SlotId file_slot = 0;
    std::uint16_t misc_slot = 0; // Index of the owned stage copy; zero means absent.
};
struct RecordSnapshot {
    SlotId slot = 0;
    std::array<std::uint8_t, set_layout::kSlotBytes> serialized_bytes{};
    bool serialized_present = false; // Parser's list/type test, not eligibility.
    std::optional<Placement> consumed_placement;
    std::array<std::uint32_t, 4> condition_words{};
    std::uint16_t unique_id = 0;
    std::uint8_t communication_id = 0, range = 0;
    std::uint32_t misc_index = 0;
    std::optional<StageOrigin> stage_origin;
    std::optional<std::array<std::uint8_t, 32>> stage_misc_payload;
    std::size_t original_work_bytes = 0;
    bool reserved = false;
    bool task_live = false; // Ownership lease is independent of source flags.
    StageFactory live_factory = StageFactory::Unsupported;
    std::uint64_t live_exec_calls = 0;
    bool source_associated = false;
    bool source_association_stale = false;
    std::uint64_t binding_generation = 0;
    tasks::TaskHandle task;
    std::optional<Sample2Snapshot> sample2;
};
struct RuntimeSnapshot {
    std::uint64_t revision = 0;
    std::size_t live_tasks = 0, reserved_slots = 0;
    std::size_t stage_layouts = 0, imported_slots = 0, imported_misc = 0;
    std::array<bool, kMaxStageLayouts> stage_files_present{};
    std::size_t work_allocations = 0, work_bytes = 0;
    std::int32_t destruction_mode = 0;
    SourceGuards source_guards;
    std::array<bool, 256> communication_dirty{};
    Error fault = Error::None;
};
struct CommunicationResult {
    Status status;
    std::uint64_t revision = 0;
    set_communication::Result list;
    explicit operator bool() const noexcept { return static_cast<bool>(status); }
};
struct EndResult {
    Status status;
    // Source changes/free precede the allocating host list snapshot. A failed
    // rebuild can therefore return state_committed=true and a dirty ID.
    bool state_committed = false;
    CommunicationResult communication;
    explicit operator bool() const noexcept { return static_cast<bool>(status); }
};

namespace detail { struct State; struct Binding; class SetObject; class Sample2Task; }
struct LoadResult;

// G9SE8P loader inputs. A missing team selects just the two base files.
// Mode 2 selects P5 for any present team, otherwise team kinds 0..3 select P1..P4.
Query<std::vector<std::filesystem::path>> StageLayoutPaths(const std::filesystem::path& prefix,
    std::optional<std::uint8_t> team_kind, std::uint8_t stage_mode) noexcept;

// Single-thread context. Each native task retains shared owned State, not this
// facade or a borrowed TaskRuntime pointer. Destroying the facade first is safe.
// Its operation/native-callback guards reject same-context reentry. They do not
// claim to observe unrelated TaskRuntime dispatch, which has no public busy API.
class StageSetRuntime final {
public:
    static LoadResult ReadMemory(const std::uint8_t* bytes, std::size_t size,
                                 const RangeInputs& inputs, Config config = {}) noexcept;
    static LoadResult ReadFile(const std::filesystem::path& path,
                               const RangeInputs& inputs, Config config = {}) noexcept;
    // Import one to three caller-selected layouts in order. Runtime slot IDs are
    // compacted across files. No runtime is published on a failed import.
    static LoadResult LoadStageFiles(const std::vector<std::filesystem::path>& paths,
                                     const RangeInputs& inputs, Config config = {},
                                     MissingLayout missing = MissingLayout::Fail) noexcept;
    ~StageSetRuntime() noexcept;
    StageSetRuntime(const StageSetRuntime&) = delete;
    StageSetRuntime& operator=(const StageSetRuntime&) = delete;
    StageSetRuntime(StageSetRuntime&&) = delete;
    StageSetRuntime& operator=(StageSetRuntime&&) = delete;

    Status SetRangeInputs(const RangeInputs& inputs) noexcept;
    Query<std::uint8_t> RecordPlayerPosition(std::uint8_t player, Vec3 position) noexcept;
    // Advance all three roster histories and publish the selected leader together.
    Query<std::uint8_t> RecordTeamPositions(std::uint8_t team, std::uint8_t leader,
                                           const std::array<Vec3, 3>& positions) noexcept;
    Status SetSourceGuards(SourceGuards guards) noexcept;
    Status SetDestructionMode(std::int32_t mode) noexcept;
    Status SetConditionBits(SlotId slot, std::uint32_t set_mask,
                            std::uint32_t clear_mask = 0) noexcept;

    // Explicit host factory choice. Requires condition bit 1, valid source
    // guards and a finite selected placement, including zero list/type slots.
    // Does not set eligibility or infer a mapping from serialized type/0xfffe.
    // Source SetInit commits only after TaskRuntime::Spawn succeeds. Pending
    // constructor/Publish cleanup releases the reservation without source
    // SetDestroy effects, preserving prior flags, work and association.
    FactoryResult CreateSample2(tasks::TaskRuntime& tasks,
                                tasks::TaskHandle parent, SlotId slot) noexcept;

    // Installs the shared stage generator under TL_00, before its TL_05 objects.
    // Call once on a freshly imported stage. Run the task tree to advance it.
    Status StartGenerator(tasks::TaskRuntime& tasks, std::uint8_t game_byte_05 = 0) noexcept;
    Query<GeneratorFrame> LastGeneratorFrame() const noexcept;
    Query<GeneratorActivity> ObserveGenerator() const noexcept;
    // One motion sample for the next task Exec. No sample means no contacts;
    // pulses/cooldowns still advance. Overlapping springs use task order and
    // can launch each role at most once per frame.
    Status SetSpringMotions(const std::array<stage_spring::Motion, 3>& motions) noexcept;
    Query<SpringFrame> ObserveSprings() const noexcept;
    Status SetRingMotions(const std::array<stage_ring::Motion, 3>& motions) noexcept;
    Query<RingFrame> ObserveRings() const noexcept;
    Status SetSwitchMotions(const std::array<stage_switch::Motion, 3>& motions) noexcept;
    Query<SwitchFrame> ObserveSwitches() const noexcept;
    // Goal ring contact sample for the next task Exec; once reached, later samples change nothing.
    Status SetGoalMotions(const std::array<stage_goal::Motion, 3>& motions) noexcept;
    Query<GoalFrame> ObserveGoal() const noexcept;
    // Member feet after movement for the next task Exec; passed posts stay passed when reloaded.
    Status SetCheckpointFeet(const std::array<stage_checkpoint::Point, 3>& feet) noexcept;
    Query<CheckpointFrame> ObserveCheckpoints() const noexcept;
    // Member feet after movement for this frame's jump panel tests (enable_jump_panel).
    Status SetJumpPanelFeet(const std::array<stage_jump_panel::Point, 3>& feet) noexcept;
    Query<JumpPanelFrame> ObserveJumpPanels() const noexcept;
    // Member feet after movement and the leader role for this frame's cannons (enable_cannon).
    Status SetCannonTeam(const std::array<stage_cannon::Point, 3>& feet, std::uint8_t leader) noexcept;
    Query<CannonFrame> ObserveCannons() const noexcept;
    // Member motions for this frame's item balloons (enable_balloon); ring items add to the ring count.
    Status SetBalloonMotions(const std::array<stage_balloon::Motion, 3>& motions) noexcept;
    Query<BalloonFrame> ObserveBalloons() const noexcept;
    // Leader role and its motion for this frame's form gates (enable_form_gate).
    Status SetFormGateLeader(const stage_form_gate::Motion& motion, std::uint8_t leader) noexcept;
    Query<FormGateFrame> ObserveFormGates() const noexcept;
    // Member motions and attacking members for this frame's breakable walls (enable_breakable).
    Status SetBreakableMotions(const std::array<stage_breakable::Motion, 3>& motions,
                               const std::array<bool, 3>& attacking) noexcept;
    Query<BreakableFrame> ObserveBreakables() const noexcept;
    // Member motions and attacking members for this frame's enemies (enable_enemy).
    Status SetEnemyMotions(const std::array<stage_enemy::Motion, 3>& motions,
                           const std::array<bool, 3>& attacking) noexcept;
    Query<EnemyFrame> ObserveEnemies() const noexcept;
    // Member feet after movement for this frame's dash panel tests (enable_dash_panel).
    Status SetDashPanelFeet(const std::array<stage_dash_panel::Point, 3>& feet) noexcept;
    Query<DashPanelFrame> ObserveDashPanels() const noexcept;
    // Member feet after movement for this frame's dash ring tests (enable_dash_ring).
    Status SetDashRingFeet(const std::array<stage_dash_ring::Point, 3>& feet) noexcept;
    Query<DashRingFrame> ObserveDashRings() const noexcept;
    // Member motions for this frame's item boxes (enable_item_box); ring items add to the ring count.
    Status SetItemBoxMotions(const std::array<stage_item_box::Motion, 3>& motions) noexcept;
    Query<ItemBoxFrame> ObserveItemBoxes() const noexcept;
    // Signals in range (enable_signal): bobbed position and reported capsule; Exec runs every frame.
    Query<SignalFrame> ObserveSignals() const noexcept;
    // Collision volumes in range (enable_set_collision) with their engine records.
    Query<SetCollisionFrame> ObserveSetCollisions() const noexcept;
    // Member body centres after movement for this frame's ruin trigger tests (enable_ruins).
    Status SetRuinCentres(const std::array<stage_ruin::Point, 3>& centres) noexcept;
    // Ruins and triggers in range (enable_ruins) and the signalled groups.
    Query<RuinFrame> ObserveRuins() const noexcept;
    // Host restart rule: the ring count returns to zero; collected ring substances stay collected.
    Status ResetRingCount() noexcept;
    // Eligible SET records, including unloaded switches' retained work. Kinds
    // 5, 6, 7 and 0x1104 participate; a nonempty group with no switches passes.
    Query<GroupState> ObserveGroup(std::uint8_t id) const noexcept;

    Query<bool> CheckMustKill(SlotId slot) const noexcept;
    Query<bool> CheckRangeOut(SlotId slot) const noexcept;
    Query<bool> CheckRangeOutWithoutIgnoreRangeFlag(SlotId slot) const noexcept;
    Query<bool> CheckRangeOut2(Vec3 position, float range_squared) const noexcept;
    Query<std::int32_t> OnEdit(SlotId slot) const noexcept; // Literal zero.
    Status EditOnChange(SlotId slot) noexcept; // Literal empty operation.
    Query<Vec3> PlayerPositionHistory(std::uint8_t player,
                                     std::uint8_t offset) const noexcept;

    // Literal SetEnd: does not request task kill. The ownership lease survives
    // until destruction even though source association/binding flags can clear.
    // Requires a live lease and generator availability; repeated calls are valid.
    EndResult SetEnd(SlotId slot) noexcept;
    CommunicationResult RebuildCommunication(std::uint8_t id) noexcept;

    // Only owned raw scalar ::operator new/delete bytes; no borrowed pointers,
    // custom deleters, arrays or nontrivial typed storage. Mutation requires no
    // live/reserved task lease; reads return independent value copies.
    Status WriteOriginalWork(SlotId slot, const std::uint8_t* bytes,
                             std::size_t size) noexcept;
    Status ClearOriginalWork(SlotId slot) noexcept;
    Query<std::vector<std::uint8_t>> ReadOriginalWork(SlotId slot) const noexcept;

    Query<RecordSnapshot> Inspect(SlotId slot) const noexcept;
    Query<RuntimeSnapshot> Snapshot() const noexcept;

private:
    explicit StageSetRuntime(std::shared_ptr<detail::State> state) noexcept;
    std::shared_ptr<detail::State> state_;
};
struct LoadResult {
    Status status;
    std::unique_ptr<StageSetRuntime> runtime;
    std::string detail;
    explicit operator bool() const noexcept { return static_cast<bool>(status); }
};

const char* ErrorName(Error error) noexcept;

} // namespace port::set_runtime
