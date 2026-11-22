#include "port/set_runtime.hpp"
#include <cstring>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <cmath>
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
constexpr char kFormat[] = "sonic-heroes-windows-set-runtime-v1";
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
                    const std::filesystem::path& executable,
                    const std::vector<std::filesystem::path>& inputs) {
    if (!HasJsonExtension(report) || SameFile(report, executable) ||
        std::any_of(inputs.begin(), inputs.end(), [&](const auto& path) { return SameFile(report, path); })) {
        throw std::runtime_error("Require a JSON report distinct from the running diagnostic executable and SET input.");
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
                 const std::vector<std::filesystem::path>& inputs,
                 const std::string& payload) {
    ValidateOutput(report, executable, inputs);
    const auto destination = std::filesystem::absolute(report).lexically_normal();
    std::filesystem::create_directories(destination.parent_path());
    ValidateOutput(destination, executable, inputs);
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
        ValidateOutput(destination, executable, inputs);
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
namespace sr = port::set_runtime;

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

std::uint32_t Decimal(const wchar_t* value, std::uint32_t lower, std::uint32_t upper) {
    std::uint32_t number = 0;
    if (*value == 0) throw std::runtime_error("Numeric values must not be empty.");
    for (; *value; ++value) {
        if (*value < L'0' || *value > L'9') throw std::runtime_error("Require a bounded decimal integer.");
        const auto digit = static_cast<std::uint32_t>(*value - L'0');
        if (number > (upper - digit) / 10 || digit > upper)
            throw std::runtime_error("Numeric option exceeds its supported bound.");
        number = number * 10 + digit;
    }
    if (number < lower || number > upper) throw std::runtime_error("Numeric option is outside its supported range.");
    return number;
}

void Require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}
void SetOkay(sr::Status status, const char* operation) {
    if (!status) throw std::runtime_error(std::string(operation) + ": " + sr::ErrorName(status.error) +
                                         " / " + port::tasks::ErrorName(status.task_error));
}
sr::Vec3 ParseLeader(const wchar_t* value) {
    std::wistringstream stream(value);
    stream.imbue(std::locale::classic());
    sr::Vec3 point;
    wchar_t first = 0, second = 0;
    Require((stream >> point.x >> first >> point.y >> second >> point.z) &&
            first == L',' && second == L',' && stream.peek() == std::char_traits<wchar_t>::eof() &&
            std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z),
            "A leader position requires three finite comma-separated coordinates.");
    return point;
}
sr::RecordSnapshot Inspect(sr::StageSetRuntime& set, sr::SlotId slot) {
    auto query = set.Inspect(slot);
    SetOkay(query.status, "SET record inspection");
    return std::move(query.value);
}
void VecJson(std::ostream& output, sr::Vec3 value) {
    output << '[' << value.x << ',' << value.y << ',' << value.z << ']';
}
std::uint32_t AngleBits(std::int32_t value) noexcept {
    std::uint32_t result;
    std::memcpy(&result, &value, sizeof(result));
    return result;
}

struct Observation {
    const char* phase;
    sr::RecordSnapshot record;
    std::size_t task_count;
};
struct RunObservation {
    const char* phase;
    Pass pass;
    RunResult result;
};

std::string StageReport(sr::StageSetRuntime& set) {
    const auto snapshot = set.Snapshot();
    SetOkay(snapshot.status, "Inspecting loaded stage");
    const auto& stage = snapshot.value;
    std::ostringstream out;
    out << "{\"format\":\"sonic-heroes-windows-stage-set-v1\",\"layout_count\":" << stage.stage_layouts
        << ",\"object_count\":" << stage.imported_slots << ",\"misc_count\":" << stage.imported_misc
        << ",\"files_present\":[";
    for (std::size_t index = 0; index < stage.stage_layouts; ++index) {
        if (index != 0) out << ',';
        out << std::boolalpha << stage.stage_files_present[index];
    }
    out << "],\"records\":[";
    for (std::size_t slot = 0; slot < stage.imported_slots; ++slot) {
        const auto record = Inspect(set, static_cast<sr::SlotId>(slot));
        const auto& origin = record.stage_origin.value();
        if (slot != 0) out << ',';
        out << "\n{\"slot\":" << slot << ",\"layout_index\":" << origin.layout_index
            << ",\"file_slot\":" << origin.file_slot << ",\"object_id\":" << record.unique_id
            << ",\"condition_words\":";
        Array(out, record.condition_words);
        out << ",\"serialized_bytes\":";
        Array(out, record.serialized_bytes);
        out << ",\"misc_slot\":" << origin.misc_slot << ",\"misc_payload\":";
        if (record.stage_misc_payload) Array(out, *record.stage_misc_payload);
        else out << "null";
        out << '}';
    }
    out << "]}\n";
    return out.str();
}

std::string GeneratorReport(sr::StageSetRuntime& set, std::uint32_t ticks, sr::Vec3 leader,
                            const std::optional<sr::Vec3>& second, std::uint8_t game_byte) {
    sr::RangeInputs ranges;
    ranges.history[0][0] = leader;
    ranges.multiplayer = second.has_value();
    if (second) { ranges.teams[1].members[0] = 1; ranges.history[1][0] = *second; }
    SetOkay(set.SetRangeInputs(ranges), "Setting generator leaders");
    TaskRuntime tasks;
    Require(static_cast<bool>(tasks.Initialize()), "Task initialization failed.");
    SetOkay(set.StartGenerator(tasks, game_byte), "Starting the stage generator");
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out.precision((std::numeric_limits<float>::max_digits10));
    out << "{\"format\":\"sonic-heroes-windows-stage-generator-v1\",\"game_byte_05\":" << +game_byte
        << ",\"leaders\":[";
    VecJson(out, leader);
    if (second) { out << ','; VecJson(out, *second); }
    out << "],\"frames\":[";
    for (std::uint32_t i = 0; i < ticks; ++i) {
        const auto run = tasks.Run(Pass::Exec);
        Require(run && run.timing_available, "Task frame or host clock failed.");
        const auto observed = set.LastGeneratorFrame();
        SetOkay(observed.status, "Reading generator frame");
        const auto& frame = observed.value;
        SetOkay(frame.status, "Generating stage objects");
        if (i) out << ',';
        out << "{\"number\":" << frame.number << ",\"delay\":" << +frame.delay
            << ",\"visited\":" << frame.visited << ",\"armed\":" << frame.armed
            << ",\"restored\":" << frame.restored << ",\"requests\":[";
        bool first = true;
        for (const auto& event : frame.requests) {
            if (!first) out << ',';
            first = false;
            out << '[' << event.slot << ',' << event.object_id << ',';
            if (event.created) {
                const auto node = tasks.Inspect(event.created);
                Require(node && node->parent == tasks.Root(RootId::L05), "Created task has the wrong owner.");
                out << JsonString(node->name);
            } else out << "null";
            out << ']';
        }
        out << "]}";
    }
    const auto snapshot = set.Snapshot();
    SetOkay(snapshot.status, "Reading stage state");
    out << "],\"slots\":[";
    for (std::size_t i = 0; i < snapshot.value.imported_slots; ++i) {
        const auto record = Inspect(set, static_cast<sr::SlotId>(i));
        if (i) out << ',';
        out << "{\"conditions\":";
        Array(out, record.condition_words);
        out << ",\"exec_calls\":" << record.live_exec_calls << ",\"task\":";
        if (record.task_live) out << JsonString(tasks.Inspect(record.task).value().name);
        else out << "null";
        out << '}';
    }
    Require(static_cast<bool>(tasks.Shutdown()), "Stage task shutdown failed.");
    const auto closed = set.Snapshot();
    Require(closed && closed.value.live_tasks == 0 && closed.value.reserved_slots == 0 &&
            tasks.Snapshot().object_count == 0, "Stage task cleanup left live ownership.");
    out << "],\"shutdown_clean\":true}\n";
    return out.str();
}

std::string Exercise(sr::StageSetRuntime& set, sr::SlotId slot,
                     std::uint32_t ticks, const std::shared_ptr<CountingServices>& services) {
    sr::RangeInputs ranges;
    const auto before = Inspect(set, slot);
    Require((before.condition_words[0] & 1) != 0,
            "Explicit Sample2 selection requires this slot's condition bit 1; this diagnostic does not activate it.");
    Require(before.consumed_placement.has_value(), "Explicit Sample2 selection requires finite placement data.");
    // Authored diagnostic positions centered on the selected placement. These
    // are owned history inputs, not live players or recovered stage behavior.
    for (auto& player : ranges.history) for (auto& position : player) position = before.consumed_placement->position;
    ranges.reference_position = before.consumed_placement->position;
    SetOkay(set.SetRangeInputs(ranges), "Setting authored centered range history");

    TaskRuntime tasks(RuntimeConfig{32, 8, 1024, services});
    Require(static_cast<bool>(tasks.Initialize()), "Native task initialization failed.");
    const auto parent = tasks.Root(RootId::L00);
    std::vector<Observation> observations;
    observations.reserve(6);
    auto observe = [&](const char* phase) { observations.push_back({phase, Inspect(set, slot), tasks.Snapshot().object_count}); };
    observe("before_factory");
    constexpr std::array<std::uint8_t, 8> work{{0x53, 0x45, 0x54, 0x32, 1, 2, 3, 4}};
    SetOkay(set.WriteOriginalWork(slot, work.data(), work.size()), "Allocating owned diagnostic originalWork");
    const auto created = set.CreateSample2(tasks, parent, slot);
    SetOkay(created.status, "Explicit native Sample2 factory");
    observe("bound");
    Require(observations.back().record.task_live && observations.back().record.source_associated &&
            observations.back().record.sample2.has_value() && observations.back().task_count == 13,
            "Factory did not publish one associated native Sample2 task.");

    std::vector<RunObservation> runs;
    runs.reserve(static_cast<std::size_t>(ticks) + 6);
    auto run = [&](const char* phase, Pass pass, std::uint64_t expected_callbacks) {
        const auto result = tasks.RunChildren(parent, pass);
        Require(static_cast<bool>(result) && result.timing_available && result.callbacks == expected_callbacks,
                "Native Sample2 callback pass failed or has an unexpected callback count.");
        Require(tasks.Snapshot().task_nest == 0, "Native task nesting did not restore.");
        runs.push_back({phase, pass, result});
    };
    for (std::uint32_t tick = 0; tick < ticks; ++tick) run("normal", Pass::Exec, 1);
    for (const auto pass : {Pass::Disp, Pass::TDisp, Pass::PDisp, Pass::ImmAftSetRaster}) run("display", pass, 1);
    observe("after_ticks");
    const auto& after_ticks = observations.back().record;
    Require(after_ticks.sample2 && after_ticks.sample2->exec_calls == ticks, "Sample2 execution count differs.");
    const auto expected_angle = AngleBits(before.consumed_placement->angles.y) + ticks * std::uint32_t{0x38e};
    Require(AngleBits(after_ticks.sample2->angles.y) == expected_angle &&
            after_ticks.sample2->angles.x == before.consumed_placement->angles.x &&
            after_ticks.sample2->angles.z == before.consumed_placement->angles.z,
            "Sample2 source-derived angle progression differs.");

    const auto communication_before = set.RebuildCommunication(before.communication_id);
    SetOkay(communication_before.status, "Initial communication rebuild");
    const auto ended = set.SetEnd(slot);
    SetOkay(ended.status, "Source SetEnd and communication rebuild");
    Require(ended.state_committed && ended.communication.list.ok, "Source SetEnd did not commit and rebuild its list.");
    observe("after_set_end");
    const auto& after_end = observations.back().record;
    Require(after_end.task_live && !after_end.source_associated && after_end.original_work_bytes == 0 &&
            tasks.Inspect(created.handle).has_value() && (after_end.condition_words[0] & 1) == 0,
            "SetEnd must unbind and free work without destroying the native task lease.");
    Require(std::none_of(ended.communication.list.entries.begin(), ended.communication.list.entries.end(),
                        [slot](const auto& entry) { return entry.slot == slot; }),
            "Ended slot remains in its source communication list.");
    const auto duplicate = set.CreateSample2(tasks, parent, slot);
    Require(!duplicate && duplicate.status.error == sr::Error::Occupied,
            "A surviving ended task must retain its exclusive native slot lease.");
    SetOkay(set.SetConditionBits(slot, 4), "Setting the source must-kill condition");
    run("mark_kill", Pass::Exec, 1);
    observe("deferred_kill");
    const auto pending = tasks.Inspect(created.handle);
    Require(pending && (pending->signals & 1) && observations.back().record.task_live,
            "First kill callback must defer native destruction until the next sweep.");
    run("consume_kill", Pass::Exec, 0);
    observe("destroyed");
    Require(!tasks.Inspect(created.handle) && !observations.back().record.task_live &&
            observations.back().task_count == 12 && observations.back().record.original_work_bytes == 0,
            "Deferred kill did not destroy and clean the Sample2 binding.");
    Require(static_cast<bool>(tasks.Shutdown()) && static_cast<bool>(tasks.Shutdown()), "Native task shutdown failed.");
    const auto final = set.Snapshot();
    SetOkay(final.status, "Final SET state");
    Require(final.value.live_tasks == 0 && final.value.reserved_slots == 0 && final.value.work_allocations == 0 &&
            final.value.work_bytes == 0 && final.value.fault == sr::Error::None,
            "SET task/work ownership remains after cleanup.");
    Require(services->allocations == 13 && services->frees == 13 && services->outstanding == 0 &&
            services->outstanding_bytes == 0 && services->invalid_frees == 0 && services->allocation_failures == 0 &&
            services->tracking_errors == 0 && services->clock_failures == 0,
            "Actual native task storage or QPC accounting differs.");

    std::ostringstream out;
    out.imbue(std::locale::classic());
    out.precision((std::numeric_limits<float>::max_digits10));
    out << std::boolalpha << "{\n\"format\":" << JsonString(kFormat) << ",\n\"passed\":true,"
        << "\n\"source_commit\":\"2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208\","
        << "\n\"factory\":\"sample2\",\n\"activation_policy\":\"explicit host factory; existing condition bit 1 required; no serialized mapping\","
        << "\n\"scope\":\"native semantic adaptation of TObjSetObj and TObjSample2; no running stage or GameCube ABI claim\","
        << "\n\"range_input_policy\":\"authored owned player history centered on selected placement; no live players\","
        << "\n\"slot_space\":\"" << (before.stage_origin ? "compacted stage" : "serialized file") << "\","
        << "\n\"slot\":" << slot << ",\n\"ticks\":" << ticks
        << ",\n\"native_task_allocations\":" << services->allocations << ",\n\"native_task_frees\":" << services->frees
        << ",\n\"native_task_outstanding\":" << services->outstanding << ",\n\"native_task_invalid_frees\":" << services->invalid_frees
        << ",\n\"allocation_scope\":\"native task storage and explicit SET work only; no all-process leak claim\","
        << "\n\"counter_frequency_hz\":" << services->frequency << ",\n\"counter_samples\":" << services->samples
        << ",\n\"timing_units\":\"host elapsed microseconds, not FPS or original units\","
        << "\n\"communication_id\":" << +before.communication_id
        << ",\n\"communication_count_before\":" << communication_before.list.entries.size()
        << ",\n\"communication_count_after_end\":" << ended.communication.list.entries.size()
        << ",\n\"set_live_tasks_final\":" << final.value.live_tasks << ",\n\"set_work_bytes_final\":" << final.value.work_bytes
        << ",\n\"observations\":[";
    bool first = true;
    for (const auto& observation : observations) {
        if (!first) out << ',';
        first = false;
        const auto& record = observation.record;
        out << "\n{\"phase\":" << JsonString(observation.phase) << ",\"conditions\":";
        Array(out, record.condition_words);
        out << ",\"task_count\":" << observation.task_count << ",\"task_live\":" << record.task_live
            << ",\"source_associated\":" << record.source_associated << ",\"work_bytes\":" << record.original_work_bytes;
        if (record.sample2) {
            out << ",\"sample_exec_calls\":" << record.sample2->exec_calls << ",\"sample_position\":";
            VecJson(out, record.sample2->position);
            out << ",\"sample_angles\": [" << record.sample2->angles.x << ',' << record.sample2->angles.y << ',' << record.sample2->angles.z << ']';
        }
        out << '}';
    }
    out << "\n],\n\"runs\":[";
    first = true;
    for (const auto& row : runs) {
        if (!first) out << ',';
        first = false;
        out << "\n{\"phase\":" << JsonString(row.phase) << ",\"pass\":" << JsonString(PassName(row.pass))
            << ",\"callbacks\":" << row.result.callbacks << ",\"work\":" << row.result.work
            << ",\"timing_available\":" << row.result.timing_available << ",\"elapsed_microseconds\":" << row.result.elapsed_microseconds << '}';
    }
    out << "\n]}\n";
    return out.str();
}
} // namespace

int wmain(int argc, wchar_t* argv[]) {
    try {
        std::vector<std::filesystem::path> inputs;
        std::filesystem::path report, stage_prefix;
        std::optional<std::uint8_t> team_kind;
        std::uint8_t stage_mode = 0;
        std::uint32_t slot = 0, ticks = 3;
        sr::Vec3 leader;
        std::optional<sr::Vec3> second_leader;
        std::uint8_t game_byte = 0;
        std::array<bool, 13> seen{};
        const std::array<std::wstring, 13> options{{L"--input", L"--report", L"--slot", L"--factory", L"--ticks",
            L"--stage-layout", L"--stage-prefix", L"--team-index", L"--stage-mode", L"--generator",
            L"--leader", L"--second-leader", L"--game-byte-05"}};
        for (int index = 1; index < argc; ++index) {
            const std::wstring option(argv[index]);
            const auto found = std::find(options.begin(), options.end(), option);
            if (found == options.end() || index + 1 >= argc) throw std::runtime_error("Unknown option or missing value.");
            const auto number = static_cast<std::size_t>(found - options.begin());
            if (seen[number] && number != 5) throw std::runtime_error("Duplicate SET runtime option.");
            seen[number] = true;
            const wchar_t* value = argv[++index];
            if (*value == 0) throw std::runtime_error("SET runtime option values must not be empty.");
            switch (number) {
            case 0:
            case 5:
                Require(inputs.size() < sr::kMaxStageLayouts, "At most three ordered SET layouts can be imported.");
                inputs.emplace_back(value);
                break;
            case 1: report = value; break;
            case 2: slot = Decimal(value, 0, 2047); break;
            case 3: Require(std::wstring(value) == L"sample2", "Only the explicit sample2 factory is supported."); break;
            case 4: ticks = Decimal(value, 1, 1024); break;
            case 6: stage_prefix = value; break;
            case 7: team_kind = static_cast<std::uint8_t>(Decimal(value, 0, 255)); break;
            case 8: stage_mode = static_cast<std::uint8_t>(Decimal(value, 0, 255)); break;
            case 9: Require(std::wstring(value) == L"shared", "Only the shared stage registry is supported."); break;
            case 10: leader = ParseLeader(value); break;
            case 11: second_leader = ParseLeader(value); break;
            case 12: game_byte = static_cast<std::uint8_t>(Decimal(value, 0, 255)); break;
            default: throw std::runtime_error("Invalid parsed option.");
            }
        }
        Require(seen[0] + seen[5] + seen[6] == 1 && seen[1],
                "Choose --input, --stage-layout or --stage-prefix and supply --report local.json.");
        Require(seen[6] || (!seen[7] && !seen[8]), "--team-index and --stage-mode require --stage-prefix.");
        Require(seen[2] == seen[3] && (seen[3] || !seen[0]) && (seen[3] || seen[9] || !seen[4]),
                "Use --slot with --factory sample2. --ticks requires a factory or generator.");
        Require(!seen[9] || (!seen[3] && !seen[0] && ticks <= 32),
                "The generator runs 1..32 ticks on imported layouts and chooses its own factories.");
        Require(seen[9] || !(seen[10] || seen[11] || seen[12]), "Leader and game-byte options require --generator shared.");
        if (seen[6]) {
            auto paths = sr::StageLayoutPaths(stage_prefix, team_kind, stage_mode);
            SetOkay(paths.status, "Selecting stage layouts");
            inputs = std::move(paths.value);
        }
        const auto executable = Executable();
        ValidateOutput(report, executable, inputs);
        const auto missing = seen[6] ? sr::MissingLayout::EmptyLayer : sr::MissingLayout::Fail;
        auto loaded = seen[0] ? sr::StageSetRuntime::ReadFile(inputs.front(), {})
                              : sr::StageSetRuntime::LoadStageFiles(inputs, {}, {}, missing);
        if (!loaded) throw std::runtime_error(std::string("SET load failed: ") + sr::ErrorName(loaded.status.error) + ": " + loaded.detail);
        if (seen[9]) {
            WriteReport(report, executable, inputs, GeneratorReport(*loaded.runtime, ticks, leader, second_leader, game_byte));
            std::cout << "Ran " << ticks << " native stage-generator frames.\n";
        } else if (seen[3]) {
            const auto services = std::make_shared<CountingServices>(MakeHostServices());
            WriteReport(report, executable, inputs, Exercise(*loaded.runtime, static_cast<sr::SlotId>(slot), ticks, services));
            std::cout << "Explicit Sample2 SET diagnostic: " << ticks << " source-adapted Exec ticks; 13 real task allocations/frees; PASS.\n";
        } else {
            WriteReport(report, executable, inputs, StageReport(*loaded.runtime));
            std::cout << "Imported " << inputs.size() << " ordered stage SET layout(s).\n";
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
