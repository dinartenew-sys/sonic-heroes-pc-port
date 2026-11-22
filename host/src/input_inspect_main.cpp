#include "port/xinput.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
#include <chrono>
#include <thread>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
constexpr char kFormat[] = "sonic-heroes-windows-input-v1";
struct Sample {
    std::uint64_t elapsed_ms = 0;
    port::xinput::Snapshots raw{};
    port::input::Pads mapped{}, normalized{};
};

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
                FailWindows("Input diagnostic output path could not be inspected");
            }
        } else {
            if (attributes & FILE_ATTRIBUTE_REPARSE_POINT) {
                throw std::runtime_error("Input diagnostic output must not traverse a symbolic link, junction or reparse point.");
            }
            if (current == absolute) {
                if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
                    throw std::runtime_error("Input diagnostic report must be a regular file.");
                }
                FileHandle handle(CreateFileW(current.c_str(), FILE_READ_ATTRIBUTES,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                    FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
                if (handle.value == INVALID_HANDLE_VALUE) { FailWindows("Input diagnostic report identity could not be opened"); }
                BY_HANDLE_FILE_INFORMATION information{};
                if (!GetFileInformationByHandle(handle.value, &information)) { FailWindows("Input diagnostic report identity could not be read"); }
                if (information.nNumberOfLinks != 1 ||
                    (information.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))) {
                    throw std::runtime_error("Input diagnostic report must not replace a linked file or reparse point.");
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
            FailWindows("Input diagnostic temporary report could not be created");
        }
    }
    if (created == INVALID_HANDLE_VALUE) { throw std::runtime_error("Input diagnostic temporary report names were exhausted."); }
    try {
        FileHandle handle(created);
        std::size_t offset = 0;
        while (offset < payload.size()) {
            const auto remaining = payload.size() - offset;
            const DWORD count = static_cast<DWORD>((std::min)(remaining, static_cast<std::size_t>((std::numeric_limits<DWORD>::max)())));
            DWORD written = 0;
            if (!WriteFile(handle.value, payload.data() + offset, count, &written, nullptr) || written == 0) {
                FailWindows("Input diagnostic report write failed");
            }
            offset += written;
        }
        if (!FlushFileBuffers(handle.value)) { FailWindows("Input diagnostic report flush failed"); }
        if (!handle.Close()) { FailWindows("Input diagnostic report close failed"); }
        ValidateOutput(destination, executable);
        if (!MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            FailWindows("Input diagnostic report replacement failed");
        }
    } catch (...) {
        DeleteFileW(temporary.c_str());
        throw;
    }
}

std::filesystem::path Executable() {
    std::wstring buffer(32768, L'\0');
    const DWORD count = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    if (count == 0 || count >= buffer.size()) { FailWindows("Input diagnostic executable path could not be read"); }
    buffer.resize(count);
    return buffer;
}

std::uint32_t Number(const wchar_t* value) {
    std::uint32_t result = 0;
    if (*value == 0) throw std::runtime_error("Diagnostic numeric options must not be empty.");
    for (; *value != 0; ++value) {
        if (*value < L'0' || *value > L'9' || result > 100000u)
            throw std::runtime_error("Diagnostic numeric options require bounded decimal integers.");
        result = result * 10 + static_cast<std::uint32_t>(*value - L'0');
    }
    return result;
}

void Pad(std::ostream& output, const port::input::PadStatus& pad) {
    output << "{\"buttons\":" << pad.buttons << ",\"stick_x\":" << +pad.stick_x
           << ",\"stick_y\":" << +pad.stick_y << ",\"substick_x\":" << +pad.substick_x
           << ",\"substick_y\":" << +pad.substick_y << ",\"trigger_left\":" << +pad.trigger_left
           << ",\"trigger_right\":" << +pad.trigger_right << ",\"analog_a\":" << +pad.analog_a
           << ",\"analog_b\":" << +pad.analog_b << ",\"error\":" << +pad.error
           << ",\"reserved\":" << +pad.reserved << '}';
}

std::string Report(const std::vector<Sample>& samples, std::uint32_t interval,
                   std::size_t connected, std::size_t disconnected, std::size_t otherErrors) {
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << "{\n\"format\":" << JsonString(kFormat)
           << ",\n\"passed\":" << (otherErrors == 0 ? "true" : "false")
           << ",\n\"api\":\"Windows XInput 1.4; installed SDK xinput.lib\""
           << ",\n\"mapping_policy\":\"named-buttons-axis-divide-256-no-y-flip-v1\""
           << ",\n\"normalizer\":\"unchanged reconstructed original PADClamp\""
           << ",\n\"sample_count\":" << samples.size() << ",\n\"slots_per_sample\":4"
           << ",\n\"requested_interval_ms\":" << interval
           << ",\n\"connected_observations\":" << connected
           << ",\n\"disconnected_observations\":" << disconnected
           << ",\n\"other_error_observations\":" << otherErrors << ",\n\"samples\":[";
    bool firstSample = true;
    for (const auto& sample : samples) {
        if (!firstSample) output << ',';
        firstSample = false;
        output << "\n{\"elapsed_ms\":" << sample.elapsed_ms << ",\"slots\":[";
        for (std::size_t slot = 0; slot < sample.raw.size(); ++slot) {
            if (slot) output << ',';
            const auto& raw = sample.raw[slot];
            output << "{\"slot\":" << slot << ",\"raw\":{\"status\":" << raw.status
                   << ",\"packet_number\":" << raw.packet_number << ",\"buttons\":" << raw.buttons
                   << ",\"left_x\":" << raw.left_x << ",\"left_y\":" << raw.left_y
                   << ",\"right_x\":" << raw.right_x << ",\"right_y\":" << raw.right_y
                   << ",\"trigger_left\":" << +raw.trigger_left << ",\"trigger_right\":" << +raw.trigger_right
                   << "},\"mapped\":";
            Pad(output, sample.mapped[slot]);
            output << ",\"normalized\":";
            Pad(output, sample.normalized[slot]);
            output << '}';
        }
        output << "]}";
    }
    output << "\n]}\n";
    return output.str();
}
} // namespace

int wmain(int argc, wchar_t* argv[]) {
    try {
        std::filesystem::path report;
        std::uint32_t count = 1, interval = 0;
        bool reportSeen = false, countSeen = false, intervalSeen = false;
        for (int index = 1; index < argc; ++index) {
            const std::wstring option(argv[index]);
            if (index + 1 >= argc) throw std::runtime_error("Diagnostic options require a value.");
            const wchar_t* value = argv[++index];
            if (option == L"--report" && !reportSeen) {
                if (*value == 0) throw std::runtime_error("Diagnostic report path must not be empty.");
                report = value; reportSeen = true;
            }
            else if (option == L"--samples" && !countSeen) { count = Number(value); countSeen = true; }
            else if (option == L"--interval-ms" && !intervalSeen) { interval = Number(value); intervalSeen = true; }
            else throw std::runtime_error("Usage: HeroesInputInspect --report output.json [--samples 1..120] [--interval-ms 0..1000].");
        }
        if (report.empty() || count == 0 || count > 120 || interval > 1000 ||
            static_cast<std::uint64_t>(count - 1) * interval > 30000)
            throw std::runtime_error("Require a JSON report, 1..120 samples, 0..1000 ms interval, and at most 30 seconds requested span.");
        const auto executable = Executable();
        ValidateOutput(report, executable);
        std::vector<Sample> samples;
        samples.reserve(count);
        std::size_t connected = 0, disconnected = 0, otherErrors = 0;
        const auto start = std::chrono::steady_clock::now();
        for (std::uint32_t index = 0; index < count; ++index) {
            std::this_thread::sleep_until(start + std::chrono::milliseconds(static_cast<std::uint64_t>(index) * interval));
            Sample sample;
            sample.elapsed_ms = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now() - start).count());
            sample.raw = port::xinput::Poll();
            sample.mapped = port::xinput::Map(sample.raw);
            sample.normalized = port::input::Normalize(sample.mapped);
            for (const auto& raw : sample.raw) {
                if (raw.status == port::xinput::kSuccess) ++connected;
                else if (raw.status == port::xinput::kDeviceNotConnected) ++disconnected;
                else ++otherErrors;
            }
            samples.push_back(sample);
        }
        WriteReport(report, executable, Report(samples, interval, connected, disconnected, otherErrors));
        std::cout << "Input diagnostic: " << count << " real four-slot samples; " << connected
                  << " connected, " << disconnected << " disconnected, " << otherErrors << " other Windows errors.\n";
        return otherErrors == 0 ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
