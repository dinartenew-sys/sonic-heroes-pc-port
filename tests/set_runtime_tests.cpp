#include "port/set_runtime.hpp"
#include "set_runtime_expected.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>
#ifdef _DEBUG
#include <crtdbg.h>
#endif

namespace allocation_fault {
// This translation unit's refusal is scoped to one public operation. Every
// successful scalar allocation is real CRT storage, paired with the same free.
thread_local bool enabled = false;
thread_local std::size_t remaining = 0, refusals = 0;
bool Refuse() noexcept {
    if (!enabled) return false;
    if (remaining != 0) { --remaining; return false; }
    enabled = false; ++refusals; return true;
}
struct Scope {
    explicit Scope(std::size_t allowed) { remaining=allowed; enabled=true; }
    ~Scope() { enabled=false; }
};
} // namespace allocation_fault
void* operator new(std::size_t size) {
    if (allocation_fault::Refuse()) throw std::bad_alloc();
    if (void* value=std::malloc(size==0?1:size)) return value;
    throw std::bad_alloc();
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void* value) noexcept { std::free(value); }
void operator delete[](void* value) noexcept { std::free(value); }
void operator delete(void* value,std::size_t) noexcept { std::free(value); }
void operator delete[](void* value,std::size_t) noexcept { std::free(value); }

namespace {
namespace sr = port::set_runtime;
namespace tr = port::tasks;
using Bytes = std::vector<std::uint8_t>;
constexpr sr::SlotId first = 499, last = 2047, hidden = 17;
constexpr std::uint8_t communication = 0x91;
std::size_t checks = 0, failures = 0;

void Check(bool condition, const std::string& label) {
    ++checks;
    if (!condition) { ++failures; std::cerr << "FAIL: " << label << '\n'; }
}
template <class T> void Okay(const T& result, const std::string& label) {
    Check(static_cast<bool>(result), label);
}
void Word(Bytes& bytes, std::size_t offset, std::uint32_t value) {
    for (std::size_t part = 0; part < 4; ++part)
        bytes.at(offset + part) = static_cast<std::uint8_t>(value >> ((3 - part) * 8));
}
void Float(Bytes& bytes, std::size_t offset, float value) {
    std::uint32_t bits = 0; std::memcpy(&bits, &value, sizeof(bits)); Word(bytes, offset, bits);
}
std::uint32_t Bits(std::int32_t value) {
    std::uint32_t bits = 0; std::memcpy(&bits, &value, sizeof(bits)); return bits;
}
bool Equal(sr::Vec3 a, sr::Vec3 b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
bool Equal(sr::Angles a, sr::Angles b) { return a.x == b.x && a.y == b.y && a.z == b.z; }
void PutSlot(Bytes& bytes, sr::SlotId slot, std::uint32_t flags,
             sr::Vec3 position, std::uint32_t y_angle, std::uint8_t range,
             std::uint8_t list, std::uint8_t type, std::uint8_t id = communication) {
    const auto base = static_cast<std::size_t>(slot) * port::set_layout::kSlotBytes;
    Float(bytes, base, position.x); Float(bytes, base + 4, position.y); Float(bytes, base + 8, position.z);
    Word(bytes, base + 0x0c, 0xffff8000u); Word(bytes, base + 0x10, y_angle); Word(bytes, base + 0x14, 0x12345678u);
    Word(bytes, base + 0x18, flags); Word(bytes, base + 0x1c, 0x10203040u);
    Word(bytes, base + 0x20, 0x55667788u); Word(bytes, base + 0x24, 0xabcdef01u);
    bytes[base + 0x28] = list; bytes[base + 0x29] = type;
    bytes[base + 0x2a] = id; bytes[base + 0x2b] = range; Word(bytes, base + 0x2c, 0);
}
Bytes Fixture(std::uint32_t flags = 1, std::uint32_t y_angle = 0) {
    Bytes bytes(port::set_layout::kMiscOffset + 2 * port::set_layout::kMiscRecordBytes, 0);
    // The inactive opaque record is not consumed, and must never stop sparse scanning.
    Word(bytes, 0, 0x7fc00000u); Word(bytes, 0x2c, 0xffffffffu);
    PutSlot(bytes, first, flags, {10, 20, 30}, y_angle, 0, 0, 3);
    PutSlot(bytes, last, 1, {0, 0, 0}, 0, 255, 2, 0);
    PutSlot(bytes, hidden, 1, {2, 4, 6}, 0, 3, 0, 0);
    for (std::size_t i = 0; i < 2 * port::set_layout::kMiscRecordBytes; ++i)
        bytes[port::set_layout::kMiscOffset + i] = static_cast<std::uint8_t>(i + 0x20);
    Word(bytes, static_cast<std::size_t>(first) * port::set_layout::kSlotBytes + 0x2c, 1);
    return bytes;
}
sr::RangeInputs Inputs() {
    sr::RangeInputs inputs;
    for (auto& player : inputs.history) for (auto& point : player) point = {50000, 0, 0};
    inputs.teams[0] = {2, {7, 3, 5}}; inputs.teams[1] = {1, {1, 6, 2}};
    inputs.history_heads[5] = 9; inputs.history[5][9] = {10, 20, 30};
    inputs.history_heads[6] = 255; inputs.reference_position = {13, 24, 35};
    return inputs;
}
std::unique_ptr<sr::StageSetRuntime> Load(Bytes bytes = Fixture(), sr::RangeInputs inputs = Inputs(), sr::Config config = {}) {
    auto loaded = sr::StageSetRuntime::ReadMemory(bytes.data(), bytes.size(), inputs, config);
    Okay(loaded, "Authored raw SET parsed into owned lifecycle context");
    if (!loaded) throw std::runtime_error(loaded.detail);
    return std::move(loaded.runtime);
}
sr::RecordSnapshot Record(sr::StageSetRuntime& stage, sr::SlotId slot = first) {
    auto result = stage.Inspect(slot); Okay(result, "Record snapshot available");
    if (!result) throw std::runtime_error("Record snapshot failed");
    return result.value;
}
sr::RuntimeSnapshot State(sr::StageSetRuntime& stage) {
    auto result = stage.Snapshot(); Okay(result, "Runtime snapshot available");
    if (!result) throw std::runtime_error("Runtime snapshot failed");
    return result.value;
}
bool SameUnbound(const sr::RecordSnapshot& a, const sr::RecordSnapshot& b) {
    return a.serialized_bytes == b.serialized_bytes && a.serialized_present == b.serialized_present &&
        a.condition_words == b.condition_words && a.original_work_bytes == b.original_work_bytes &&
        a.task_live == b.task_live && a.reserved == b.reserved && a.source_associated == b.source_associated &&
        a.source_association_stale == b.source_association_stale && a.binding_generation == b.binding_generation &&
        a.task == b.task && a.sample2.has_value() == b.sample2.has_value();
}
void List(sr::StageSetRuntime& stage, std::initializer_list<sr::SlotId> expected,
          const std::string& label) {
    const auto result = stage.RebuildCommunication(communication); Okay(result, label + " rebuild");
    bool matches = result && result.list.ok && result.list.entries.size() == expected.size();
    std::vector<sr::SlotId> slots(expected);
    if (matches) for (std::size_t i = 0; i < slots.size(); ++i) {
        const auto& entry = result.list.entries[i];
        matches = matches && entry.slot == slots[i] &&
            entry.previous == (i == 0 ? port::set_communication::kNoSlot : slots[i - 1]) &&
            entry.next == (i + 1 == slots.size() ? port::set_communication::kNoSlot : slots[i + 1]);
    }
    matches = matches && result.list.head == (slots.empty() ? port::set_communication::kNoSlot : slots.front()) &&
        result.list.tail == (slots.empty() ? port::set_communication::kNoSlot : slots.back());
    Check(matches, label + " ordered slot membership and links");
}
// Deterministic refusal/counts only. Successful storage AND all timing calls
// delegate to production aligned CRT/QPC services. No console symbol is supplied.
class NativeServices final : public tr::Services {
public:
    NativeServices() : backing_(tr::MakeHostServices()) {}
    void* Allocate(std::size_t bytes, std::size_t alignment) noexcept override {
        ++attempts;
        if (deny_next) { deny_next = false; return nullptr; }
        void* storage = backing_->Allocate(bytes, alignment);
        if (!storage) return nullptr;
        try { live_.insert(storage); } catch (...) { backing_->Free(storage); return nullptr; }
        ++allocations;
        if (after_allocate) { try { after_allocate(); } catch (...) { hook_failed=true; } }
        return storage;
    }
    void Free(void* storage) noexcept override {
        if (!storage) return;
        if (live_.erase(storage) != 1) { ++invalid_frees; return; }
        ++frees; backing_->Free(storage);
        if (after_free) { try { after_free(); } catch (...) { hook_failed = true; } }
    }
    tr::ClockSample Sample() noexcept override { ++samples; return backing_->Sample(); }
    std::size_t Outstanding() const noexcept { return live_.size(); }
    std::size_t attempts = 0, allocations = 0, frees = 0, invalid_frees = 0, samples = 0;
    bool deny_next = false, hook_failed = false;
    std::function<void()> after_free;
    std::function<void()> after_allocate;
private:
    std::shared_ptr<tr::Services> backing_;
    std::unordered_set<void*> live_;
};
struct NativeRun {
    std::shared_ptr<NativeServices> memory = std::make_shared<NativeServices>();
    tr::TaskRuntime tasks;
    explicit NativeRun(tr::RuntimeConfig config = {}) : tasks(WithServices(std::move(config), memory)) {
        Okay(tasks.Initialize(), "Real native task roots initialized");
    }
    static tr::RuntimeConfig WithServices(tr::RuntimeConfig config, const std::shared_ptr<NativeServices>& memory) {
        config.services = memory; return config;
    }
    void Close() {
        Okay(tasks.Shutdown(), "Native task storage shut down");
        Check(memory->Outstanding() == 0 && memory->allocations == memory->frees && memory->invalid_frees == 0,
              "Actual aligned native allocations balanced exactly");
    }
};

struct TemporaryLayout {
    std::filesystem::path path = std::filesystem::temp_directory_path() /
        ("heroes-authored-set-runtime-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
    void Write(const Bytes& bytes) const {
        std::ofstream file(path, std::ios::binary);
        file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        file.close();
        if (!file) throw std::runtime_error("Fixture write failed");
    }
    ~TemporaryLayout() { std::error_code error; std::filesystem::remove(path, error); }
};

void ParsingAndOwnership() {
    auto bytes = Fixture(); auto inputs = Inputs();
    const auto parsed = port::set_layout::ReadMemory(bytes.data(), bytes.size());
    Check(parsed.ok && parsed.layout.objects.size() == 2 && parsed.layout.objects[0].slot_index == first &&
          parsed.layout.objects[1].slot_index == last, "Real parser retains sparse serialized objects 499 and2047");
    auto stage = Load(bytes, inputs);
    const auto before = Record(*stage);
    Check(before.serialized_present && before.condition_words == std::array<std::uint32_t,4>{1,0x10203040u,0x55667788u,0xabcdef01u},
          "Raw big-endian condition words interpreted without type-to-behavior mapping");
    Check(before.communication_id == communication && before.range == 0 && before.misc_index == 1,
          "Communication, range and misc reference decoded from raw SET");
    const auto opaque = Record(*stage, 0);
    Check(!opaque.serialized_present && opaque.serialized_bytes[0] == 0x7f && opaque.serialized_bytes[1] == 0xc0 &&
          opaque.serialized_bytes[0x2c] == 0xff, "Unrequested opaque inactive record preserved");
    Check(!Record(*stage, hidden).serialized_present && Record(*stage, hidden).condition_words[0] == 1,
          "Zero list/type record keeps independent runtime membership bit1");
    List(*stage, {hidden, first, last}, "Initial communication");
    bytes.assign(1, 0); inputs.history[5][9] = {50000,0,0}; inputs.reference_position = {-1,-1,-1};
    Check(Record(*stage).serialized_bytes == before.serialized_bytes, "Context owns bytes after caller mutation");
    const auto history = stage->PlayerPositionHistory(5,0);
    Check(history && Equal(history.value, {10,20,30}), "Context owns full player-history input");
    NativeRun native;
    Check(State(*stage).live_tasks == 0 && native.tasks.Snapshot().object_count == 12,
          "Loading membership never automatically instantiates Sample2");
    const auto zero = stage->CreateSample2(native.tasks, native.tasks.Root(tr::RootId::L00), hidden);
    Okay(zero, "Explicit Sample2 selection accepts condition1 zero-list/type slot");
    const auto zero_record = Record(*stage, hidden);
    Check(zero_record.task_live && zero_record.source_associated && zero_record.sample2 &&
          Equal(zero_record.sample2->position, {2,4,6}), "Explicit host factory uses selected slot placement");
    Okay(native.tasks.DestroySubtree(zero.handle), "Zero-list/type native task destroyed");
    const auto active = stage->CreateSample2(native.tasks, native.tasks.Root(tr::RootId::L00), first);
    Okay(active, "Explicit Sample2 selection accepts parser object id3");
    const auto initial = Record(*stage);
    Check(initial.sample2 && Equal(initial.sample2->position,{10,20,30}) &&
          Bits(initial.sample2->angles.x) == 0xffff8000u && Bits(initial.sample2->angles.z) == 0x12345678u,
          "Construction copies all position and angle fields");
    auto snapshot = stage->RebuildCommunication(communication); Okay(snapshot, "Value communication snapshot retained");
    Okay(stage->SetConditionBits(last,0,1), "Separate slot membership removed");
    Check(snapshot.list.entries.size() == 3 && snapshot.list.entries.back().slot == last,
          "Earlier communication snapshot survives later mutation");
    native.Close();
    Check(State(*stage).live_tasks == 0 && !Record(*stage).task_live, "Runtime destruction releases SET lease");

    TemporaryLayout file;
    const auto file_bytes = Fixture();
    file.Write(file_bytes);
    const auto from_file = sr::StageSetRuntime::ReadFile(file.path,Inputs());
    Check(from_file && Record(*from_file.runtime).serialized_bytes == before.serialized_bytes,
          "Real file-reader path agrees with memory parser on authored bytes");
    const auto malformed = sr::StageSetRuntime::ReadMemory(file_bytes.data(),port::set_layout::kMiscOffset - 1,Inputs());
    Check(!malformed && !malformed.runtime && malformed.status.error == sr::Error::ParseFailure,
          "Malformed raw SET returns visible parse failure without context");
}

void LifecycleFlagsAndWork() {
    const Bytes work{0x00,0x80,0xff,0x42,0x13};
    for (const auto& row : set_runtime_expectations::lifecycle_flags) {
        for (const std::int32_t mode : {0,1,2,-1}) {
            auto stage = Load(Fixture(row.initial)); NativeRun native;
            Okay(stage->SetDestructionMode(mode), "Source destruction mode selected");
            Okay(stage->WriteOriginalWork(first,work.data(),work.size()), "Owned scalar work installed");
            auto owned_work = stage->ReadOriginalWork(first); Okay(owned_work,"Work snapshot read");
            if (owned_work) owned_work.value[0] = 0x99;
            Check(stage->ReadOriginalWork(first).value == work, "Work reads return independent value copies");
            const auto made = stage->CreateSample2(native.tasks,native.tasks.Root(tr::RootId::L00),first); Okay(made,"Flag row bound");
            const auto bound = Record(*stage);
            Check(bound.condition_words[0] == row.after_bind && bound.source_associated && bound.task_live,
                  "SetInit sets2 clears4 and publishes source association");
            Check(stage->WriteOriginalWork(first,work.data(),work.size()).error == sr::Error::Occupied &&
                  stage->ClearOriginalWork(first).error == sr::Error::Occupied,
                  "Bound task forbids replacing or clearing owned work");
            const auto duplicate = stage->CreateSample2(native.tasks,native.tasks.Root(tr::RootId::L01),first);
            Check(!duplicate && duplicate.status.error == sr::Error::Occupied,
                  "Duplicate factory cannot take live ownership lease");
            Okay(native.tasks.DestroySubtree(made.handle), "Ordinary task destruction executes SetDestroy");
            const auto destroyed = Record(*stage);
            Check(destroyed.condition_words[0] == (mode == 1 ? row.after_destroy_mode1 : row.after_destroy_mode0),
                  "Ordinary SetDestroy literal condition row");
            const bool releases_work = mode == 1 || (row.initial & 0x10u) != 0;
            Check(!destroyed.task_live && !destroyed.source_associated && !destroyed.source_association_stale &&
                  destroyed.original_work_bytes == (releases_work ? 0 : work.size()),
                  "Mode equality and bit0x10 determine remaining owned work");
            Check(destroyed.condition_words[1] == 0x10203040u && destroyed.condition_words[2] == 0x55667788u &&
                  destroyed.condition_words[3] == 0xabcdef01u, "Lifecycle preserves other three condition words");
            Check(State(*stage).work_bytes == (releases_work ? 0 : work.size()), "Native work ledger follows source ownership");
            Okay(stage->ClearOriginalWork(first), "Remaining work cleanup is repeatable");
            Okay(stage->ClearOriginalWork(first), "Repeated work cleanup succeeds");
            native.Close();
        }
        auto stage = Load(Fixture(row.initial)); NativeRun native;
        Okay(stage->WriteOriginalWork(first,work.data(),work.size()), "SetEnd owned work installed");
        const auto made = stage->CreateSample2(native.tasks,native.tasks.Root(tr::RootId::L00),first); Okay(made,"SetEnd row bound");
        auto prior_list = stage->RebuildCommunication(communication); Okay(prior_list,"Pre-End list snapshot");
        const auto ended = stage->SetEnd(first); Okay(ended,"Literal SetEnd executed");
        const auto after = Record(*stage);
        Check(ended.state_committed && after.condition_words[0] == row.after_end && after.original_work_bytes == 0 &&
              !after.source_associated && after.task_live && native.tasks.Inspect(made.handle).has_value(),
              "SetEnd clears membership/association/work but retains living native task");
        List(*stage,{hidden,last},"Post-End communication");
        Check(prior_list.list.entries.size() == 3, "Pre-End communication value retains old membership");
        Okay(stage->SetConditionBits(first,1),"Membership explicitly restored after End");
        const auto rebound = stage->CreateSample2(native.tasks,native.tasks.Root(tr::RootId::L00),first);
        Check(!rebound && rebound.status.error == sr::Error::Occupied, "End lease prevents rebinding until old task dies");
        Okay(stage->SetEnd(first), "Repeated SetEnd remains valid while lease lives");
        Okay(native.tasks.DestroySubtree(made.handle),"Ended native task destroyed once");
        Check(!Record(*stage).task_live && State(*stage).work_bytes == 0, "Ended task destruction releases lease without double free");
        Okay(stage->SetConditionBits(first,1),"Membership restored for new generation");
        const auto next = stage->CreateSample2(native.tasks,native.tasks.Root(tr::RootId::L00),first); Okay(next,"Rebind after actual native destruction");
        Check(next.handle != made.handle && Record(*stage).binding_generation > after.binding_generation,
              "Rebinding uses fresh native identity and binding generation");
        Check(!native.tasks.RequestKill(made.handle), "Stale native handle cannot kill replacement");
        native.Close();
    }
}

void RangesAndHistory() {
    auto stage = Load();
    auto inputs = Inputs();
    auto range = [&](sr::Vec3 position, bool normal_out, bool strict_out, const char* label) {
        inputs.history[5][9] = position; Okay(stage->SetRangeInputs(inputs),std::string(label)+" inputs");
        const auto normal = stage->CheckRangeOut(first); const auto strict = stage->CheckRangeOutWithoutIgnoreRangeFlag(first);
        Check(normal && normal.value == normal_out && strict && strict.value == strict_out,label);
    };
    range({10,20,30},false,false,"Range0 exact origin is inside both variants");
    range({110,20,30},false,true,"Normal range0 inclusive100 boundary versus WithoutIgnore zero radius");
    range({110.125f,20,30},true,true,"Just outside normal100 boundary is out");
    range({70,100,30},false,true,"Literal three-dimensional squared-distance100 boundary");
    range({70,100,30.125f},true,true,"Nonzero third component moves past inclusive boundary");
    Okay(stage->SetConditionBits(first,0x400),"Ignore-range condition set");
    range({50000,0,0},false,true,"Normal bit0x400 bypass does not affect WithoutIgnore variant");
    Okay(stage->SetConditionBits(first,0,0x400),"Ignore-range condition cleared");
    inputs.multiplayer = true; inputs.history[5][9] = {50000,0,0}; inputs.history[6][255] = {10,20,30};
    Okay(stage->SetRangeInputs(inputs),"Second selected team leader input");
    Check(!stage->CheckRangeOut(first).value && !stage->CheckRangeOutWithoutIgnoreRangeFlag(first).value,
          "Second team selected leader keeps object in range");
    inputs.multiplayer = false; Okay(stage->SetRangeInputs(inputs),"Single-team mode restored");
    Check(stage->CheckRangeOut(first).value, "Single-team mode ignores second team near position");
    inputs = Inputs(); inputs.history_heads[5] = 0; inputs.history[5][0] = {1,2,3}; inputs.history[5][255] = {4,5,6};
    Okay(stage->SetRangeInputs(inputs),"History head wrap inputs");
    Check(Equal(stage->PlayerPositionHistory(5,0).value,{1,2,3}) &&
          Equal(stage->PlayerPositionHistory(5,1).value,{4,5,6}), "History unsigned8 subtraction wraps from head0 to255");
    Check(!stage->PlayerPositionHistory(8,0), "Out-of-range player index rejected visibly");
    inputs = Inputs(); inputs.history[5][9] = {25600,0,0}; Okay(stage->SetRangeInputs(inputs),"Range255 boundary input");
    Check(!stage->CheckRangeOut(last).value && stage->CheckRangeOutWithoutIgnoreRangeFlag(last).value,
          "Range255 normal radius25600 and WithoutIgnore radius25500 differ");
    inputs.history[5][9] = {25500,0,0}; Okay(stage->SetRangeInputs(inputs),"WithoutIgnore255 boundary");
    Check(!stage->CheckRangeOutWithoutIgnoreRangeFlag(last).value, "WithoutIgnore255 boundary is inclusive");
    inputs.history[5][9] = {25600.125f,0,0}; Okay(stage->SetRangeInputs(inputs),"Range255 just outside input");
    Check(stage->CheckRangeOut(last).value, "Range255 just outside is out");
    inputs = Inputs(); inputs.history[5][9] = {3,4,0}; Okay(stage->SetRangeInputs(inputs),"Squared helper point input");
    Check(!stage->CheckRangeOut2({0,0,0},25).value && stage->CheckRangeOut2({0,0,0},24).value,
          "Explicit helper consumes caller squared radius with inclusive comparison");
    const auto saved_history = stage->PlayerPositionHistory(5,0).value;
    auto invalid = inputs; invalid.teams[0].leader_index = 3;
    Check(!stage->SetRangeInputs(invalid) && Equal(stage->PlayerPositionHistory(5,0).value,saved_history),
          "Invalid leader rejected before replacing input snapshot");
    invalid = inputs; invalid.teams[0].members[2] = 8;
    Check(!stage->SetRangeInputs(invalid), "Selected player index8 rejected");
    invalid = inputs; invalid.history[5][9].x = (std::numeric_limits<float>::quiet_NaN)();
    Check(!stage->SetRangeInputs(invalid), "Nonfinite consumed player position rejected");
    invalid = inputs; invalid.reference_position.z = (std::numeric_limits<float>::infinity)();
    Check(!stage->SetRangeInputs(invalid), "Nonfinite Sample2 reference input rejected");
    invalid = inputs; invalid.history[0][123].z = (std::numeric_limits<float>::quiet_NaN)();
    Check(!stage->SetRangeInputs(invalid), "Owned inactive history entries also require finite snapshots");
    invalid = inputs; invalid.teams[1].leader_index=255; invalid.teams[1].members={255,255,255};
    Okay(stage->SetRangeInputs(invalid),"Dormant second team selection ignored in single-team mode");
    invalid.multiplayer=true;
    Check(!stage->SetRangeInputs(invalid),"Second team selection validated when multiplayer becomes active");
    Okay(stage->SetRangeInputs(inputs),"Valid owned inputs restored");
    Check(stage->CheckRangeOut2({0,0,0},-1) && stage->CheckRangeOut2({0,0,0},-1).value,
          "Finite negative squared radius preserves literal source out classification");
    Check(!stage->CheckRangeOut2({0,0,0},(std::numeric_limits<float>::infinity)()) &&
          !stage->CheckRangeOut2({(std::numeric_limits<float>::quiet_NaN)(),0,0},25),
          "Invalid explicit squared helper arguments fail visibly");
    inputs.history[5][9] = {4096,1,1}; Okay(stage->SetRangeInputs(inputs),"Float32 association input");
    Check(!stage->CheckRangeOut2({0,0,0},16777216.0f).value,
          "Source z*z+(x*x+y*y) rounds two small squares independently at2^24");
    const auto must = stage->CheckMustKill(first); Check(must && !must.value, "Initial must-kill bit4 clear");
    Okay(stage->SetConditionBits(first,4),"Must-kill bit set"); Check(stage->CheckMustKill(first).value,"Must-kill observes bit4");
    const auto before = Record(*stage); const auto edit = stage->OnEdit(first);
    Check(edit && edit.value == 0 && stage->EditOnChange(first) && SameUnbound(before,Record(*stage)),
          "Source OnEdit stays zero and EditOnChange is dormant");
}

void ExecutionAndDeferredKill() {
    for (const auto& row : set_runtime_expectations::angle_bits) {
        auto stage = Load(Fixture(1,row.initial)); NativeRun native;
        const auto made = stage->CreateSample2(native.tasks,native.tasks.Root(tr::RootId::L00),first); Okay(made,"Angle row instantiated");
        const auto before = Record(*stage);
        const auto one = native.tasks.Run(tr::Pass::Exec); Okay(one,"Real task Exec first pass");
        Check(one.timing_available && native.memory->samples >= 2,"Exec profiles through actual Windows QPC");
        auto after = Record(*stage);
        Check(after.sample2 && Bits(after.sample2->angles.y) == row.after_one && after.sample2->exec_calls == 1,
              "Sample2 first Exec matches literal modulo32 angle result");
        Check(after.sample2 && before.sample2 && Equal(after.sample2->position,before.sample2->position) &&
              after.sample2->angles.x == before.sample2->angles.x && after.sample2->angles.z == before.sample2->angles.z &&
              after.sample2->observed_discarded_delta && Equal(*after.sample2->observed_discarded_delta,{3,4,5}),
              "Exec preserves placement/other angles and exposes unused source subtraction");
        for (std::size_t pass = 1; pass < 600; ++pass) Okay(native.tasks.Run(tr::Pass::Exec),"Sample2 repeated Exec");
        after = Record(*stage);
        Check(after.sample2 && Bits(after.sample2->angles.y) == row.after_600 && after.sample2->exec_calls == 600,
              "Sample2 600-pass angle matches independent literal overflow expectation");
        for (const auto pass : {tr::Pass::Disp,tr::Pass::TDisp,tr::Pass::PDisp,tr::Pass::ImmAftSetRaster})
            Okay(native.tasks.Run(pass),"Non-Exec pass dispatch");
        const auto nonexec = Record(*stage);
        Check(nonexec.sample2 && nonexec.sample2->exec_calls == 600 &&
              Bits(nonexec.sample2->angles.y) == row.after_600,"Dormant rendering callbacks do not advance Sample2 Exec");
        native.Close();
    }
    for (const bool kill_bit : {false,true}) {
        auto stage = Load(); NativeRun native;
        const auto made = stage->CreateSample2(native.tasks,native.tasks.Root(tr::RootId::L00),first); Okay(made,"Deferred-kill task instantiated");
        if (kill_bit) Okay(stage->SetConditionBits(first,4),"Authored SET kill condition set");
        else { auto inputs=Inputs(); inputs.history[5][9]={50000,0,0}; Okay(stage->SetRangeInputs(inputs),"Authored range-out input set"); }
        const auto frees_before = native.memory->frees;
        Okay(native.tasks.Run(tr::Pass::Exec),"First Exec requests deferred task kill");
        const auto marked = Record(*stage); const auto native_marked=native.tasks.Inspect(made.handle);
        Check(marked.task_live && marked.sample2 && marked.sample2->exec_calls == 1 &&
              Bits(marked.sample2->angles.y) == 0 && native_marked && (native_marked->signals & 1) != 0 &&
              native.memory->frees == frees_before,"First out-of-range/kill Exec retains storage and angle");
        Okay(native.tasks.Run(tr::Pass::Exec),"Following sweep destroys deferred-kill task");
        const auto dead = Record(*stage);
        Check(!dead.task_live && !dead.source_associated && !dead.sample2 && !native.tasks.Inspect(made.handle) &&
              native.memory->frees == frees_before + 1 && dead.condition_words[0] == 1,
              "Next native sweep runs destructor, unbinds and clears source2/4 exactly once");
        native.Close();
    }
}

void FailuresGuardsAndLifetimes() {
    const Bytes work{0x21,0x43,0x65,0x87};
    auto stage = Load(Fixture(0x15)); NativeRun native;
    Okay(stage->WriteOriginalWork(first,work.data(),work.size()),"Rollback work installed");
    const auto before = Record(*stage); const auto list_before = stage->RebuildCommunication(communication);
    native.memory->deny_next = true;
    const auto denied = stage->CreateSample2(native.tasks,native.tasks.Root(tr::RootId::L00),first);
    Check(!denied && denied.status.error == sr::Error::TaskFailure && denied.status.task_error == tr::Error::AllocationFailure,
          "Real native allocator refusal propagates exact TaskRuntime failure");
    Check(SameUnbound(before,Record(*stage)) && stage->ReadOriginalWork(first).value == work &&
          State(*stage).reserved_slots == 0 && stage->RebuildCommunication(communication).list.entries.size() == list_before.list.entries.size(),
          "Failed allocation restores flags, association, work, lease and communication");
    const auto invalid = stage->CreateSample2(native.tasks,{},first);
    Check(!invalid && SameUnbound(before,Record(*stage)),"Invalid parent failure is transactional");
    NativeRun foreign;
    const auto wrong = stage->CreateSample2(native.tasks,foreign.tasks.Root(tr::RootId::L00),first);
    Check(!wrong && SameUnbound(before,Record(*stage)),"Foreign runtime parent failure is transactional");
    const auto invalid_slot=stage->CreateSample2(native.tasks,native.tasks.Root(tr::RootId::L00),static_cast<sr::SlotId>(2048));
    Check(!invalid_slot && invalid_slot.status.error == sr::Error::InvalidSlot,"Slot2048 cannot access outside fixed table");
    Okay(stage->SetConditionBits(first,0,1),"Eligibility cleared independently");
    const auto ineligible=stage->CreateSample2(native.tasks,native.tasks.Root(tr::RootId::L00),first);
    Check(!ineligible && ineligible.status.error == sr::Error::NotEligible,"Serialized object id never substitutes for condition1 eligibility");
    Okay(stage->SetConditionBits(first,1),"Eligibility restored");
    const auto made=stage->CreateSample2(native.tasks,native.tasks.Root(tr::RootId::L00),first); Okay(made,"Retry succeeds after reachable native failures");
    Okay(stage->SetSourceGuards({false,true}),"Generator source guard disabled");
    const auto pre_end=Record(*stage); const auto unavailable=stage->SetEnd(first);
    Check(!unavailable && !unavailable.state_committed && SameUnbound(pre_end,Record(*stage)),
          "SetEnd missing generator fails before source mutation");
    Okay(native.tasks.DestroySubtree(made.handle),"Destruction while source guard disabled");
    const auto stale=Record(*stage);
    Check(!stale.task_live && stale.source_associated && stale.source_association_stale &&
          stale.condition_words[0] == pre_end.condition_words[0] && stale.original_work_bytes == work.size(),
          "Disabled source guards preserve logical stale association but release native lease");
    Okay(stage->SetSourceGuards({true,true}),"Source guards restored");
    const auto rebound=stage->CreateSample2(native.tasks,native.tasks.Root(tr::RootId::L00),first); Okay(rebound,"Explicit rebind replaces stale source association");
    Okay(stage->SetSourceGuards({true,false}),"Only set-buffer source guard disabled");
    const auto ended=stage->SetEnd(first); Okay(ended,"SetEnd source path with unavailable buffer");
    const auto after_end=Record(*stage);
    Check(after_end.task_live && after_end.source_associated && (after_end.condition_words[0]&1)==0 &&
          (after_end.condition_words[0]&2)!=0 && after_end.original_work_bytes==0,
          "Buffer-disabled End skips SetDestroy but clears1/freeswork and keeps native task");
    List(*stage,{hidden,last},"Buffer-disabled End communication");
    native.Close(); foreign.Close();

    for (const bool node_limit : {false,true}) {
        tr::RuntimeConfig config; if (node_limit) config.max_nodes=12; else config.max_depth=2;
        NativeRun limited(config); auto candidate=Load(Fixture(0x15));
        Okay(candidate->WriteOriginalWork(first,work.data(),work.size()),"Limited runtime candidate work");
        const auto initial=Record(*candidate);
        const auto refusal=candidate->CreateSample2(limited.tasks,limited.tasks.Root(tr::RootId::L00),first);
        Check(!refusal && refusal.status.error==sr::Error::TaskFailure &&
              refusal.status.task_error==(node_limit?tr::Error::NodeLimit:tr::Error::DepthLimit) &&
              SameUnbound(initial,Record(*candidate)),"Node/depth native publication precondition leaves SET state exact");
        limited.Close();
    }
    auto opaque_bytes=Fixture();
    Word(opaque_bytes,static_cast<std::size_t>(hidden)*port::set_layout::kSlotBytes,0x7fc00000u);
    auto opaque_stage=Load(opaque_bytes); NativeRun opaque_native;
    Okay(opaque_stage->SetConditionBits(hidden,0x400),"Opaque placement range bypass set");
    Check(opaque_stage->CheckRangeOut(hidden) && !opaque_stage->CheckRangeOut(hidden).value &&
          !opaque_stage->CheckRangeOutWithoutIgnoreRangeFlag(hidden),
          "Normal source bypass precedes opaque placement validation while WithoutIgnore consumes it");
    const auto bad_placement=opaque_stage->CreateSample2(opaque_native.tasks,opaque_native.tasks.Root(tr::RootId::L00),hidden);
    Check(!bad_placement && bad_placement.status.error==sr::Error::NonFinitePlacement &&
          !Record(*opaque_stage,hidden).task_live,"Opaque inactive placement becomes validated only when explicitly consumed");
    opaque_native.Close();

    sr::Config work_limits; work_limits.max_work_bytes_per_slot=4; work_limits.max_total_work_bytes=6;
    auto bounded=Load(Fixture(),Inputs(),work_limits);
    Check(!bounded->WriteOriginalWork(first,nullptr,4),"Nonempty null work rejected");
    Okay(bounded->WriteOriginalWork(first,work.data(),4),"Work at per-slot byte limit accepted");
    Check(!bounded->WriteOriginalWork(last,work.data(),4) && State(*bounded).work_bytes==4,
          "Total work budget refuses second allocation transactionally");
    const Bytes large{1,2,3,4,5};
    Check(!bounded->WriteOriginalWork(first,large.data(),large.size()) && bounded->ReadOriginalWork(first).value==work,
          "Oversize replacement preserves existing owned work");
    Okay(bounded->ClearOriginalWork(first),"Bounded work released");
    Check(State(*bounded).work_allocations==0 && State(*bounded).work_bytes==0,"Owned work ledger returns to zero");

    auto shared_memory=std::make_shared<NativeServices>();
    {
        tr::RuntimeConfig config; config.services=shared_memory; tr::TaskRuntime task_owner(config);
        Okay(task_owner.Initialize(),"Facade-first lifetime native roots initialized");
        auto facade=Load(); Okay(facade->WriteOriginalWork(first,work.data(),work.size()),"Facade-first retained work");
        const auto child=facade->CreateSample2(task_owner,task_owner.Root(tr::RootId::L00),first); Okay(child,"Facade-first native task bound");
        facade.reset();
        Okay(task_owner.Run(tr::Pass::Exec),"Task executes after caller SET facade destroyed");
        Okay(task_owner.Shutdown(),"Task-owned state and retained work released after facade destruction");
    }
    Check(shared_memory->Outstanding()==0 && shared_memory->allocations==shared_memory->frees && shared_memory->invalid_frees==0,
          "Facade-first destruction balances actual native storage");
    auto surviving=Load(); auto dying_memory=std::make_shared<NativeServices>();
    {
        tr::RuntimeConfig config; config.services=dying_memory; tr::TaskRuntime dying(config); Okay(dying.Initialize(),"Runtime-first native roots initialized");
        const auto child=surviving->CreateSample2(dying,dying.Root(tr::RootId::L00),first); Okay(child,"Runtime-first task bound");
    }
    Check(!Record(*surviving).task_live && !Record(*surviving).source_associated && dying_memory->Outstanding()==0,
          "TaskRuntime destruction before facade unbinds without borrowed runtime pointer");
    surviving.reset();

    auto left=Load(),right=Load(); NativeRun shared_native;
    const auto left_task=left->CreateSample2(shared_native.tasks,shared_native.tasks.Root(tr::RootId::L00),first);
    const auto right_task=right->CreateSample2(shared_native.tasks,shared_native.tasks.Root(tr::RootId::L01),first);
    Check(left_task && right_task && left_task.handle!=right_task.handle,"Independent contexts can own the same slot number in one TaskRuntime");
    Okay(left->SetConditionBits(first,4),"One context kill flag selected");
    Okay(shared_native.tasks.Run(tr::Pass::Exec),"Two independent contexts dispatched");
    Check(Record(*left).sample2 && Bits(Record(*left).sample2->angles.y)==0 &&
          Record(*right).sample2 && Bits(Record(*right).sample2->angles.y)==0x38e,
          "One context kill flag does not leak into another context at the same slot");
    Okay(shared_native.tasks.Run(tr::Pass::Exec),"Independent context deferred kill sweep");
    Check(!Record(*left).task_live && Record(*right).task_live,"One context destructor cannot clear another ownership lease");
    shared_native.Close();

    auto threaded=Load(); sr::Status thread_status; sr::Query<sr::RecordSnapshot> thread_query;
    std::thread foreign_thread([&] { thread_status=threaded->SetConditionBits(first,4); thread_query=threaded->Inspect(first); });
    foreign_thread.join();
    Check(thread_status.error==sr::Error::WrongThread && thread_query.status.error==sr::Error::WrongThread &&
          Record(*threaded).condition_words[0]==1,"Wrong-thread operations fail visibly before context mutation");

    auto guarded=Load(); NativeRun guard_native; sr::Status nested_status; sr::Query<sr::RecordSnapshot> nested_query;
    guard_native.memory->after_allocate=[&] { nested_status=guarded->SetConditionBits(first,4); nested_query=guarded->Inspect(first); };
    const auto guarded_task=guarded->CreateSample2(guard_native.tasks,guard_native.tasks.Root(tr::RootId::L00),first);
    guard_native.memory->after_allocate={};
    Check(guarded_task && nested_status.error==sr::Error::Busy && nested_query.status.error==sr::Error::Busy &&
          Record(*guarded).condition_words[0]==3 && !guard_native.memory->hook_failed,
          "Same-context reentry during actual native allocation is rejected by operation guard");
    guard_native.Close();

    auto overflow_bytes=Fixture(0x401); const float largest=(std::numeric_limits<float>::max)();
    Float(overflow_bytes,static_cast<std::size_t>(first)*port::set_layout::kSlotBytes,largest);
    auto overflow_inputs=Inputs(); overflow_inputs.history[5][9]={-largest,20,30}; overflow_inputs.reference_position={-largest,20,30};
    auto overflow=Load(overflow_bytes,overflow_inputs); NativeRun overflow_native;
    Check(overflow->CheckRangeOutWithoutIgnoreRangeFlag(first).value,"Finite source operands with overflowing squared distance classify outside");
    const auto overflow_task=overflow->CreateSample2(overflow_native.tasks,overflow_native.tasks.Root(tr::RootId::L00),first); Okay(overflow_task,"Finite extreme placement instantiated");
    Okay(overflow_native.tasks.Run(tr::Pass::Exec),"Bypassed extreme-range source Exec");
    const auto overflow_record=Record(*overflow);
    Check(overflow_record.sample2 && overflow_record.sample2->observed_discarded_delta &&
          std::isinf(overflow_record.sample2->observed_discarded_delta->x) &&
          overflow_record.sample2->observed_discarded_delta->x<0 && Bits(overflow_record.sample2->angles.y)==0x38e,
          "Unused subtraction retains IEEE overflow outcome from finite inputs");
    overflow_native.Close();
}

void AllocatingOperationFailures() {
#ifdef _DEBUG
    // MSVC's checked-iterator string move allocates a proxy inside its noexcept
    // implementation. Generic global-new exhaustion may terminate there;
    // execute the complete normal Debug path, and the fault sweep in Release
    // and its independently instrumented ASAN build with consistent CRTs.
    std::cout << "Scoped global-new failure sweep: Release/ASAN only (MSVC checked-iterator noexcept proxy allocation)\n";
#else
    const Bytes work{0xde,0xad,0xbe,0xef};
    bool before_native_failure=false, after_native_failure=false, successful_retry=false;
    // Vary prior public native publications and enumerate failure budgets;
    // neither a vector capacity, allocation size nor private class layout is
    // used as an expected value. A task-error AllocationFailure following a
    // successful native allocation proves the real post-constructor path ran.
    for (std::size_t existing=0; existing<24 && !after_native_failure; ++existing) {
        for (std::size_t budget=0; budget<6 && !after_native_failure; ++budget) {
            NativeRun native;
            for (std::size_t i=0;i<existing;++i)
                Okay(native.tasks.Spawn<tr::TaskObject>(native.tasks.Root(tr::RootId::L00)),"Prepare native publication history");
            auto stage=Load(Fixture(0x15));
            Okay(stage->WriteOriginalWork(first,work.data(),work.size()),"Allocation-scan rollback work");
            const auto before=Record(*stage); const auto old_list=stage->RebuildCommunication(communication);
            const auto allocations=native.memory->allocations, frees=native.memory->frees;
            sr::FactoryResult attempt;
            { allocation_fault::Scope refusal(budget); attempt=stage->CreateSample2(native.tasks,native.tasks.Root(tr::RootId::L00),first); }
            if (!attempt) {
                Check(SameUnbound(before,Record(*stage)) && stage->ReadOriginalWork(first).value==work &&
                      State(*stage).reserved_slots==0 &&
                      stage->RebuildCommunication(communication).list.entries.size()==old_list.list.entries.size(),
                      "Scoped real C++ allocation failure leaves full source state unchanged");
                if (native.memory->allocations==allocations) before_native_failure=true;
                if (attempt.status.task_error==tr::Error::AllocationFailure && native.memory->allocations==allocations+1) {
                    after_native_failure=true;
                    Check(native.memory->frees==frees+1,"Failed post-constructor publication releases real native task allocation");
                    std::cout << "Observed native post-constructor publication allocation refusal: prior tasks=" << existing
                              << ", scoped successful C++ allocations=" << budget << '\n';
                }
                const auto retry=stage->CreateSample2(native.tasks,native.tasks.Root(tr::RootId::L00),first);
                Okay(retry,"Actual allocation fault removed permits factory retry"); successful_retry=successful_retry||static_cast<bool>(retry);
            }
            native.Close();
        }
    }
    Check(before_native_failure && after_native_failure && successful_retry,
          "Executed pre-native and post-constructor publication allocation refusal with retry");

    bool committed_failure=false;
    for (std::size_t budget=0;budget<4 && !committed_failure;++budget) {
        NativeRun native; auto stage=Load(Fixture(0x15));
        Okay(stage->WriteOriginalWork(first,work.data(),work.size()),"End-fault original work");
        const auto made=stage->CreateSample2(native.tasks,native.tasks.Root(tr::RootId::L00),first); Okay(made,"End-fault native task created");
        sr::EndResult ended;
        { allocation_fault::Scope refusal(budget); ended=stage->SetEnd(first); }
        if (!ended && ended.state_committed) {
            committed_failure=true;
            std::cout << "Observed committed SetEnd communication allocation failure: scoped successful C++ allocations=" << budget << '\n';
            const auto record=Record(*stage); const auto state=State(*stage);
            Check(record.condition_words[0]==0 && record.original_work_bytes==0 && !record.source_associated &&
                  record.task_live && state.communication_dirty[communication],
                  "Failed allocating End rebuild reports committed flags/work cleanup and dirty ID");
            List(*stage,{hidden,last},"Explicit rebuild recovers committed End failure");
            Check(!State(*stage).communication_dirty[communication],"Successful rebuild clears dirty ID after committed failure");
        }
        native.Close();
    }
    Check(committed_failure,"Actually executed allocating communication failure after irreversible End cleanup");
#endif
}
struct GeneratorSlot {
    std::uint16_t id;
    sr::Vec3 position;
    std::uint8_t range = 1;
    std::uint32_t flags = 1;
};
std::unique_ptr<sr::StageSetRuntime> ImportGeneratorStage(std::initializer_list<GeneratorSlot> slots) {
    Bytes bytes(port::set_layout::kMiscOffset, 0);
    sr::SlotId file_slot = 5;
    for (const auto& slot : slots) {
        PutSlot(bytes, file_slot, slot.flags, slot.position, 0, slot.range,
                static_cast<std::uint8_t>(slot.id >> 8), static_cast<std::uint8_t>(slot.id));
        Word(bytes, file_slot * port::set_layout::kSlotBytes + 0x20, slot.flags);
        file_slot += 3;
    }
    TemporaryLayout file;
    file.Write(bytes);
    auto loaded = sr::StageSetRuntime::LoadStageFiles({file.path}, {});
    if (!loaded) throw std::runtime_error("Generator stage import failed: " + loaded.detail);
    return std::move(loaded.runtime);
}
sr::GeneratorFrame Tick(NativeRun& native, sr::StageSetRuntime& stage,
                        sr::Error expected = sr::Error::None) {
    const auto run = native.tasks.Run(tr::Pass::Exec);
    Check(run && run.timing_available, "Generator runs inside a timed native task pass");
    auto observed = stage.LastGeneratorFrame();
    if (!observed) throw std::runtime_error("Generator frame unavailable");
    Check(observed.value.status.error == expected, "Generator frame status");
    return std::move(observed.value);
}
void Requests(const sr::GeneratorFrame& frame, std::initializer_list<sr::SlotId> expected) {
    std::vector<sr::SlotId> slots;
    for (const auto& request : frame.requests) slots.push_back(request.slot);
    Check(frame.visited == 2048 && slots == std::vector<sr::SlotId>(expected),
          "Every slot visited and requests arrived in expected slot order at frame " + std::to_string(frame.number));
}
void Countdown(NativeRun& native, sr::StageSetRuntime& stage) {
    for (std::uint64_t i = 1; i <= 2; ++i) {
        const auto frame = Tick(native, stage);
        Check(frame.number == i && frame.delay == 2 - i && frame.visited == 0 && frame.requests.empty(),
              "Two countdown frames precede activation");
    }
}
void GeneratorTeamHistory() {
    auto stage = ImportGeneratorStage({{0xfff0, {0, 0, 0}}});
    sr::RangeInputs inputs;
    inputs.teams[0].members = {4, 7, 1};
    inputs.history_heads[7] = 254;
    Okay(stage->SetRangeInputs(inputs), "Install noncontiguous team roster");
    NativeRun native;
    Okay(stage->StartGenerator(native.tasks), "Attach generator to team histories");
    Countdown(native, *stage);

    const std::array<sr::Vec3, 3> positions{{{500,0,0}, {5,0,0}, {600,0,0}}};
    Okay(stage->RecordTeamPositions(0, 0, positions), "Record all members with distant leader");
    Requests(Tick(native, *stage), {});
    auto invalid = positions;
    invalid[2].x = std::numeric_limits<float>::quiet_NaN();
    const auto revision = State(*stage).revision;
    Check(!stage->RecordTeamPositions(0, 1, invalid) &&
          !stage->RecordTeamPositions(0, 3, positions) && !stage->RecordTeamPositions(1, 1, positions) &&
          State(*stage).revision == revision, "Rejected team frame preserves every cursor and the leader");
    auto next = positions;
    next[1].x = 9;
    const auto head = stage->RecordTeamPositions(0, 1, next);
    Check(head && head.value == 0 &&
          Equal(stage->PlayerPositionHistory(7, 1).value, positions[1]) &&
          Equal(stage->PlayerPositionHistory(7, 0).value, next[1]) &&
          Equal(stage->PlayerPositionHistory(4, 0).value, positions[0]) &&
          Equal(stage->PlayerPositionHistory(1, 0).value, positions[2]),
          "Handoff selects the new leader's wrapped history and retains both followers");
    Requests(Tick(native, *stage), {0});
    Check(Record(*stage, 0).live_factory == sr::StageFactory::System1,
          "Stage generator creates the object when the new leader reaches its range");
}
void GeneratorSelection() {
    const auto stage = ImportGeneratorStage({
        {0xfff0, {100,0,0}}, {0xfff0, {0,0,100}}, {0xfff0, {0,60,80}},
        {0xfff0, {std::nextafter(100.0f, 0.0f),0,0}}, {0xfffe, {5000,2,3}},
        {0xfff0, {9000,0,0}, 0, 0x401}, {0xfffe, {9000,0,0}, 0, 0x08000001},
        {0xfff0, {}, 1, 0x02000001}, {0xffff, {}}, {0xfff0, {}, 0}
    });
    NativeRun native;
    Okay(stage->StartGenerator(native.tasks), "Shared generator installed");
    const auto count = native.memory->allocations;
    Check(stage->StartGenerator(native.tasks).error == sr::Error::Occupied && native.memory->allocations == count,
          "A second start leaves a single generator and companion");
    const auto l00 = native.tasks.Root(tr::RootId::L00);
    Check(native.tasks.Inspect(native.tasks.Inspect(l00).value().first_child).value().name == "TObjSetGen",
          "Stage generator installed under TL_00");
    Countdown(native, *stage);
    const auto initial = Tick(native, *stage);
    Requests(initial, {3,5,6,8});
    const auto system = Record(*stage, 3);
    Check(system.live_factory == sr::StageFactory::System1 && system.live_exec_calls == 1 &&
          native.tasks.Inspect(system.task).value().parent == native.tasks.Root(tr::RootId::L05),
          "System1 runs under TL_05 in its creation frame");
    Check(initial.requests.at(3).factory == sr::StageFactory::Unsupported &&
          !initial.requests.at(3).created && !Record(*stage, 8).task_live, "Unported Sample1 has no placeholder task");
    const auto transient = Record(*stage, 6);
    Check(transient.condition_words[0] == 3 && (native.tasks.Inspect(transient.task).value().signals & 1u),
          "One-shot bypass clears before Sample2 queues an out-of-range kill");
    sr::RangeInputs inputs;
    inputs.multiplayer = true;
    inputs.teams[1] = {2, {0, 1, 5}};
    inputs.history_heads[5] = 31;
    inputs.history[5][31] = {5000,2,3};
    Okay(stage->SetRangeInputs(inputs), "Enable the second team's current leader");
    Requests(Tick(native, *stage), {4,8});
    const auto sample = Record(*stage, 4);
    Check(sample.live_factory == sr::StageFactory::Sample2 && sample.sample2 && sample.sample2->angles.y == 0x38e,
          "Second leader activates Sample2 and its real Exec advances its yaw");
    Check(!native.tasks.Inspect(transient.task) && !Record(*stage, 6).task_live &&
          Record(*stage, 5).condition_words[0] == 0x403, "Deferred kill consumed while persistent bypass remains");
    Okay(stage->SetConditionBits(3, 4), "Mark System1 for deferred kill");
    Requests(Tick(native, *stage), {8});
    Check((native.tasks.Inspect(system.task).value().signals & 1u) != 0, "System1 requests deferred kill");
    Requests(Tick(native, *stage), {8});
    Check(!native.tasks.Inspect(system.task), "Previous System1 handle is stale after the kill sweep");
    Requests(Tick(native, *stage), {3,8});
    Check(Record(*stage, 3).binding_generation > system.binding_generation, "Eligible slot obtains a new lease");
    native.Close();
    Check(State(*stage).live_tasks == 0 && State(*stage).reserved_slots == 0, "Stage releases all SET leases");
}
void GeneratorRestoration() {
    auto stage = ImportGeneratorStage({{0xfff0, {}, 1, 0x01000001u}, {0xffff, {}}});
    NativeRun native;
    Okay(stage->StartGenerator(native.tasks), "Install generator for reactivation");
    Countdown(native, *stage);
    Requests(Tick(native, *stage), {0,1});
    const auto original = Record(*stage, 0);
    Okay(stage->SetEnd(0), "End the original membership with its task still alive");
    sr::RangeInputs inputs;
    inputs.multiplayer = true;
    inputs.history[0][0] = {500,0,0};
    inputs.teams[1].members[0] = 1;
    Okay(stage->SetRangeInputs(inputs), "Only the second leader is in range");
    Check(Tick(native, *stage).armed == 0, "One nearby leader prevents rearming");
    inputs.history[1][0] = {-500,0,0};
    Okay(stage->SetRangeInputs(inputs), "Both leaders leave the slot");
    const auto armed = Tick(native, *stage);
    Requests(armed, {});
    Check(armed.armed == 1 && armed.restored == 0 && Record(*stage, 0).condition_words[0] == 0x01000040u,
          "Inactive membership is armed on a separate frame");
    List(*stage, {1}, "Armed slot stays off its communication list");
    inputs.history[0][0] = {};
    Okay(stage->SetRangeInputs(inputs), "First leader returns before restoration");
    const auto restored = Tick(native, *stage);
    Requests(restored, {1});
    Check(restored.restored == 1 && !State(*stage).communication_dirty[communication] &&
          Record(*stage, 0).condition_words == std::array<std::uint32_t,4>{0x01000001u,0xabcdef01u,0x01000001u,0xabcdef01u},
          "Restore copies backup words, clears arm and rebuilds communication before next activation");
    List(*stage, {0,1}, "Restored communication");
    Requests(Tick(native, *stage), {0,1});
    const auto next = Record(*stage, 0);
    Check(!native.tasks.Inspect(original.task) && next.task != original.task, "Restored slot spawns a new task");
    Okay(stage->SetEnd(0), "End the second membership while still in range");
    Okay(stage->SetConditionBits(0, 0x40), "Arm restoration with the old task still in range");
    Check(Tick(native, *stage).restored == 1, "Restore membership of a leased slot");
    Requests(Tick(native, *stage), {1});
    Check(Record(*stage, 0).task == next.task, "Generator respects an outstanding lease after SetEnd");
    native.Close();
}
void GeneratorFailureAndRetry() {
    auto stage = ImportGeneratorStage({{0xfffe, {}, 1, 0x0a000001}, {0xfff0, {}}});
    NativeRun native;
    auto raw = Load();
    Check(raw->StartGenerator(native.tasks).error == sr::Error::InvalidConfig, "Generator requires imported stage slots");
    native.memory->deny_next = true;
    const auto failed = stage->StartGenerator(native.tasks, 255);
    Check(failed.error == sr::Error::TaskFailure && failed.task_error == tr::Error::AllocationFailure &&
          !stage->LastGeneratorFrame() && native.memory->Outstanding() == 12, "Failed startup publishes no generator");
    native.memory->after_allocate = [&] { native.memory->deny_next = true; };
    Okay(stage->StartGenerator(native.tasks, 255), "Retry generator start with a nonzero game byte");
    native.memory->after_allocate = {};
    Check(native.memory->Outstanding() == 13, "Missing load-time companion allows the countdown to run");
    Countdown(native, *stage);
    Check(native.memory->Outstanding() == 14, "Countdown expiry retries the companion allocation");
    Okay(stage->SetDestructionMode(1), "Suppress active dispatch");
    Requests(Tick(native, *stage), {});
    Okay(stage->SetDestructionMode(2), "Only destruction mode one suppresses dispatch");
    Okay(stage->SetConditionBits(0, 0x40), "Preserve both transient bits on refusal");
    const auto before = Record(*stage, 0);
    native.memory->deny_next = true;
    const auto frame = Tick(native, *stage, sr::Error::TaskFailure);
    Requests(frame, {0,1});
    Check(frame.status.task_error == tr::Error::AllocationFailure && !frame.requests.at(0).created &&
          frame.requests.at(1).created && SameUnbound(before, Record(*stage, 0)),
          "Unsuccessful factory rolls back its slot and a later eligible object still runs");
    Requests(Tick(native, *stage), {0});
    Check(Record(*stage, 0).condition_words[0] == 0x02000003 && Record(*stage, 0).live_exec_calls == 1,
          "Retry consumes the transient bits and binds exactly once");
    native.Close();
    Check(State(*stage).live_tasks == 0 && State(*stage).reserved_slots == 0, "Retried bindings shut down cleanly");
}
} // namespace

int main(int argc, char** argv) {
    std::cout.setf(std::ios::unitbuf);
#ifdef _DEBUG
    _CrtSetReportMode(_CRT_WARN,_CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_WARN,_CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ERROR,_CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ERROR,_CRTDBG_FILE_STDERR);
    _CrtSetReportMode(_CRT_ASSERT,_CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT,_CRTDBG_FILE_STDERR);
#endif
    try {
        if (argc == 2 && std::string(argv[1]) == "--generator") {
            GeneratorSelection(); GeneratorRestoration(); GeneratorFailureAndRetry(); GeneratorTeamHistory();
        } else if (argc == 1) {
            ParsingAndOwnership(); LifecycleFlagsAndWork(); RangesAndHistory();
            ExecutionAndDeferredKill(); FailuresGuardsAndLifetimes(); AllocatingOperationFailures();
        } else { throw std::invalid_argument("Unknown test selection"); }
    } catch (const std::exception& error) { ++failures; std::cerr << "EXCEPTION: " << error.what() << '\n'; }
    catch (...) { ++failures; std::cerr << "EXCEPTION: unknown\n"; }
    std::cout << "Native authored SET runtime: " << checks << " checks, " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}
