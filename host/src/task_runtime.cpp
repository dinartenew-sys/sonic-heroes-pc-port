#include "port/task_runtime.hpp"

#include <algorithm>
#include <atomic>
#include <limits>
#include <stdexcept>

// Semantic adaptation of contributor-written Task.cpp, Jovinull/sonicheroes,
// MIT, copyright (c) 2026 Jovinull, pinned at
// 2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208. See TASK_RUNTIME_ADAPTATION.md.
// This file uses native C++ objects and host services, not GameCube ABI data.

namespace port::tasks {
namespace {
std::atomic<std::uint64_t> next_identity{1};
constexpr std::size_t root_count = static_cast<std::size_t>(RootId::Count);
constexpr const char* root_names[root_count] = {
    "TL_SU", "TL_00", "TL_01", "TL_02", "TL_03", "TL_04", "TL_05",
    "TL_06", "TL_07", "TL_PARTICLE", "TL_TIMESTOP"
};
template <class F> class ScopeExit {
public:
    explicit ScopeExit(F action) : action_(std::move(action)) {}
    ~ScopeExit() noexcept { action_(); }
    ScopeExit(const ScopeExit&) = delete;
    ScopeExit& operator=(const ScopeExit&) = delete;
private:
    F action_;
};
template <class F> ScopeExit<F> AtExit(F action) { return ScopeExit<F>(std::move(action)); }
bool ValidPass(Pass pass) noexcept {
    switch (pass) {
    case Pass::Exec: case Pass::Disp: case Pass::TDisp:
    case Pass::PDisp: case Pass::ImmAftSetRaster: case Pass::PrePhysics: return true;
    }
    return false;
}
}

TaskObject::TaskObject(std::string name) : name_(std::move(name)) {}
TaskObject::~TaskObject() noexcept {
    if (runtime_) runtime_->OnBaseDestruction(this);
}
TaskRuntime& TaskObject::Runtime() const {
    if (!runtime_) throw std::logic_error("Task is not published in a runtime");
    return *runtime_;
}

TaskRuntime::TaskRuntime(RuntimeConfig config)
    : config_(std::move(config)),
      services_(config_.services ? config_.services : MakeHostServices()),
      identity_(next_identity.fetch_add(1, std::memory_order_relaxed)) {}

TaskRuntime::~TaskRuntime() noexcept { (void)Shutdown(); }

Status TaskRuntime::Initialize() noexcept {
    if (dispatch_active_ || construction_depth_ || destruction_depth_ || initializing_)
        return {Error::Busy};
    if (initialized_) return {fault_ == Error::None ? Error::None : Error::Faulted};
    if (!services_ || identity_ == 0 || config_.max_nodes < root_count + 1 ||
        config_.max_nodes > (std::numeric_limits<std::uint32_t>::max)() ||
        config_.max_depth < 2 || config_.max_depth > RuntimeConfig::max_supported_depth ||
        config_.max_work == 0 ||
        epoch_ == (std::numeric_limits<std::uint64_t>::max)()) return {Error::InvalidConfig};
    ++epoch_;
    initializing_ = true;
    fault_ = Error::None;
    exec_mask_ = exec_old_ = disp_mask_ = disp_old_ = imm_trigger_ = imm_old_ = 0;
    work_ = callbacks_ = 0;
    task_nest_ = legacy_depth_ = max_depth_seen_ = 0;
    auto finish = AtExit([this] { initializing_ = false; });
    auto main_result = MakeBase(nullptr, "TMainTask");
    if (!main_result) return main_result.status;
    main_ = Find(main_result.handle);
    for (std::size_t index = 0; index < root_count; ++index) {
        auto result = MakeBase(main_, root_names[index]);
        if (!result) {
            ClearOwned();
            return result.status;
        }
        roots_[index] = Find(result.handle);
    }
    initialized_ = true;
    return {};
}

Status TaskRuntime::Shutdown() noexcept {
    if (dispatch_active_ || construction_depth_ || destruction_depth_ || initializing_)
        return {Error::Busy};
    if (!initialized_) return {};
    ClearOwned();
    initialized_ = false;
    fault_ = Error::None;
    task_nest_ = legacy_depth_ = 0;
    return {};
}

TaskHandle TaskRuntime::Main() const noexcept { return main_ ? main_->handle_ : TaskHandle{}; }
TaskHandle TaskRuntime::Root(RootId root) const noexcept {
    const auto index = static_cast<std::size_t>(root);
    return index < root_count && roots_[index] ? roots_[index]->handle_ : TaskHandle{};
}

Status TaskRuntime::MutateStatus(bool allow_dispatch) const noexcept {
    if (!initialized_ && !initializing_) return {Error::NotInitialized};
    if (construction_depth_ || destruction_depth_ || initializing_)
        return {Error::Busy};
    if (!allow_dispatch && dispatch_active_) return {Error::Busy};
    if (fault_ != Error::None) return {Error::Faulted};
    return {};
}

Status TaskRuntime::BeginConstruction(TaskHandle parent, std::size_t bytes,
                                      std::size_t alignment) noexcept {
    const auto status = MutateStatus();
    if (!status) return status;
    auto* owner = Find(parent);
    if (!owner || owner->destroying_) return {Error::InvalidHandle};
    if (owner == main_) return {Error::ProtectedNode};
    if (alignment > 16 || bytes == 0 ||
        bytes > (std::numeric_limits<std::size_t>::max)() - native_bytes_)
        return {Error::InvalidConfig};
    if (object_count_ >= config_.max_nodes) return {Error::NodeLimit};
    // Bound structural depth as well as dispatch recursion so controlled
    // teardown never needs an unbounded C++ destructor stack.
    std::uint32_t depth = 1;
    for (auto* cursor = owner; cursor; cursor = cursor->parent_) {
        if (depth >= config_.max_depth) return {Error::DepthLimit};
        ++depth;
    }
    ++construction_depth_;
    return {};
}
void TaskRuntime::EndConstruction() noexcept { --construction_depth_; }

SpawnResult TaskRuntime::Publish(TaskObject* object, void* allocation,
                                 TaskHandle parent, std::size_t bytes,
                                 void (*destroy)(TaskObject*) noexcept,
                                 bool protect) noexcept {
    auto* owner = parent ? Find(parent) : nullptr;
    if (parent && (!owner || owner->destroying_)) return {{Error::InvalidHandle}, {}};
    std::size_t slot_index = 0;
    for (; slot_index < slots_.size(); ++slot_index) {
        if (!slots_[slot_index].object && slots_[slot_index].generation != 0) break;
    }
    if (slot_index == slots_.size()) {
        if (slot_index >= (std::numeric_limits<std::uint32_t>::max)())
            return {{Error::NodeLimit}, {}};
        try { slots_.push_back({}); }
        catch (...) { return {{Error::AllocationFailure}, {}}; }
    }
    const TaskHandle handle{identity_, epoch_, static_cast<std::uint32_t>(slot_index),
                            slots_[slot_index].generation};
    object->runtime_ = this;
    object->handle_ = handle;
    object->allocation_ = allocation;
    object->native_bytes_ = bytes;
    object->destroy_ = destroy;
    object->protected_ = protect;
    object->parent_ = owner;
    object->child_ = nullptr;
    object->next_ = nullptr;
    if (!owner) object->previous_ = object;
    else if (owner->child_) {
        auto* first = owner->child_;
        object->previous_ = first->previous_;
        first->previous_->next_ = object;
        first->previous_ = object;
    } else {
        object->previous_ = object;
        owner->child_ = object;
    }
    slots_[slot_index].object = object;
    ++object_count_;
    native_bytes_ += bytes;
    return {{}, handle};
}

SpawnResult TaskRuntime::MakeBase(TaskObject* parent, const char* name) noexcept {
    if (object_count_ >= config_.max_nodes) return {{Error::NodeLimit}, {}};
    ++construction_depth_;
    auto finish = AtExit([this] { --construction_depth_; });
    auto* storage = services_->Allocate(sizeof(TaskObject), 16);
    if (!storage) return {{Error::AllocationFailure}, {}};
    TaskObject* object = nullptr;
    try { object = ::new (storage) TaskObject(name); }
    catch (...) { services_->Free(storage); return {{Error::ConstructionFailure}, {}}; }
    auto result = Publish(object, storage, parent ? parent->handle_ : TaskHandle{},
                          sizeof(TaskObject),
                          [](TaskObject* value) noexcept { value->~TaskObject(); }, true);
    if (!result) { object->~TaskObject(); services_->Free(storage); }
    return result;
}

TaskObject* TaskRuntime::Find(TaskHandle handle) const noexcept {
    if ((!initialized_ && !initializing_) || handle.runtime != identity_ ||
        handle.epoch != epoch_ || handle.slot >= slots_.size()) return nullptr;
    const auto& slot = slots_[handle.slot];
    return slot.generation == handle.generation ? slot.object : nullptr;
}

void TaskRuntime::OnBaseDestruction(TaskObject* object) noexcept {
    // The source's infinite loop on literal bit 0x20 is replaced by the
    // separate native destroying guard. Literal signal 0x20 remains testable.
    object->signals_ |= 0x20;
    DestroyChildren(object);
    if (object->parent_) {
        if (object->previous_ == object) object->parent_->child_ = nullptr;
        else if (object->parent_->child_ == object) {
            object->parent_->child_ = object->next_;
            object->previous_->next_ = nullptr;
            if (object->next_) object->next_->previous_ = object->previous_;
        } else {
            object->previous_->next_ = object->next_;
            if (object->next_) object->next_->previous_ = object->previous_;
            else object->parent_->child_->previous_ = object->previous_;
        }
    }
    auto& slot = slots_[object->handle_.slot];
    slot.object = nullptr;
    if (slot.generation == (std::numeric_limits<std::uint32_t>::max)()) slot.generation = 0;
    else ++slot.generation;
    --object_count_;
    native_bytes_ -= object->native_bytes_;
    object->runtime_ = nullptr;
}

bool TaskRuntime::ReserveDestruction(TaskObject* first) noexcept {
    // Count and reserve all base-destructor node visits before invoking any
    // derived destructor. Exhaustion leaves this subtree wholly owned/alive.
    std::uint64_t count = 0;
    auto* cursor = first;
    for (;;) {
        if (!Visit()) return false;
        ++count;
        if (cursor->child_) cursor = cursor->child_;
        else {
            while (cursor != first && !cursor->next_) cursor = cursor->parent_;
            if (cursor == first) break;
            cursor = cursor->next_;
        }
    }
    if (count > config_.max_work - work_) { Fail(Error::WorkLimit); return false; }
    work_ += count;
    return true;
}
void TaskRuntime::Destroy(TaskObject* object) noexcept {
    if (!object || object->destroying_) return;
    if (dispatch_active_ && destruction_depth_ == 0 && !ReserveDestruction(object)) return;
    auto* allocation = object->allocation_;
    auto destroy = object->destroy_;
    object->destroying_ = true;
    ++destruction_depth_;
    auto finish = AtExit([this] { --destruction_depth_; });
    destroy(object);
    // Derived cleanup may observe its root identity, but the object lifetime
    // has ended before an overridable Free service can inspect the runtime.
    for (auto*& root : roots_) if (root == object) root = nullptr;
    if (main_ == object) main_ = nullptr;
    services_->Free(allocation);
}
void TaskRuntime::DestroyChildren(TaskObject* parent) noexcept {
    while (parent->child_) {
        Destroy(parent->child_);
        if (dispatch_active_ && destruction_depth_ == 0 && fault_ != Error::None) break;
    }
}
void TaskRuntime::ClearOwned() noexcept {
    for (auto*& root : roots_) {
        Destroy(root);
        root = nullptr;
    }
    Destroy(main_);
    main_ = nullptr;
    slots_.clear();
}

void TaskRuntime::Fail(Error error) noexcept { if (fault_ == Error::None) fault_ = error; }
bool TaskRuntime::Visit() noexcept {
    if (fault_ != Error::None) return false;
    if (work_ >= config_.max_work) { Fail(Error::WorkLimit); return false; }
    ++work_;
    return true;
}
bool TaskRuntime::EnterDepth() noexcept {
    if (task_nest_ + legacy_depth_ >= config_.max_depth) {
        Fail(Error::DepthLimit); return false;
    }
    ++task_nest_;
    max_depth_seen_ = (std::max)(max_depth_seen_, task_nest_ + legacy_depth_);
    return true;
}
void TaskRuntime::LeaveDepth() noexcept { --task_nest_; }
bool TaskRuntime::Invoke(TaskObject* object, Pass pass) noexcept {
    ++callbacks_;
    try {
        switch (pass) {
        case Pass::Exec: object->Exec(); break;
        case Pass::PrePhysics: object->PrePhysics(); break;
        case Pass::Disp: object->Disp(); break;
        case Pass::TDisp: object->TDisp(); break;
        case Pass::PDisp: object->PDisp(); break;
        case Pass::ImmAftSetRaster: object->ImmAftSetRaster(); break;
        }
    } catch (...) { Fail(Error::CallbackException); }
    return fault_ == Error::None;
}

void TaskRuntime::Traverse(TaskObject* parent, Pass pass) noexcept {
    if (!Visit() || !EnterDepth()) return;
    auto leave = AtExit([this] { LeaveDepth(); });
    auto* cursor = parent->child_;
    if (pass == Pass::PrePhysics) {
        while (parent->child_ && cursor && fault_ == Error::None) {
            if (!Visit()) return;
            auto* object = cursor;
            cursor = cursor->next_;
            // This host-only scheduling pass never consumes source task
            // lifetime signals. Exec remains their sole owner.
            if ((object->signals_ & 0xF) != 0) continue;
            if (!Invoke(object, pass)) return;
            if ((object->signals_ & 0xF) == 0) Traverse(object, pass);
        }
        return;
    }
    if (pass == Pass::Exec) {
        while (parent->child_ && cursor && fault_ == Error::None) {
            if (!Visit()) return;
            auto* object = cursor;
            cursor = cursor->next_;
            if ((object->signals_ & 0xF) != 0) {
                if ((object->signals_ & 1) != 0) {
                    object->signals_ &= static_cast<std::uint16_t>(~1U);
                    if ((object->signals_ & 0x20) == 0) {
                        Destroy(object);
                        continue;
                    }
                }
                if ((object->signals_ & 2) != 0) {
                    DestroyChildren(object);
                    if (fault_ != Error::None || !Invoke(object, pass)) return;
                    object->signals_ &= static_cast<std::uint16_t>(~2U);
                }
                if ((object->signals_ & 4) != 0) continue;
                if ((object->signals_ & 8) != 0) continue;
            } else {
                if (!Invoke(object, pass)) return;
                Traverse(object, pass);
            }
        }
        return;
    }
    while (cursor && fault_ == Error::None) {
        if (!Visit()) return;
        const bool skip = (pass == Pass::Disp || pass == Pass::TDisp) &&
                          (cursor->signals_ & 0x10) != 0;
        if (!skip) {
            if (!Invoke(cursor, pass)) return;
            Traverse(cursor, pass);
        }
        // These four passes intentionally read next after the callback and
        // recursive traversal, unlike Exec's prefetched cursor.
        cursor = cursor->next_;
    }
}

void TaskRuntime::ApplyMasks(Pass pass) noexcept {
    std::uint32_t *previous = nullptr, trigger = 0, mask = 0;
    std::uint16_t signal = 0x10;
    if (pass == Pass::Exec || pass == Pass::PrePhysics) {
        trigger = mask = exec_mask_; previous = &exec_old_; signal = 8;
    } else if (pass == Pass::ImmAftSetRaster) {
        trigger = imm_trigger_; mask = disp_mask_; previous = &imm_old_;
    } else { trigger = mask = disp_mask_; previous = &disp_old_; }
    if (trigger == *previous) return;
    std::uint32_t bit = 1;
    for (auto* cursor = main_->child_; cursor; cursor = cursor->next_, bit <<= 1) {
        if (!Visit()) return;
        if ((mask & bit) != 0) cursor->signals_ |= signal;
        else cursor->signals_ &= static_cast<std::uint16_t>(~signal);
    }
    *previous = trigger;
}

RunResult TaskRuntime::FinishOperation(Status status, ClockSample begin) noexcept {
    RunResult result;
    const auto end = services_->Sample();
    if (status && fault_ != Error::None) status = {fault_};
    result.status = status;
    result.work = work_;
    result.callbacks = callbacks_;
    result.max_depth = max_depth_seen_;
    result.timing_available = ElapsedMicroseconds(begin, end, result.elapsed_microseconds);
    if (!result.timing_available && result.status) {
        Fail(Error::ClockFailure);
        result.status = {Error::ClockFailure};
    }
    return result;
}
RunResult TaskRuntime::Execute(TaskObject* parent, Pass pass, bool apply_masks) noexcept {
    dispatch_active_ = true;
    auto finish = AtExit([this] { dispatch_active_ = false; });
    work_ = callbacks_ = 0;
    max_depth_seen_ = 0;
    const auto begin = services_->Sample();
    if (!begin.ok || begin.frequency == 0) Fail(Error::ClockFailure);
    if (fault_ == Error::None && apply_masks) ApplyMasks(pass);
    if (fault_ == Error::None) Traverse(parent, pass);
    return FinishOperation({fault_}, begin);
}
RunResult TaskRuntime::Run(Pass pass) noexcept {
    auto status = MutateStatus(false);
    if (!status) return {status};
    if (!ValidPass(pass)) return {{Error::InvalidConfig}};
    return Execute(main_, pass, true);
}
RunResult TaskRuntime::RunChildren(TaskHandle parent, Pass pass) noexcept {
    auto status = MutateStatus(false);
    if (!status) return {status};
    auto* object = Find(parent);
    if (!object || object->destroying_) return {{Error::InvalidHandle}};
    if (!ValidPass(pass)) return {{Error::InvalidConfig}};
    return Execute(object, pass, false);
}

void TaskRuntime::KillChildLiteral(TaskObject* parent) noexcept {
    if (!Visit()) return;
    if (task_nest_ + legacy_depth_ >= config_.max_depth) { Fail(Error::DepthLimit); return; }
    ++legacy_depth_;
    max_depth_seen_ = (std::max)(max_depth_seen_, task_nest_ + legacy_depth_);
    auto finish = AtExit([this] { --legacy_depth_; });
    auto* object = parent->child_;
    while (object && fault_ == Error::None) {
        if (!Visit()) return;
        parent->child_->signals_ |= 1;
        KillChildLiteral(parent->child_);
        object = object->next_;
    }
}
RunResult TaskRuntime::LegacyKillChild(TaskHandle parent) noexcept {
    const auto status = MutateStatus();
    if (!status) return {status};
    auto* object = Find(parent);
    if (!object || object->destroying_) return {{Error::InvalidHandle}};
    if (object == main_) return {{Error::ProtectedNode}};
    if (dispatch_active_) {
        const auto before = work_;
        const auto old_callbacks = callbacks_;
        KillChildLiteral(object);
        RunResult result;
        result.status = {fault_}; result.work = work_ - before;
        result.callbacks = callbacks_ - old_callbacks;
        result.max_depth = max_depth_seen_;
        return result;
    }
    dispatch_active_ = true;
    auto finish = AtExit([this] { dispatch_active_ = false; });
    work_ = callbacks_ = 0; max_depth_seen_ = 0;
    const auto begin = services_->Sample();
    if (!begin.ok || begin.frequency == 0) Fail(Error::ClockFailure);
    if (fault_ == Error::None) KillChildLiteral(object);
    return FinishOperation({fault_}, begin);
}

Status TaskRuntime::RequestKill(TaskHandle handle) noexcept {
    // Derived destructors may mark other owned, not-yet-destroying tasks even
    // during faulted controlled teardown. No other topology mutation is admitted.
    if (!initialized_ && !initializing_) return {Error::NotInitialized};
    if (construction_depth_ || initializing_) return {Error::Busy};
    if (!destruction_depth_ && fault_ != Error::None) return {Error::Faulted};
    auto* object = Find(handle);
    if (!object || object->destroying_) return {Error::InvalidHandle};
    if (object->protected_) return {Error::ProtectedNode};
    object->signals_ |= 1;
    return {};
}
Status TaskRuntime::SetSignals(TaskHandle handle, std::uint16_t set_mask,
                               std::uint16_t clear_mask) noexcept {
    const auto status = MutateStatus();
    if (!status) return status;
    auto* object = Find(handle);
    if (!object || object->destroying_) return {Error::InvalidHandle};
    if (object->protected_ && (set_mask & 1) != 0) return {Error::ProtectedNode};
    object->signals_ = static_cast<std::uint16_t>((object->signals_ & ~clear_mask) | set_mask);
    return {};
}
Status TaskRuntime::DestroySubtree(TaskHandle handle) noexcept {
    const auto status = MutateStatus(false);
    if (!status) return status;
    auto* object = Find(handle);
    if (!object || object->destroying_) return {Error::InvalidHandle};
    if (object->protected_) return {Error::ProtectedNode};
    Destroy(object);
    return {};
}
Status TaskRuntime::ResetSelectedRoots() noexcept {
    const auto status = MutateStatus(false);
    if (!status) return status;
    for (std::size_t index = static_cast<std::size_t>(RootId::Particle);
         index >= static_cast<std::size_t>(RootId::L00); --index)
        DestroyChildren(roots_[index]);
    return {};
}
Status TaskRuntime::TogglePauseSelectedRoots() noexcept {
    const auto status = MutateStatus();
    if (!status) return status;
    for (std::size_t index = static_cast<std::size_t>(RootId::L02);
         index <= static_cast<std::size_t>(RootId::Particle); ++index)
        roots_[index]->signals_ ^= 8;
    return {};
}
Status TaskRuntime::ContinueSelectedRoots() noexcept {
    const auto status = MutateStatus();
    if (!status) return status;
    for (std::size_t index = static_cast<std::size_t>(RootId::L02);
         index <= static_cast<std::size_t>(RootId::Particle); ++index)
        roots_[index]->signals_ &= static_cast<std::uint16_t>(~8U);
    return {};
}
Status TaskRuntime::SetExecMask(std::uint32_t mask) noexcept {
    const auto status = MutateStatus(); if (status) exec_mask_ = mask; return status;
}
Status TaskRuntime::SetDispMask(std::uint32_t mask) noexcept {
    const auto status = MutateStatus(); if (status) disp_mask_ = mask; return status;
}
Status TaskRuntime::SetImmTrigger(std::uint32_t trigger) noexcept {
    const auto status = MutateStatus(); if (status) imm_trigger_ = trigger; return status;
}

QueryResult<bool> TaskRuntime::SourceAlive(TaskHandle handle) const noexcept {
    auto* object = Find(handle);
    if (!object) return {{Error::InvalidHandle}, false};
    std::uint64_t visits = 0;
    while (object) {
        if (visits++ >= config_.max_work) return {{Error::WorkLimit}, false};
        if ((object->signals_ & 1) != 0) return {{}, false};
        object = object->parent_;
    }
    return {{}, true};
}
QueryResult<std::size_t> TaskRuntime::ChildCount(TaskHandle handle) const noexcept {
    auto* object = Find(handle);
    if (!object) return {{Error::InvalidHandle}, 0};
    std::size_t count = 0;
    for (auto* cursor = object->child_; cursor; cursor = cursor->next_) {
        if (count >= config_.max_work) return {{Error::WorkLimit}, 0};
        ++count;
    }
    return {{}, count};
}
NodeSnapshot TaskRuntime::Describe(const TaskObject* object) const {
    const auto handle = [](const TaskObject* value) { return value ? value->handle_ : TaskHandle{}; };
    return {object->handle_, handle(object->parent_), handle(object->child_),
            handle(object->previous_), handle(object->next_), object->name_,
            object->signals_, object->native_bytes_, object->protected_, object->destroying_};
}
std::optional<NodeSnapshot> TaskRuntime::Inspect(TaskHandle handle) const {
    const auto* object = Find(handle);
    return object ? std::optional<NodeSnapshot>(Describe(object)) : std::nullopt;
}
RuntimeSnapshot TaskRuntime::Snapshot() const {
    RuntimeSnapshot result;
    result.initialized = initialized_; result.faulted = fault_ != Error::None;
    result.fault = fault_; result.epoch = epoch_; result.object_count = object_count_;
    result.allocated_native_bytes = native_bytes_; result.task_nest = task_nest_;
    result.exec_mask = exec_mask_; result.exec_old_mask = exec_old_;
    result.disp_mask = disp_mask_; result.disp_old_mask = disp_old_;
    result.imm_trigger = imm_trigger_; result.imm_old_trigger = imm_old_;
    result.nodes.reserve(object_count_);
    for (const auto& slot : slots_) if (slot.object) result.nodes.push_back(Describe(slot.object));
    return result;
}

const char* ErrorName(Error error) noexcept {
    switch (error) {
    case Error::None: return "none";
    case Error::NotInitialized: return "not initialized";
    case Error::Busy: return "operation forbidden during dispatch, construction or destruction";
    case Error::InvalidHandle: return "invalid task handle";
    case Error::ProtectedNode: return "protected main sentinel or root";
    case Error::NodeLimit: return "node limit";
    case Error::DepthLimit: return "depth limit";
    case Error::WorkLimit: return "work limit";
    case Error::AllocationFailure: return "allocation failure";
    case Error::ConstructionFailure: return "construction failure";
    case Error::CallbackException: return "callback exception";
    case Error::ClockFailure: return "host clock failure";
    case Error::Faulted: return "runtime faulted; controlled shutdown required";
    case Error::InvalidConfig: return "invalid runtime configuration";
    }
    return "unknown task error";
}
const char* PassName(Pass pass) noexcept {
    switch (pass) {
    case Pass::Exec: return "Exec"; case Pass::Disp: return "Disp";
    case Pass::TDisp: return "TDisp"; case Pass::PDisp: return "PDisp";
    case Pass::ImmAftSetRaster: return "ImmAftSetRaster";
    case Pass::PrePhysics: return "PrePhysics";
    }
    return "invalid pass";
}
const char* RootName(RootId root) noexcept {
    const auto index = static_cast<std::size_t>(root);
    return index < root_count ? root_names[index] : "invalid root";
}
} // namespace port::tasks
