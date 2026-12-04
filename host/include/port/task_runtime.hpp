#pragma once

#include "port/task_services.hpp"

#include <cstddef>
#include <cstdint>
#include <new>
#include <optional>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

namespace port::tasks {

// PrePhysics is a host scheduling extension. It is not one of the five
// original task callback passes below.
enum class Pass { Exec, Disp, TDisp, PDisp, ImmAftSetRaster, PrePhysics };
enum class RootId : std::uint8_t {
    SU, L00, L01, L02, L03, L04, L05, L06, L07, Particle, TimeStop, Count
};
enum class Error {
    None, NotInitialized, Busy, InvalidHandle, ProtectedNode, NodeLimit,
    DepthLimit, WorkLimit, AllocationFailure, ConstructionFailure,
    CallbackException, ClockFailure, Faulted, InvalidConfig
};
struct Status {
    Error error = Error::None;
    explicit operator bool() const noexcept { return error == Error::None; }
};
struct TaskHandle {
    std::uint64_t runtime = 0;
    std::uint64_t epoch = 0;
    std::uint32_t slot = 0;
    std::uint32_t generation = 0;
    explicit operator bool() const noexcept { return runtime != 0; }
    friend bool operator==(TaskHandle a, TaskHandle b) noexcept {
        return a.runtime == b.runtime && a.epoch == b.epoch && a.slot == b.slot &&
               a.generation == b.generation;
    }
    friend bool operator!=(TaskHandle a, TaskHandle b) noexcept { return !(a == b); }
};
struct SpawnResult {
    Status status;
    TaskHandle handle;
    explicit operator bool() const noexcept { return static_cast<bool>(status); }
};
template <class T> struct QueryResult {
    Status status;
    T value{};
    explicit operator bool() const noexcept { return static_cast<bool>(status); }
};
struct RunResult {
    Status status;
    std::uint64_t work = 0;
    std::uint64_t callbacks = 0;
    std::uint32_t max_depth = 0;
    bool timing_available = false;
    std::uint64_t elapsed_microseconds = 0;
    explicit operator bool() const noexcept { return static_cast<bool>(status); }
};
struct RuntimeConfig {
    static constexpr std::uint32_t max_supported_depth = 256;
    // Counts include the native main sentinel and eleven roots. No claim of
    // equivalence to the original 0x70000-byte arena or profiling fields.
    std::size_t max_nodes = 4096;
    // Native recursive destruction is supported only through this hard cap.
    std::uint32_t max_depth = 128;
    std::uint64_t max_work = 100000;
    std::shared_ptr<Services> services;
};
struct NodeSnapshot {
    TaskHandle handle, parent, first_child, previous, next;
    std::string name;
    std::uint16_t signals = 0;
    std::size_t native_bytes = 0;
    bool protected_node = false;
    bool destroying = false;
};
struct RuntimeSnapshot {
    bool initialized = false;
    bool faulted = false;
    Error fault = Error::None;
    std::uint64_t epoch = 0;
    std::size_t object_count = 0;
    std::size_t allocated_native_bytes = 0;
    std::uint32_t task_nest = 0;
    std::uint32_t exec_mask = 0, exec_old_mask = 0;
    std::uint32_t disp_mask = 0, disp_old_mask = 0;
    std::uint32_t imm_trigger = 0, imm_old_trigger = 0;
    std::vector<NodeSnapshot> nodes;
};

class TaskRuntime;

// Native C++ object; no target vtable storage or binary layout overlay.
// A derived constructor receives only its own arguments. Runtime()/Handle()
// become usable after complete construction and publication. Do not delete
// task pointers directly; the owning runtime destroys registered objects.
class TaskObject {
public:
    explicit TaskObject(std::string name = "TObject");
    virtual ~TaskObject() noexcept;
    TaskObject(const TaskObject&) = delete;
    TaskObject& operator=(const TaskObject&) = delete;
    TaskRuntime& Runtime() const;
    TaskHandle Handle() const noexcept { return handle_; }
    std::uint16_t Signals() const noexcept { return signals_; }
    const std::string& Name() const noexcept { return name_; }

protected:
    virtual void Exec() {}
    virtual void PrePhysics() {}
    virtual void Disp() {}
    virtual void TDisp() {}
    virtual void PDisp() {}
    virtual void ImmAftSetRaster() {}
    virtual void Debug() {}
    virtual void ErrorMessage(const char*) {}
    virtual void Render() {}

private:
    friend class TaskRuntime;
    TaskRuntime* runtime_ = nullptr;
    TaskHandle handle_;
    TaskObject *previous_ = nullptr, *next_ = nullptr;
    TaskObject *parent_ = nullptr, *child_ = nullptr;
    std::string name_;
    std::uint16_t signals_ = 0;
    std::size_t native_bytes_ = 0;
    void* allocation_ = nullptr;
    void (*destroy_)(TaskObject*) noexcept = nullptr;
    bool protected_ = false;
    bool destroying_ = false;
};

class TaskRuntime final {
public:
    explicit TaskRuntime(RuntimeConfig config = {});
    ~TaskRuntime() noexcept;
    TaskRuntime(const TaskRuntime&) = delete;
    TaskRuntime& operator=(const TaskRuntime&) = delete;
    TaskRuntime(TaskRuntime&&) = delete;
    TaskRuntime& operator=(TaskRuntime&&) = delete;

    Status Initialize() noexcept;
    Status Shutdown() noexcept;
    TaskHandle Main() const noexcept;
    TaskHandle Root(RootId root) const noexcept;

    template <class T, class... Args>
    SpawnResult Spawn(TaskHandle parent, Args&&... args) noexcept {
        static_assert(std::is_base_of_v<TaskObject, T>, "T must derive from TaskObject");
        static_assert(std::is_nothrow_destructible_v<T>, "Task destructors must not throw");
        auto status = BeginConstruction(parent, sizeof(T), alignof(T));
        if (!status) return {status, {}};
        void* storage = services_->Allocate(sizeof(T), 16);
        if (!storage) {
            EndConstruction();
            return {{Error::AllocationFailure}, {}};
        }
        T* object = nullptr;
        try {
            object = ::new (storage) T(std::forward<Args>(args)...);
        } catch (...) {
            services_->Free(storage);
            EndConstruction();
            return {{Error::ConstructionFailure}, {}};
        }
        const auto result = Publish(object, storage, parent, sizeof(T),
            [](TaskObject* node) noexcept { static_cast<T*>(node)->~T(); }, false);
        if (!result) {
            object->~T();
            services_->Free(storage);
        }
        EndConstruction();
        return result;
    }

    RunResult Run(Pass pass) noexcept;
    RunResult RunChildren(TaskHandle parent, Pass pass) noexcept;
    // Literal Task.cpp KillChild: repeatedly marks first-child branches,
    // not every sibling. All loop/recursive visits consume the shared budget.
    RunResult LegacyKillChild(TaskHandle parent) noexcept;
    Status RequestKill(TaskHandle object) noexcept;
    // Literal source signal bits, including 0x20, are distinct from the native
    // destroying guard. Root/main kill requests are always rejected.
    Status SetSignals(TaskHandle object, std::uint16_t set_mask,
                      std::uint16_t clear_mask = 0) noexcept;
    Status DestroySubtree(TaskHandle object) noexcept;
    Status ResetSelectedRoots() noexcept;
    Status TogglePauseSelectedRoots() noexcept;
    Status ContinueSelectedRoots() noexcept;
    Status SetExecMask(std::uint32_t mask) noexcept;
    Status SetDispMask(std::uint32_t mask) noexcept;
    Status SetImmTrigger(std::uint32_t trigger) noexcept;

    QueryResult<bool> SourceAlive(TaskHandle object) const noexcept;
    QueryResult<std::size_t> ChildCount(TaskHandle object) const noexcept;
    std::optional<NodeSnapshot> Inspect(TaskHandle object) const;
    RuntimeSnapshot Snapshot() const;
    Error Fault() const noexcept { return fault_; }

private:
    friend class TaskObject;
    struct Slot { TaskObject* object = nullptr; std::uint32_t generation = 1; };
    RuntimeConfig config_;
    std::shared_ptr<Services> services_;
    std::uint64_t identity_ = 0, epoch_ = 0;
    std::vector<Slot> slots_;
    TaskObject* main_ = nullptr;
    TaskObject* roots_[static_cast<std::size_t>(RootId::Count)]{};
    std::size_t object_count_ = 0, native_bytes_ = 0;
    std::uint32_t task_nest_ = 0, max_depth_seen_ = 0;
    std::uint32_t construction_depth_ = 0, destruction_depth_ = 0;
    std::uint32_t legacy_depth_ = 0;
    bool initialized_ = false, initializing_ = false, dispatch_active_ = false;
    Error fault_ = Error::None;
    std::uint64_t work_ = 0, callbacks_ = 0;
    std::uint32_t exec_mask_ = 0, exec_old_ = 0;
    std::uint32_t disp_mask_ = 0, disp_old_ = 0;
    std::uint32_t imm_trigger_ = 0, imm_old_ = 0;

    Status MutateStatus(bool allow_dispatch = true) const noexcept;
    Status BeginConstruction(TaskHandle parent, std::size_t bytes,
                             std::size_t alignment) noexcept;
    void EndConstruction() noexcept;
    SpawnResult Publish(TaskObject*, void* allocation, TaskHandle parent, std::size_t bytes,
                        void (*destroy)(TaskObject*) noexcept, bool protect) noexcept;
    SpawnResult MakeBase(TaskObject* parent, const char* name) noexcept;
    TaskObject* Find(TaskHandle handle) const noexcept;
    NodeSnapshot Describe(const TaskObject* object) const;
    void OnBaseDestruction(TaskObject*) noexcept;
    bool ReserveDestruction(TaskObject*) noexcept;
    void Destroy(TaskObject*) noexcept;
    void DestroyChildren(TaskObject*) noexcept;
    void ClearOwned() noexcept;
    bool Visit() noexcept;
    bool EnterDepth() noexcept;
    void LeaveDepth() noexcept;
    void Fail(Error error) noexcept;
    bool Invoke(TaskObject*, Pass) noexcept;
    RunResult Execute(TaskObject*, Pass, bool apply_masks) noexcept;
    void Traverse(TaskObject*, Pass) noexcept;
    void KillChildLiteral(TaskObject*) noexcept;
    void ApplyMasks(Pass) noexcept;
    RunResult FinishOperation(Status status, ClockSample begin) noexcept;
};

const char* ErrorName(Error error) noexcept;
const char* PassName(Pass pass) noexcept;
const char* RootName(RootId root) noexcept;

} // namespace port::tasks
