#include "port/set_runtime.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <new>
#include <stdexcept>
#include <thread>
#include <utility>

// Native semantic adaptation of contributor-written setObj.cpp, System1 and Sample2,
// Jovinull/sonicheroes, MIT, copyright (c) 2026 Jovinull, reference commit
// c1a87472d74ce6a82051d9340e4c4f1e32276c53. See SET_RUNTIME_ADAPTATION.md.
// No GameCube object layout, vtable, allocator or absolute global is emulated.

namespace port::set_runtime {
namespace {
static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
static_assert(sizeof(std::int32_t) == 4 && sizeof(std::uint32_t) == 4);

bool Finite(Vec3 value) noexcept {
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}
bool ValidInputs(const RangeInputs& inputs) noexcept {
    if (!Finite(inputs.reference_position)) return false;
    for (const auto& player : inputs.history)
        for (const auto position : player)
            if (!Finite(position)) return false;
    const std::size_t active_teams = inputs.multiplayer ? 2u : 1u;
    for (std::size_t index = 0; index < active_teams; ++index) {
        const auto& team = inputs.teams[index];
        if (team.leader_index >= team.members.size() ||
            team.members[team.leader_index] >= kPlayerCount) return false;
    }
    return true;
}
bool ValidConfig(const Config& config) noexcept {
    return config.max_work_bytes_per_slot != 0 && config.max_total_work_bytes != 0 &&
           config.max_work_bytes_per_slot <= config.max_total_work_bytes &&
           config.layout_limits.max_objects != 0 &&
           config.layout_limits.max_objects <= kSlotCount &&
           config.layout_limits.max_misc_records <= 65536 &&
           std::isfinite(config.goal_body_radius) && config.goal_body_radius >= 0 &&
           config.goal_body_radius <= 100 &&
           std::isfinite(config.checkpoint_body_radius) && config.checkpoint_body_radius >= 0 &&
           config.checkpoint_body_radius <= 100 &&
           std::isfinite(config.balloon_body_radius) && config.balloon_body_radius >= 0 &&
           config.balloon_body_radius <= 100 &&
           std::isfinite(config.item_box_body_radius) && config.item_box_body_radius >= 0 &&
           config.item_box_body_radius <= 100 &&
           std::isfinite(config.form_gate_body_radius) && config.form_gate_body_radius >= 0 &&
           config.form_gate_body_radius <= 100 &&
           std::isfinite(config.breakable_body_radius) && config.breakable_body_radius >= 0 &&
           config.breakable_body_radius <= 100 &&
           std::isfinite(config.enemy_body_radius) && config.enemy_body_radius >= 0 &&
           config.enemy_body_radius <= 100;
}
std::uint32_t BigWord(const std::uint8_t* bytes) noexcept {
    return (static_cast<std::uint32_t>(bytes[0]) << 24) |
           (static_cast<std::uint32_t>(bytes[1]) << 16) |
           (static_cast<std::uint32_t>(bytes[2]) << 8) | bytes[3];
}
std::int32_t BigSigned(const std::uint8_t* bytes) noexcept {
    const auto bits = BigWord(bytes);
    std::int32_t value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}
float BigFloat(const std::uint8_t* bytes) noexcept {
    const auto bits = BigWord(bytes);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}
Query<Placement> DecodePlacement(
    const std::array<std::uint8_t, set_layout::kSlotBytes>& raw) noexcept {
    Placement value;
    value.position = {BigFloat(raw.data()), BigFloat(raw.data() + 4),
                      BigFloat(raw.data() + 8)};
    if (!Finite(value.position)) return {{Error::NonFinitePlacement}, {}};
    value.angles = {BigSigned(raw.data() + 0x0c), BigSigned(raw.data() + 0x10),
                    BigSigned(raw.data() + 0x14)};
    return {{}, value};
}
// Source misc.cpp association: z*z + (x*x + y*y). Finite coordinates can
// produce IEEE float infinity on subtraction/squaring; source comparisons
// then classify that distance out. No sqrt or double promotion is added.
float DistanceSquared(Vec3 a, Vec3 b) noexcept {
    const float x = a.x - b.x;
    const float y = a.y - b.y;
    const float z = a.z - b.z;
    return (z * z) + ((x * x) + (y * y));
}
Vec3 Subtract(Vec3 a, Vec3 b) noexcept {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
std::int32_t AddAngle(std::int32_t angle) noexcept {
    std::uint32_t bits;
    std::memcpy(&bits, &angle, sizeof(bits));
    bits += 0x38eu;
    std::memcpy(&angle, &bits, sizeof(angle));
    return angle;
}
} // namespace

namespace detail {
class Sample2Task;
class SpringTask;
class RingTask;
class SwitchTask;
class GoalTask;
class CheckpointTask;
class JumpPanelTask;
class CannonTask;
class BalloonTask;
class FormGateTask;
class BreakableTask;
class DashPanelTask;
class DashRingTask;
class ItemBoxTask;
class SignalTask;
class SetCollisionTask;
class RuinTask;
class RuinTriggerTask;
class EnemyTask;
struct Binding;
struct Record {
    std::array<std::uint8_t, set_layout::kSlotBytes> raw{};
    std::array<std::uint32_t, 4> conditions{};
    std::optional<Placement> placement;
    std::optional<StageOrigin> stage_origin;
    void* work = nullptr;
    std::size_t work_bytes = 0;
    Binding* lease = nullptr; // Cleared before Binding/task destruction ends.
    bool reserved = false;
    std::uint64_t last_generation = 0;
    // Safe value identity for source objPointer semantics; never a stale C++
    // address. The actual typed SET-base pointer lives only in a live Binding.
    std::uint64_t source_association = 0;

    void ReadSlot(const std::array<std::uint8_t, set_layout::kSlotBytes>& slot) noexcept {
        raw = slot;
        for (std::size_t word = 0; word < conditions.size(); ++word)
            conditions[word] = BigWord(raw.data() + 0x18 + word * 4);
    }
};
struct State {
    Config config;
    RangeInputs inputs;
    std::vector<set_layout::MiscRecord> file_misc; // Backing for the raw diagnostic's file indices.
    std::vector<std::array<std::uint8_t, 32>> stage_misc; // Stage ID n uses element n - 1.
    std::size_t stage_layouts = 0, imported_slots = 0;
    bool generator_started = false;
    tasks::TaskHandle generator_companion;
    GeneratorFrame generator_frame;
    GeneratorActivity activity;
    std::optional<std::array<stage_spring::Motion, 3>> pending_spring_motions, spring_motions;
    std::array<std::optional<SpringLaunch>, 3> spring_launches{};
    std::uint64_t spring_launch_count = 0;
    std::optional<std::array<stage_ring::Motion, 3>> pending_ring_motions, ring_motions;
    stage_ring::Counter ring_counter;
    std::optional<std::array<stage_switch::Motion, 3>> pending_switch_motions, switch_motions;
    std::optional<std::array<stage_goal::Motion, 3>> pending_goal_motions, goal_motions;
    std::optional<GoalReach> goal_reach;
    std::optional<std::array<stage_checkpoint::Point, 3>> pending_checkpoint_feet, checkpoint_feet;
    std::optional<CheckpointPass> checkpoint_latest;
    std::uint64_t checkpoint_passes = 0;
    std::array<bool, kSlotCount> checkpoint_passed{}; // Host stand-in for the post's condition bit 0x10000.
    std::optional<std::array<stage_jump_panel::Point, 3>> pending_jump_panel_feet, jump_panel_feet;
    std::array<std::optional<JumpPanelLaunch>, 3> jump_panel_launches{};
    std::uint64_t jump_panel_launch_count = 0;
    struct CannonInput { std::array<stage_cannon::Point, 3> feet{}; std::uint8_t leader = 0; };
    std::optional<CannonInput> pending_cannon_team, cannon_team;
    std::array<std::optional<CannonCatch>, 3> cannon_caught{};
    std::array<std::optional<CannonShot>, 3> cannon_shots{};
    std::uint64_t cannon_catch_count = 0, cannon_shot_count = 0;
    std::optional<std::array<stage_balloon::Motion, 3>> pending_balloon_motions, balloon_motions;
    std::vector<BalloonBurst> balloon_bursts;
    std::array<std::optional<SlotId>, 3> balloon_bounces{};
    std::uint64_t balloon_burst_count = 0, balloon_item_rings = 0;
    std::array<std::uint64_t, stage_balloon::kItemKinds> balloon_items{};
    struct FormGateInput { stage_form_gate::Motion motion{}; std::uint8_t leader = 0; };
    std::optional<FormGateInput> pending_form_gate_leader, form_gate_leader;
    std::vector<FormGatePass> form_gate_passes;
    std::uint64_t form_gate_pass_count = 0;
    struct BreakableInput { std::array<stage_breakable::Motion, 3> motions{}; std::array<bool, 3> attacking{}; };
    std::optional<BreakableInput> pending_breakable_input, breakable_input;
    std::vector<BreakableBreak> breakable_breaks;
    std::uint64_t breakable_break_count = 0, breakable_end_count = 0, breakable_score = 0;
    std::optional<std::array<stage_dash_panel::Point, 3>> pending_dash_panel_feet, dash_panel_feet;
    std::array<std::optional<DashPanelLaunch>, 3> dash_panel_launches{};
    std::uint64_t dash_panel_launch_count = 0;
    std::optional<std::array<stage_dash_ring::Point, 3>> pending_dash_ring_feet, dash_ring_feet;
    std::array<std::optional<DashRingLaunch>, 3> dash_ring_launches{};
    std::uint64_t dash_ring_launch_count = 0;
    std::optional<std::array<stage_item_box::Motion, 3>> pending_item_box_motions, item_box_motions;
    std::vector<ItemBoxOpen> item_box_opened;
    std::optional<BreakableInput> pending_enemy_input, enemy_input;
    std::vector<EnemyDefeat> enemy_defeats;
    std::array<bool, 3> enemy_touched{};
    std::array<std::optional<stage_enemy::Point>, 3> enemy_touch_centre;
    std::uint64_t enemy_defeat_count = 0, enemy_score = 0, enemy_touch_frames = 0;
    std::uint64_t item_box_open_count = 0, item_box_item_rings = 0;
    std::array<std::uint64_t, stage_item_box::kItemKinds> item_box_items{};
    std::uint64_t signal_steps = 0;
    std::optional<std::array<stage_ruin::Point, 3>> pending_ruin_centres, ruin_centres;
    std::array<bool, 256> ruin_signalled{}; // Host stand-in for the group's stored communication value.
    std::array<bool, kSlotCount> ruin_settled{}; // Host stand-in for the ruin's condition bit 0x10000.
    std::uint64_t ruin_signals = 0, ruin_settles = 0;
    std::array<bool, kMaxStageLayouts> stage_files_present{};
    std::array<Record, kSlotCount> records{};
    const std::thread::id thread = std::this_thread::get_id();
    bool busy = false;
    std::uint64_t revision = 1, next_generation = 0;
    std::size_t work_bytes = 0, work_allocations = 0;
    std::array<bool, 256> dirty{};
    Error fault = Error::None;

    State(const RangeInputs& range_inputs, Config options)
        : config(std::move(options)), inputs(range_inputs) { dirty.fill(true); }

    State(set_layout::Layout layout, const RangeInputs& range_inputs, Config options)
        : State(range_inputs, std::move(options)) {
        if (layout.raw_slots.size() != kSlotCount)
            throw std::invalid_argument("SET reader did not provide all slots");
        file_misc = std::move(layout.misc_records);
        for (std::size_t index = 0; index < kSlotCount; ++index) {
            records[index].ReadSlot(layout.raw_slots[index]);
        }
        for (const auto& object : layout.objects) {
            if (object.slot_index >= kSlotCount)
                throw std::invalid_argument("SET reader returned an invalid slot");
            records[object.slot_index].placement = Placement{
                {object.position[0], object.position[1], object.position[2]},
                {object.rotation[0], object.rotation[1], object.rotation[2]}};
        }
    }

    // G9SE8P 0x8005ACF0. The enclosing LoadStageFiles owns this unpublished
    // state until all files succeed. Keep original bytes for source inspection.
    Status Import(const set_layout::Layout& layout) {
        for (std::size_t slot = 0; slot < layout.raw_slots.size(); ++slot) {
            const auto& raw = layout.raw_slots[slot];
            if ((BigWord(raw.data() + 0x18) & 1u) == 0) continue;
            if (imported_slots >= config.layout_limits.max_objects) return {Error::StageCapacity};

            StageOrigin origin{stage_layouts, static_cast<SlotId>(slot), 0};
            const auto file_misc_index = BigWord(raw.data() + 0x2c);
            if (file_misc_index != 0) {
                if (file_misc_index >= layout.misc_records.size()) return {Error::InvalidMiscIndex};
                if (stage_misc.size() >= kStageMiscCapacity) return {Error::StageCapacity};
                stage_misc.push_back(layout.misc_records[file_misc_index].bytes);
                origin.misc_slot = static_cast<std::uint16_t>(stage_misc.size());
            }
            auto& record = records[imported_slots++];
            record.ReadSlot(raw);
            record.stage_origin = origin;
            auto& words = record.conditions;
            words[0] &= ~0x52u;
            words[2] &= ~0x10u;
            words[1] = words[3];
            constexpr std::uint32_t fromFirstWord = 0x080000ffu;
            words[0] = (words[0] & fromFirstWord) | (words[2] & ~fromFirstWord);
        }
        stage_files_present[stage_layouts++] = true;
        return {};
    }
    ~State() noexcept {
        // Authored final context policy: retained raw work must not leak after
        // the facade and every task lease have released their shared state.
        for (auto& record : records) FreeWork(record);
    }
    void FreeWork(Record& record) noexcept {
        if (!record.work) return;
        ::operator delete(record.work);
        record.work = nullptr;
        work_bytes -= record.work_bytes;
        record.work_bytes = 0;
        --work_allocations;
    }
    bool CanRevise() const noexcept {
        return revision != (std::numeric_limits<std::uint64_t>::max)();
    }
    void Revise() noexcept {
        if (CanRevise()) ++revision;
        else if (fault == Error::None) fault = Error::RevisionExhausted;
    }
    Vec3 History(std::uint8_t player, std::uint8_t offset) const noexcept {
        const auto index = static_cast<std::uint8_t>(inputs.history_heads[player] - offset);
        return inputs.history[player][index];
    }
    std::uint8_t AppendPosition(std::uint8_t player, Vec3 position) noexcept {
        // fn_8003EC84 advances the byte cursor before writing the position.
        auto& head = inputs.history_heads[player];
        head = static_cast<std::uint8_t>(head + 1u);
        inputs.history[player][head] = position;
        return head;
    }
    Vec3 Leader(std::size_t team_index) const noexcept {
        const auto& team = inputs.teams[team_index];
        return History(team.members[team.leader_index], 0);
    }
    bool RangeOut2(Vec3 position, float squared_range) const noexcept {
        if (DistanceSquared(Leader(0), position) <= squared_range) return false;
        if (!inputs.multiplayer) return true;
        return !(DistanceSquared(Leader(1), position) <= squared_range);
    }
    Query<Placement> PlacementFor(const Record& record) const noexcept {
        return record.placement ? Query<Placement>{{}, *record.placement}
                                : DecodePlacement(record.raw);
    }
    Query<bool> RangeOut(const Record& record, bool without_ignore) const noexcept {
        if (!without_ignore && (record.conditions[0] & 0x400u) != 0)
            return {{}, false};
        const auto placement = PlacementFor(record);
        if (!placement) return {placement.status, false};
        const unsigned range_byte = record.raw[0x2b];
        const float range = 100.0f * static_cast<float>(
            without_ignore ? range_byte : range_byte + 1u);
        const float squared_range = range * range;
        return {{}, RangeOut2(placement.value.position, squared_range)};
    }
    set_communication::RuntimeTable CommunicationTable() const noexcept {
        set_communication::RuntimeTable table{};
        for (std::size_t index = 0; index < kSlotCount; ++index) {
            table[index].condition_flags = records[index].conditions[0];
            table[index].communication_id = records[index].raw[0x2a];
        }
        return table;
    }
    CommunicationResult Rebuild(std::uint8_t id) noexcept {
        CommunicationResult result;
        result.revision = revision;
        try { result.list = set_communication::Rebuild(CommunicationTable(), id); }
        catch (...) { result.status = {Error::CommunicationFailure}; dirty[id] = true; return result; }
        if (!result.list.ok) {
            result.status = {Error::CommunicationFailure};
            dirty[id] = true;
        } else dirty[id] = false;
        return result;
    }
    Query<GroupState> Group(std::uint8_t id) const noexcept {
        // obj_group_query.cpp, evaluated over precisely the membership/order
        // of RebuildCommunicateIdList. No allocation or native pointers escape.
        GroupState result{true,true,true};
        bool nonempty = false;
        for (const auto& record : records) {
            if (!(record.conditions[0] & 1u) || record.raw[0x2a] != id) continue;
            nonempty = true;
            const unsigned kind = (record.raw[0x28] << 8) | record.raw[0x29];
            if (kind != 5 && kind != 6 && kind != 7 && kind != 0x1104) continue;
            if (!record.work) { result.all_set = result.all_active = false; continue; }
            if (record.work_bytes < stage_switch::kWorkBytes) return {{Error::InvalidObjectParameters},{}};
            std::int32_t value;
            std::memcpy(&value,static_cast<const std::uint8_t*>(record.work)+16,sizeof(value));
            result.all_set &= value == 2;
            result.all_active &= value != 0;
            result.none_active &= value == 0;
        }
        if (!nonempty) result.all_set = result.all_active = false;
        return {{},result};
    }
    GroupState RequireGroup(std::uint8_t id) const {
        const auto query = Group(id);
        if (!query) throw std::logic_error(ErrorName(query.status.error));
        return query.value;
    }
};

class Operation {
public:
    explicit Operation(State& state, bool permit_fault = false) noexcept : state_(&state) {
        if (std::this_thread::get_id() != state.thread) status_ = {Error::WrongThread};
        else if (state.busy) status_ = {Error::Busy};
        else if (!permit_fault && state.fault != Error::None) status_ = {Error::Faulted};
        else { state.busy = true; entered_ = true; }
    }
    ~Operation() noexcept { if (entered_) state_->busy = false; }
    Status GetStatus() const noexcept { return status_; }
    explicit operator bool() const noexcept { return entered_; }
private:
    State* state_;
    Status status_;
    bool entered_ = false;
};

class SetObject {
public:
    explicit SetObject(std::shared_ptr<Binding> binding);
    ~SetObject() noexcept; // Like source TObjSetObj, not a virtual destructor.
    SetObject(const SetObject&) = delete;
    SetObject& operator=(const SetObject&) = delete;
    virtual void EditOnChange(Placement*) noexcept { }
    std::int32_t OnEdit() const noexcept { return 0; }
protected:
    std::shared_ptr<Binding> binding_;
};

struct Binding {
    enum class Phase { Pending, Committed, Released };
    std::shared_ptr<State> state;
    SlotId slot;
    std::uint64_t generation;
    Placement placement;
    Phase phase = Phase::Pending;
    SetObject* owner = nullptr;
    Sample2Task* sample = nullptr;
    SpringTask* spring = nullptr;
    RingTask* ring = nullptr;
    SwitchTask* switch_task = nullptr;
    GoalTask* goal = nullptr;
    CheckpointTask* checkpoint = nullptr;
    JumpPanelTask* jump_panel = nullptr;
    CannonTask* cannon = nullptr;
    BalloonTask* balloon = nullptr;
    FormGateTask* form_gate = nullptr;
    BreakableTask* breakable = nullptr;
    DashPanelTask* dash_panel = nullptr;
    DashRingTask* dash_ring = nullptr;
    ItemBoxTask* item_box = nullptr;
    SignalTask* signal = nullptr;
    SetCollisionTask* set_collision = nullptr;
    RuinTask* ruin = nullptr;
    RuinTriggerTask* ruin_trigger = nullptr;
    EnemyTask* enemy = nullptr;
    StageFactory factory = StageFactory::Unsupported;
    tasks::TaskHandle task;
    std::uint64_t exec_calls = 0;

    Binding(std::shared_ptr<State> context, SlotId id, std::uint64_t identity,
            Placement initial) noexcept
        : state(std::move(context)), slot(id), generation(identity), placement(initial) {}
    ~Binding() noexcept { ReleasePending(); }
    bool Matches() const noexcept { return state->records[slot].lease == this; }
    void ReleasePending() noexcept {
        if (phase != Phase::Pending) return;
        if (Matches()) {
            state->records[slot].lease = nullptr;
            state->records[slot].reserved = false;
        }
        owner = nullptr;
        sample = nullptr;
        spring = nullptr;
        ring = nullptr;
        switch_task = nullptr;
        goal = nullptr;
        checkpoint = nullptr;
        jump_panel = nullptr;
        cannon = nullptr;
        balloon = nullptr;
        form_gate = nullptr;
        breakable = nullptr;
        dash_panel = nullptr;
        dash_ring = nullptr;
        item_box = nullptr;
        signal = nullptr;
        set_collision = nullptr;
        enemy = nullptr;
        ruin = nullptr;
        ruin_trigger = nullptr;
        phase = Phase::Released;
    }
    void Commit(tasks::TaskHandle handle) noexcept {
        auto& record = state->records[slot];
        // No allocation, callback or throwable operation follows Spawn success.
        task = handle;
        phase = Phase::Committed;
        record.reserved = false;
        record.placement = placement;
        record.last_generation = generation;
        record.conditions[0] |= 2u;
        record.conditions[0] &= ~4u;
        record.source_association = generation;
        ++state->activity.creations;
        ++state->activity.live_objects;
        state->Revise();
    }
    // Source SetDestroy effects only. It deliberately does not release the
    // task lease or rebuild lists; SetEnd can call it while the task survives.
    void SourceDestroy() noexcept {
        if (!Matches() || phase != Phase::Committed) {
            if (state->fault == Error::None) state->fault = Error::InvalidBinding;
            return;
        }
        if (!state->config.source_guards.generator_available ||
            !state->config.source_guards.set_buffer_available) return;
        auto& record = state->records[slot];
        const auto before = record.conditions[0];
        record.conditions[0] &= ~2u;
        record.conditions[0] &= ~4u;
        record.source_association = 0;
        if ((record.conditions[0] & 0x10u) != 0) {
            record.conditions[0] &= ~0x10u;
            state->FreeWork(record);
        }
        if (state->config.destruction_mode == 1) {
            record.conditions[0] &= ~1u;
            record.conditions[0] &= ~0x10u;
            state->FreeWork(record);
        }
        if (((before ^ record.conditions[0]) & 1u) != 0)
            state->dirty[record.raw[0x2a]] = true;
    }
    void Destroy() noexcept {
        if (phase == Phase::Pending) { ReleasePending(); return; }
        if (phase != Phase::Committed) return;
        if (std::this_thread::get_id() != state->thread && state->fault == Error::None)
            state->fault = Error::WrongThread;
        SourceDestroy();
        ++state->activity.retirements;
        --state->activity.live_objects;
        if (Matches()) {
            // Even disabled source guards cannot leave an unsafe native owner
            // pointer. A nonzero logical source identity is reported stale.
            state->records[slot].lease = nullptr;
            state->records[slot].reserved = false;
        }
        owner = nullptr;
        sample = nullptr;
        spring = nullptr;
        ring = nullptr;
        switch_task = nullptr;
        goal = nullptr;
        checkpoint = nullptr;
        jump_panel = nullptr;
        cannon = nullptr;
        balloon = nullptr;
        form_gate = nullptr;
        breakable = nullptr;
        dash_panel = nullptr;
        dash_ring = nullptr;
        item_box = nullptr;
        signal = nullptr;
        set_collision = nullptr;
        enemy = nullptr;
        ruin = nullptr;
        ruin_trigger = nullptr;
        phase = Phase::Released;
        state->Revise();
    }
};

SetObject::SetObject(std::shared_ptr<Binding> binding) : binding_(std::move(binding)) {
    if (!binding_ || binding_->phase != Binding::Phase::Pending || !binding_->Matches())
        throw std::invalid_argument("SET constructor requires its reserved binding");
    binding_->owner = this; // Actual native SET-base identity; never serialized.
}
SetObject::~SetObject() noexcept { binding_->Destroy(); }

class NativeSetTask : public tasks::TaskObject, public SetObject {
public:
    NativeSetTask(const char* name, std::shared_ptr<Binding> binding)
        : TaskObject(name), SetObject(std::move(binding)) {}
protected:
    void Exec() final {
        auto& context = *binding_->state;
        Operation operation(context);
        if (!operation) throw std::logic_error(ErrorName(operation.GetStatus().error));
        if (!binding_->Matches() || binding_->phase != Binding::Phase::Committed)
            throw std::logic_error("SET callback has no committed ownership lease");
        auto& record = context.records[binding_->slot];
        if (binding_->exec_calls != (std::numeric_limits<std::uint64_t>::max)()) ++binding_->exec_calls;
        ++context.activity.object_execs;
        const auto range = context.RangeOut(record, false);
        if (!range) throw std::logic_error(ErrorName(range.status.error));
        // Original ordering: range is evaluated before the must-kill flag.
        if (range.value || (record.conditions[0] & 4u) != 0) {
            const auto status = Runtime().RequestKill(Handle());
            if (!status) throw std::logic_error(tasks::ErrorName(status.error));
        } else InRange();
    }
    virtual void InRange() = 0;
};

class System1Task final : public NativeSetTask {
public:
    explicit System1Task(std::shared_ptr<Binding> binding)
        : NativeSetTask("TObjSystem1", std::move(binding)) {}
private:
    void InRange() override {} // System1 Exec only performs the range and kill tests.
};

class Sample2Task final : public NativeSetTask {
public:
    explicit Sample2Task(std::shared_ptr<Binding> binding)
        : NativeSetTask("TObjSample2", std::move(binding)),
          position_(binding_->placement.position), angles_(binding_->placement.angles) {
        binding_->sample = this;
    }
    Sample2Snapshot Snapshot() const noexcept {
        return {position_, angles_, binding_->exec_calls, observed_delta_};
    }
private:
    void InRange() override {
        if (OnEdit() != 0) {
            position_ = binding_->placement.position;
        } else {
            angles_.y = AddAngle(angles_.y);
            observed_delta_ = Subtract(binding_->state->inputs.reference_position,
                                       binding_->placement.position);
        }
    }
    void Disp() override { } // Complete original callback is intentionally empty.
    Vec3 position_;
    Angles angles_;
    std::optional<Vec3> observed_delta_;
};

class SpringTask final : public NativeSetTask {
public:
    SpringTask(std::shared_ptr<Binding> binding, stage_spring::Parameters parameters)
        : NativeSetTask("TObjSpring/host", std::move(binding)),
          spring_({binding_->placement.position.x, binding_->placement.position.y,
                   binding_->placement.position.z}, parameters,
                  {binding_->placement.angles.x,binding_->placement.angles.y,binding_->placement.angles.z}) {
        binding_->spring = this;
        active_ = binding_->state->records[binding_->slot].raw[0x2a] == 0;
    }
    bool Active() const noexcept { return active_; }
    SpringSnapshot Snapshot() const noexcept { return {binding_->slot, spring_.Snapshot()}; }
private:
    void InRange() override {
        auto& context = *binding_->state;
        if (!active_) {
            active_ = context.RequireGroup(context.records[binding_->slot].raw[0x2a]).all_set;
            if (!active_) return;
        }
        std::array<bool, 3> launched{};
        for (unsigned role = 0; role < 3; ++role) launched[role] = context.spring_launches[role].has_value();
        const auto impulses = spring_.Step(context.spring_motions, launched);
        for (unsigned role = 0; role < 3; ++role) {
            if (!impulses[role]) continue;
            context.spring_launches[role] = SpringLaunch{binding_->slot, *impulses[role]};
            ++context.spring_launch_count;
        }
    }
    stage_spring::Spring spring_;
    bool active_ = false;
};

class RingTask final : public NativeSetTask {
public:
    RingTask(std::shared_ptr<Binding> binding, stage_ring::Group group)
        : NativeSetTask("TObjSetRing/host", std::move(binding)), group_(std::move(group)) {
        binding_->ring = this;
        active_ = binding_->state->records[binding_->slot].raw[0x2a] == 0;
    }
    void Observe(RingFrame& frame) const {
        if (!active_) return;
        for (unsigned i = 0; i < group_.Count(); ++i)
            if (!group_.Collected(i)) frame.live.push_back({binding_->slot,i,group_.Positions()[i],binding_->placement.angles.y});
    }
private:
    void InRange() override {
        auto& context = *binding_->state;
        auto& record = context.records[binding_->slot];
        if (!active_) {
            active_ = context.RequireGroup(record.raw[0x2a]).all_set;
            return; // Source activation frame skips all substance Exec calls.
        }
        // Source counts live rings before their Exec. The final pickup hides
        // immediately; the following Exec ends the placement and requests kill.
        if (group_.Remaining() == 0) {
            if (!context.config.source_guards.generator_available || !context.CanRevise())
                throw std::logic_error("Cannot end collected ring placement");
            record.conditions[0] &= ~1u;
            context.dirty[record.raw[0x2a]] = true;
            binding_->SourceDestroy();
            context.FreeWork(record);
            context.Revise();
            const auto rebuilt = context.Rebuild(record.raw[0x2a]);
            if (!rebuilt) throw std::logic_error(ErrorName(rebuilt.status.error));
            const auto killed = Runtime().RequestKill(Handle());
            if (!killed) throw std::logic_error(tasks::ErrorName(killed.error));
            return;
        }
        const auto pickups = group_.Step(context.ring_motions);
        if (!pickups.count) return;
        context.ring_counter.Credit(pickups);
        // Copy bytes, never alias a typed object through raw placement storage.
        if (record.work) std::memcpy(record.work, group_.Storage().data(), sizeof(stage_ring::Bitmap));
        context.Revise();
    }
    stage_ring::Group group_;
    bool active_ = false;
};

class SwitchTask final : public NativeSetTask {
public:
    SwitchTask(std::shared_ptr<Binding> binding, stage_switch::Switch object)
        : NativeSetTask("TObjSwitch/host",std::move(binding)), object_(std::move(object)) {
        binding_->switch_task = this;
    }
    SwitchSnapshot Snapshot() const noexcept {
        return {binding_->slot,binding_->state->records[binding_->slot].raw[0x2a],object_.Snapshot()};
    }
private:
    void InRange() override {
        auto& context = *binding_->state;
        auto& record = context.records[binding_->slot];
        const auto& before = object_.Snapshot();
        // Interlocks query old published work, including their own. Publish
        // after this task's update, never aggregate all switch contacts first.
        const bool all_active = before.visible && before.parameters.type == 3 &&
            context.RequireGroup(record.raw[0x2a]).all_active;
        const bool reference = !before.visible && context.RequireGroup(before.parameters.reference_id).all_active;
        const auto old_state = before.logic.state;
        const bool was_visible = before.visible;
        object_.Step(context.switch_motions,all_active,reference);
        const auto value = object_.Snapshot().logic.state;
        // SetEnd may have freed work while this task still holds its lease.
        if (record.work) std::memcpy(static_cast<std::uint8_t*>(record.work)+16,&value,sizeof(value));
        if (old_state != value || was_visible != object_.Snapshot().visible) context.Revise();
    }
    stage_switch::Switch object_;
};

// TObjGoalring host stand-in: source state 1 -> 2 on the first counting member; its Exec stays in
// assembly, so the range test and kill request come from the shared SET base only.
class GoalTask final : public NativeSetTask {
public:
    GoalTask(std::shared_ptr<Binding> binding, stage_goal::Ring ring)
        : NativeSetTask("TObjGoalring/host", std::move(binding)), ring_(std::move(ring)) {
        binding_->goal = this;
    }
    GoalSnapshot Snapshot() const noexcept { return {binding_->slot, ring_.Position(), ring_.Current()}; }
private:
    void InRange() override {
        auto& context = *binding_->state;
        // One clear per runtime: a later ring (or this one after a reload) cannot reach again.
        if (context.goal_reach || !context.goal_motions) return;
        const auto reach = ring_.Step(*context.goal_motions);
        if (!reach) return;
        context.goal_reach = GoalReach{binding_->slot, reach->member, context.generator_frame.number};
        context.Revise();
    }
    stage_goal::Ring ring_;
};

// TObjCheckpoint host stand-in: the star's pass check (checkpointStarCheckPass) against host member positions.
// A pass saves the post's restart; the post stays passed across range unloading (source condition 0x10000).
class CheckpointTask final : public NativeSetTask {
public:
    CheckpointTask(std::shared_ptr<Binding> binding, stage_checkpoint::Post post)
        : NativeSetTask("TObjCheckpoint/host", std::move(binding)), post_(std::move(post)) {
        binding_->checkpoint = this;
    }
    CheckpointSnapshot Snapshot() const noexcept { return {binding_->slot, post_.Position(), post_.Current()}; }
private:
    void InRange() override {
        auto& context = *binding_->state;
        if (!context.checkpoint_feet) return;
        const auto pass = post_.Step(*context.checkpoint_feet);
        if (!pass) return;
        context.checkpoint_passed[binding_->slot] = true;
        context.checkpoint_latest = CheckpointPass{binding_->slot, pass->member, context.generator_frame.number, pass->save};
        ++context.checkpoint_passes;
        context.Revise();
    }
    stage_checkpoint::Post post_;
};

// TObjJumppanel host stand-in: JumppanelPlayer's box test and launch against host member feet (sleds omitted).
class JumpPanelTask final : public NativeSetTask {
public:
    JumpPanelTask(std::shared_ptr<Binding> binding, stage_jump_panel::Panel panel)
        : NativeSetTask("TObjJumppanel/host", std::move(binding)), panel_(std::move(panel)) {
        binding_->jump_panel = this;
    }
    JumpPanelSnapshot Snapshot() const noexcept { return {binding_->slot, panel_.Snapshot()}; }
private:
    void InRange() override {
        auto& context = *binding_->state;
        if (!context.jump_panel_feet) return;
        std::array<bool, 3> already{};
        for (unsigned role = 0; role < 3; ++role) already[role] = context.jump_panel_launches[role].has_value();
        const auto launches = panel_.Step(*context.jump_panel_feet, already);
        bool any = false;
        for (unsigned role = 0; role < 3; ++role) {
            if (!launches[role]) continue;
            context.jump_panel_launches[role] = JumpPanelLaunch{binding_->slot, *launches[role]};
            ++context.jump_panel_launch_count;
            any = true;
        }
        if (any) context.Revise();
    }
    stage_jump_panel::Panel panel_;
};

// TObjCannon host stand-in (stage_cannon.hpp): catch, aim and fire against host member feet. A role another
// cannon already caught or fired this frame is left to that cannon.
class CannonTask final : public NativeSetTask {
public:
    CannonTask(std::shared_ptr<Binding> binding, stage_cannon::Cannon cannon)
        : NativeSetTask("TObjCannon/host", std::move(binding)), cannon_(std::move(cannon)) {
        binding_->cannon = this;
    }
    CannonSnapshot Snapshot() const noexcept { return {binding_->slot, cannon_.Snapshot(), cannon_.Settings()}; }
private:
    void InRange() override {
        auto& context = *binding_->state;
        if (!context.cannon_team) return;
        const auto before = cannon_.Snapshot().phase;
        if (before == stage_cannon::Phase::Idle)
            for (const auto& caught : context.cannon_caught) if (caught) return;
        const auto frame = cannon_.Step(context.cannon_team->feet, context.cannon_team->leader);
        bool any = false;
        for (unsigned role = 0; role < 3; ++role) {
            if (frame.caught[role]) {
                context.cannon_caught[role] = CannonCatch{binding_->slot, cannon_.Pivot()};
                any = true;
            }
            if (frame.shots[role]) {
                context.cannon_shots[role] = CannonShot{binding_->slot, *frame.shots[role]};
                ++context.cannon_shot_count;
                any = true;
            }
        }
        if (frame.caught[0] || frame.caught[1] || frame.caught[2]) ++context.cannon_catch_count;
        if (any || cannon_.Snapshot().phase != before) context.Revise();
    }
    stage_cannon::Cannon cannon_;
};

// TObjItembaloon host stand-in (stage_balloon.hpp): the first touch gives the item, bounces every touching
// member and ends the placement (source state 1 -> 2, frame flag 0x10000, SetEnd), so it does not return.
class BalloonTask final : public NativeSetTask {
public:
    BalloonTask(std::shared_ptr<Binding> binding, stage_balloon::Balloon balloon)
        : NativeSetTask("TObjItembaloon/host", std::move(binding)), balloon_(std::move(balloon)) {
        binding_->balloon = this;
    }
    BalloonSnapshot Snapshot() const noexcept {
        return {binding_->slot, balloon_.Position(), balloon_.Settings(), balloon_.IsBurst()};
    }
private:
    void InRange() override {
        auto& context = *binding_->state;
        if (!context.balloon_motions || balloon_.IsBurst()) return;
        const auto burst = balloon_.Step(*context.balloon_motions);
        if (!burst) return;
        if (!context.config.source_guards.generator_available || !context.CanRevise())
            throw std::logic_error("Cannot end burst item balloon placement");
        context.balloon_bursts.push_back({binding_->slot, burst->member, burst->item, context.generator_frame.number});
        ++context.balloon_burst_count;
        if (burst->item != stage_balloon::Item::None) {
            ++context.balloon_items[static_cast<unsigned>(burst->item)];
            const auto rings = stage_balloon::RingAmount(burst->item);
            context.ring_counter.Add(rings);
            context.balloon_item_rings += rings;
        }
        for (unsigned role = 0; role < 3; ++role)
            if (burst->bounced[role] && !context.balloon_bounces[role]) context.balloon_bounces[role] = binding_->slot;
        auto& record = context.records[binding_->slot];
        record.conditions[0] &= ~1u;
        context.dirty[record.raw[0x2a]] = true;
        binding_->SourceDestroy();
        context.FreeWork(record);
        context.Revise();
        const auto rebuilt = context.Rebuild(record.raw[0x2a]);
        if (!rebuilt) throw std::logic_error(ErrorName(rebuilt.status.error));
        const auto killed = Runtime().RequestKill(Handle());
        if (!killed) throw std::logic_error(tasks::ErrorName(killed.error));
    }
    stage_balloon::Balloon balloon_;
};

// TObjSetCollision host stand-in (stage_set_collision.hpp): holds the volume's engine record while in range;
// the stage session adds live records to its pair-engine world. Exec does only the range and kill tests.
class SetCollisionTask final : public NativeSetTask {
public:
    SetCollisionTask(std::shared_ptr<Binding> binding, stage_set_collision::Volume volume)
        : NativeSetTask("TObjSetCollision/host", std::move(binding)), volume_(std::move(volume)) {
        binding_->set_collision = this;
    }
    SetCollisionSnapshot Snapshot() const noexcept {
        return {binding_->slot, volume_.Position(), volume_.Rotation(), volume_.Settings(), volume_.Chosen(),
                volume_.Record()};
    }
private:
    void InRange() override {}
    stage_set_collision::Volume volume_;
};

// S01 MOVE ISEKI host stand-in (stage_ruin.hpp): absent until its group is signalled, then rises to its
// placement; its boxes are reported for the session's moving solids. A settled ruin keeps condition 0x10000.
class RuinTask final : public NativeSetTask {
public:
    RuinTask(std::shared_ptr<Binding> binding, stage_ruin::Ruin ruin, std::uint8_t group)
        : NativeSetTask("TObjS01MoveIseki/host", std::move(binding)), ruin_(std::move(ruin)), group_(group) {
        binding_->ruin = this;
    }
    RuinSnapshot Snapshot() const noexcept {
        const auto& p = binding_->placement.position;
        const stage_ruin::Point placement{p.x, p.y, p.z};
        return {binding_->slot, group_, placement, ruin_.Position(), ruin_.Settings(), ruin_.Snapshot(), ruin_.Boxes()};
    }
private:
    void InRange() override {
        auto& context = *binding_->state;
        const auto before = ruin_.Snapshot().phase;
        if (ruin_.Step(context.ruin_signalled[group_])) {
            context.ruin_settled[binding_->slot] = true;
            ++context.ruin_settles;
        }
        if (before != stage_ruin::Phase::Settled) context.Revise();
    }
    stage_ruin::Ruin ruin_;
    std::uint8_t group_ = 0;
};

// TObjS01Ciseki host stand-in (stage_ruin.hpp): a member body touching the box signals the trigger's group.
class RuinTriggerTask final : public NativeSetTask {
public:
    RuinTriggerTask(std::shared_ptr<Binding> binding, stage_ruin::Trigger trigger)
        : NativeSetTask("TObjS01Ciseki/host", std::move(binding)), trigger_(std::move(trigger)) {
        binding_->ruin_trigger = this;
    }
    RuinTriggerSnapshot Snapshot() const noexcept {
        return {binding_->slot, trigger_.Group(), trigger_.Position(), trigger_.Settings()};
    }
private:
    void InRange() override {
        auto& context = *binding_->state;
        if (!context.ruin_centres || context.ruin_signalled[trigger_.Group()]) return;
        if (!trigger_.Touched(*context.ruin_centres, context.config.ruin_body_radius)) return;
        context.ruin_signalled[trigger_.Group()] = true;
        ++context.ruin_signals;
        context.Revise();
    }
    stage_ruin::Trigger trigger_;
};

// TObjSignal host stand-in (stage_signal.hpp): bobs about its placement each in-range frame; its capsule is
// reported, not solid. Out of range it ends and returns through the generator, as other placements do.
class SignalTask final : public NativeSetTask {
public:
    SignalTask(std::shared_ptr<Binding> binding, stage_signal::Signal signal)
        : NativeSetTask("TObjSignal/host", std::move(binding)), signal_(std::move(signal)) {
        binding_->signal = this;
    }
    SignalSnapshot Snapshot() const noexcept {
        return {binding_->slot, signal_.Settings(), signal_.Base(), signal_.Position(), signal_.Collision()};
    }
private:
    void InRange() override {
        auto& context = *binding_->state;
        signal_.Step(context.generator_frame.number);
        ++context.signal_steps;
    }
    stage_signal::Signal signal_;
};

// TObjItembox host stand-in (stage_item_box.hpp): the first touch opens the box, gives its item and ends the
// placement (source state 1 -> 2, frame flag 0x10000, SetEnd), so it does not return.
class ItemBoxTask final : public NativeSetTask {
public:
    ItemBoxTask(std::shared_ptr<Binding> binding, stage_item_box::Box box)
        : NativeSetTask("TObjItembox/host", std::move(binding)), box_(std::move(box)) {
        binding_->item_box = this;
    }
    ItemBoxSnapshot Snapshot() const noexcept {
        return {binding_->slot, box_.Position(), box_.Settings(), box_.IsOpen()};
    }
private:
    void InRange() override {
        auto& context = *binding_->state;
        if (!context.item_box_motions || box_.IsOpen()) return;
        const auto open = box_.Step(*context.item_box_motions);
        if (!open) return;
        if (!context.config.source_guards.generator_available || !context.CanRevise())
            throw std::logic_error("Cannot end opened item box placement");
        context.item_box_opened.push_back({binding_->slot, open->member, open->item, context.generator_frame.number});
        ++context.item_box_open_count;
        if (open->item != stage_item_box::Item::None) {
            ++context.item_box_items[static_cast<unsigned>(open->item)];
            const auto rings = stage_balloon::RingAmount(open->item);
            context.ring_counter.Add(rings);
            context.item_box_item_rings += rings;
        }
        auto& record = context.records[binding_->slot];
        record.conditions[0] &= ~1u;
        context.dirty[record.raw[0x2a]] = true;
        binding_->SourceDestroy();
        context.FreeWork(record);
        context.Revise();
        const auto rebuilt = context.Rebuild(record.raw[0x2a]);
        if (!rebuilt) throw std::logic_error(ErrorName(rebuilt.status.error));
        const auto killed = Runtime().RequestKill(Handle());
        if (!killed) throw std::logic_error(tasks::ErrorName(killed.error));
    }
    stage_item_box::Box box_;
};

// TObjEnemyPawn / TObjEnemySearcher host stand-in (stage_enemy.hpp): a stationary hit sphere; the attacking
// leader defeats it and the placement ends for good (the pawn removes itself in pawn_md_destroy.cpp).
class EnemyTask final : public NativeSetTask {
public:
    EnemyTask(std::shared_ptr<Binding> binding, stage_enemy::Enemy enemy)
        : NativeSetTask(enemy.Settings().kind == stage_enemy::Kind::Pawn ? "TObjEnemyPawn/host" : "TObjEnemySearcher/host",
                        std::move(binding)), enemy_(std::move(enemy)) {
        binding_->enemy = this;
    }
    EnemySnapshot Snapshot() const noexcept { return {binding_->slot, enemy_.Position(), enemy_.Settings()}; }
private:
    void InRange() override {
        auto& context = *binding_->state;
        if (!context.enemy_input || enemy_.Defeated()) return;
        const auto contact = enemy_.Step(context.enemy_input->motions, context.enemy_input->attacking);
        for (unsigned role = 0; role < 3; ++role) {
            if (!contact.touched[role] || context.enemy_touched[role]) continue;
            context.enemy_touched[role] = true;
            context.enemy_touch_centre[role] = enemy_.Centre();
            ++context.enemy_touch_frames;
        }
        if (!contact.defeated_by) return;
        if (!context.config.source_guards.generator_available || !context.CanRevise())
            throw std::logic_error("Cannot end defeated enemy placement");
        const auto score = stage_enemy::Score(enemy_.Settings());
        context.enemy_defeats.push_back({binding_->slot, *contact.defeated_by, enemy_.Settings().kind, score,
                                         context.generator_frame.number});
        ++context.enemy_defeat_count;
        context.enemy_score += score;
        auto& record = context.records[binding_->slot];
        record.conditions[0] &= ~1u;
        context.dirty[record.raw[0x2a]] = true;
        binding_->SourceDestroy();
        context.FreeWork(record);
        context.Revise();
        const auto rebuilt = context.Rebuild(record.raw[0x2a]);
        if (!rebuilt) throw std::logic_error(ErrorName(rebuilt.status.error));
        const auto killed = Runtime().RequestKill(Handle());
        if (!killed) throw std::logic_error(tasks::ErrorName(killed.error));
    }
    stage_enemy::Enemy enemy_;
};

// TObjFormGate/TObjFormGateSub host stand-in (stage_form_gate.hpp): the leader entering the armed trigger
// requests a formation; the placement stays and re-arms once the leader is outside.
class FormGateTask final : public NativeSetTask {
public:
    FormGateTask(std::shared_ptr<Binding> binding, stage_form_gate::Gate gate)
        : NativeSetTask("TObjFormGate/host", std::move(binding)), gate_(std::move(gate)) {
        binding_->form_gate = this;
    }
    FormGateSnapshot Snapshot() const noexcept {
        return {binding_->slot, gate_.Position(), gate_.Rotation(), gate_.Settings(), gate_.Passed()};
    }
private:
    void InRange() override {
        auto& context = *binding_->state;
        if (!context.form_gate_leader) return;
        const bool before = gate_.Passed();
        const auto role = gate_.Step(context.form_gate_leader->motion);
        if (role) {
            context.form_gate_passes.push_back({binding_->slot, context.form_gate_leader->leader, *role,
                                                context.generator_frame.number});
            ++context.form_gate_pass_count;
        }
        if (role || gate_.Passed() != before) context.Revise();
    }
    stage_form_gate::Gate gate_;
};

// s01_koware host stand-in (stage_breakable.hpp): an attacking member breaks the wall, which then counts its end
// timer down and ends the placement (record flag 0x10000 and task end in the source), so it does not return.
class BreakableTask final : public NativeSetTask {
public:
    BreakableTask(std::shared_ptr<Binding> binding, stage_breakable::Wall wall)
        : NativeSetTask("TObjS01Koware/host", std::move(binding)), wall_(std::move(wall)) {
        binding_->breakable = this;
    }
    BreakableSnapshot Snapshot() const noexcept {
        return {binding_->slot, wall_.Position(), wall_.Rotation(), wall_.State()};
    }
private:
    void InRange() override {
        auto& context = *binding_->state;
        if (wall_.State() == stage_breakable::Phase::Ended) return;
        // Without published motions the timer still runs; nobody attacks.
        const auto input = context.breakable_input ? *context.breakable_input : State::BreakableInput{};
        const auto before = wall_.State();
        const auto member = wall_.Step(input.motions, input.attacking);
        if (member) {
            context.breakable_breaks.push_back({binding_->slot, *member, context.generator_frame.number});
            ++context.breakable_break_count;
            context.breakable_score += stage_breakable::kScore;
        }
        if (wall_.State() != stage_breakable::Phase::Ended) {
            if (wall_.State() != before) context.Revise();
            return;
        }
        if (!context.config.source_guards.generator_available || !context.CanRevise())
            throw std::logic_error("Cannot end broken wall placement");
        ++context.breakable_end_count;
        auto& record = context.records[binding_->slot];
        record.conditions[0] &= ~1u;
        context.dirty[record.raw[0x2a]] = true;
        binding_->SourceDestroy();
        context.FreeWork(record);
        context.Revise();
        const auto rebuilt = context.Rebuild(record.raw[0x2a]);
        if (!rebuilt) throw std::logic_error(ErrorName(rebuilt.status.error));
        const auto killed = Runtime().RequestKill(Handle());
        if (!killed) throw std::logic_error(tasks::ErrorName(killed.error));
    }
    stage_breakable::Wall wall_;
};

// TObjDashpanel host stand-in (stage_dash_panel.hpp): objBoxTrigger's box test and dash against host member
// feet (carried objects omitted).
class DashPanelTask final : public NativeSetTask {
public:
    DashPanelTask(std::shared_ptr<Binding> binding, stage_dash_panel::Panel panel)
        : NativeSetTask("TObjDashpanel/host", std::move(binding)), panel_(std::move(panel)) {
        binding_->dash_panel = this;
    }
    DashPanelSnapshot Snapshot() const noexcept { return {binding_->slot, panel_.Snapshot()}; }
private:
    void InRange() override {
        auto& context = *binding_->state;
        if (!context.dash_panel_feet) return;
        std::array<bool, 3> already{};
        for (unsigned role = 0; role < 3; ++role) already[role] = context.dash_panel_launches[role].has_value();
        const auto launches = panel_.Step(*context.dash_panel_feet, already);
        bool any = false;
        for (unsigned role = 0; role < 3; ++role) {
            if (!launches[role]) continue;
            context.dash_panel_launches[role] = DashPanelLaunch{binding_->slot, *launches[role]};
            ++context.dash_panel_launch_count;
            any = true;
        }
        if (any) context.Revise();
    }
    stage_dash_panel::Panel panel_;
};

// TObjDashring host stand-in (stage_dash_ring.hpp): the ring trigger's cylinder test and launch against host
// member feet (carried objects and the team-mode wait omitted).
class DashRingTask final : public NativeSetTask {
public:
    DashRingTask(std::shared_ptr<Binding> binding, stage_dash_ring::Ring ring)
        : NativeSetTask("TObjDashring/host", std::move(binding)), ring_(std::move(ring)) {
        binding_->dash_ring = this;
    }
    DashRingSnapshot Snapshot() const noexcept { return {binding_->slot, ring_.Snapshot()}; }
private:
    void InRange() override {
        auto& context = *binding_->state;
        if (!context.dash_ring_feet) return;
        std::array<bool, 3> already{};
        for (unsigned role = 0; role < 3; ++role) already[role] = context.dash_ring_launches[role].has_value();
        const auto launches = ring_.Step(*context.dash_ring_feet, already);
        bool any = false;
        for (unsigned role = 0; role < 3; ++role) {
            if (!launches[role]) continue;
            context.dash_ring_launches[role] = DashRingLaunch{binding_->slot, *launches[role]};
            ++context.dash_ring_launch_count;
            any = true;
        }
        if (any) context.Revise();
    }
    stage_dash_ring::Ring ring_;
};
} // namespace detail

StageSetRuntime::StageSetRuntime(std::shared_ptr<detail::State> state) noexcept
    : state_(std::move(state)) {}
StageSetRuntime::~StageSetRuntime() noexcept = default;

LoadResult StageSetRuntime::ReadMemory(const std::uint8_t* bytes, std::size_t size,
                                     const RangeInputs& inputs, Config config) noexcept {
    if (!ValidConfig(config)) return {{Error::InvalidConfig}, {}, {}};
    if (!ValidInputs(inputs)) return {{Error::InvalidRangeInputs}, {}, {}};
    try {
        auto read = set_layout::ReadMemory(bytes, size, config.layout_limits);
        if (!read.ok) return {{Error::ParseFailure}, {}, std::move(read.error)};
        auto state = std::make_shared<detail::State>(std::move(read.layout), inputs, config);
        auto runtime = std::unique_ptr<StageSetRuntime>(new StageSetRuntime(std::move(state)));
        return {{}, std::move(runtime), {}};
    } catch (...) { return {{Error::AllocationFailure}, {}, {}}; }
}
LoadResult StageSetRuntime::ReadFile(const std::filesystem::path& path,
                                   const RangeInputs& inputs, Config config) noexcept {
    if (!ValidConfig(config)) return {{Error::InvalidConfig}, {}, {}};
    if (!ValidInputs(inputs)) return {{Error::InvalidRangeInputs}, {}, {}};
    try {
        auto read = set_layout::ReadFile(path, config.layout_limits);
        if (!read.ok) return {{Error::ParseFailure}, {}, std::move(read.error)};
        auto state = std::make_shared<detail::State>(std::move(read.layout), inputs, config);
        auto runtime = std::unique_ptr<StageSetRuntime>(new StageSetRuntime(std::move(state)));
        return {{}, std::move(runtime), {}};
    } catch (...) { return {{Error::AllocationFailure}, {}, {}}; }
}

Query<std::vector<std::filesystem::path>> StageLayoutPaths(const std::filesystem::path& prefix,
    std::optional<std::uint8_t> team_kind, std::uint8_t stage_mode) noexcept {
    try {
        const auto name = prefix.filename();
        if (name.empty() || name == L"." || name == L".." || (team_kind && stage_mode != 2 && *team_kind > 3))
            return {{Error::InvalidConfig}, {}};
        std::vector<std::filesystem::path> paths;
        auto append = [&](const wchar_t* suffix) {
            paths.push_back(prefix);
            paths.back() += suffix;
        };
        append(L"_PB.bin");
        append(L"_DB.bin");
        if (team_kind) {
            constexpr const wchar_t* variants[] = {L"_P1.bin", L"_P2.bin", L"_P3.bin", L"_P4.bin"};
            append(stage_mode == 2 ? L"_P5.bin" : variants[*team_kind]);
        }
        return {{}, std::move(paths)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}

LoadResult StageSetRuntime::LoadStageFiles(const std::vector<std::filesystem::path>& paths,
                                          const RangeInputs& inputs, Config config, MissingLayout missing) noexcept {
    if (!ValidConfig(config) || paths.empty() || paths.size() > kMaxStageLayouts)
        return {{Error::InvalidConfig}, {}, {}};
    if (!ValidInputs(inputs)) return {{Error::InvalidRangeInputs}, {}, {}};
    try {
        auto state = std::make_shared<detail::State>(inputs, config);
        auto limits = config.layout_limits;
        limits.max_file_bytes = (std::min)(limits.max_file_bytes, std::size_t{0x42000});
        for (const auto& path : paths) {
            if (missing == MissingLayout::EmptyLayer) {
                std::error_code error;
                const bool present = std::filesystem::exists(path, error);
                if (error) return {{Error::ParseFailure}, {}, error.message()};
                if (!present) {
                    ++state->stage_layouts;
                    continue;
                }
            }
            auto read = set_layout::ReadFile(path, limits, set_layout::Projection::RawSlots);
            if (!read.ok) return {{Error::ParseFailure}, {}, std::move(read.error)};
            const auto status = state->Import(read.layout);
            if (!status) return {status, {}, {}};
        }
        if (std::none_of(state->stage_files_present.begin(), state->stage_files_present.end(), [](bool v) { return v; }))
            return {{Error::ParseFailure}, {}, "No layout files for the requested stage selection"};
        return {{}, std::unique_ptr<StageSetRuntime>(new StageSetRuntime(std::move(state))), {}};
    } catch (...) { return {{Error::AllocationFailure}, {}, {}}; }
}

Status StageSetRuntime::SetRangeInputs(const RangeInputs& inputs) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!ValidInputs(inputs)) return {Error::InvalidRangeInputs};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->inputs = inputs;
    state_->Revise();
    return {};
}
Query<std::uint8_t> StageSetRuntime::RecordPlayerPosition(std::uint8_t player, Vec3 position) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return {operation.GetStatus(), 0};
    if (player >= kPlayerCount || !Finite(position)) return {{Error::InvalidRangeInputs}, 0};
    if (!state_->CanRevise()) return {{Error::RevisionExhausted}, 0};
    const auto head = state_->AppendPosition(player, position);
    state_->Revise();
    return {{}, head};
}
Query<std::uint8_t> StageSetRuntime::RecordTeamPositions(std::uint8_t team, std::uint8_t leader,
                                                        const std::array<Vec3, 3>& positions) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return {operation.GetStatus(), 0};
    if (team >= (state_->inputs.multiplayer ? 2 : 1) || leader >= positions.size())
        return {{Error::InvalidRangeInputs}, 0};
    auto& roster = state_->inputs.teams[team];
    std::array<bool, kPlayerCount> seen{};
    for (std::size_t role = 0; role < positions.size(); ++role) {
        const auto player = roster.members[role];
        if (player >= kPlayerCount || seen[player] || !Finite(positions[role]))
            return {{Error::InvalidRangeInputs}, 0};
        seen[player] = true;
    }
    if (!state_->CanRevise()) return {{Error::RevisionExhausted}, 0};
    for (std::size_t role = 0; role < positions.size(); ++role)
        state_->AppendPosition(roster.members[role], positions[role]);
    roster.leader_index = leader;
    state_->Revise();
    return {{}, state_->inputs.history_heads[roster.members[leader]]};
}
Status StageSetRuntime::SetSourceGuards(SourceGuards guards) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->config.source_guards = guards;
    state_->Revise();
    return {};
}
Status StageSetRuntime::SetDestructionMode(std::int32_t mode) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->config.destruction_mode = mode;
    state_->Revise();
    return {};
}
Status StageSetRuntime::SetConditionBits(SlotId slot, std::uint32_t set_mask,
                                       std::uint32_t clear_mask) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (slot >= kSlotCount) return {Error::InvalidSlot};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    auto& record = state_->records[slot];
    const auto before = record.conditions[0];
    record.conditions[0] = (before | set_mask) & ~clear_mask;
    if (((before ^ record.conditions[0]) & 1u) != 0)
        state_->dirty[record.raw[0x2a]] = true;
    state_->Revise();
    return {};
}

namespace {
FactoryResult SpawnSetTask(const std::shared_ptr<detail::State>& state, tasks::TaskRuntime& runtime,
                           tasks::TaskHandle parent, SlotId slot, StageFactory factory) noexcept {
    if (slot >= kSlotCount) return {{Error::InvalidSlot}, {}};
    auto& record = state->records[slot];
    // Ownership wins over source flags, especially after a live task's SetEnd.
    if (record.lease || record.reserved) return {{Error::Occupied}, {}};
    if (!state->config.source_guards.generator_available ||
        !state->config.source_guards.set_buffer_available)
        return {{Error::SourceUnavailable}, {}};
    if ((record.conditions[0] & 1u) == 0) return {{Error::NotEligible}, {}};
    const auto placement = state->PlacementFor(record);
    if (!placement) return {placement.status, {}};
    std::optional<stage_spring::Parameters> spring;
    std::optional<stage_ring::Group> ring;
    std::optional<stage_switch::Switch> switch_object;
    std::optional<stage_goal::Ring> goal;
    std::size_t required_work = 0;
    if (factory == StageFactory::Goal) {
        // The class registers no editable parameters; only the placement is used.
        try {
            const auto& v = placement.value.position;
            goal.emplace(stage_goal::Point{v.x, v.y, v.z}, state->config.goal_body_radius);
        } catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    std::optional<stage_checkpoint::Post> checkpoint;
    if (factory == StageFactory::Checkpoint) {
        // One editor parameter; a record without a stage parameter block keeps the constructor's zero.
        try {
            std::int16_t kind = 0;
            if (record.stage_origin && record.stage_origin->misc_slot != 0)
                kind = stage_checkpoint::DecodeKind(state->stage_misc[record.stage_origin->misc_slot - 1u]);
            const auto& v = placement.value;
            checkpoint.emplace(stage_checkpoint::Point{v.position.x, v.position.y, v.position.z}, v.angles.y, kind,
                               state->config.checkpoint_body_radius, state->checkpoint_passed[slot]);
        } catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    std::optional<stage_jump_panel::Panel> jump_panel;
    if (factory == StageFactory::JumpPanel) {
        // Three editor parameters (ffs); a placement without its parameter block is refused.
        if (!record.stage_origin || record.stage_origin->misc_slot == 0)
            return {{Error::InvalidObjectParameters}, {}};
        try {
            const auto& v = placement.value;
            jump_panel.emplace(stage_jump_panel::Point{v.position.x, v.position.y, v.position.z},
                               stage_jump_panel::Angles{v.angles.x, v.angles.y, v.angles.z},
                               stage_jump_panel::Decode(state->stage_misc[record.stage_origin->misc_slot - 1u]));
        } catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    std::optional<stage_dash_panel::Panel> dash_panel;
    if (factory == StageFactory::DashPanel) {
        // Two editor parameters (fs); a placement without its parameter block is refused.
        if (!record.stage_origin || record.stage_origin->misc_slot == 0)
            return {{Error::InvalidObjectParameters}, {}};
        try {
            const auto& v = placement.value;
            dash_panel.emplace(stage_dash_panel::Point{v.position.x, v.position.y, v.position.z},
                               stage_dash_panel::Angles{v.angles.x, v.angles.y, v.angles.z},
                               stage_dash_panel::Decode(state->stage_misc[record.stage_origin->misc_slot - 1u]));
        } catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    std::optional<stage_dash_ring::Ring> dash_ring;
    if (factory == StageFactory::DashRing) {
        // Two editor parameters (fs); a placement without its parameter block is refused.
        if (!record.stage_origin || record.stage_origin->misc_slot == 0)
            return {{Error::InvalidObjectParameters}, {}};
        try {
            const auto& v = placement.value;
            dash_ring.emplace(stage_dash_ring::Point{v.position.x, v.position.y, v.position.z},
                               stage_dash_ring::Angles{v.angles.x, v.angles.y, v.angles.z},
                               stage_dash_ring::Decode(state->stage_misc[record.stage_origin->misc_slot - 1u]));
        } catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    std::optional<stage_set_collision::Volume> volume;
    if (factory == StageFactory::SetCollision) {
        // Shape and sizes; a placement without its parameter block is refused.
        if (!record.stage_origin || record.stage_origin->misc_slot == 0)
            return {{Error::InvalidObjectParameters}, {}};
        try {
            const auto& v = placement.value;
            volume.emplace(stage_set_collision::Point{v.position.x, v.position.y, v.position.z},
                           stage_set_collision::Angles{v.angles.x, v.angles.y, v.angles.z},
                           set_collision::Decode(state->stage_misc[record.stage_origin->misc_slot - 1u]));
        } catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    std::optional<stage_ruin::Ruin> ruin;
    std::optional<stage_ruin::Trigger> ruin_trigger;
    if (factory == StageFactory::Ruin || factory == StageFactory::RuinTrigger) {
        // Kind, start height and acceleration, or the trigger box; a placement without its block is refused.
        if (!record.stage_origin || record.stage_origin->misc_slot == 0)
            return {{Error::InvalidObjectParameters}, {}};
        try {
            const auto& v = placement.value.position;
            const auto& payload = state->stage_misc[record.stage_origin->misc_slot - 1u];
            const stage_ruin::Point at{v.x, v.y, v.z};
            if (factory == StageFactory::Ruin)
                ruin.emplace(at, stage_ruin::Decode(payload),
                             state->ruin_settled[slot] || (record.conditions[0] & 0x10000u) != 0);
            else
                ruin_trigger.emplace(at, stage_ruin::DecodeTrigger(payload), record.raw[0x2a]);
        } catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    std::optional<stage_signal::Signal> signal;
    if (factory == StageFactory::Signal) {
        // Kind ("c"); a placement without its parameter block is refused.
        if (!record.stage_origin || record.stage_origin->misc_slot == 0)
            return {{Error::InvalidObjectParameters}, {}};
        try {
            const auto& v = placement.value;
            signal.emplace(stage_signal::Point{v.position.x, v.position.y, v.position.z},
                           stage_signal::Angles{v.angles.x, v.angles.y, v.angles.z},
                           stage_signal::Decode(state->stage_misc[record.stage_origin->misc_slot - 1u]));
        } catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    std::optional<stage_item_box::Box> item_box;
    if (factory == StageFactory::ItemBox) {
        // Item and flag ("cc"); a placement without its parameter block is refused.
        if (!record.stage_origin || record.stage_origin->misc_slot == 0)
            return {{Error::InvalidObjectParameters}, {}};
        try {
            const auto& v = placement.value;
            item_box.emplace(stage_item_box::Point{v.position.x, v.position.y, v.position.z},
                             stage_item_box::Decode(state->stage_misc[record.stage_origin->misc_slot - 1u]),
                             state->config.item_box_body_radius);
        } catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    std::optional<stage_enemy::Enemy> enemy;
    if (factory == StageFactory::Enemy) {
        // Settings bytes 0..3; a placement without its parameter block is refused.
        if (!record.stage_origin || record.stage_origin->misc_slot == 0)
            return {{Error::InvalidObjectParameters}, {}};
        try {
            const auto& v = placement.value;
            const auto& payload = state->stage_misc[record.stage_origin->misc_slot - 1u];
            const auto id = static_cast<std::uint16_t>((record.raw[0x28] << 8) | record.raw[0x29]);
            enemy.emplace(stage_enemy::Point{v.position.x, v.position.y, v.position.z},
                          id == stage_enemy::kPawnId ? stage_enemy::DecodePawn(payload) : stage_enemy::DecodeSearcher(payload),
                          state->config.enemy_body_radius);
        } catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    std::optional<stage_balloon::Balloon> balloon;
    if (factory == StageFactory::Balloon) {
        // Item and size ("cf"); a placement without its parameter block is refused.
        if (!record.stage_origin || record.stage_origin->misc_slot == 0)
            return {{Error::InvalidObjectParameters}, {}};
        try {
            const auto& v = placement.value;
            balloon.emplace(stage_balloon::Point{v.position.x, v.position.y, v.position.z},
                            stage_balloon::Decode(state->stage_misc[record.stage_origin->misc_slot - 1u]),
                            state->config.balloon_body_radius);
        } catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    std::optional<stage_form_gate::Gate> form_gate;
    if (factory == StageFactory::FormGate) {
        // Kind, width and height ("cff"); a placement without its parameter block is refused.
        if (!record.stage_origin || record.stage_origin->misc_slot == 0)
            return {{Error::InvalidObjectParameters}, {}};
        try {
            const auto& v = placement.value;
            form_gate.emplace(stage_form_gate::Point{v.position.x, v.position.y, v.position.z},
                              stage_form_gate::Angles{v.angles.x, v.angles.y, v.angles.z},
                              stage_form_gate::Decode(state->stage_misc[record.stage_origin->misc_slot - 1u]),
                              state->config.form_gate_body_radius);
        } catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    std::optional<stage_breakable::Wall> breakable;
    if (factory == StageFactory::Breakable) {
        try {
            const auto& v = placement.value;
            breakable.emplace(stage_breakable::Point{v.position.x, v.position.y, v.position.z},
                              stage_breakable::Angles{v.angles.x, v.angles.y, v.angles.z},
                              state->config.breakable_body_radius);
        } catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    std::optional<stage_cannon::Cannon> cannon;
    if (factory == StageFactory::Cannon) {
        // Twelve editor parameters (s x 12); a placement without its parameter block is refused.
        if (!record.stage_origin || record.stage_origin->misc_slot == 0)
            return {{Error::InvalidObjectParameters}, {}};
        try {
            const auto& v = placement.value;
            cannon.emplace(stage_cannon::Point{v.position.x, v.position.y, v.position.z},
                           stage_cannon::Angles{v.angles.x, v.angles.y, v.angles.z},
                           stage_cannon::Decode(state->stage_misc[record.stage_origin->misc_slot - 1u]));
        } catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    if (factory == StageFactory::Spring) {
        if (!record.stage_origin || record.stage_origin->misc_slot == 0)
            return {{Error::InvalidObjectParameters}, {}};
        const auto id = static_cast<std::uint16_t>((record.raw[0x28] << 8) | record.raw[0x29]);
        const auto& misc = state->stage_misc[record.stage_origin->misc_slot - 1u];
        try { spring = id == stage_spring::kTripleObjectId ? stage_spring::DecodeTriple(misc) : stage_spring::Decode(misc); }
        catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    if (factory == StageFactory::Ring) {
        required_work = sizeof(stage_ring::Bitmap);
        if (!record.stage_origin || record.stage_origin->misc_slot == 0 ||
            (record.work && record.work_bytes != sizeof(stage_ring::Bitmap)))
            return {{Error::InvalidObjectParameters}, {}};
        if (!record.work && (sizeof(stage_ring::Bitmap) > state->config.max_work_bytes_per_slot ||
            sizeof(stage_ring::Bitmap) > state->config.max_total_work_bytes - state->work_bytes))
            return {{Error::WorkLimit}, {}};
        try {
            stage_ring::Bitmap bitmap{};
            if (record.work) std::memcpy(bitmap.data(), record.work, sizeof(bitmap));
            const auto p = stage_ring::Decode(state->stage_misc[record.stage_origin->misc_slot - 1u]);
            const auto& v = placement.value;
            ring.emplace(stage_ring::Point{v.position.x,v.position.y,v.position.z},
                         stage_ring::Angles{v.angles.x,v.angles.y,v.angles.z}, p, bitmap);
        } catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    if (factory == StageFactory::Switch) {
        required_work = stage_switch::kWorkBytes;
        if (!record.stage_origin || record.stage_origin->misc_slot == 0 ||
            (record.work && record.work_bytes != required_work))
            return {{Error::InvalidObjectParameters}, {}};
        if (!record.work && (required_work > state->config.max_work_bytes_per_slot ||
            required_work > state->config.max_total_work_bytes - state->work_bytes))
            return {{Error::WorkLimit}, {}};
        try {
            std::int32_t restored = 0;
            if (record.work) std::memcpy(&restored,static_cast<const std::uint8_t*>(record.work)+16,4);
            const auto parameters = stage_switch::Decode(state->stage_misc[record.stage_origin->misc_slot - 1u]);
            const auto& v = placement.value;
            switch_object.emplace(stage_switch::Point{v.position.x,v.position.y,v.position.z},
                stage_switch::Angles{v.angles.x,v.angles.y,v.angles.z},parameters,restored);
        } catch (...) { return {{Error::InvalidObjectParameters}, {}}; }
    }
    if (!state->CanRevise() ||
        state->next_generation == (std::numeric_limits<std::uint64_t>::max)())
        return {{Error::RevisionExhausted}, {}};
    try {
        const auto free_storage = [](void* p) { ::operator delete(p); };
        std::unique_ptr<void, decltype(free_storage)> pending_storage(nullptr, free_storage);
        if (required_work && !record.work) {
            pending_storage.reset(::operator new(required_work));
            std::memset(pending_storage.get(), 0, required_work);
        }
        auto binding = std::make_shared<detail::Binding>(state, slot,
            state->next_generation + 1u, placement.value);
        binding->factory = factory;
        ++state->next_generation;
        record.lease = binding.get();
        record.reserved = true;
        tasks::SpawnResult created;
        if (factory == StageFactory::Spring) created = runtime.Spawn<detail::SpringTask>(parent, binding, *spring);
        else if (factory == StageFactory::Ring) created = runtime.Spawn<detail::RingTask>(parent, binding, *ring);
        else if (factory == StageFactory::Switch) created = runtime.Spawn<detail::SwitchTask>(parent, binding, *switch_object);
        else if (factory == StageFactory::Goal) created = runtime.Spawn<detail::GoalTask>(parent, binding, *goal);
        else if (factory == StageFactory::Checkpoint)
            created = runtime.Spawn<detail::CheckpointTask>(parent, binding, *checkpoint);
        else if (factory == StageFactory::JumpPanel)
            created = runtime.Spawn<detail::JumpPanelTask>(parent, binding, *jump_panel);
        else if (factory == StageFactory::Cannon)
            created = runtime.Spawn<detail::CannonTask>(parent, binding, *cannon);
        else if (factory == StageFactory::Balloon)
            created = runtime.Spawn<detail::BalloonTask>(parent, binding, *balloon);
        else if (factory == StageFactory::FormGate)
            created = runtime.Spawn<detail::FormGateTask>(parent, binding, *form_gate);
        else if (factory == StageFactory::Breakable)
            created = runtime.Spawn<detail::BreakableTask>(parent, binding, *breakable);
        else if (factory == StageFactory::DashPanel)
            created = runtime.Spawn<detail::DashPanelTask>(parent, binding, *dash_panel);
        else if (factory == StageFactory::DashRing)
            created = runtime.Spawn<detail::DashRingTask>(parent, binding, *dash_ring);
        else if (factory == StageFactory::ItemBox)
            created = runtime.Spawn<detail::ItemBoxTask>(parent, binding, *item_box);
        else if (factory == StageFactory::Signal)
            created = runtime.Spawn<detail::SignalTask>(parent, binding, *signal);
        else if (factory == StageFactory::SetCollision)
            created = runtime.Spawn<detail::SetCollisionTask>(parent, binding, *volume);
        else if (factory == StageFactory::Ruin)
            created = runtime.Spawn<detail::RuinTask>(parent, binding, *ruin, record.raw[0x2a]);
        else if (factory == StageFactory::RuinTrigger)
            created = runtime.Spawn<detail::RuinTriggerTask>(parent, binding, *ruin_trigger);
        else if (factory == StageFactory::Enemy)
            created = runtime.Spawn<detail::EnemyTask>(parent, binding, *enemy);
        else if (factory == StageFactory::System1) created = runtime.Spawn<detail::System1Task>(parent, binding);
        else created = runtime.Spawn<detail::Sample2Task>(parent, binding);
        if (!created) {
            binding->ReleasePending();
            return {{Error::TaskFailure, created.status.error}, {}};
        }
        if (pending_storage) {
            record.work = pending_storage.release(); record.work_bytes = required_work;
            state->work_bytes += record.work_bytes; ++state->work_allocations;
        }
        binding->Commit(created.handle);
        return {{}, created.handle};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}

// The generator rejects equality at each comparison. The original SET object's
// later destruction test uses a different radius and arithmetic order.
bool InGeneratorRange(Vec3 leader, Vec3 pos, float limit) noexcept {
    const float dx = leader.x - pos.x;
    if (dx >= limit) return false;
    const float xx = dx * dx;
    if (xx >= limit) return false;
    const float dz = leader.z - pos.z;
    const float xz = xx + dz * dz;
    if (xz >= limit) return false;
    const float dy = leader.y - pos.y;
    return xz + dy * dy < limit;
}

class StageGeneratorTask final : public tasks::TaskObject {
public:
    StageGeneratorTask(std::shared_ptr<detail::State> state, std::uint8_t game_byte_05)
        : TaskObject("TObjSetGen"), state_(std::move(state)), game_byte_05_(game_byte_05) {}
private:
    Query<bool> InRange(const detail::Record& record) const noexcept {
        if ((record.conditions[0] & 0x08000400u) != 0) return {{}, true};
        const auto placement = state_->PlacementFor(record);
        if (!placement) return {placement.status, false};
        const unsigned range = record.raw[0x2b];
        const float limit = 10000.0f * static_cast<float>(range * range);
        const auto pos = placement.value.position;
        return {{}, InGeneratorRange(state_->Leader(0), pos, limit) ||
                    (state_->inputs.multiplayer && InGeneratorRange(state_->Leader(1), pos, limit))};
    }
    Status Scan(SlotId slot) {
        auto& record = state_->records[slot];
        auto& words = record.conditions;
        auto& frame = state_->generator_frame;
        if ((words[0] & 1u) == 0) {
            if ((words[2] & 1u) == 0) return {};
            if ((words[0] & 0x40u) != 0) {
                const auto saved = words;
                words[0] = (words[2] | 1u) & ~0x40u;
                words[1] = words[3];
                const auto rebuilt = state_->Rebuild(record.raw[0x2a]);
                if (!rebuilt) { words = saved; return rebuilt.status; }
                ++frame.restored;
                state_->Revise();
            } else if ((words[0] & 0x01000000u) != 0) {
                const auto inside = InRange(record);
                if (!inside) return inside.status;
                if (!inside.value) {
                    words[0] |= 0x40u;
                    ++frame.armed;
                    state_->Revise();
                }
            }
            return {};
        }
        // SetEnd can clear the source binding flag while its task still owns
        // the slot. A restored slot must wait for that task's destructor.
        if (record.lease || state_->config.destruction_mode == 1 || (words[0] & 2u) != 0 ||
            (game_byte_05_ == 0 && (words[0] & 0x02000000u) != 0)) return {};
        const auto inside = InRange(record);
        if (!inside || !inside.value) return inside.status;

        const auto id = static_cast<std::uint16_t>((record.raw[0x28] << 8) | record.raw[0x29]);
        // First matching registration in the shared modules' stageSlotB.
        auto factory = id == 0xfff0 ? StageFactory::System1 :
                       id == 0xfffe ? StageFactory::Sample2 : StageFactory::Unsupported;
        if ((id == 1 || id == stage_spring::kTripleObjectId) && state_->config.enable_springs)
            factory = StageFactory::Spring;
        if (id == 5 && state_->config.enable_switches) factory = StageFactory::Switch;
        if (id == stage_goal::kObjectId && state_->config.enable_goal) factory = StageFactory::Goal;
        if (id == stage_checkpoint::kObjectId && state_->config.enable_checkpoint) factory = StageFactory::Checkpoint;
        if (id == stage_jump_panel::kObjectId && state_->config.enable_jump_panel) factory = StageFactory::JumpPanel;
        if (id == stage_cannon::kObjectId && state_->config.enable_cannon) factory = StageFactory::Cannon;
        if (id == stage_balloon::kObjectId && state_->config.enable_balloon) factory = StageFactory::Balloon;
        if (id == stage_form_gate::kObjectId && state_->config.enable_form_gate) factory = StageFactory::FormGate;
        if (id == stage_breakable::kObjectId && state_->config.enable_breakable) factory = StageFactory::Breakable;
        if (id == stage_dash_panel::kObjectId && state_->config.enable_dash_panel) factory = StageFactory::DashPanel;
        if (id == stage_dash_ring::kObjectId && state_->config.enable_dash_ring) factory = StageFactory::DashRing;
        if (id == stage_item_box::kObjectId && state_->config.enable_item_box) factory = StageFactory::ItemBox;
        if (id == stage_signal::kObjectId && state_->config.enable_signal) factory = StageFactory::Signal;
        if (id == stage_set_collision::kObjectId && state_->config.enable_set_collision)
            factory = StageFactory::SetCollision;
        if (id == stage_ruin::kRuinId && state_->config.enable_ruins) factory = StageFactory::Ruin;
        if (id == stage_ruin::kTriggerId && state_->config.enable_ruins) factory = StageFactory::RuinTrigger;
        if ((id == stage_enemy::kPawnId || id == stage_enemy::kSearcherId) && state_->config.enable_enemy)
            factory = StageFactory::Enemy;
        if (id == 3 && state_->config.enable_rings) {
            factory = StageFactory::Ring;
            // Kind 4 has moving/scattered-ring behavior, not stationary pickups.
            if (record.stage_origin && record.stage_origin->misc_slot) {
                const auto& p = state_->stage_misc[record.stage_origin->misc_slot - 1u];
                if (p[0] == 0 && p[1] == 4) factory = StageFactory::Unsupported;
            }
        }
        frame.requests.push_back({slot, id, factory, {}});
        ++state_->activity.requests;
        const auto before = words[0];
        words[0] &= ~0x08000040u;
        if (factory == StageFactory::Unsupported) {
            if (before != words[0]) state_->Revise();
            return {};
        }
        const auto made = SpawnSetTask(state_, Runtime(), Runtime().Root(tasks::RootId::L05), slot, factory);
        if (!made) { words[0] = before; return made.status; }
        frame.requests.back().created = made.handle;
        return {};
    }
    void Exec() override {
        auto& frame = state_->generator_frame;
        detail::Operation operation(*state_);
        if (!operation) throw std::logic_error(ErrorName(operation.GetStatus().error));
        ++frame.number;
        state_->spring_motions = std::exchange(state_->pending_spring_motions, std::nullopt);
        state_->spring_launches.fill(std::nullopt);
        state_->ring_motions = std::exchange(state_->pending_ring_motions, std::nullopt);
        state_->switch_motions = std::exchange(state_->pending_switch_motions, std::nullopt);
        state_->goal_motions = std::exchange(state_->pending_goal_motions, std::nullopt);
        state_->checkpoint_feet = std::exchange(state_->pending_checkpoint_feet, std::nullopt);
        state_->jump_panel_feet = std::exchange(state_->pending_jump_panel_feet, std::nullopt);
        state_->jump_panel_launches.fill(std::nullopt);
        state_->cannon_team = std::exchange(state_->pending_cannon_team, std::nullopt);
        state_->cannon_caught.fill(std::nullopt);
        state_->cannon_shots.fill(std::nullopt);
        state_->balloon_motions = std::exchange(state_->pending_balloon_motions, std::nullopt);
        state_->balloon_bursts.clear();
        state_->balloon_bounces.fill(std::nullopt);
        state_->form_gate_leader = std::exchange(state_->pending_form_gate_leader, std::nullopt);
        state_->form_gate_passes.clear();
        state_->breakable_input = std::exchange(state_->pending_breakable_input, std::nullopt);
        state_->breakable_breaks.clear();
        state_->dash_panel_feet = std::exchange(state_->pending_dash_panel_feet, std::nullopt);
        state_->dash_panel_launches.fill(std::nullopt);
        state_->dash_ring_feet = std::exchange(state_->pending_dash_ring_feet, std::nullopt);
        state_->dash_ring_launches.fill(std::nullopt);
        state_->item_box_motions = std::exchange(state_->pending_item_box_motions, std::nullopt);
        state_->item_box_opened.clear();
        state_->enemy_input = std::exchange(state_->pending_enemy_input, std::nullopt);
        state_->enemy_defeats.clear();
        state_->enemy_touched.fill(false);
        state_->enemy_touch_centre.fill(std::nullopt);
        state_->ruin_centres = std::exchange(state_->pending_ruin_centres, std::nullopt);
        frame.status = {};
        frame.visited = frame.armed = frame.restored = 0;
        frame.requests.clear();
        if (frame.delay != 0) {
            if (--frame.delay == 0 && !state_->generator_companion) {
                const auto made = Runtime().Spawn<tasks::TaskObject>(Runtime().Root(tasks::RootId::L05));
                state_->generator_companion = made.handle;
                if (!made) frame.status = {Error::TaskFailure, made.status.error};
            }
            return;
        }
        if (!state_->config.source_guards.generator_available || !state_->config.source_guards.set_buffer_available) {
            frame.status = {Error::SourceUnavailable};
            return;
        }
        for (SlotId slot = 0; slot < kSlotCount; ++slot) {
            ++frame.visited;
            if (!state_->CanRevise()) { frame.status = {Error::RevisionExhausted}; break; }
            const auto status = Scan(slot);
            // A failed factory keeps its flags for retry. Later slots still get
            // their turn, and the caller can inspect the first failure.
            if (!status && frame.status) frame.status = status;
        }
    }
    std::shared_ptr<detail::State> state_;
    std::uint8_t game_byte_05_;
};
} // namespace

FactoryResult StageSetRuntime::CreateSample2(tasks::TaskRuntime& runtime,
                                            tasks::TaskHandle parent, SlotId slot) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return {operation.GetStatus(), {}};
    return SpawnSetTask(state_, runtime, parent, slot, StageFactory::Sample2);
}

Status StageSetRuntime::StartGenerator(tasks::TaskRuntime& runtime, std::uint8_t game_byte_05) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (state_->stage_layouts == 0) return {Error::InvalidConfig};
    if (state_->generator_started) return {Error::Occupied};
    try { state_->generator_frame.requests.reserve(kSlotCount); }
    catch (...) { return {Error::AllocationFailure}; }
    const auto made = runtime.Spawn<StageGeneratorTask>(runtime.Root(tasks::RootId::L00), state_, game_byte_05);
    if (!made) return {Error::TaskFailure, made.status.error};
    state_->generator_started = true;
    state_->generator_frame.delay = 2;
    // The original accepts a null auxiliary TObject on load and tries once
    // more when the countdown expires.
    state_->generator_companion = runtime.Spawn<tasks::TaskObject>(runtime.Root(tasks::RootId::L05)).handle;
    return {};
}

Query<GeneratorFrame> StageSetRuntime::LastGeneratorFrame() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    if (!state_->generator_started) return {{Error::InvalidConfig}, {}};
    try { return {{}, state_->generator_frame}; }
    catch (...) { return {{Error::AllocationFailure}, {}}; }
}
Query<GeneratorActivity> StageSetRuntime::ObserveGenerator() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    if (!state_->generator_started) return {{Error::InvalidConfig}, {}};
    auto result = state_->activity;
    result.frames = state_->generator_frame.number;
    result.status = state_->generator_frame.status;
    return {{}, result};
}

Status StageSetRuntime::SetSpringMotions(const std::array<stage_spring::Motion, 3>& motions) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->config.enable_springs || !state_->generator_started) return {Error::InvalidConfig};
    for (const auto& motion : motions)
        if (!stage_spring::Valid(motion)) return {Error::InvalidRangeInputs};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->pending_spring_motions = motions;
    state_->Revise();
    return {};
}
Status StageSetRuntime::SetRingMotions(const std::array<stage_ring::Motion, 3>& motions) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->config.enable_rings || !state_->generator_started) return {Error::InvalidConfig};
    for (const auto& motion : motions)
        if (!stage_spring::Valid(motion)) return {Error::InvalidRangeInputs};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->pending_ring_motions = motions;
    state_->Revise();
    return {};
}
Query<RingFrame> StageSetRuntime::ObserveRings() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    try {
        RingFrame frame;
        frame.counter = state_->ring_counter;
        for (const auto& record : state_->records)
            if (record.lease && record.lease->phase == detail::Binding::Phase::Committed && record.lease->ring)
                record.lease->ring->Observe(frame);
        return {{}, std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}
Status StageSetRuntime::SetSwitchMotions(const std::array<stage_switch::Motion, 3>& motions) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->config.enable_switches || !state_->generator_started) return {Error::InvalidConfig};
    for (const auto& motion : motions)
        if (!stage_spring::Valid(motion)) return {Error::InvalidRangeInputs};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->pending_switch_motions = motions;
    state_->Revise();
    return {};
}
Query<SwitchFrame> StageSetRuntime::ObserveSwitches() const noexcept {
    detail::Operation operation(*state_,true);
    if (!operation) return {operation.GetStatus(),{}};
    try {
        SwitchFrame frame;
        for (const auto& record : state_->records)
            if (record.lease && record.lease->phase == detail::Binding::Phase::Committed && record.lease->switch_task)
                frame.live.push_back(record.lease->switch_task->Snapshot());
        return {{},std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure},{}}; }
}
Status StageSetRuntime::SetGoalMotions(const std::array<stage_goal::Motion, 3>& motions) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->config.enable_goal || !state_->generator_started) return {Error::InvalidConfig};
    for (const auto& motion : motions)
        if (!stage_spring::Valid(motion)) return {Error::InvalidRangeInputs};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->pending_goal_motions = motions;
    state_->Revise();
    return {};
}
Query<GoalFrame> StageSetRuntime::ObserveGoal() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    try {
        GoalFrame frame;
        frame.reached = state_->goal_reach;
        for (const auto& record : state_->records)
            if (record.lease && record.lease->phase == detail::Binding::Phase::Committed && record.lease->goal)
                frame.live.push_back(record.lease->goal->Snapshot());
        return {{}, std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}
Status StageSetRuntime::SetCheckpointFeet(const std::array<stage_checkpoint::Point, 3>& feet) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->config.enable_checkpoint || !state_->generator_started) return {Error::InvalidConfig};
    for (const auto& point : feet)
        for (float v : point) if (!std::isfinite(v) || std::fabs(v) > 1e10f) return {Error::InvalidRangeInputs};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->pending_checkpoint_feet = feet;
    state_->Revise();
    return {};
}
Query<CheckpointFrame> StageSetRuntime::ObserveCheckpoints() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    try {
        CheckpointFrame frame;
        frame.latest = state_->checkpoint_latest;
        frame.passes = state_->checkpoint_passes;
        for (const auto& record : state_->records)
            if (record.lease && record.lease->phase == detail::Binding::Phase::Committed && record.lease->checkpoint)
                frame.live.push_back(record.lease->checkpoint->Snapshot());
        return {{}, std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}
Status StageSetRuntime::SetJumpPanelFeet(const std::array<stage_jump_panel::Point, 3>& feet) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->config.enable_jump_panel || !state_->generator_started) return {Error::InvalidConfig};
    for (const auto& point : feet)
        for (float v : point) if (!std::isfinite(v) || std::fabs(v) > 1e10f) return {Error::InvalidRangeInputs};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->pending_jump_panel_feet = feet;
    state_->Revise();
    return {};
}
Query<JumpPanelFrame> StageSetRuntime::ObserveJumpPanels() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    try {
        JumpPanelFrame frame;
        frame.launches = state_->jump_panel_launches;
        frame.total_launches = state_->jump_panel_launch_count;
        for (const auto& record : state_->records)
            if (record.lease && record.lease->phase == detail::Binding::Phase::Committed && record.lease->jump_panel)
                frame.live.push_back(record.lease->jump_panel->Snapshot());
        return {{}, std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}
Status StageSetRuntime::SetCannonTeam(const std::array<stage_cannon::Point, 3>& feet, std::uint8_t leader) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->config.enable_cannon || !state_->generator_started) return {Error::InvalidConfig};
    if (leader >= 3) return {Error::InvalidRangeInputs};
    for (const auto& point : feet)
        for (float v : point) if (!std::isfinite(v) || std::fabs(v) > 1e10f) return {Error::InvalidRangeInputs};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->pending_cannon_team = detail::State::CannonInput{feet, leader};
    state_->Revise();
    return {};
}
Query<CannonFrame> StageSetRuntime::ObserveCannons() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    try {
        CannonFrame frame;
        frame.caught = state_->cannon_caught;
        frame.shots = state_->cannon_shots;
        frame.total_catches = state_->cannon_catch_count;
        frame.total_shots = state_->cannon_shot_count;
        for (const auto& record : state_->records)
            if (record.lease && record.lease->phase == detail::Binding::Phase::Committed && record.lease->cannon)
                frame.live.push_back(record.lease->cannon->Snapshot());
        return {{}, std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}
Status StageSetRuntime::SetBalloonMotions(const std::array<stage_balloon::Motion, 3>& motions) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->config.enable_balloon || !state_->generator_started) return {Error::InvalidConfig};
    for (const auto& motion : motions) if (!stage_spring::Valid(motion)) return {Error::InvalidRangeInputs};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->pending_balloon_motions = motions;
    state_->Revise();
    return {};
}
Query<BalloonFrame> StageSetRuntime::ObserveBalloons() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    try {
        BalloonFrame frame;
        frame.bursts = state_->balloon_bursts;
        frame.bounces = state_->balloon_bounces;
        frame.total_bursts = state_->balloon_burst_count;
        frame.item_rings = state_->balloon_item_rings;
        frame.items = state_->balloon_items;
        for (const auto& record : state_->records)
            if (record.lease && record.lease->phase == detail::Binding::Phase::Committed && record.lease->balloon)
                frame.live.push_back(record.lease->balloon->Snapshot());
        return {{}, std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}
Query<SetCollisionFrame> StageSetRuntime::ObserveSetCollisions() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    try {
        SetCollisionFrame frame;
        for (const auto& record : state_->records)
            if (record.lease && record.lease->phase == detail::Binding::Phase::Committed && record.lease->set_collision)
                frame.live.push_back(record.lease->set_collision->Snapshot());
        return {{}, std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}
Query<SignalFrame> StageSetRuntime::ObserveSignals() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    try {
        SignalFrame frame;
        frame.steps = state_->signal_steps;
        for (const auto& record : state_->records)
            if (record.lease && record.lease->phase == detail::Binding::Phase::Committed && record.lease->signal)
                frame.live.push_back(record.lease->signal->Snapshot());
        return {{}, std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}
Status StageSetRuntime::SetItemBoxMotions(const std::array<stage_item_box::Motion, 3>& motions) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->config.enable_item_box || !state_->generator_started) return {Error::InvalidConfig};
    for (const auto& motion : motions) if (!stage_spring::Valid(motion)) return {Error::InvalidRangeInputs};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->pending_item_box_motions = motions;
    state_->Revise();
    return {};
}
Query<ItemBoxFrame> StageSetRuntime::ObserveItemBoxes() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    try {
        ItemBoxFrame frame;
        frame.opened = state_->item_box_opened;
        frame.total_opened = state_->item_box_open_count;
        frame.item_rings = state_->item_box_item_rings;
        frame.items = state_->item_box_items;
        for (const auto& record : state_->records)
            if (record.lease && record.lease->phase == detail::Binding::Phase::Committed && record.lease->item_box)
                frame.live.push_back(record.lease->item_box->Snapshot());
        return {{}, std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}
Status StageSetRuntime::SetFormGateLeader(const stage_form_gate::Motion& motion, std::uint8_t leader) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->config.enable_form_gate || !state_->generator_started) return {Error::InvalidConfig};
    if (!stage_spring::Valid(motion) || leader >= 3) return {Error::InvalidRangeInputs};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->pending_form_gate_leader = detail::State::FormGateInput{motion, leader};
    state_->Revise();
    return {};
}
Query<FormGateFrame> StageSetRuntime::ObserveFormGates() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    try {
        FormGateFrame frame;
        frame.passes = state_->form_gate_passes;
        if (!frame.passes.empty()) frame.request = frame.passes.front().role;
        frame.total_passes = state_->form_gate_pass_count;
        for (const auto& record : state_->records)
            if (record.lease && record.lease->phase == detail::Binding::Phase::Committed && record.lease->form_gate)
                frame.live.push_back(record.lease->form_gate->Snapshot());
        return {{}, std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}
Status StageSetRuntime::SetBreakableMotions(const std::array<stage_breakable::Motion, 3>& motions,
                                            const std::array<bool, 3>& attacking) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->config.enable_breakable || !state_->generator_started) return {Error::InvalidConfig};
    for (const auto& motion : motions) if (!stage_spring::Valid(motion)) return {Error::InvalidRangeInputs};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->pending_breakable_input = detail::State::BreakableInput{motions, attacking};
    state_->Revise();
    return {};
}
Status StageSetRuntime::SetEnemyMotions(const std::array<stage_enemy::Motion, 3>& motions,
                                        const std::array<bool, 3>& attacking) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->config.enable_enemy || !state_->generator_started) return {Error::InvalidConfig};
    for (const auto& motion : motions) if (!stage_spring::Valid(motion)) return {Error::InvalidRangeInputs};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->pending_enemy_input = detail::State::BreakableInput{motions, attacking};
    state_->Revise();
    return {};
}
Query<EnemyFrame> StageSetRuntime::ObserveEnemies() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    try {
        EnemyFrame frame;
        frame.defeats = state_->enemy_defeats;
        frame.touched = state_->enemy_touched;
        frame.touched_centre = state_->enemy_touch_centre;
        frame.total_defeats = state_->enemy_defeat_count;
        frame.score = state_->enemy_score;
        frame.touch_frames = state_->enemy_touch_frames;
        for (const auto& record : state_->records)
            if (record.lease && record.lease->phase == detail::Binding::Phase::Committed && record.lease->enemy)
                frame.live.push_back(record.lease->enemy->Snapshot());
        return {{}, std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}
Query<BreakableFrame> StageSetRuntime::ObserveBreakables() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    try {
        BreakableFrame frame;
        frame.breaks = state_->breakable_breaks;
        frame.total_breaks = state_->breakable_break_count;
        frame.total_ended = state_->breakable_end_count;
        frame.score = state_->breakable_score;
        for (const auto& record : state_->records)
            if (record.lease && record.lease->phase == detail::Binding::Phase::Committed && record.lease->breakable)
                frame.live.push_back(record.lease->breakable->Snapshot());
        return {{}, std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}
Status StageSetRuntime::SetRuinCentres(const std::array<stage_ruin::Point, 3>& centres) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->config.enable_ruins || !state_->generator_started) return {Error::InvalidConfig};
    for (const auto& point : centres)
        for (float v : point) if (!std::isfinite(v) || std::fabs(v) > 1e10f) return {Error::InvalidRangeInputs};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->pending_ruin_centres = centres;
    state_->Revise();
    return {};
}
Query<RuinFrame> StageSetRuntime::ObserveRuins() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    try {
        RuinFrame frame;
        frame.signalled = state_->ruin_signalled;
        frame.signals = state_->ruin_signals;
        frame.settled = state_->ruin_settles;
        for (const auto& record : state_->records) {
            if (!record.lease || record.lease->phase != detail::Binding::Phase::Committed) continue;
            if (record.lease->ruin) frame.live.push_back(record.lease->ruin->Snapshot());
            if (record.lease->ruin_trigger) frame.triggers.push_back(record.lease->ruin_trigger->Snapshot());
        }
        return {{}, std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}
Status StageSetRuntime::SetDashPanelFeet(const std::array<stage_dash_panel::Point, 3>& feet) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->config.enable_dash_panel || !state_->generator_started) return {Error::InvalidConfig};
    for (const auto& point : feet)
        for (float v : point) if (!std::isfinite(v) || std::fabs(v) > 1e10f) return {Error::InvalidRangeInputs};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->pending_dash_panel_feet = feet;
    state_->Revise();
    return {};
}
Query<DashPanelFrame> StageSetRuntime::ObserveDashPanels() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    try {
        DashPanelFrame frame;
        frame.launches = state_->dash_panel_launches;
        frame.total_launches = state_->dash_panel_launch_count;
        for (const auto& record : state_->records)
            if (record.lease && record.lease->phase == detail::Binding::Phase::Committed && record.lease->dash_panel)
                frame.live.push_back(record.lease->dash_panel->Snapshot());
        return {{}, std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}
Status StageSetRuntime::SetDashRingFeet(const std::array<stage_dash_ring::Point, 3>& feet) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->config.enable_dash_ring || !state_->generator_started) return {Error::InvalidConfig};
    for (const auto& point : feet)
        for (float v : point) if (!std::isfinite(v) || std::fabs(v) > 1e10f) return {Error::InvalidRangeInputs};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->pending_dash_ring_feet = feet;
    state_->Revise();
    return {};
}
Query<DashRingFrame> StageSetRuntime::ObserveDashRings() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    try {
        DashRingFrame frame;
        frame.launches = state_->dash_ring_launches;
        frame.total_launches = state_->dash_ring_launch_count;
        for (const auto& record : state_->records)
            if (record.lease && record.lease->phase == detail::Binding::Phase::Committed && record.lease->dash_ring)
                frame.live.push_back(record.lease->dash_ring->Snapshot());
        return {{}, std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}
Status StageSetRuntime::ResetRingCount() noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    state_->ring_counter.rings = 0;
    state_->Revise();
    return {};
}
Query<GroupState> StageSetRuntime::ObserveGroup(std::uint8_t id) const noexcept {
    detail::Operation operation(*state_);
    if (!operation) return {operation.GetStatus(),{}};
    return state_->Group(id);
}
Query<SpringFrame> StageSetRuntime::ObserveSprings() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    try {
        SpringFrame frame;
        frame.launches = state_->spring_launches;
        frame.total_launches = state_->spring_launch_count;
        for (const auto& record : state_->records) {
            if (record.lease && record.lease->phase == detail::Binding::Phase::Committed && record.lease->spring &&
                record.lease->spring->Active())
                frame.live.push_back(record.lease->spring->Snapshot());
        }
        return {{}, std::move(frame)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}

Query<bool> StageSetRuntime::CheckMustKill(SlotId slot) const noexcept {
    detail::Operation operation(*state_);
    if (!operation) return {operation.GetStatus(), false};
    if (slot >= kSlotCount) return {{Error::InvalidSlot}, false};
    return {{}, (state_->records[slot].conditions[0] & 4u) != 0};
}
Query<bool> StageSetRuntime::CheckRangeOut(SlotId slot) const noexcept {
    detail::Operation operation(*state_);
    if (!operation) return {operation.GetStatus(), false};
    if (slot >= kSlotCount) return {{Error::InvalidSlot}, false};
    return state_->RangeOut(state_->records[slot], false);
}
Query<bool> StageSetRuntime::CheckRangeOutWithoutIgnoreRangeFlag(SlotId slot) const noexcept {
    detail::Operation operation(*state_);
    if (!operation) return {operation.GetStatus(), false};
    if (slot >= kSlotCount) return {{Error::InvalidSlot}, false};
    return state_->RangeOut(state_->records[slot], true);
}
Query<bool> StageSetRuntime::CheckRangeOut2(Vec3 position, float range_squared) const noexcept {
    detail::Operation operation(*state_);
    if (!operation) return {operation.GetStatus(), false};
    if (!Finite(position) || !std::isfinite(range_squared))
        return {{Error::InvalidRangeInputs}, false};
    return {{}, state_->RangeOut2(position, range_squared)};
}
Query<std::int32_t> StageSetRuntime::OnEdit(SlotId slot) const noexcept {
    detail::Operation operation(*state_);
    if (!operation) return {operation.GetStatus(), 0};
    if (slot >= kSlotCount) return {{Error::InvalidSlot}, 0};
    return {{}, 0};
}
Status StageSetRuntime::EditOnChange(SlotId slot) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    return slot < kSlotCount ? Status{} : Status{Error::InvalidSlot};
}
Query<Vec3> StageSetRuntime::PlayerPositionHistory(std::uint8_t player,
                                                 std::uint8_t offset) const noexcept {
    detail::Operation operation(*state_);
    if (!operation) return {operation.GetStatus(), {}};
    if (player >= kPlayerCount) return {{Error::InvalidRangeInputs}, {}};
    return {{}, state_->History(player, offset)};
}

EndResult StageSetRuntime::SetEnd(SlotId slot) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return {operation.GetStatus(), false, {}};
    if (slot >= kSlotCount) return {{Error::InvalidSlot}, false, {}};
    auto& record = state_->records[slot];
    if (!record.lease || record.reserved ||
        record.lease->phase != detail::Binding::Phase::Committed)
        return {{Error::NoBoundObject}, false, {}};
    // Source unconditionally calls its generator at the end. Null generator
    // is outside that method's safe precondition, so reject before mutation.
    if (!state_->config.source_guards.generator_available)
        return {{Error::SourceUnavailable}, false, {}};
    if (!state_->CanRevise()) return {{Error::RevisionExhausted}, false, {}};
    record.conditions[0] &= ~1u;
    state_->dirty[record.raw[0x2a]] = true;
    record.lease->SourceDestroy();
    state_->FreeWork(record);
    state_->Revise();
    auto communication = state_->Rebuild(record.raw[0x2a]);
    const auto status = communication.status;
    return {status, true, std::move(communication)};
}
CommunicationResult StageSetRuntime::RebuildCommunication(std::uint8_t id) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return {operation.GetStatus(), state_->revision, {}};
    return state_->Rebuild(id);
}

Status StageSetRuntime::WriteOriginalWork(SlotId slot, const std::uint8_t* bytes,
                                        std::size_t size) noexcept {
    detail::Operation operation(*state_);
    if (!operation) return operation.GetStatus();
    if (slot >= kSlotCount) return {Error::InvalidSlot};
    auto& record = state_->records[slot];
    if (record.lease || record.reserved) return {Error::Occupied};
    if (size != 0 && !bytes) return {Error::InvalidConfig};
    if (size > state_->config.max_work_bytes_per_slot ||
        size > state_->config.max_total_work_bytes - (state_->work_bytes - record.work_bytes))
        return {Error::WorkLimit};
    if (!state_->CanRevise()) return {Error::RevisionExhausted};
    void* storage = nullptr;
    if (size != 0) {
        try { storage = ::operator new(size); }
        catch (...) { return {Error::AllocationFailure}; }
        std::memcpy(storage, bytes, size);
    }
    state_->FreeWork(record);
    record.work = storage;
    record.work_bytes = size;
    if (storage) { state_->work_bytes += size; ++state_->work_allocations; }
    state_->Revise();
    return {};
}
Status StageSetRuntime::ClearOriginalWork(SlotId slot) noexcept {
    return WriteOriginalWork(slot, nullptr, 0);
}
Query<std::vector<std::uint8_t>> StageSetRuntime::ReadOriginalWork(SlotId slot) const noexcept {
    detail::Operation operation(*state_);
    if (!operation) return {operation.GetStatus(), {}};
    if (slot >= kSlotCount) return {{Error::InvalidSlot}, {}};
    const auto& record = state_->records[slot];
    try {
        std::vector<std::uint8_t> bytes(record.work_bytes);
        if (record.work_bytes != 0) std::memcpy(bytes.data(), record.work, record.work_bytes);
        return {{}, std::move(bytes)};
    } catch (...) { return {{Error::AllocationFailure}, {}}; }
}

Query<RecordSnapshot> StageSetRuntime::Inspect(SlotId slot) const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    if (slot >= kSlotCount) return {{Error::InvalidSlot}, {}};
    const auto& record = state_->records[slot];
    RecordSnapshot result;
    result.slot = slot;
    result.serialized_bytes = record.raw;
    result.serialized_present = record.raw[0x28] != 0 || record.raw[0x29] != 0;
    const auto placement = state_->PlacementFor(record);
    if (placement) result.consumed_placement = placement.value;
    result.condition_words = record.conditions;
    result.unique_id = static_cast<std::uint16_t>(
        (static_cast<std::uint16_t>(record.raw[0x28]) << 8) | record.raw[0x29]);
    result.communication_id = record.raw[0x2a];
    result.range = record.raw[0x2b];
    result.misc_index = BigWord(record.raw.data() + 0x2c);
    result.stage_origin = record.stage_origin;
    if (record.stage_origin && record.stage_origin->misc_slot != 0)
        result.stage_misc_payload = state_->stage_misc[record.stage_origin->misc_slot - 1u];
    result.original_work_bytes = record.work_bytes;
    result.reserved = record.reserved;
    result.task_live = record.lease && !record.reserved &&
        record.lease->phase == detail::Binding::Phase::Committed;
    result.source_associated = record.source_association != 0;
    result.source_association_stale = result.source_associated && !result.task_live;
    result.binding_generation = record.last_generation;
    if (result.task_live) {
        result.live_factory = record.lease->factory;
        result.live_exec_calls = record.lease->exec_calls;
        result.task = record.lease->task;
        if (record.lease->sample) result.sample2 = record.lease->sample->Snapshot();
    }
    return {{}, result};
}
Query<RuntimeSnapshot> StageSetRuntime::Snapshot() const noexcept {
    detail::Operation operation(*state_, true);
    if (!operation) return {operation.GetStatus(), {}};
    RuntimeSnapshot result;
    result.revision = state_->revision;
    result.work_allocations = state_->work_allocations;
    result.stage_layouts = state_->stage_layouts;
    result.stage_files_present = state_->stage_files_present;
    result.imported_slots = state_->imported_slots;
    result.imported_misc = state_->stage_misc.size();
    result.work_bytes = state_->work_bytes;
    result.destruction_mode = state_->config.destruction_mode;
    result.source_guards = state_->config.source_guards;
    result.communication_dirty = state_->dirty;
    result.fault = state_->fault;
    for (const auto& record : state_->records) {
        if (record.reserved) ++result.reserved_slots;
        else if (record.lease) ++result.live_tasks;
    }
    return {{}, result};
}

const char* ErrorName(Error error) noexcept {
    switch (error) {
    case Error::None: return "none";
    case Error::ParseFailure: return "SET parse failure";
    case Error::InvalidConfig: return "invalid SET runtime configuration";
    case Error::InvalidSlot: return "invalid SET slot";
    case Error::StageCapacity: return "compacted SET object or settings capacity exceeded";
    case Error::InvalidMiscIndex: return "imported SET slot refers outside its file's settings table";
    case Error::InvalidObjectParameters: return "invalid or absent SET object settings or work";
    case Error::InvalidRangeInputs: return "invalid range inputs";
    case Error::NonFinitePlacement: return "non-finite selected placement";
    case Error::NotEligible: return "condition bit 1 is clear";
    case Error::Occupied: return "SET slot has a live or reserved task lease";
    case Error::Busy: return "SET operation or callback active";
    case Error::WrongThread: return "SET context accessed from another thread";
    case Error::SourceUnavailable: return "source generator or SET buffer unavailable";
    case Error::NoBoundObject: return "SET slot has no committed task lease";
    case Error::AllocationFailure: return "native allocation failure";
    case Error::WorkLimit: return "original-work byte budget exceeded";
    case Error::TaskFailure: return "native task creation failed";
    case Error::CommunicationFailure: return "communication snapshot rebuild failed";
    case Error::RevisionExhausted: return "SET revision or binding identity exhausted";
    case Error::InvalidBinding: return "SET ownership lease invariant failed";
    case Error::Faulted: return "SET context faulted";
    }
    return "unknown SET runtime error";
}

} // namespace port::set_runtime
