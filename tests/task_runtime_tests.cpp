#include "port/task_runtime.hpp"
#include "task_runtime_expected.hpp"
#include "task_runtime_test_services.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
using namespace port::tasks;
using task_tests::TestServices;
using namespace task_test_expectations;
std::size_t checks = 0, failures = 0;
void Check(bool condition, const std::string& label) {
    ++checks;
    if (!condition) { ++failures; std::cerr << "FAIL: " << label << '\n'; }
}
void Okay(Status status, const std::string& label) {
    Check(static_cast<bool>(status), label + " (" + ErrorName(status.error) + ")");
}
void Reject(Status status, Error expected, const std::string& label) {
    Check(status.error == expected, label + " (" + ErrorName(status.error) + ")");
}
struct Log {
    std::vector<std::string> events;
    std::vector<std::uint32_t> nests;
    bool failed = false;
    void Add(std::string event) noexcept {
        try { events.push_back(std::move(event)); } catch (...) { failed = true; }
    }
    std::string Text() const {
        std::string result;
        for (const auto& event : events) { if (!result.empty()) result += ' '; result += event; }
        return result;
    }
    void Clear() { events.clear(); nests.clear(); failed = false; }
};
struct Node : TaskObject {
    Node(Log& log, const char* name) : TaskObject(name), log_(log) {}
    ~Node() noexcept override { log_.Add("~" + Name()); if (on_destroy) { try { on_destroy(*this); } catch (...) { log_.failed = true; } } }
    std::function<void(Node&, Pass)> action;
    std::function<void(Node&)> on_destroy;
    bool detailed = false;
    void BaseNoops() { TaskObject::Exec(); TaskObject::PrePhysics(); TaskObject::Disp(); TaskObject::TDisp(); TaskObject::PDisp(); TaskObject::ImmAftSetRaster(); TaskObject::Debug(); TaskObject::ErrorMessage("authored test"); TaskObject::Render(); }
protected:
    void Exec() override { Emit(Pass::Exec, "E"); }
    void PrePhysics() override { Emit(Pass::PrePhysics, "H"); }
    void Disp() override { Emit(Pass::Disp, "D"); }
    void TDisp() override { Emit(Pass::TDisp, "T"); }
    void PDisp() override { Emit(Pass::PDisp, "P"); }
    void ImmAftSetRaster() override { Emit(Pass::ImmAftSetRaster, "I"); }
    void Debug() override { log_.Add("unexpected-debug"); }
    void Render() override { log_.Add("unexpected-render"); }
private:
    void Emit(Pass pass, const char* prefix) {
        log_.Add(detailed ? std::string(prefix) + ':' + Name() : Name());
        log_.nests.push_back(Runtime().Snapshot().task_nest);
        if (action) action(*this, pass);
    }
    Log& log_;
};
struct ThrowConstruction : TaskObject {
    explicit ThrowConstruction(int& attempts) { ++attempts; throw std::runtime_error("authored constructor failure"); }
};
struct ConstructionGuard : TaskObject {
    ConstructionGuard(TaskRuntime& runtime, std::array<Error, 5>& errors, bool& unpublished) {
        unpublished = !Handle();
        try { (void)Runtime(); unpublished = false; } catch (const std::exception&) {}
        errors[0] = runtime.Shutdown().error;
        errors[1] = runtime.ResetSelectedRoots().error;
        errors[2] = runtime.Run(Pass::Exec).status.error;
        errors[3] = runtime.Initialize().error;
        errors[4] = runtime.Spawn<TaskObject>(runtime.Root(RootId::L00)).status.error;
    }
};
struct Fixture {
    std::shared_ptr<TestServices> services = std::make_shared<TestServices>();
    TaskRuntime runtime;
    Log log;
    explicit Fixture(std::size_t nodes = 4096, std::uint32_t depth = 128, std::uint64_t work = 100000)
        : runtime(RuntimeConfig{nodes, depth, work, services}) {
        Okay(runtime.Initialize(), "fixture initialization");
    }
    ~Fixture() {
        (void)runtime.Shutdown();
        Check(services->Outstanding() == 0 && services->invalid_frees == 0 &&
              services->allocations == services->frees, "real task allocations freed exactly once");
        Check(!log.failed, "trace recorder remained valid");
    }
    TaskHandle Parent() const { return runtime.Root(RootId::L00); }
    TaskHandle Spawn(TaskHandle parent, const char* name, Node** address = nullptr) {
        struct CaptureNode final : Node {
            CaptureNode(Log& log, const char* text, Node** output) : Node(log, text) { if (output) *output = this; }
        };
        const auto result = runtime.Spawn<CaptureNode>(parent, log, name, address);
        Check(static_cast<bool>(result), std::string("spawn ") + name);
        return result.handle;
    }
    TaskHandle Spawn(const char* name, Node** address = nullptr) { return Spawn(Parent(), name, address); }
    void Trace(const char* expected, const std::string& label) {
        Check(log.Text() == expected, label + " [" + log.Text() + "]");
    }
    void GuardRestored(const std::string& label) {
        const auto snapshot = runtime.Snapshot();
        Check(snapshot.task_nest == 0, label + ": TaskNest restored");
    }
};
std::uint16_t Signals(TaskRuntime& runtime, TaskHandle handle) {
    const auto node = runtime.Inspect(handle);
    Check(node.has_value(), "live handle inspect succeeds");
    return node ? node->signals : 0;
}
void Count(TaskRuntime& runtime, TaskHandle handle, std::size_t expected, const char* label) {
    const auto result = runtime.ChildCount(handle);
    Check(result && result.value == expected, label);
}
void RunOkay(TaskRuntime& runtime, TaskHandle parent, Pass pass, const char* label) {
    const auto result = runtime.RunChildren(parent, pass);
    Check(static_cast<bool>(result), std::string(label) + " (" + ErrorName(result.status.error) + ")");
}
void TestRootsAndLifecycle() {
    Fixture f;
    const auto first = f.runtime.Snapshot();
    Check(first.initialized && first.object_count == 12 && first.nodes.size() == 12, "sentinel plus eleven roots counted");
    Check(first.nodes.front().name == "TMainTask", "main sentinel has source identity");
    Count(f.runtime, f.runtime.Main(), 11, "main has eleven immediate roots");
    auto cursor = f.runtime.Inspect(f.runtime.Main())->first_child;
    for (std::size_t i = 0; i < kRootNames.size(); ++i) {
        const auto root = f.runtime.Root(static_cast<RootId>(i));
        const auto info = f.runtime.Inspect(root);
        Check(info && info->name == kRootNames[i] && root == cursor && info->parent == f.runtime.Main() && info->protected_node,
              "source root identity/order " + std::to_string(i));
        if (info) cursor = info->next;
        Reject(f.runtime.RequestKill(root), Error::ProtectedNode, "root kill rejected");
        Reject(f.runtime.DestroySubtree(root), Error::ProtectedNode, "root direct deletion rejected");
        Reject(f.runtime.SetSignals(root, 1), Error::ProtectedNode, "root kill signal rejected");
    }
    Check(!cursor, "root sibling chain terminates");
    Reject(f.runtime.Spawn<TaskObject>(f.runtime.Main()).status, Error::ProtectedNode, "main cannot receive extra roots through public spawn");
    Okay(f.runtime.Initialize(), "active Initialize is idempotent");
    Check(f.runtime.Snapshot().epoch == first.epoch && f.runtime.Snapshot().object_count == 12,
          "repeated initialization does not replace live roots");
    Check(!f.runtime.Root(RootId::Count), "out-of-range root identity rejected");
    for (std::size_t i = 0; i < kRootNames.size(); ++i)
        f.Spawn(f.runtime.Root(static_cast<RootId>(i)), kRootNames[i]);
    Okay(f.runtime.SetExecMask(0x555), "seed remembered exec mask");
    Check(static_cast<bool>(f.runtime.Run(Pass::Exec)), "mask wrapper runs");
    for (std::size_t i = 0; i < kRootNames.size(); ++i)
        Okay(f.runtime.SetSignals(f.runtime.Root(static_cast<RootId>(i)), 0x40), "seed root high signal");
    const auto before = f.runtime.Snapshot();
    f.log.Clear();
    Okay(f.runtime.ResetSelectedRoots(), "source Reset");
    f.Trace(kResetDestruction, "Reset exact reverse selected-root order");
    Check(f.runtime.Snapshot().object_count == 14, "Reset retains sentinel roots and SU/TimeStop children");
    Count(f.runtime, f.runtime.Root(RootId::SU), 1, "SU child survives Reset");
    Count(f.runtime, f.runtime.Root(RootId::TimeStop), 1, "TimeStop child survives Reset");
    const auto after = f.runtime.Snapshot();
    Check(after.exec_old_mask == before.exec_old_mask && after.exec_mask == before.exec_mask,
          "Reset preserves remembered/current masks");
    for (std::size_t i = 0; i < kRootNames.size(); ++i)
        Check(Signals(f.runtime, f.runtime.Root(static_cast<RootId>(i))) == before.nodes[i + 1].signals,
              "Reset preserves root signals");
    const auto stale = f.runtime.Root(RootId::SU);
    f.log.Clear();
    Okay(f.runtime.Shutdown(), "ordered Shutdown");
    f.Trace("~TL_SU ~TL_TIMESTOP", "Shutdown visits remaining root subtrees forward");
    Check(!f.runtime.Snapshot().initialized && f.runtime.Snapshot().object_count == 0 && f.services->Outstanding() == 0,
          "Shutdown clears all runtime ownership");
    Okay(f.runtime.Shutdown(), "Shutdown idempotent");
    Okay(f.runtime.Initialize(), "reinitialize after Shutdown");
    Check(f.runtime.Snapshot().epoch != first.epoch && !f.runtime.Inspect(stale), "old epoch root handle invalidated");
    Reject(f.runtime.RequestKill(stale), Error::InvalidHandle, "stale epoch mutation rejected");
    std::array<bool,11> root_destruction_observed{};
    for (std::size_t i = 0; i < kRootNames.size(); ++i) {
        const auto root = f.runtime.Root(static_cast<RootId>(i)); Node* child = nullptr;
        f.Spawn(root,kRootNames[i],&child);
        child->on_destroy = [&f,&root_destruction_observed,i,root](Node&) {
            bool order = f.runtime.Root(static_cast<RootId>(i)) == root && f.runtime.Inspect(root).has_value();
            for (std::size_t j = 0; j < i; ++j) order = order && !f.runtime.Root(static_cast<RootId>(j));
            for (std::size_t j = i + 1; j < kRootNames.size(); ++j) order = order && static_cast<bool>(f.runtime.Root(static_cast<RootId>(j)));
            root_destruction_observed[i] = order;
        };
    }
    f.log.Clear(); Okay(f.runtime.Shutdown(),"full eleven-root teardown");
    f.Trace(kShutdownDestruction,"Shutdown exact forward root-subtree order");
    for (const bool observed : root_destruction_observed) Check(observed,"root identity clears after cleanup and before later root teardown");
}
void TestTraversalAndLists() {
    Fixture f;
    Node *a = nullptr, *a1 = nullptr, *a1a = nullptr, *a2 = nullptr, *b = nullptr, *b1 = nullptr, *c = nullptr;
    const auto ah = f.Spawn("A", &a), a1h = f.Spawn(ah, "A1", &a1);
    f.Spawn(a1h, "A1a", &a1a); f.Spawn(ah, "A2", &a2);
    const auto bh = f.Spawn("B", &b); f.Spawn(bh, "B1", &b1); const auto ch = f.Spawn("C", &c);
    const std::array<Node*, 7> nodes{{a, a1, a1a, a2, b, b1, c}};
    const std::array<Pass, 5> passes{{Pass::Exec, Pass::Disp, Pass::TDisp, Pass::PDisp, Pass::ImmAftSetRaster}};
    const std::array<const char*, 5> traces{{"E:A E:A1 E:A1a E:A2 E:B E:B1 E:C", "D:A D:A1 D:A1a D:A2 D:B D:B1 D:C", "T:A T:A1 T:A1a T:A2 T:B T:B1 T:C", "P:A P:A1 P:A1a P:A2 P:B P:B1 P:C", "I:A I:A1 I:A1a I:A2 I:B I:B1 I:C"}};
    for (auto* node : nodes) node->detailed = true;
    for (std::size_t i = 0; i < passes.size(); ++i) {
        f.log.Clear();
        const auto result = f.runtime.RunChildren(f.Parent(), passes[i]);
        Check(result && result.callbacks == 7 && result.max_depth == 4 && result.timing_available && result.elapsed_microseconds == 100,
              "five-pass callback/depth/timing accounting");
        f.Trace(traces[i], "typed virtual preorder pass " + std::to_string(i));
        Check(f.log.nests == std::vector<std::uint32_t>({1,2,3,2,1,2,1}), "callback TaskNest source sequence");
        f.GuardRestored("ordinary pass");
    }
    for (auto* node : nodes) node->detailed = false;
    Okay(f.runtime.SetSignals(ah, 0x10), "display sleep bit set");
    for (const auto pass : passes) {
        f.log.Clear(); RunOkay(f.runtime, f.Parent(), pass, "sleep comparison pass");
        f.Trace(pass == Pass::Disp || pass == Pass::TDisp ? kDisplaySleepPreorder : kPreorder, "only Disp/TDisp skip sleep subtrees");
    }
    Okay(f.runtime.SetSignals(ah, 0, 0x10), "clear display sleep");
    Count(f.runtime, f.Parent(), 3, "ChildCount excludes grandchildren");
    const auto parent = f.runtime.Inspect(f.Parent());
    Check(parent && parent->first_child == ah && f.runtime.Inspect(ah)->previous == ch && !f.runtime.Inspect(ch)->next,
          "first child's prev stores tail; last next is null");
    f.log.Clear(); Okay(f.runtime.DestroySubtree(bh), "unlink middle child"); f.Trace("~B ~B1", "derived destructor before base child-first cleanup");
    Check(f.runtime.Inspect(ah)->next == ch && f.runtime.Inspect(ch)->previous == ah, "middle unlink repairs both neighbors");
    f.log.Clear(); Okay(f.runtime.DestroySubtree(ch), "unlink tail child");
    Check(f.runtime.Inspect(ah)->previous == ah && !f.runtime.Inspect(ah)->next, "tail unlink restores singleton links");
    f.log.Clear(); Okay(f.runtime.DestroySubtree(ah), "unlink final head subtree"); f.Trace("~A ~A1 ~A1a ~A2", "child-first destruction in first-child order");
    Count(f.runtime, f.Parent(), 0, "singleton unlink clears parent child");
    const auto replacement = f.Spawn("Replacement");
    Check(replacement != ah && !f.runtime.Inspect(ah), "freed handle remains stale after slot reuse");
    Reject(f.runtime.RequestKill(ah), Error::InvalidHandle, "stale generation request rejected");
    const auto next = f.Spawn("Next");
    Okay(f.runtime.DestroySubtree(replacement), "unlink head with next sibling");
    Check(f.runtime.Inspect(f.Parent())->first_child == next && f.runtime.Inspect(next)->previous == next,
          "head unlink transfers tail to new first child");
    Node noop(f.log, "Unpublished"); noop.BaseNoops();
}
void TestPrePhysicsExtension() {
    Fixture f;
    Node *first = nullptr, *child = nullptr;
    const auto first_handle = f.Spawn(f.Parent(), "BeforePhysics", &first);
    f.Spawn(first_handle, "NestedBeforePhysics", &child);
    first->detailed = child->detailed = true;
    Check(std::string(PassName(Pass::PrePhysics)) == "PrePhysics",
          "host scheduling extension has a distinct pass name");
    f.log.Clear();
    const auto result = f.runtime.Run(Pass::PrePhysics);
    Check(result && result.callbacks == 13 && result.timing_available,
          "pre-physics callback accounting and timing");
    f.Trace("H:BeforePhysics H:NestedBeforePhysics", "pre-physics callbacks use task preorder");

    Okay(f.runtime.SetExecMask(std::uint32_t{1} << static_cast<unsigned>(RootId::L00)),
         "set execution mask for pre-physics");
    f.log.Clear();
    Check(static_cast<bool>(f.runtime.Run(Pass::PrePhysics)), "masked pre-physics dispatch");
    f.Trace("", "pre-physics honors the execution root mask");
    Check((f.runtime.Inspect(f.runtime.Root(RootId::L00))->signals & 8) != 0,
          "pre-physics mask uses the execution sleep signal");

    Okay(f.runtime.SetExecMask(0), "clear execution mask for pre-physics");
    f.log.Clear();
    Check(static_cast<bool>(f.runtime.Run(Pass::PrePhysics)), "unmasked pre-physics dispatch");
    f.Trace("H:BeforePhysics H:NestedBeforePhysics", "pre-physics resumes with its execution root");
    f.log.Clear();
    Check(static_cast<bool>(f.runtime.Run(Pass::Exec)), "original Exec remains separate");
    f.Trace("E:BeforePhysics E:NestedBeforePhysics", "pre-physics does not replace original Exec");

    Okay(f.runtime.SetSignals(first_handle, 1), "mark task for original Exec destruction");
    f.log.Clear();
    Check(static_cast<bool>(f.runtime.Run(Pass::PrePhysics)), "pre-physics preserves source lifetime signals");
    f.Trace("", "pending source destruction is not consumed by pre-physics");
    Check(f.runtime.Inspect(first_handle).has_value() &&
          (f.runtime.Inspect(first_handle)->signals & 1) != 0,
          "pre-physics leaves the marked task alive and its signal intact");
    Check(static_cast<bool>(f.runtime.Run(Pass::Exec)), "original Exec consumes pending destruction");
    Check(!f.runtime.Inspect(first_handle).has_value(),
          "original Exec still owns source task destruction");
}
void TestFlagTable() {
    for (const auto& row : kExecFlagCases) {
        Fixture f;
        const auto parent = f.Spawn("P"); f.Spawn(parent, "C"); f.Spawn("S");
        Okay(f.runtime.SetSignals(parent, row.flags), "set authored low-nibble/high20 case");
        f.log.Clear(); RunOkay(f.runtime, f.Parent(), Pass::Exec, "flag table Exec");
        f.Trace(row.trace, "literal expected trace flags " + std::to_string(row.flags));
        Check(f.runtime.Inspect(parent).has_value() == row.survives, "expected node survival flags " + std::to_string(row.flags));
        if (row.survives) {
            Check(Signals(f.runtime, parent) == row.remaining_flags, "expected consumed signals");
            Count(f.runtime, parent, row.remaining_children, "expected immediate child retention");
        }
        f.GuardRestored("flag case");
    }
    Fixture f;
    const auto high = f.Spawn("High"); f.Spawn(high, "Child");
    Okay(f.runtime.SetSignals(high, 0xfff0), "high-only source signals"); f.log.Clear();
    RunOkay(f.runtime, f.Parent(), Pass::Exec, "high signals ordinary Exec"); f.Trace("High Child", "high flags do not choose special branch");
}
void TestMasksAndPause() {
    Fixture f;
    for (std::size_t i = 0; i < kRootNames.size(); ++i) {
        const auto mask = std::uint32_t{1} << i;
        Okay(f.runtime.SetExecMask(mask), "set independent exec root bit");
        Check(static_cast<bool>(f.runtime.Run(Pass::Exec)), "exec root-mask wrapper");
        for (std::size_t j = 0; j < kRootNames.size(); ++j)
            Check((Signals(f.runtime, f.runtime.Root(static_cast<RootId>(j))) & 8) == (i == j ? 8 : 0),
                  "exec mask maps every root bit in list order");
        Okay(f.runtime.SetDispMask(mask), "set independent display root bit");
        const auto pass = i % 3 == 0 ? Pass::Disp : i % 3 == 1 ? Pass::TDisp : Pass::PDisp;
        Check(static_cast<bool>(f.runtime.Run(pass)), "shared display-mask wrapper");
        for (std::size_t j = 0; j < kRootNames.size(); ++j)
            Check((Signals(f.runtime, f.runtime.Root(static_cast<RootId>(j))) & 0x10) == (i == j ? 0x10 : 0),
                  "display mask maps every root bit in list order");
    }
    const auto su = f.runtime.Root(RootId::SU), l00 = f.runtime.Root(RootId::L00);
    Okay(f.runtime.SetExecMask(1), "set exec mask one"); Check(static_cast<bool>(f.runtime.Run(Pass::Exec)), "apply exec mask one");
    Okay(f.runtime.SetSignals(su, 0, 8), "manually clear exec sleep");
    Check(static_cast<bool>(f.runtime.Run(Pass::Exec)), "unchanged exec trigger");
    Check((Signals(f.runtime, su) & 8) == 0, "unchanged exec trigger does not repair direct flag changes");
    Okay(f.runtime.SetExecMask(0), "clear exec mask"); Check(static_cast<bool>(f.runtime.Run(Pass::Exec)), "apply neutral exec mask");
    f.Spawn(su, "SU"); f.Spawn(l00, "00");
    Okay(f.runtime.SetDispMask(1), "display mask SU"); f.log.Clear();
    Check(static_cast<bool>(f.runtime.Run(Pass::PDisp)), "PDisp updates masks but visits sleeping roots");
    f.Trace("SU 00", "PDisp ignores display sleep it applied");
    Okay(f.runtime.SetSignals(su, 0, 0x10), "manual display clear"); f.log.Clear();
    Check(static_cast<bool>(f.runtime.Run(Pass::TDisp)), "TDisp shares prior PDisp trigger");
    f.Trace("SU 00", "shared unchanged trigger leaves manual clear observable");
    Okay(f.runtime.SetDispMask(2), "display mask L00"); f.log.Clear();
    Check(static_cast<bool>(f.runtime.Run(Pass::Disp)), "Disp apply changed mask"); f.Trace("SU", "Disp suppresses selected root subtree");
    Okay(f.runtime.SetSignals(su, 0x10), "manual root display flag"); f.log.Clear();
    Check(static_cast<bool>(f.runtime.Run(Pass::TDisp)), "unchanged display mask"); f.Trace("", "unchanged trigger preserves manual root flag");
    Okay(f.runtime.SetImmTrigger(7), "independent Imm trigger"); f.log.Clear();
    Check(static_cast<bool>(f.runtime.Run(Pass::ImmAftSetRaster)), "Imm applies display mask"); f.Trace("SU 00", "Imm traversal ignores sleep");
    Check((Signals(f.runtime, su) & 0x10) == 0 && (Signals(f.runtime, l00) & 0x10) != 0,
          "Imm trigger seven applies display mask two rather than trigger seven");
    const auto imm = f.runtime.Snapshot();
    Check(imm.imm_old_trigger == 7 && imm.disp_old_mask == 2, "Imm remembers independent trigger without changing shared display old mask");
    Okay(f.runtime.SetDispMask(1), "change display mask without Imm trigger");
    Check(static_cast<bool>(f.runtime.Run(Pass::ImmAftSetRaster)), "unchanged Imm trigger run");
    Check((Signals(f.runtime, su) & 0x10) == 0 && (Signals(f.runtime, l00) & 0x10) != 0,
          "unchanged Imm trigger does not apply changed display mask");
    Okay(f.runtime.SetImmTrigger(8), "change Imm trigger"); Check(static_cast<bool>(f.runtime.Run(Pass::ImmAftSetRaster)), "apply changed Imm trigger");
    Check((Signals(f.runtime, su) & 0x10) != 0 && (Signals(f.runtime, l00) & 0x10) == 0,
          "changed Imm trigger applies current display mask");
    for (std::size_t i = 0; i < kRootNames.size(); ++i)
        Okay(f.runtime.SetSignals(f.runtime.Root(static_cast<RootId>(i)), 0x40, 8), "seed pause flags");
    Okay(f.runtime.TogglePauseSelectedRoots(), "first XOR pause");
    for (std::size_t i = 0; i < kRootNames.size(); ++i) {
        const bool selected = i >= 3 && i <= 9;
        Check(Signals(f.runtime, f.runtime.Root(static_cast<RootId>(i))) == static_cast<std::uint16_t>(0x40 | (selected ? 8 : 0) | (i == 0 ? 0x10 : 0)),
              "pause toggles exactly02..07 and Particle preserving other flags");
    }
    Okay(f.runtime.TogglePauseSelectedRoots(), "second XOR pause");
    for (std::size_t i = 0; i < kRootNames.size(); ++i)
        Check((Signals(f.runtime, f.runtime.Root(static_cast<RootId>(i))) & 8) == 0, "second pause resumes selected roots");
    Okay(f.runtime.TogglePauseSelectedRoots(), "pause before Continue"); Okay(f.runtime.ContinueSelectedRoots(), "Continue clears pause");
    for (std::size_t i = 0; i < kRootNames.size(); ++i)
        Check((Signals(f.runtime, f.runtime.Root(static_cast<RootId>(i))) & 8) == 0, "Continue clears only selected pause flags");
}
void TestSourceAliveAndForeign() {
    Fixture f, other;
    const auto parent = f.Spawn("P"), child = f.Spawn(parent, "C"), sibling = f.Spawn("S");
    Okay(f.runtime.SetSignals(parent, 0x3c), "source flags excluding kill");
    Check(f.runtime.SourceAlive(child) && f.runtime.SourceAlive(child).value, "alive ignores freeze/sleep/destruction source flags");
    Okay(f.runtime.RequestKill(parent), "deferred ancestor kill");
    Check(!f.runtime.SourceAlive(parent).value && !f.runtime.SourceAlive(child).value && f.runtime.SourceAlive(sibling).value,
          "source alive checks self and ancestors only");
    Check(f.runtime.Inspect(parent).has_value(), "kill request retains native object before Exec");
    Reject(f.runtime.RequestKill(other.Parent()), Error::InvalidHandle, "foreign runtime handle mutation rejected");
    Reject(f.runtime.ChildCount(other.Parent()).status, Error::InvalidHandle, "foreign query rejected before dereference");
    Reject(f.runtime.SourceAlive({}).status, Error::InvalidHandle, "empty handle distinguished from killed live object");
    Reject(f.runtime.Spawn<TaskObject>(other.Parent()).status, Error::InvalidHandle, "foreign parent rejected");
    Reject(f.runtime.RunChildren(other.Parent(), Pass::Exec).status, Error::InvalidHandle, "foreign traversal rejected");
    Reject(f.runtime.DestroySubtree(other.Parent()), Error::InvalidHandle, "foreign immediate teardown rejected");
    Check(!f.runtime.Inspect(other.Parent()), "foreign snapshot inspection rejected");
}
void TestCallbackFlagsAndAppend() {
    for (const auto signal : std::array<std::uint16_t, 3>{{1,4,8}}) {
        Fixture f; Node* parent = nullptr;
        const auto ph = f.Spawn("P", &parent); f.Spawn(ph, "C"); f.Spawn("S");
        parent->action = [signal](Node& node, Pass) { (void)node.Runtime().SetSignals(node.Handle(), signal); };
        f.log.Clear(); RunOkay(f.runtime, f.Parent(), Pass::Exec, "callback changes own signal");
        f.Trace("P C S", "callback-set flags do not change already selected ordinary recursion");
        parent->action = {};
        f.log.Clear(); RunOkay(f.runtime, f.Parent(), Pass::Exec, "next Exec observes callback-set signal");
        f.Trace(signal == 1 ? "~P ~C S" : "S", "callback-set kill/freeze/sleep deferred to next entry");
    }
    for (const bool restart : {false, true}) {
        Fixture f; Node* parent = nullptr;
        const auto ph = f.Spawn("P", &parent); f.Spawn(ph, "Old");
        bool once = false;
        parent->action = [&f, &once](Node& node, Pass) { if (!once) { once = true; f.Spawn(node.Handle(), "New"); } };
        if (restart) Okay(f.runtime.SetSignals(ph, 2), "restart request");
        f.log.Clear(); RunOkay(f.runtime, f.Parent(), Pass::Exec, "callback child append");
        f.Trace(restart ? "~Old P" : "P Old New", "ordinary/restart callback child visibility");
        parent->action = {}; f.log.Clear(); RunOkay(f.runtime, f.Parent(), Pass::Exec, "later appended child traversal");
        f.Trace(restart ? "P New" : "P Old New", "restart child waits for later ordinary pass");
    }
    const std::array<Pass, 5> passes{{Pass::Exec,Pass::Disp,Pass::TDisp,Pass::PDisp,Pass::ImmAftSetRaster}};
    for (const auto pass : passes) {
        for (const bool at_tail : {true, false}) {
            Fixture f; Node* appender = nullptr;
            f.Spawn("A", at_tail ? nullptr : &appender); f.Spawn("B", at_tail ? &appender : nullptr);
            bool once = false;
            appender->action = [&f, &once](Node&, Pass) { if (!once) { once = true; f.Spawn("New"); } };
            f.log.Clear(); RunOkay(f.runtime, f.Parent(), pass, "callback sibling append");
            f.Trace(pass == Pass::Exec && at_tail ? "A B" : "A B New", "prefetched Exec versus post-callback display next visibility");
            appender->action = {};
        }
    }
    {
        Fixture f; Node* first = nullptr; Node* last = nullptr;
        const auto a = f.Spawn("A", &first), b = f.Spawn("B"); f.Spawn("C", &last);
        first->action = [b](Node& n, Pass) { (void)n.Runtime().RequestKill(b); };
        last->action = [a](Node& n, Pass) { (void)n.Runtime().RequestKill(a); };
        f.log.Clear(); RunOkay(f.runtime, f.Parent(), Pass::Exec, "mark next and visited sibling");
        f.Trace("A ~B C", "unvisited sibling killed immediately on entry; visited sibling retained");
        Check(f.runtime.Inspect(a).has_value() && !f.runtime.SourceAlive(a).value, "already-visited sibling remains pending kill");
        first->action = {}; last->action = {};
        f.log.Clear(); RunOkay(f.runtime, f.Parent(), Pass::Exec, "consume visited sibling kill next pass"); f.Trace("~A C", "visited sibling kill consumed next pass");
    }
    {
        Fixture f; Node* child = nullptr;
        const auto parent = f.Spawn("P"); f.Spawn(parent, "C", &child); f.Spawn(parent, "D"); f.Spawn("S");
        child->action = [parent](Node& n, Pass) { (void)n.Runtime().RequestKill(parent); };
        f.log.Clear(); RunOkay(f.runtime, f.Parent(), Pass::Exec, "child marks ancestor"); f.Trace("P C D S", "ancestor kill does not abort active recursion");
        child->action = {}; f.log.Clear(); RunOkay(f.runtime, f.Parent(), Pass::Exec, "ancestor kill later consumed"); f.Trace("~P ~C ~D S", "ancestor subtree destroyed at next entry");
    }
}
void TestCallbackGuardsAndExceptions() {
    for (const auto pass : std::array<Pass,5>{{Pass::Exec,Pass::Disp,Pass::TDisp,Pass::PDisp,Pass::ImmAftSetRaster}}) {
        Fixture f; Node* a = nullptr;
        const auto ah = f.Spawn("A", &a), bh = f.Spawn("B"); f.Spawn(ah, "Child");
        std::array<Error, 7> errors{};
        a->action = [&f, &errors, ah, bh](Node&, Pass) {
            errors[0] = f.runtime.DestroySubtree(ah).error;
            errors[1] = f.runtime.DestroySubtree(bh).error;
            errors[2] = f.runtime.DestroySubtree(f.Parent()).error;
            errors[3] = f.runtime.ResetSelectedRoots().error;
            errors[4] = f.runtime.Shutdown().error;
            errors[5] = f.runtime.Run(Pass::Exec).status.error;
            errors[6] = f.runtime.RunChildren(ah, Pass::Exec).status.error;
        };
        f.log.Clear(); RunOkay(f.runtime, f.Parent(), pass, "active callback mutation guards");
        for (const auto error : errors) Check(error == Error::Busy, "immediate teardown/public traversal reentry rejected Busy");
        f.Trace("A Child B", "rejected mutations leave active traversal intact");
        Check(f.runtime.Fault() == Error::None, "rejected callback operation does not fault outer pass");
        a->action = {}; f.GuardRestored("rejected callback requests");
        Okay(f.runtime.DestroySubtree(ah), "idle destruction remains available after Busy rejections");
    }
    for (const auto pass : std::array<Pass,5>{{Pass::Exec,Pass::Disp,Pass::TDisp,Pass::PDisp,Pass::ImmAftSetRaster}}) {
        Fixture f; Node* a = nullptr; f.Spawn("A", &a); f.Spawn("B");
        a->action = [](Node&, Pass) { throw std::runtime_error("authored callback exception"); };
        const auto result = f.runtime.RunChildren(f.Parent(), pass);
        Reject(result.status, Error::CallbackException, "callback exception caught at runtime boundary");
        Check(f.runtime.Fault() == Error::CallbackException, "callback fault retained");
        f.GuardRestored("exception");
        Reject(f.runtime.Run(Pass::Exec).status, Error::Faulted, "subsequent dispatch rejects faulted runtime");
        Okay(f.runtime.Shutdown(), "faulted runtime controlled Shutdown");
        Check(f.services->Outstanding() == 0, "callback fault cleanup releases real storage");
        Okay(f.runtime.Initialize(), "new epoch after fault cleanup");
        Check(f.runtime.Fault() == Error::None && static_cast<bool>(f.runtime.Run(Pass::Exec)), "new epoch clears fault and guards");
    }
    {
        Fixture f;
        std::array<Error,5> errors{}; bool unpublished = false;
        const auto node = f.runtime.Spawn<ConstructionGuard>(f.Parent(), f.runtime, errors, unpublished);
        Check(node && unpublished, "construction occurs before handle/runtime publication");
        for (const auto error : errors) Check(error == Error::Busy, "constructor reentry blocked until publication");
        Count(f.runtime, f.Parent(), 1, "guarded constructor publishes exactly once");
        Check(static_cast<bool>(f.runtime.Run(Pass::Exec)), "constructor guard restored after complete spawn");
    }
    {
        Fixture f; Node* a = nullptr; const auto ah = f.Spawn("A", &a); f.Spawn(ah, "Child");
        bool observed_live_child = false, observed_unlink_after_derived = false;
        a->on_destroy = [&f, &observed_live_child, &observed_unlink_after_derived, ah](Node&) {
            const auto count = f.runtime.ChildCount(ah);
            observed_live_child = count && count.value == 1;
            const auto parent = f.runtime.Inspect(f.Parent());
            observed_unlink_after_derived = parent && parent->first_child == ah;
            Check(f.runtime.Shutdown().error == Error::Busy && f.runtime.Run(Pass::Exec).status.error == Error::Busy,
                  "derived cleanup cannot reenter lifecycle/dispatch");
        };
        f.log.Clear(); Okay(f.runtime.DestroySubtree(ah), "explicit subtree teardown observer");
        f.Trace("~A ~Child", "derived cleanup precedes base child destruction");
        Check(observed_live_child && observed_unlink_after_derived, "handle/list remains observable during derived cleanup");
    }
}
void TestFailuresAndLimits() {
    std::size_t initialization_allocations = 0;
    {
        auto services = std::make_shared<TestServices>();
        TaskRuntime runtime(RuntimeConfig{4096,128,100000,services});
        Okay(runtime.Initialize(), "measure actual initialization allocations");
        initialization_allocations = services->allocation_attempts;
        Check(initialization_allocations >= 12, "sentinel and eleven roots use real service allocation");
        Okay(runtime.Shutdown(), "release measured initialization");
        Check(services->Outstanding() == 0 && services->allocations == services->frees, "measured initialization balanced");
    }
    for (std::size_t fail_at = 0; fail_at < initialization_allocations; ++fail_at) {
        auto services = std::make_shared<TestServices>(); services->permit_allocations = fail_at;
        TaskRuntime runtime(RuntimeConfig{4096,128,100000,services});
        Reject(runtime.Initialize(), Error::AllocationFailure, "initialization fails at actual allocation " + std::to_string(fail_at));
        const auto snapshot = runtime.Snapshot();
        Check(!snapshot.initialized && snapshot.object_count == 0 && snapshot.nodes.empty() && services->Outstanding() == 0,
              "every initialization failure rolls back all published roots");
        services->PermitAllocations(); Okay(runtime.Initialize(), "retry after initialization allocation failure");
        Okay(runtime.Shutdown(), "shutdown after initialization retry");
        Check(services->Outstanding() == 0 && services->invalid_frees == 0 && services->allocations == services->frees,
              "initialization retry allocations balanced");
    }
    {
        Fixture f;
        const auto before = f.runtime.Snapshot(); const auto outstanding = f.services->Outstanding();
        f.services->FailNextAllocation();
        Reject(f.runtime.Spawn<TaskObject>(f.Parent()).status, Error::AllocationFailure, "spawn allocation failure injected");
        Check(f.runtime.Snapshot().object_count == before.object_count && f.services->Outstanding() == outstanding,
              "failed spawn allocation publishes nothing");
        f.services->PermitAllocations(); int attempts = 0;
        Reject(f.runtime.Spawn<ThrowConstruction>(f.Parent(), attempts).status, Error::ConstructionFailure, "derived constructor throw handled");
        Check(attempts == 1 && f.services->Outstanding() == outstanding && f.runtime.Snapshot().object_count == before.object_count,
              "failed complete construction frees storage without attachment");
        f.Spawn("AfterFailure"); Count(f.runtime, f.Parent(), 1, "successful spawn after failures preserves child list");
    }
    for (const RuntimeConfig config : std::array<RuntimeConfig,4>{{RuntimeConfig{11,128,100000,{}}, RuntimeConfig{12,0,100000,{}}, RuntimeConfig{12,128,0,{}}, RuntimeConfig{12,257,100000,{}}}}) {
        TaskRuntime runtime(config);
        Reject(runtime.Initialize(), Error::InvalidConfig, "invalid host limit rejected before usable runtime");
        Check(!runtime.Snapshot().initialized && runtime.Snapshot().object_count == 0, "invalid config publishes no roots");
        Okay(runtime.Shutdown(), "invalid configuration Shutdown harmless");
    }
    {
        Fixture f(13);
        f.Spawn("Only");
        Reject(f.runtime.Spawn<TaskObject>(f.Parent()).status, Error::NodeLimit, "node limit counts sentinel and roots");
        Count(f.runtime, f.Parent(), 1, "node-limit spawn failure is atomic");
    }
    {
        Fixture f(64,5);
        const auto a = f.Spawn("A"), b = f.Spawn(a,"B"), c = f.Spawn(b,"C");
        const auto count = f.runtime.Snapshot().object_count;
        Reject(f.runtime.Spawn<TaskObject>(c).status, Error::DepthLimit, "structural depth bound rejects child before allocation/publication");
        Check(f.runtime.Snapshot().object_count == count && f.runtime.Fault() == Error::None,
              "structural depth rejection is atomic and leaves runtime usable");
        const auto result = f.runtime.Run(Pass::Exec);
        Check(result && result.max_depth == 5, "deepest permitted tree includes empty child traversal at bound");
        f.GuardRestored("deepest permitted tree");
    }
    {
        Fixture f(64,128,8);
        for (const auto* name : {"A","B","C","D","E","F","G","H"}) f.Spawn(name);
        const auto result = f.runtime.RunChildren(f.Parent(), Pass::Exec);
        Reject(result.status, Error::WorkLimit, "bounded node/empty traversal work");
        Check(result.work <= 8 && result.callbacks < 8, "work limit includes more than callback count");
        f.GuardRestored("work limit"); Okay(f.runtime.Shutdown(), "work fault cleanup remains available");
    }
    {
        Fixture f(128,128,16); Node* first = nullptr; f.Spawn("Appender", &first);
        std::function<void(Node&,Pass)> append;
        append = [&f, &append](Node& n, Pass) {
            Node* created = nullptr;
            struct Appended final : Node {
                Appended(Log& log, Node** output) : Node(log,"Added") { *output = this; }
            };
            const auto result = n.Runtime().Spawn<Appended>(f.Parent(), f.log, &created);
            if (result && created) created->action = append;
        };
        first->action = append;
        const auto result = f.runtime.RunChildren(f.Parent(), Pass::PDisp);
        Reject(result.status, Error::WorkLimit, "continuously appended display siblings cannot run forever");
        Check(result.work <= 16 && f.runtime.Snapshot().object_count < 128, "append work bounded before node cap");
        f.GuardRestored("continuous append"); Okay(f.runtime.Shutdown(), "continuous append fault still cleans ownership");
    }
    {
        Fixture f; f.Spawn("Clock"); f.services->clock_ok = false;
        const auto result = f.runtime.RunChildren(f.Parent(), Pass::Exec);
        Check(!result.timing_available, "invalid test clock is reported unavailable");
        Check(result.status.error == Error::ClockFailure && f.runtime.Fault() == Error::ClockFailure,
              "clock reporting does not invent a successful duration");
        f.GuardRestored("clock failure");
    }
    {
        Fixture f; f.Spawn("ClockEnd"); f.services->fail_sample_at = f.services->samples + 2;
        f.log.Clear(); const auto result = f.runtime.RunChildren(f.Parent(), Pass::Exec);
        Reject(result.status,Error::ClockFailure,"invalid ending sample faults after complete callbacks");
        Check(!result.timing_available && result.elapsed_microseconds == 0 && f.runtime.Fault() == Error::ClockFailure,
              "invalid ending clock sample never invents a duration");
        f.Trace("ClockEnd","ending clock failure preserves executed callback trace");
        f.GuardRestored("ending clock failure"); Okay(f.runtime.Shutdown(),"ending clock fault cleanup");
    }
    {
        Fixture f(512,256);
        auto parent = f.Parent();
        for (unsigned int i = 0; i < 254; ++i) parent = f.Spawn(parent,"Chain");
        const auto result = f.runtime.Run(Pass::Exec);
        Check(result && result.max_depth == 256,"hard-cap256 permits deepest bounded tree and empty leaf pass");
        Count(f.runtime,parent,0,"hard-cap leaf has no children");
        Reject(f.runtime.Spawn<TaskObject>(parent).status,Error::DepthLimit,"hard-cap tree cannot grow past256");
        f.GuardRestored("hard-cap tree"); Okay(f.runtime.Shutdown(),"hard-cap256 recursive native teardown completes");
        Check(f.services->Outstanding() == 0 && f.services->allocations == f.services->frees && f.services->invalid_frees == 0,
              "hard-cap256 real allocations release exactly once");
    }    {
        TaskRuntime runtime;
        Okay(runtime.Initialize(), "default runtime uses genuine production services");
        const auto spawned = runtime.Spawn<TaskObject>(runtime.Root(RootId::L00));
        Check(static_cast<bool>(spawned), "production allocation constructs native task");
        const auto result = runtime.Run(Pass::Exec);
        Check(result && result.timing_available, "production QPC samples support bounded real runtime pass");
        Okay(runtime.Shutdown(), "production runtime native teardown");
    }
}
void TestLegacyKillChild() {
    {
        Fixture f;
        const auto a = f.Spawn("A"), a1 = f.Spawn(a,"A1"), a1a = f.Spawn(a1,"A1a"), a1b = f.Spawn(a1,"A1b");
        const auto a2 = f.Spawn(a,"A2"), b = f.Spawn("B"), b1 = f.Spawn(b,"B1");
        const auto result = f.runtime.LegacyKillChild(f.Parent());
        Check(static_cast<bool>(result), "literal KillChild completes bounded sibling fixture");
        for (const auto handle : {a,a1,a1a}) Check((Signals(f.runtime, handle) & 1) != 0, "legacy repeated first branch marked");
        for (const auto handle : {a1b,a2,b,b1}) Check((Signals(f.runtime, handle) & 1) == 0, "legacy nonfirst siblings remain unmarked");
        Count(f.runtime,f.Parent(),2,"legacy marks without eager native destruction");
        f.log.Clear(); RunOkay(f.runtime,f.Parent(),Pass::Exec,"consume legacy first-branch kill");
        f.Trace("~A ~A1 ~A1a ~A1b ~A2 B B1", "legacy kills first subtree at later Exec entry");
        f.GuardRestored("legacy kill");
    }
    {
        Fixture f(128,128,12);
        const auto a = f.Spawn("A"), a1 = f.Spawn(a,"A1");
        f.Spawn(a1,"A1a"); f.Spawn(a1,"A1b"); f.Spawn(a,"A2");
        const auto b = f.Spawn("B"); f.Spawn(b,"B1");
        const auto result = f.runtime.LegacyKillChild(f.Parent());
        Reject(result.status, Error::WorkLimit, "legacy repeated first-branch visits consume all-visit budget");
        Check(result.work <= 12 && f.runtime.Fault() == Error::WorkLimit, "legacy repetition is bounded and faulted");
        f.GuardRestored("legacy budget"); Okay(f.runtime.Shutdown(), "legacy budget fault cleanup");
    }
}
void TestDestructionBudgetBoundaries() {
    {
        // Two traversal visits, then one preflight and one destruction unit per node.
        Fixture f(64, 128, 8);
        const auto root = f.Parent();
        const auto parent = f.Spawn("P");
        const auto child = f.Spawn(parent, "C");
        const auto grandchild = f.Spawn(child, "G");
        const auto allocated = f.services->Outstanding();
        Okay(f.runtime.RequestKill(parent), "mark three-node subtree for exact-budget kill");
        const auto result = f.runtime.RunChildren(root, Pass::Exec);
        Check(result && result.work == 8 && result.callbacks == 0,
              "exact budget completes all three destructions");
        f.Trace("~P ~C ~G", "exact-budget destruction visits each node once");
        Count(f.runtime, root, 0, "exact-budget kill unlinks the subtree from its root");
        Check(!f.runtime.Inspect(parent) && !f.runtime.Inspect(child) &&
              !f.runtime.Inspect(grandchild) && f.services->Outstanding() + 3 == allocated,
              "all three handles retire and their storage is freed");
        Okay(f.runtime.Shutdown(), "shutdown after exact-budget kill");
        f.Trace("~P ~C ~G", "shutdown never repeats completed subtree destructors");
    }
    {
        // Restart can afford its first child, but runs one unit short on the next subtree.
        Fixture f(64, 128, 7);
        const auto parent = f.Spawn("P");
        const auto leaf = f.Spawn(parent, "Leaf");
        const auto branch = f.Spawn(parent, "Branch");
        const auto grandchild = f.Spawn(branch, "G");
        const auto allocated = f.services->Outstanding();
        Okay(f.runtime.SetSignals(parent, 2), "mark parent for restart under a limited budget");
        const auto result = f.runtime.RunChildren(f.Parent(), Pass::Exec);
        Reject(result.status, Error::WorkLimit, "restart faults on the second subtree reservation");
        Check(result.work == 6 && result.callbacks == 0,
              "failed reservation charges preflight visits and skips the parent callback");
        f.Trace("~Leaf", "only the first child is destroyed during the restart");
        const auto remaining = f.runtime.Inspect(parent);
        const auto subtree = f.runtime.Inspect(branch);
        const auto descendant = f.runtime.Inspect(grandchild);
        Check(!f.runtime.Inspect(leaf) && remaining && remaining->first_child == branch &&
              subtree && subtree->parent == parent && subtree->previous == branch &&
              !subtree->next && subtree->first_child == grandchild &&
              descendant && descendant->parent == branch,
              "surviving subtree retains its parent, child and sibling links");
        Check(f.services->Outstanding() + 1 == allocated, "only the first child's storage was freed");
        f.GuardRestored("restart destruction fault");
        Okay(f.runtime.Shutdown(), "shutdown cleans the remainder of the faulted restart");
        f.Trace("~Leaf ~P ~Branch ~G", "shutdown completes each remaining destructor once");
    }
}
void TestAdditionalMutationBoundaries() {
    for (const auto pass : std::array<Pass,2>{{Pass::Disp,Pass::TDisp}}) {
        Fixture f; Node* parent = nullptr;
        const auto ph = f.Spawn("P",&parent); f.Spawn(ph,"Child"); f.Spawn("S");
        parent->action = [](Node& node,Pass) { (void)node.Runtime().SetSignals(node.Handle(),0x10); };
        f.log.Clear(); RunOkay(f.runtime,f.Parent(),pass,"display callback changes own sleep");
        f.Trace("P Child S","callback display sleep does not change already selected same-pass recursion");
        parent->action = {}; f.log.Clear(); RunOkay(f.runtime,f.Parent(),pass,"later display observes callback sleep");
        f.Trace("S","callback-set display sleep applies on next node entry");
    }
    {
        Fixture f; Node* parent = nullptr;
        const auto ph = f.Spawn("P",&parent); f.Spawn(ph,"Old"); f.Spawn("S");
        parent->action = [&f](Node& node,Pass) {
            f.Spawn(node.Handle(),"New");
            (void)node.Runtime().SetSignals(node.Handle(),1|2|8);
        };
        Okay(f.runtime.SetSignals(ph,2),"restart before callback signal rewrite");
        f.log.Clear(); RunOkay(f.runtime,f.Parent(),Pass::Exec,"restart callback rewrites signals");
        f.Trace("~Old P S","restart clears children before one callback and never recurses");
        Check(Signals(f.runtime,ph) == 9,"restart clears newly set bit2 after callback while retaining kill/sleep");
        Count(f.runtime,ph,1,"restart-created child retained unvisited");
        parent->action = {}; f.log.Clear(); RunOkay(f.runtime,f.Parent(),Pass::Exec,"later restart callback kill");
        f.Trace("~P ~New S","callback kill beats retained sleep at next entry");
    }
    {
        Fixture f(64,128,6);
        const auto ph = f.Spawn("P"); f.Spawn(ph,"C"); f.Spawn(ph,"D");
        const auto allocated = f.services->Outstanding(); Okay(f.runtime.RequestKill(ph),"kill subtree under small budget");
        f.log.Clear(); const auto result = f.runtime.RunChildren(f.Parent(),Pass::Exec);
        Reject(result.status,Error::WorkLimit,"subtree destruction budget preflight fails before derived destructor");
        f.Trace("","insufficient destruction budget invokes no partial destructor body");
        Count(f.runtime,ph,2,"budget-rejected subtree still owns every child");
        Check(f.runtime.Inspect(ph).has_value() && f.services->Outstanding() == allocated,"destruction preflight fault preserves storage ownership");
        f.GuardRestored("destruction budget preflight");
        Okay(f.runtime.Shutdown(),"preflight-fault Shutdown performs complete teardown");
        f.Trace("~P ~C ~D","controlled cleanup remains complete after preflight fault");
    }
}
void TestNativeOffsetsAndNestedLegacy() {
    {
        Fixture f;
        struct OtherBase {
            explicit OtherBase(Log& target) : log(target) {}
            virtual ~OtherBase() noexcept { log.Add("~Other"); }
            Log& log;
            std::uint64_t unrelated = 0x1234;
        };
        struct OffsetTask final : OtherBase, Node {
            OffsetTask(Log& log, OffsetTask** output) : OtherBase(log), Node(log,"Offset") { *output = this; }
            ~OffsetTask() noexcept override { OtherBase::log.Add("~MostDerived"); }
        };
        OffsetTask* address = nullptr;
        const auto result = f.runtime.Spawn<OffsetTask>(f.Parent(), f.log, &address);
        Check(result && address && static_cast<void*>(address) != static_cast<void*>(static_cast<TaskObject*>(address)),
              "native fixture exercises a nonzero TaskObject base offset");
        if (result) {
            Check(f.runtime.Inspect(result.handle)->native_bytes == sizeof(OffsetTask), "native byte metric uses complete derived allocation");
            f.Spawn(result.handle,"Child");
            f.log.Clear(); RunOkay(f.runtime,f.Parent(),Pass::Exec,"offset-base virtual dispatch"); f.Trace("Offset Child","typed task callback uses native base adjustment");
            f.log.Clear(); Okay(f.runtime.DestroySubtree(result.handle),"offset-base typed destructor/free");
            f.Trace("~MostDerived ~Offset ~Child ~Other","most-derived cleanup and child ownership precede paired full-allocation free");
        }
        struct alignas(32) OverAligned final : TaskObject { std::byte padding[32 - sizeof(TaskObject) % 32]{}; };
        const auto allocations = f.services->allocation_attempts;
        Reject(f.runtime.Spawn<OverAligned>(f.Parent()).status,Error::InvalidConfig,"unsupported over-alignment rejected explicitly");
        Check(f.services->allocation_attempts == allocations,"over-alignment failure precedes allocation");
    }
    {
        Fixture f; Node* parent = nullptr;
        const auto a = f.Spawn("A",&parent), x = f.Spawn(a,"X"), x1 = f.Spawn(x,"X1"), y = f.Spawn(a,"Y"); f.Spawn("B");
        RunResult nested; std::uint32_t before = 0, after = 0;
        parent->action = [&nested,&before,&after](Node& node,Pass) {
            before = node.Runtime().Snapshot().task_nest;
            nested = node.Runtime().LegacyKillChild(node.Handle());
            after = node.Runtime().Snapshot().task_nest;
        };
        f.log.Clear(); const auto result = f.runtime.RunChildren(f.Parent(),Pass::Exec);
        Check(result && nested && nested.callbacks == 0 && before == 1 && after == before,
              "callback legacy mutation shares outer operation without callback or TaskNest reset");
        f.Trace("A ~X ~X1 Y B","ordinary recursion consumes callback legacy first-child kill in same pass");
        Check(!f.runtime.Inspect(x) && !f.runtime.Inspect(x1) && f.runtime.SourceAlive(y).value,
              "callback legacy affects first branch and leaves sibling live");
        parent->action = {}; f.GuardRestored("callback legacy");
        Reject(f.runtime.LegacyKillChild(f.runtime.Main()).status,Error::ProtectedNode,"legacy cannot mark protected main roots");
    }
    {
        Fixture f(64,5,100000); Node* leaf = nullptr;
        const auto a = f.Spawn("A"), b = f.Spawn(a,"B"); f.Spawn(b,"C",&leaf);
        RunResult nested;
        leaf->action = [&f,&nested](Node&,Pass) { nested = f.runtime.LegacyKillChild(f.Parent()); };
        const auto result = f.runtime.RunChildren(f.Parent(),Pass::Exec);
        Reject(nested.status,Error::DepthLimit,"nested legacy depth shares current traversal budget");
        Reject(result.status,Error::DepthLimit,"nested legacy depth fault propagates to outer pass");
        Check(result.max_depth <= 5,"nested legacy depth never exceeds configured bound");
        f.GuardRestored("nested legacy depth fault"); Okay(f.runtime.Shutdown(),"nested legacy depth fault controlled cleanup");
    }
    {
        Fixture f(64,128,12); Node* parent = nullptr;
        const auto a = f.Spawn("A",&parent), x = f.Spawn(a,"X");
        f.Spawn(x,"X1"); f.Spawn(x,"X2"); f.Spawn(a,"Y"); f.Spawn("B");
        RunResult nested;
        parent->action = [&nested](Node& node,Pass) { nested = node.Runtime().LegacyKillChild(node.Handle()); };
        const auto result = f.runtime.RunChildren(f.Parent(),Pass::Exec);
        Reject(result.status,Error::WorkLimit,"nested legacy exhausts shared all-visit operation budget");
        Check(result.work <= 12 && nested.work <= result.work && result.timing_available,
              "nested legacy never resets outer work accounting or timing");
        f.GuardRestored("nested legacy work fault"); Okay(f.runtime.Shutdown(),"nested legacy work fault cleanup");
    }
    {
        Fixture f; Node* task = nullptr; const auto handle = f.Spawn("Dying",&task);
        bool alive_during_derived = false, destroying_observed = false;
        task->on_destroy = [&f,&alive_during_derived,&destroying_observed,handle](Node&) {
            const auto alive = f.runtime.SourceAlive(handle); const auto info = f.runtime.Inspect(handle);
            alive_during_derived = alive && alive.value;
            destroying_observed = info && info->destroying && (info->signals & 1) == 0;
        };
        Okay(f.runtime.RequestKill(handle),"request kill before destructor observation");
        RunOkay(f.runtime,f.Parent(),Pass::Exec,"consume observed kill");
        Check(alive_during_derived && destroying_observed,"source-alive ignores native destroying state after kill bit consumed");
    }
    {
        auto services = std::make_shared<TestServices>(); TaskRuntime runtime(RuntimeConfig{4096,128,100000,services});
        Reject(runtime.Run(Pass::Exec).status,Error::NotInitialized,"dispatch before Initialize rejected");
        Reject(runtime.Spawn<TaskObject>({}).status,Error::NotInitialized,"spawn before Initialize rejected");
        Reject(runtime.ResetSelectedRoots(),Error::NotInitialized,"Reset before Initialize rejected");
        Okay(runtime.Shutdown(),"Shutdown before Initialize idempotent");
        Okay(runtime.Initialize(),"initialize after harmless invalid requests");
        Reject(runtime.Run(static_cast<Pass>(99)).status,Error::InvalidConfig,"invalid pass value rejected");
        Check(runtime.Fault() == Error::None && runtime.Snapshot().task_nest == 0,"invalid pass leaves guards and fault state intact");
        Okay(runtime.Shutdown(),"uninitialized-policy fixture cleanup");
        Check(services->Outstanding() == 0,"policy fixture native allocation balance");
    }
}
} // namespace

namespace {
void TestServiceFreeReentry() {
    auto services = std::make_shared<TestServices>();
    TaskRuntime runtime(RuntimeConfig{64, 128, 100000, services});
    Okay(runtime.Initialize(), "free-hook runtime initialization");
    const auto first = runtime.Spawn<TaskObject>(runtime.Root(RootId::Particle));
    const auto second = runtime.Spawn<TaskObject>(runtime.Root(RootId::L00));
    Check(first && second, "free-hook selected-root tasks created");
    std::size_t hooks = 0;
    bool busy = true, valid_queries = true;
    services->after_free = [&] {
        ++hooks;
        busy = busy && runtime.Shutdown().error == Error::Busy;
        busy = busy && runtime.Initialize().error == Error::Busy;
        busy = busy && runtime.ResetSelectedRoots().error == Error::Busy;
        busy = busy && runtime.Run(Pass::Exec).status.error == Error::Busy;
        busy = busy && runtime.Spawn<TaskObject>(runtime.Root(RootId::L00)).status.error == Error::Busy;
        // The real CRT storage has already been freed. Root/Main queries must
        // never dereference the just-destroyed native object at this boundary.
        const auto main = runtime.Main();
        valid_queries = valid_queries && (!main || runtime.Inspect(main).has_value());
        for (std::size_t index = 0; index < static_cast<std::size_t>(RootId::Count); ++index) {
            const auto root = runtime.Root(static_cast<RootId>(index));
            valid_queries = valid_queries && (!root || runtime.Inspect(root).has_value());
        }
    };
    Okay(runtime.ResetSelectedRoots(), "Reset with real post-free service hooks");
    Check(hooks == 2 && busy && valid_queries && !services->hook_failed,
          "post-free Reset hooks reject reentry and expose only live root handles");
    Check(runtime.Snapshot().object_count == 12, "post-free Reset retains every root");
    Okay(runtime.Shutdown(), "Shutdown with real post-free service hooks");
    Check(hooks == 14 && busy && valid_queries && !services->hook_failed,
          "post-free root and main cleanup remain guarded through actual free");
    Check(services->Outstanding() == 0 && services->allocations == services->frees && services->invalid_frees == 0,
          "post-free service-reentry scenario balances actual native storage");
    services->after_free = {};
}
void TestEndSampleFaultReporting() {
    auto services = std::make_shared<TestServices>();
    TaskRuntime runtime(RuntimeConfig{64, 128, 10, services});
    Okay(runtime.Initialize(), "end-sample hook runtime initialization");
    for (int index = 0; index < 6; ++index)
        Check(static_cast<bool>(runtime.Spawn<TaskObject>(runtime.Root(RootId::Particle))),
              "end-sample legacy fixture population");
    services->after_sample = [&] {
        if (services->samples == 2) (void)runtime.LegacyKillChild(runtime.Root(RootId::Particle));
    };
    const auto result = runtime.RunChildren(runtime.Root(RootId::L00), Pass::Exec);
    Reject(result.status, Error::WorkLimit, "ending service-sample mutation cannot report stale success");
    Check(result.work == 10 && result.callbacks == 0 && result.timing_available &&
          runtime.Fault() == Error::WorkLimit && !services->hook_failed,
          "ending service-sample reports final shared work and fault");
    services->after_sample = {};
    Okay(runtime.Shutdown(), "end-sample fault cleanup");
    Check(services->Outstanding() == 0 && services->invalid_frees == 0,
          "end-sample fault retains balanced actual storage");
}
} // namespace

int main() {
    try {
        TestRootsAndLifecycle(); TestTraversalAndLists(); TestPrePhysicsExtension(); TestFlagTable();
        TestMasksAndPause(); TestSourceAliveAndForeign(); TestCallbackFlagsAndAppend();
        TestCallbackGuardsAndExceptions(); TestFailuresAndLimits(); TestLegacyKillChild(); TestNativeOffsetsAndNestedLegacy(); TestAdditionalMutationBoundaries();
        TestDestructionBudgetBoundaries();
        TestServiceFreeReentry();
        TestEndSampleFaultReporting();
    } catch (const std::exception& error) {
        ++failures; std::cerr << "UNEXPECTED TEST EXCEPTION: " << error.what() << '\n';
    } catch (...) { ++failures; std::cerr << "UNEXPECTED NONSTANDARD TEST EXCEPTION\n"; }
    std::cout << "Native authored Task runtime: " << checks << " checks, " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}
