#include "port/set_communication.hpp"
#include "port/set_layout.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <algorithm>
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
constexpr std::size_t kMaximumManifestBytes = 1024u * 1024u;
constexpr std::size_t kMaximumQueries = 256;
constexpr char kFormat[] = "sonic-heroes-set-communication-v1";

struct Query {
    std::uint8_t id = 0;
};
struct CompletedQuery {
    Query query;
    port::set_communication::Result result;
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
                    const std::filesystem::path& input,
                    const std::filesystem::path& manifest) {
    if (!HasJsonExtension(report) || SameFile(report, input) || SameFile(report, manifest)) {
        throw std::runtime_error("Require a JSON report distinct from the collision input and query manifest.");
    }
    const auto absolute = std::filesystem::absolute(report).lexically_normal();
    for (auto current = absolute; !current.empty();) {
        const DWORD attributes = GetFileAttributesW(current.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES) {
            const DWORD error = GetLastError();
            if (error != ERROR_FILE_NOT_FOUND && error != ERROR_PATH_NOT_FOUND) {
                FailWindows("SET communication output path could not be inspected");
            }
        } else {
            if (attributes & FILE_ATTRIBUTE_REPARSE_POINT) {
                throw std::runtime_error("SET communication output must not traverse a symbolic link, junction or reparse point.");
            }
            if (current == absolute) {
                if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
                    throw std::runtime_error("SET communication report must be a regular file.");
                }
                FileHandle handle(CreateFileW(current.c_str(), FILE_READ_ATTRIBUTES,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                    FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
                if (handle.value == INVALID_HANDLE_VALUE) { FailWindows("SET communication report identity could not be opened"); }
                BY_HANDLE_FILE_INFORMATION information{};
                if (!GetFileInformationByHandle(handle.value, &information)) { FailWindows("SET communication report identity could not be read"); }
                if (information.nNumberOfLinks != 1 ||
                    (information.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))) {
                    throw std::runtime_error("SET communication report must not replace a linked file or reparse point.");
                }
            }
        }
        const auto parent = current.parent_path();
        if (parent == current) { break; }
        current = parent;
    }
}

void WriteReport(const std::filesystem::path& report,
                 const std::filesystem::path& input,
                 const std::filesystem::path& manifest,
                 const std::string& payload) {
    ValidateOutput(report, input, manifest);
    const auto destination = std::filesystem::absolute(report).lexically_normal();
    std::filesystem::create_directories(destination.parent_path());
    ValidateOutput(destination, input, manifest);
    std::filesystem::path temporary;
    HANDLE created = INVALID_HANDLE_VALUE;
    for (unsigned int attempt = 0; attempt < 32; ++attempt) {
        temporary = destination.parent_path() / (destination.filename().native() + L".tmp-" +
            std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L"-" + std::to_wstring(attempt));
        created = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                              FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_WRITE_THROUGH, nullptr);
        if (created != INVALID_HANDLE_VALUE) { break; }
        if (GetLastError() != ERROR_FILE_EXISTS && GetLastError() != ERROR_ALREADY_EXISTS) {
            FailWindows("SET communication temporary report could not be created");
        }
    }
    if (created == INVALID_HANDLE_VALUE) { throw std::runtime_error("SET communication temporary report names were exhausted."); }
    try {
        FileHandle handle(created);
        std::size_t offset = 0;
        while (offset < payload.size()) {
            const auto remaining = payload.size() - offset;
            const DWORD count = static_cast<DWORD>((std::min)(remaining, static_cast<std::size_t>((std::numeric_limits<DWORD>::max)())));
            DWORD written = 0;
            if (!WriteFile(handle.value, payload.data() + offset, count, &written, nullptr) || written == 0) {
                FailWindows("SET communication report write failed");
            }
            offset += written;
        }
        if (!FlushFileBuffers(handle.value)) { FailWindows("SET communication report flush failed"); }
        if (!handle.Close()) { FailWindows("SET communication report close failed"); }
        ValidateOutput(destination, input, manifest);
        if (!MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            FailWindows("SET communication report replacement failed");
        }
    } catch (...) {
        DeleteFileW(temporary.c_str());
        throw;
    }
}

std::string ReadManifest(const std::filesystem::path& path) {
    const auto size = std::filesystem::file_size(path);
    if (size == 0 || size > kMaximumManifestBytes) { throw std::runtime_error("Query manifest must contain 1 byte through 1 MiB."); }
    std::ifstream input(path, std::ios::binary);
    if (!input) { throw std::runtime_error("Query manifest could not be opened."); }
    std::string text(static_cast<std::size_t>(size), '\0');
    input.read(text.data(), static_cast<std::streamsize>(text.size()));
    if (!input || input.gcount() != static_cast<std::streamsize>(text.size()) || input.peek() != std::char_traits<char>::eof()) {
        throw std::runtime_error("Query manifest changed or could not be read completely.");
    }
    if (text.find('\0') != std::string::npos ||
        MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0) == 0) {
        throw std::runtime_error("Query manifest must be valid UTF-8 text without NUL bytes.");
    }
    if (text.compare(0, 3, "\xef\xbb\xbf") == 0) { text.erase(0, 3); }
    return text;
}

bool EndOfRecord(std::istringstream& line) {
    line >> std::ws;
    return line.eof() || line.peek() == '#';
}

std::vector<Query> ParseManifest(const std::filesystem::path& path) {
    std::istringstream lines(ReadManifest(path));
    lines.imbue(std::locale::classic());
    std::vector<Query> result;
    std::set<unsigned int> identifiers;
    bool header = false;
    std::string text;
    while (std::getline(lines, text)) {
        std::istringstream line(text);
        line.imbue(std::locale::classic());
        if (EndOfRecord(line)) continue;
        std::string operation;
        line >> operation;
        if (!header) {
            std::string version;
            if (operation != "heroes_set_communication_queries" || !(line >> version) || version != "1" || !EndOfRecord(line))
                throw std::runtime_error("Require 'heroes_set_communication_queries 1' as the first manifest record.");
            header = true;
            continue;
        }
        std::string token;
        if (operation != "id" || !(line >> token) || token.empty() || token.size() > 3 || !EndOfRecord(line))
            throw std::runtime_error("Each communication query requires 'id' and one decimal byte value.");
        unsigned int id = 0;
        for (const unsigned char digit : token) {
            if (digit < '0' || digit > '9') throw std::runtime_error("Communication IDs must be unsigned decimal bytes.");
            id = id * 10 + static_cast<unsigned int>(digit - '0');
        }
        if (id > 255 || !identifiers.insert(id).second || result.size() >= kMaximumQueries)
            throw std::runtime_error("Require 1..256 unique communication IDs in the range 0..255.");
        result.push_back({static_cast<std::uint8_t>(id)});
    }
    if (!header || result.empty()) throw std::runtime_error("Communication manifest requires its version and at least one ID.");
    return result;
}

port::set_communication::RuntimeTable Replay(const port::set_layout::Layout& layout) {
    if (layout.raw_slots.size() != port::set_communication::kEntryCount)
        throw std::runtime_error("Serialized-condition replay requires all 2048 raw slots.");
    port::set_communication::RuntimeTable table{};
    for (std::size_t slot = 0; slot < table.size(); ++slot) {
        const auto& bytes = layout.raw_slots[slot];
        table[slot].condition_flags = (static_cast<std::uint32_t>(bytes[0x18]) << 24) |
            (static_cast<std::uint32_t>(bytes[0x19]) << 16) | (static_cast<std::uint32_t>(bytes[0x1a]) << 8) |
            static_cast<std::uint32_t>(bytes[0x1b]);
        table[slot].communication_id = bytes[0x2a];
    }
    return table;
}

std::string Report(const std::filesystem::path& input, const port::set_layout::ReadResult& decoded,
                   const port::set_communication::RuntimeTable& runtime, std::size_t queryCount,
                   const std::vector<CompletedQuery>& completed, const std::string& error) {
    std::size_t eligible = 0, eligibleZeroObjectId = 0;
    if (decoded.ok) {
        for (std::size_t slot = 0; slot < runtime.size(); ++slot) {
            if (runtime[slot].condition_flags & 1u) {
                ++eligible;
                const auto& bytes = decoded.layout.raw_slots[slot];
                if (bytes[0x28] == 0 && bytes[0x29] == 0) ++eligibleZeroObjectId;
            }
        }
    }
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << "{\n\"format\":" << JsonString(kFormat) << ",\n\"passed\":" << (error.empty() ? "true" : "false")
           << ",\n\"mode\":\"serialized-condition-replay\""
           << ",\n\"policy\":\"authored data interpretation; no original activation or spawning\""
           << ",\n\"condition_flags_offset\":24,\n\"communication_id_offset\":42,\n\"no_slot\":65535"
           << ",\n\"input_name\":" << JsonString(input.filename().u8string())
           << ",\n\"input_bytes\":" << decoded.layout.input_bytes
           << ",\n\"slot_count\":" << decoded.layout.raw_slots.size()
           << ",\n\"serialized_present_count\":" << decoded.layout.objects.size()
           << ",\n\"eligible_slot_count\":" << eligible
           << ",\n\"eligible_zero_object_id_slot_count\":" << eligibleZeroObjectId
           << ",\n\"query_count\":" << queryCount << ",\n\"error\":" << JsonString(error) << ",\n\"results\":[";
    bool first = true;
    for (const auto& completedQuery : completed) {
        if (!first) output << ',';
        first = false;
        const auto& result = completedQuery.result;
        output << "\n{\"communication_id\":" << +completedQuery.query.id
               << ",\"ok\":" << (result.ok ? "true" : "false") << ",\"error\":" << JsonString(result.error)
               << ",\"head\":";
        if (result.ok) output << result.head;
        else output << "null";
        output << ",\"tail\":";
        if (result.ok) output << result.tail;
        else output << "null";
        output << ",\"entries\":[";
        bool firstEntry = true;
        for (const auto& entry : result.entries) {
            if (!firstEntry) output << ',';
            firstEntry = false;
            output << "{\"slot\":" << entry.slot << ",\"previous\":" << entry.previous << ",\"next\":" << entry.next << '}';
        }
        output << "]}";
    }
    output << "\n]}\n";
    return output.str();
}
} // namespace

int wmain(int argc, wchar_t* argv[]) {
    try {
        std::filesystem::path input, manifest, report;
        bool modeSeen = false;
        for (int index = 1; index < argc; ++index) {
            const std::wstring option(argv[index]);
            if (index + 1 >= argc) throw std::runtime_error("SET communication options require a value.");
            const wchar_t* value = argv[++index];
            if (option == L"--mode") {
                if (modeSeen || std::wstring(value) != L"serialized-condition-replay")
                    throw std::runtime_error("Explicit unique --mode serialized-condition-replay is required; no original activation is performed.");
                modeSeen = true;
                continue;
            }
            if (option != L"--input" && option != L"--queries" && option != L"--report")
                throw std::runtime_error("Usage: HeroesSetCommunication --input layout.bin --queries ids.queries --report result.json --mode serialized-condition-replay");
            auto& destination = option == L"--input" ? input : option == L"--queries" ? manifest : report;
            if (!destination.empty() || *value == 0) throw std::runtime_error("SET communication paths must be nonempty and unique.");
            destination = value;
        }
        if (input.empty() || manifest.empty() || report.empty() || !modeSeen)
            throw std::runtime_error("Require --input, --queries, --report and explicit --mode serialized-condition-replay.");
        ValidateOutput(report, input, manifest);
        const auto queries = ParseManifest(manifest);
        const auto decoded = port::set_layout::ReadFile(input);
        std::string error = decoded.error;
        if (!decoded.ok && error.empty()) error = "SET resource could not be decoded.";
        port::set_communication::RuntimeTable runtime{};
        std::vector<CompletedQuery> completed;
        if (error.empty()) {
            runtime = Replay(decoded.layout);
            completed.reserve(queries.size());
            for (const auto& query : queries) {
                auto result = port::set_communication::Rebuild(runtime, query.id);
                if (!result.ok || !result.error.empty()) error = "One or more communication rebuilds failed; this batch did not pass.";
                completed.push_back({query, std::move(result)});
            }
        }
        WriteReport(report, input, manifest, Report(input, decoded, runtime, queries.size(), completed, error));
        std::cout << "SET communication replay: " << queries.size() << " IDs, "
                  << (error.empty() ? "passed" : "failed") << ". No original activation or spawning is performed.\n";
        return error.empty() ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
