#include "port/task_runtime.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <locale>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
constexpr char kFormat[] = "sonic-heroes-windows-task-v1";
[[noreturn]] void FailWindows(const char* message) {
    throw std::runtime_error(std::string(message) + " (Windows error " + std::to_string(GetLastError()) + ").");
}

struct FileHandle {
    explicit FileHandle(HANDLE handleValue) noexcept : value(handleValue) {}
    ~FileHandle() { if (value != INVALID_HANDLE_VALUE) { CloseHandle(value); } }
    FileHandle(const FileHandle&) = delete;
    FileHandle& operator=(const FileHandle&) = delete;
    bool Close() noexcept {
        const HANDLE current = value;
        value = INVALID_HANDLE_VALUE;
        return current == INVALID_HANDLE_VALUE || CloseHandle(current) != FALSE;
    }
    HANDLE value = INVALID_HANDLE_VALUE;
};

std::string JsonString(const std::string& value) {
    constexpr char digits[] = "0123456789abcdef";
    std::string result = "\"";
    for (const unsigned char byte : value) {
        if (byte == '"' || byte == '\\') { result += '\\'; result += static_cast<char>(byte); }
        else if (byte < 32) { result += "\\u00"; result += digits[byte >> 4]; result += digits[byte & 15]; }
        else { result += static_cast<char>(byte); }
    }
    return result + '"';
}

template<class Values> void Array(std::ostream& output, const Values& values) {
    output << '[';
    bool first = true;
    for (const auto& value : values) {
        if (!first) { output << ','; }
        first = false;
        output << +value;
    }
    output << ']';
}

bool SameFile(const std::filesystem::path& first, const std::filesystem::path& second) {
    const auto a = std::filesystem::weakly_canonical(first).native();
    const auto b = std::filesystem::weakly_canonical(second).native();
    return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL ||
        (std::filesystem::exists(first) && std::filesystem::exists(second) && std::filesystem::equivalent(first, second));
}

bool HasJsonExtension(const std::filesystem::path& path) {
    const auto extension = path.extension().native();
    return CompareStringOrdinal(extension.c_str(), -1, L".json", -1, TRUE) == CSTR_EQUAL;
}

void ValidateOutput(const std::filesystem::path& report,
                    const std::filesystem::path& executable) {
    if (!HasJsonExtension(report) || SameFile(report, executable)) {
        throw std::runtime_error("Require a JSON report distinct from the running diagnostic executable.");
    }
    const auto absolute = std::filesystem::absolute(report).lexically_normal();
    for (auto current = absolute; !current.empty();) {
        const DWORD attributes = GetFileAttributesW(current.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            const DWORD error = GetLastError();
            if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) {
                FailWindows("Task diagnostic output path could not be inspected");
            }
        } else {
            if (attributes & FILE_ATTRIBUTE_REPARSE_POINT) {
                throw std::runtime_error("Task diagnostic output must not traverse a symbolic link, junction or reparse point.");
            }
            if (current == absolute) {
                if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
                    throw std::runtime_error("Task diagnostic report must be a regular file.");
                }
                FileHandle handle(CreateFileW(current.c_str(), FILE_READ_ATTRIBUTES,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                    FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
                if (handle.value == INVALID_HANDLE_VALUE) { FailWindows("Task diagnostic report identity could not be opened"); }
                BY_HANDLE_FILE_INFORMATION information{};
                if (!GetFileInformationByHandle(handle.value, &information)) { FailWindows("Task diagnostic report identity could not be read"); }
                if (information.nNumberOfLinks != 1 ||
                    (information.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))) {
                    throw std::runtime_error("Task diagnostic report must not replace a linked file or reparse point.");
                }
            }
        }
        const auto parent = current.parent_path();
        if (parent == current) { break; }
        current = parent;
    }
}

void WriteReport(const std::filesystem::path& report,
                 const std::filesystem::path& executable,
                 const std::string& payload) {
    ValidateOutput(report, executable);
    const auto destination = std::filesystem::absolute(report).lexically_normal();
    std::filesystem::create_directories(destination.parent_path());
    ValidateOutput(destination, executable);
    std::filesystem::path temporary;
    HANDLE created = INVALID_HANDLE_VALUE;
    for (unsigned int attempt = 0; attempt < 32; ++attempt) {
        temporary = destination.parent_path() / (destination.filename().native() + L".tmp-" +
            std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(attempt));
        created = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_WRITE_THROUGH, nullptr);
        if (created != INVALID_HANDLE_VALUE) { break; }
        if (GetLastError() != ERROR_FILE_EXISTS && GetLastError() != ERROR_ALREADY_EXISTS) {
            FailWindows("Task diagnostic temporary report could not be created");
        }
    }
    if (created == INVALID_HANDLE_VALUE) { throw std::runtime_error("Task diagnostic temporary report names were exhausted."); }
    try {
        FileHandle handle(created);
        std::size_t offset = 0;
        while (offset < payload.size()) {
            const auto remaining = payload.size() - offset;
            const DWORD count = static_cast<DWORD>((std::min)(remaining, static_cast<std::size_t>((std::numeric_limits<DWORD>::max)())));
            DWORD written = 0;
            if (!WriteFile(handle.value, payload.data() + offset, count, &written, nullptr) || written == 0) {
                FailWindows("Task diagnostic report write failed");
            }
            offset += written;
        }
        if (!FlushFileBuffers(handle.value)) { FailWindows("Task diagnostic report flush failed"); }
        if (!handle.Close()) { FailWindows("Task diagnostic report close failed"); }
        ValidateOutput(destination, executable);
        if (!MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            FailWindows("Task diagnostic report replacement failed");
        }
    } catch (...) {
        DeleteFileW(temporary.c_str());
        throw;
    }
}

std::filesystem::path Executable() {
    std::wstring buffer(32768, L'\0');
    const DWORD count = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (count == 0 || count >= buffer.size()) { FailWindows("Task diagnostic executable path could not be read"); }
    buffer.resize(count);
    return buffer;
}

using namespace port::tasks;

std::uint32_t Cycles(const wchar_t* value) {
    std::uint32_t result = 0;
    if (*value == 0) throw std::runtime_error("Task cycle count must not be empty.");
    for (; *value != 0; ++value) {
        if (*value < L'0' || *value > L'9' || result > 32)
            throw std::runtime_error("Task cycles require a decimal integer in 1..32.");
        result = result * 10 + static_cast<std::uint32_t>(*value - L'0');
    }
    if (result == 0 || result > 32)
        throw std::runtime_error("Task cycles require a decimal integer in 1..32.");
    return result;
}

// This wrapper observes only native task storage. Every successful allocation,
// every matched free, and every sample is delegated to the production service.
class CountingServices final : public Services {
public:
    explicit CountingServices(std::shared_ptr<Services> real) : real_(std::move(real)) {}
    void* Allocate(std::size_t bytes, std::size_t alignment) noexcept override {
        void* const storage = real_->Allocate(bytes, alignment);
        if (!storage) { ++allocation_failures; return nullptr; }
        ++allocations;
        for (auto& live : live_) {
            if (!live.storage) {
                live = {storage, bytes};
                ++outstanding;
                outstanding_bytes += bytes;
                return storage;
            }
        }
        // The diagnostic config permits at most 32 nodes, below this capacity.
        ++tracking_errors;
        real_->Free(storage);
        ++frees;
        return nullptr;
    }
    void Free(void* storage) noexcept override {
        if (!storage) { real_->Free(nullptr); return; }
        for (auto& live : live_) {
            if (live.storage == storage) {
                real_->Free(storage);
                ++frees;
                --outstanding;
                outstanding_bytes -= live.bytes;
                live = {};
                return;
            }
        }
        ++invalid_frees;
    }
    ClockSample Sample() noexcept override {
        ++samples;
        const auto result = real_->Sample();
        if (!result.ok || result.frequency == 0) ++clock_failures;
        else if (frequency == 0) frequency = result.frequency;
        else if (frequency != result.frequency) ++clock_failures;
        return result;
    }
    std::uint64_t allocations = 0, frees = 0, allocation_failures = 0;
    std::uint64_t outstanding = 0, outstanding_bytes = 0, invalid_frees = 0;
    std::uint64_t samples = 0, frequency = 0, clock_failures = 0, tracking_errors = 0;
private:
    struct Allocation { void* storage = nullptr; std::size_t bytes = 0; };
    std::shared_ptr<Services> real_;
    std::array<Allocation, 64> live_{};
};

struct Trace {
    std::array<int, 16> values{};
    std::size_t count = 0;
    bool overflow = false;
    void Clear() noexcept { count = 0; overflow = false; }
    void Add(int label) noexcept {
        if (count == values.size()) { overflow = true; return; }
        values[count++] = label;
    }
    bool Equals(std::initializer_list<int> expected) const noexcept {
        return !overflow && count == expected.size() &&
            std::equal(expected.begin(), expected.end(), values.begin());
    }
};

struct Events { Trace callbacks, destructors; };

class AuthoredTask final : public TaskObject {
public:
    AuthoredTask(Events& events, int label)
        : TaskObject("AuthoredDiagnosticTask"), events_(events), label_(label) {}
    ~AuthoredTask() noexcept override { events_.destructors.Add(label_); }
private:
    void Exec() override { events_.callbacks.Add(label_); }
    void Disp() override { events_.callbacks.Add(label_); }
    void TDisp() override { events_.callbacks.Add(label_); }
    void PDisp() override { events_.callbacks.Add(label_); }
    void ImmAftSetRaster() override { events_.callbacks.Add(label_); }
    Events& events_;
    int label_;
};

struct RunRecord {
    std::string phase;
    std::uint32_t cycle = 0;
    Pass pass = Pass::Exec;
    RunResult result;
    Trace trace;
    std::uint32_t task_nest = 0;
    std::size_t object_count = 0;
    bool trace_matches = false;
};

struct Diagnostic {
    bool passed = true;
    std::vector<std::string> failures;
    std::vector<RunRecord> runs;
    std::vector<std::pair<std::string, std::size_t>> counts;
    Trace destructors;
    bool pause_selection_verified = false, continue_verified = false;
    bool source_alive_after_kill_a = true, source_alive_after_kill_child = true;
    bool stale_tasks_rejected = false, reset_retention_verified = false;
    bool shutdown_idempotent = false, epoch_changed = false, old_roots_rejected = false;
    std::uint64_t first_epoch = 0, second_epoch = 0;
    void Check(bool condition, const char* message) {
        if (!condition) { passed = false; failures.emplace_back(message); }
    }
};

void StatusCheck(Diagnostic& diagnostic, Status status, const char* message) {
    diagnostic.Check(static_cast<bool>(status), message);
}

TaskHandle Spawn(TaskRuntime& runtime, TaskHandle parent, Events& events, int label) {
    const auto result = runtime.Spawn<AuthoredTask>(parent, events, label);
    if (!result) throw std::runtime_error(std::string("Authored task construction failed: ") + ErrorName(result.status.error));
    return result.handle;
}

void RecordCount(Diagnostic& diagnostic, TaskRuntime& runtime, const char* phase,
                 std::size_t expected) {
    const auto snapshot = runtime.Snapshot();
    diagnostic.counts.emplace_back(phase, snapshot.object_count);
    diagnostic.Check(snapshot.object_count == expected && snapshot.task_nest == 0,
                     "Object count or restored TaskNest differs from the authored scenario.");
    if (expected == 0) diagnostic.Check(snapshot.allocated_native_bytes == 0,
                                      "Empty runtime retains native task bytes.");
}

void RunChecked(Diagnostic& diagnostic, TaskRuntime& runtime, Events& events,
                const char* phase, std::uint32_t cycle, Pass pass,
                std::initializer_list<int> expected, std::uint64_t expectedCallbacks) {
    events.callbacks.Clear();
    RunRecord record;
    record.phase = phase;
    record.cycle = cycle;
    record.pass = pass;
    record.result = runtime.Run(pass);
    record.trace = events.callbacks;
    const auto snapshot = runtime.Snapshot();
    record.task_nest = snapshot.task_nest;
    record.object_count = snapshot.object_count;
    record.trace_matches = record.trace.Equals(expected);
    diagnostic.Check(static_cast<bool>(record.result) && record.result.timing_available &&
                         record.result.work > 0 && record.result.callbacks == expectedCallbacks &&
                         record.task_nest == 0 && record.trace_matches,
                     "A task pass failed its status, timing, callback count, ordering, or TaskNest check.");
    diagnostic.runs.push_back(std::move(record));
}

bool PauseSignals(TaskRuntime& runtime, bool paused) {
    for (std::size_t index = 0; index < static_cast<std::size_t>(RootId::Count); ++index) {
        const auto root = static_cast<RootId>(index);
        const auto node = runtime.Inspect(runtime.Root(root));
        const bool selected = index >= static_cast<std::size_t>(RootId::L02) &&
                              index <= static_cast<std::size_t>(RootId::Particle);
        if (!node || ((node->signals & 8) != 0) != (paused && selected)) return false;
    }
    return true;
}

Diagnostic Exercise(std::uint32_t cycles, const std::shared_ptr<CountingServices>& services) {
    Diagnostic diagnostic;
    diagnostic.runs.reserve(static_cast<std::size_t>(cycles) * 5 + 5);
    Events events;
    RuntimeConfig config;
    config.max_nodes = 32;
    config.max_depth = 8;
    config.max_work = 1024;
    config.services = services;
    TaskRuntime runtime(config);
    const auto initialized = runtime.Initialize();
    if (!initialized) throw std::runtime_error(std::string("Task runtime initialization failed: ") + ErrorName(initialized.error));
    RecordCount(diagnostic, runtime, "initialized", 12);
    diagnostic.first_epoch = runtime.Snapshot().epoch;
    const auto oldRoot = runtime.Root(RootId::L00);
    const auto a = Spawn(runtime, oldRoot, events, 1);
    const auto child = Spawn(runtime, a, events, 2);
    const auto b = Spawn(runtime, oldRoot, events, 3);
    const auto retainedSU = Spawn(runtime, runtime.Root(RootId::SU), events, 4);
    const auto retainedTimeStop = Spawn(runtime, runtime.Root(RootId::TimeStop), events, 5);
    RecordCount(diagnostic, runtime, "populated", 17);
    constexpr Pass passes[] = {Pass::Exec, Pass::Disp, Pass::TDisp, Pass::PDisp, Pass::ImmAftSetRaster};
    for (std::uint32_t cycle = 1; cycle <= cycles; ++cycle) {
        for (const auto pass : passes)
            RunChecked(diagnostic, runtime, events, "cycle", cycle, pass, {4, 1, 2, 3, 5}, 16);
    }
    const auto l00Bit = std::uint32_t{1} << static_cast<std::uint32_t>(RootId::L00);
    StatusCheck(diagnostic, runtime.SetExecMask(l00Bit), "Setting the L00 exec mask failed.");
    RunChecked(diagnostic, runtime, events, "mask_suppressed", 0, Pass::Exec, {4, 5}, 12);
    StatusCheck(diagnostic, runtime.SetExecMask(0), "Clearing the L00 exec mask failed.");
    RunChecked(diagnostic, runtime, events, "mask_restored", 0, Pass::Exec, {4, 1, 2, 3, 5}, 16);
    StatusCheck(diagnostic, runtime.TogglePauseSelectedRoots(), "Toggling selected pause roots failed.");
    diagnostic.pause_selection_verified = PauseSignals(runtime, true);
    diagnostic.Check(diagnostic.pause_selection_verified, "Pause affected the wrong root selection.");
    RunChecked(diagnostic, runtime, events, "pause_selected", 0, Pass::Exec, {4, 1, 2, 3, 5}, 9);
    StatusCheck(diagnostic, runtime.ContinueSelectedRoots(), "Continuing selected roots failed.");
    diagnostic.continue_verified = PauseSignals(runtime, false);
    diagnostic.Check(diagnostic.continue_verified, "Continue left a paused root.");
    RunChecked(diagnostic, runtime, events, "continue_selected", 0, Pass::Exec, {4, 1, 2, 3, 5}, 16);

    StatusCheck(diagnostic, runtime.RequestKill(a), "Requesting A destruction failed.");
    const auto aliveA = runtime.SourceAlive(a);
    const auto aliveChild = runtime.SourceAlive(child);
    diagnostic.source_alive_after_kill_a = aliveA.value;
    diagnostic.source_alive_after_kill_child = aliveChild.value;
    diagnostic.Check(aliveA && aliveChild && !aliveA.value && !aliveChild.value,
                     "SourceAlive did not observe the pending ancestor kill.");
    RunChecked(diagnostic, runtime, events, "kill_exec", 0, Pass::Exec, {4, 3, 5}, 14);
    diagnostic.Check(events.destructors.Equals({1, 2}), "A/child destructors did not run parent before child.");
    diagnostic.stale_tasks_rejected = runtime.SourceAlive(a).status.error == Error::InvalidHandle &&
                                      runtime.SourceAlive(child).status.error == Error::InvalidHandle;
    diagnostic.Check(diagnostic.stale_tasks_rejected, "Destroyed task handles remain valid.");
    RecordCount(diagnostic, runtime, "after_kill", 15);
    StatusCheck(diagnostic, runtime.ResetSelectedRoots(), "Resetting selected task roots failed.");
    diagnostic.reset_retention_verified = !runtime.Inspect(b) && runtime.Inspect(retainedSU).has_value() &&
        runtime.Inspect(retainedTimeStop).has_value() && events.destructors.Equals({1, 2, 3});
    diagnostic.Check(diagnostic.reset_retention_verified, "Reset did not destroy B while retaining SU and TimeStop.");
    RecordCount(diagnostic, runtime, "after_reset", 14);
    StatusCheck(diagnostic, runtime.Shutdown(), "Initial shutdown failed.");
    RecordCount(diagnostic, runtime, "shutdown", 0);
    diagnostic.Check(events.destructors.Equals({1, 2, 3, 4, 5}), "Shutdown destructor ordering differs.");
    const auto freesBefore = services->frees;
    const auto repeated = runtime.Shutdown();
    diagnostic.shutdown_idempotent = static_cast<bool>(repeated) && services->frees == freesBefore;
    diagnostic.Check(diagnostic.shutdown_idempotent, "Repeated shutdown performed more frees or failed.");
    StatusCheck(diagnostic, runtime.Initialize(), "Reinitializing the task runtime failed.");
    diagnostic.second_epoch = runtime.Snapshot().epoch;
    diagnostic.epoch_changed = diagnostic.second_epoch != diagnostic.first_epoch;
    diagnostic.old_roots_rejected = runtime.SourceAlive(oldRoot).status.error == Error::InvalidHandle &&
                                   runtime.Root(RootId::L00) != oldRoot;
    diagnostic.Check(diagnostic.epoch_changed && diagnostic.old_roots_rejected,
                     "Reinitialization did not invalidate an earlier root handle.");
    RecordCount(diagnostic, runtime, "reinitialized", 12);
    StatusCheck(diagnostic, runtime.Shutdown(), "Final shutdown failed.");
    RecordCount(diagnostic, runtime, "final", 0);
    diagnostic.destructors = events.destructors;
    diagnostic.Check(services->allocations == 29 && services->frees == 29 && services->outstanding == 0 &&
                         services->outstanding_bytes == 0 && services->invalid_frees == 0 &&
                         services->allocation_failures == 0 && services->tracking_errors == 0 &&
                         services->frequency > 0 && services->clock_failures == 0,
                     "Production native task allocation or counter accounting differs.");
    return diagnostic;
}

void TraceJson(std::ostream& output, const Trace& trace) {
    output << '[';
    for (std::size_t index = 0; index < trace.count; ++index) {
        if (index) output << ',';
        output << trace.values[index];
    }
    output << ']';
}

std::string Report(const Diagnostic& diagnostic, const CountingServices& services,
                   std::uint32_t cycles) {
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::boolalpha << "{\n\"format\":" << JsonString(kFormat)
           << ",\n\"passed\":" << diagnostic.passed
           << ",\n\"source_pin\":{\"repository\":\"https://github.com/Jovinull/sonicheroes\","
              "\"commit\":\"2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208\","
              "\"path\":\"src/game/Task.cpp\","
              "\"sha256_utf8_lf\":\"3cef6b7f7a5e4e67877b14037258679473d41f5563d1f345f929764fb648e505\"}"
           << ",\n\"adaptation\":\"native C++ semantic adaptation; authored diagnostic tasks; no GameCube ABI or gameplay claim\""
           << ",\n\"task_storage_api\":\"real Microsoft CRT _aligned_malloc/_aligned_free\""
           << ",\n\"clock_api\":\"real Windows QueryPerformanceCounter/QueryPerformanceFrequency\""
           << ",\n\"timing_units\":\"host elapsed microseconds; not FPS or retail timing units\""
           << ",\n\"allocation_scope\":\"native task object storage only; not an all-process leak check\""
           << ",\n\"cycles\":" << cycles << ",\n\"authored_task_count\":5,\n\"initial_sentinel_and_roots\":12"
           << ",\n\"native_task_allocations\":" << services.allocations
           << ",\n\"native_task_frees\":" << services.frees
           << ",\n\"native_task_outstanding\":" << services.outstanding
           << ",\n\"native_task_outstanding_bytes\":" << services.outstanding_bytes
           << ",\n\"native_task_invalid_frees\":" << services.invalid_frees
           << ",\n\"native_task_allocation_failures\":" << services.allocation_failures
           << ",\n\"tracking_errors\":" << services.tracking_errors
           << ",\n\"counter_frequency_hz\":" << services.frequency
           << ",\n\"counter_samples\":" << services.samples
           << ",\n\"counter_failures\":" << services.clock_failures
           << ",\n\"pause_selection_verified\":" << diagnostic.pause_selection_verified
           << ",\n\"continue_verified\":" << diagnostic.continue_verified
           << ",\n\"source_alive_after_kill_a\":" << diagnostic.source_alive_after_kill_a
           << ",\n\"source_alive_after_kill_child\":" << diagnostic.source_alive_after_kill_child
           << ",\n\"stale_tasks_rejected\":" << diagnostic.stale_tasks_rejected
           << ",\n\"reset_retention_verified\":" << diagnostic.reset_retention_verified
           << ",\n\"shutdown_idempotent\":" << diagnostic.shutdown_idempotent
           << ",\n\"epoch_changed\":" << diagnostic.epoch_changed
           << ",\n\"old_roots_rejected\":" << diagnostic.old_roots_rejected
           << ",\n\"first_epoch\":" << diagnostic.first_epoch
           << ",\n\"second_epoch\":" << diagnostic.second_epoch
           << ",\n\"destructor_trace\":";
    TraceJson(output, diagnostic.destructors);
    output << ",\n\"object_counts\":[";
    bool first = true;
    for (const auto& count : diagnostic.counts) {
        if (!first) output << ',';
        first = false;
        output << "{\"phase\":" << JsonString(count.first) << ",\"count\":" << count.second << '}';
    }
    output << "],\n\"runs\":[";
    first = true;
    for (const auto& run : diagnostic.runs) {
        if (!first) output << ',';
        first = false;
        output << "\n{\"phase\":" << JsonString(run.phase) << ",\"cycle\":" << run.cycle
               << ",\"pass\":" << JsonString(PassName(run.pass))
               << ",\"status\":" << JsonString(ErrorName(run.result.status.error))
               << ",\"work\":" << run.result.work << ",\"callbacks\":" << run.result.callbacks
               << ",\"max_depth\":" << run.result.max_depth
               << ",\"timing_available\":" << run.result.timing_available
               << ",\"elapsed_microseconds\":" << run.result.elapsed_microseconds
               << ",\"task_nest_after\":" << run.task_nest << ",\"object_count\":" << run.object_count
               << ",\"trace_matches\":" << run.trace_matches << ",\"authored_trace\":";
        TraceJson(output, run.trace);
        output << '}';
    }
    output << "\n],\n\"failures\":[";
    first = true;
    for (const auto& failure : diagnostic.failures) {
        if (!first) output << ',';
        first = false;
        output << JsonString(failure);
    }
    output << "]}\n";
    return output.str();
}
} // namespace

int wmain(int argc, wchar_t* argv[]) {
    try {
        std::filesystem::path report;
        std::uint32_t cycles = 3;
        bool reportSeen = false, cyclesSeen = false;
        for (int index = 1; index < argc; ++index) {
            const std::wstring option(argv[index]);
            if (index + 1 >= argc) throw std::runtime_error("Task diagnostic options require a value.");
            const wchar_t* value = argv[++index];
            if (option == L"--report" && !reportSeen) {
                if (*value == 0) throw std::runtime_error("Task report path must not be empty.");
                report = value;
                reportSeen = true;
            } else if (option == L"--cycles" && !cyclesSeen) {
                cycles = Cycles(value);
                cyclesSeen = true;
            } else throw std::runtime_error("Usage: HeroesTaskInspect --report output.json [--cycles 1..32].");
        }
        if (!reportSeen) throw std::runtime_error("Require --report output.json [--cycles 1..32].");
        const auto executable = Executable();
        ValidateOutput(report, executable);
        const auto services = std::make_shared<CountingServices>(MakeHostServices());
        const auto diagnostic = Exercise(cycles, services);
        WriteReport(report, executable, Report(diagnostic, *services, cycles));
        std::cout << "Task diagnostic: " << cycles << " cycles through five passes; "
                  << services->allocations << " real native task allocations, " << services->frees
                  << " frees, " << services->outstanding << " outstanding; "
                  << (diagnostic.passed ? "PASS" : "FAIL") << ".\n";
        return diagnostic.passed ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
