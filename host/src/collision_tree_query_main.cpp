#include "port/collision_tree.hpp"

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
constexpr std::size_t kMaximumIdBytes = 128;
constexpr char kFormat[] = "sonic-heroes-collision-tree-query-v1";

struct Query {
    std::string id;
    std::array<float, 3> point{};
};
struct CompletedQuery {
    Query query;
    port::collision_tree::LookupResult result;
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
                FailWindows("Collision query output path could not be inspected");
            }
        } else {
            if (attributes & FILE_ATTRIBUTE_REPARSE_POINT) {
                throw std::runtime_error("Collision query output must not traverse a symbolic link, junction or reparse point.");
            }
            if (current == absolute) {
                if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
                    throw std::runtime_error("Collision query report must be a regular file.");
                }
                FileHandle handle(CreateFileW(current.c_str(), FILE_READ_ATTRIBUTES,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                    FILE_FLAG_OPEN_REPARSE_POINT, nullptr));
                if (handle.value == INVALID_HANDLE_VALUE) { FailWindows("Collision query report identity could not be opened"); }
                BY_HANDLE_FILE_INFORMATION information{};
                if (!GetFileInformationByHandle(handle.value, &information)) { FailWindows("Collision query report identity could not be read"); }
                if (information.nNumberOfLinks != 1 ||
                    (information.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY))) {
                    throw std::runtime_error("Collision query report must not replace a linked file or reparse point.");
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
            FailWindows("Collision query temporary report could not be created");
        }
    }
    if (created == INVALID_HANDLE_VALUE) { throw std::runtime_error("Collision query temporary report names were exhausted."); }
    try {
        FileHandle handle(created);
        std::size_t offset = 0;
        while (offset < payload.size()) {
            const auto remaining = payload.size() - offset;
            const DWORD count = static_cast<DWORD>((std::min)(remaining, static_cast<std::size_t>((std::numeric_limits<DWORD>::max)())));
            DWORD written = 0;
            if (!WriteFile(handle.value, payload.data() + offset, count, &written, nullptr) || written == 0) {
                FailWindows("Collision query report write failed");
            }
            offset += written;
        }
        if (!FlushFileBuffers(handle.value)) { FailWindows("Collision query report flush failed"); }
        if (!handle.Close()) { FailWindows("Collision query report close failed"); }
        ValidateOutput(destination, input, manifest);
        if (!MoveFileExW(temporary.c_str(), destination.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            FailWindows("Collision query report replacement failed");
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

bool IsWhitespace(int character) noexcept {
    return character == ' ' || character == '\t' || character == '\r' || character == '\n' ||
           character == '\v' || character == '\f';
}

std::vector<Query> ParseManifest(const std::filesystem::path& path) {
    std::istringstream lines(ReadManifest(path));
    lines.imbue(std::locale::classic());
    std::vector<Query> result;
    std::set<std::string> identifiers;
    bool header = false;
    std::size_t lineNumber = 0;
    std::string text;
    while (std::getline(lines, text)) {
        ++lineNumber;
        std::istringstream line(text);
        line.imbue(std::locale::classic());
        if (EndOfRecord(line)) { continue; }
        std::string operation;
        line >> operation;
        if (!header) {
            std::string version;
            if (operation != "heroes_collision_tree_queries" || !(line >> version) || version != "1" || !EndOfRecord(line)) {
                throw std::runtime_error("Query manifest requires 'heroes_collision_tree_queries 1' as its first record.");
            }
            header = true;
            continue;
        }
        Query query;
        line >> std::ws;
        if (operation != "point" || line.peek() != '"' || !(line >> std::quoted(query.id))) {
            throw std::runtime_error("Invalid point record or quoted identifier at manifest line " + std::to_string(lineNumber) + '.');
        }
        if (!IsWhitespace(line.peek())) {
            throw std::runtime_error("Point components must be separated from the quoted identifier by whitespace.");
        }
        if (query.id.empty() || query.id.size() > kMaximumIdBytes ||
            query.id.find_first_of("\r\n") != std::string::npos) {
            throw std::runtime_error("Query identifiers must contain 1 through 128 UTF-8 bytes without control characters.");
        }
        for (const unsigned char byte : query.id) {
            if (byte < 32 || byte == 127) { throw std::runtime_error("Query identifiers cannot contain control characters."); }
        }
        for (float& component : query.point) {
            std::string token;
            if (!(line >> token)) { throw std::runtime_error("Point record needs exactly three numeric components."); }
            std::istringstream number(token);
            number.imbue(std::locale::classic());
            if (!(number >> component) || !std::isfinite(component)) {
                throw std::runtime_error("Query components must be finite float32 values at line " + std::to_string(lineNumber) + '.');
            }
            number >> std::ws;
            if (!number.eof()) { throw std::runtime_error("Each point component must be one complete decimal numeric token."); }
        }
        if (!EndOfRecord(line)) { throw std::runtime_error("Unexpected trailing query syntax at line " + std::to_string(lineNumber) + '.'); }
        if (!identifiers.insert(query.id).second) { throw std::runtime_error("Query identifiers must be unique."); }
        if (result.size() >= kMaximumQueries) { throw std::runtime_error("Query manifest exceeds its 256-query budget."); }
        result.push_back(std::move(query));
    }
    if (!header || result.empty()) { throw std::runtime_error("Query manifest must declare its version and at least one point query."); }
    return result;
}

std::string Report(const std::filesystem::path& input, const port::collision_tree::ReadResult& decoded,
                   std::size_t queryCount, const std::vector<CompletedQuery>& completed, const std::string& error) {
    const bool passed = error.empty();
    const auto header = decoded.tree.HeaderMetadata();
    std::ostringstream output;
    output.imbue(std::locale::classic());
    output << std::setprecision(std::numeric_limits<double>::max_digits10)
           << "{\n\"format\":" << JsonString(kFormat) << ",\n\"passed\":" << (passed ? "true" : "false")
           << ",\n\"input_name\":" << JsonString(input.filename().u8string())
           << ",\n\"input_bytes\":" << header.file_size
           << ",\n\"node_count\":" << header.node_count << ",\n\"raw_root_length\":" << header.root_length
           << ",\n\"effective_root_length\":" << decoded.tree.EffectiveRootLength()
           << ",\n\"query_count\":" << queryCount << ",\n\"error\":" << JsonString(error) << ",\n\"results\":[";
    bool first = true;
    for (const auto& completedQuery : completed) {
        if (!first) { output << ','; }
        first = false;
        const auto& query = completedQuery.query;
        const auto& result = completedQuery.result;
        output << "\n{\"id\":" << JsonString(query.id) << ",\"point\":";
        Array(output, query.point);
        output << ",\"ok\":" << (result.ok ? "true" : "false")
               << ",\"error\":" << JsonString(result.error) << ",\"node\":";
        if (result.ok) {
            const auto& node = result.node;
            output << "{\"number\":" << node.number << ",\"parent\":" << node.parent
                   << ",\"first_child\":" << node.first_child << ",\"neighbors\":";
            Array(output, node.neighbors);
            output << ",\"reference_count\":" << node.reference_count
                   << ",\"raw_reference_word\":" << node.raw_reference_word
                   << ",\"grid_x\":" << node.grid_x << ",\"grid_z\":" << node.grid_z
                   << ",\"depth\":" << +node.depth << ",\"reserved\":";
            Array(output, node.reserved);
            output << ",\"references\":";
            Array(output, node.references);
            output << "},\"center\":";
            Array(output, result.center);
        } else {
            output << "null,\"center\":null";
        }
        output << '}';
    }
    output << "\n]}\n";
    return output.str();
}
} // namespace

int wmain(int argc, wchar_t* argv[]) {
    try {
        std::filesystem::path input, manifest, report;
        for (int index = 1; index < argc; ++index) {
            const std::wstring option(argv[index]);
            if ((option != L"--input" && option != L"--queries" && option != L"--report") || index + 1 >= argc) {
                throw std::runtime_error("Usage: HeroesCollisionTreeQuery --input file.cl --queries manifest.queries --report result.json");
            }
            auto& destination = option == L"--input" ? input : option == L"--queries" ? manifest : report;
            if (!destination.empty()) { throw std::runtime_error("Duplicate collision query command-line option."); }
            destination = argv[++index];
            if (destination.empty()) { throw std::runtime_error("Collision query command-line paths must not be empty."); }
        }
        if (input.empty() || manifest.empty() || report.empty()) {
            throw std::runtime_error("Require --input, --queries and --report.");
        }
        ValidateOutput(report, input, manifest);
        const auto queries = ParseManifest(manifest);
        const auto decoded = port::collision_tree::ReadFile(input);
        std::string error = decoded.error;
        if (!decoded.ok && error.empty()) { error = "Collision tree resource could not be initialized."; }
        std::vector<CompletedQuery> completed;
        if (error.empty()) {
            completed.reserve(queries.size());
            for (const auto& query : queries) {
                auto result = decoded.tree.LocateNode(query.point);
                if (!result.ok || !result.error.empty()) { error = "One or more point lookups failed; this batch did not pass."; }
                completed.push_back({query, std::move(result)});
            }
        }
        const auto payload = Report(input, decoded, queries.size(), completed, error);
        WriteReport(report, input, manifest, payload);
        std::cout << "Collision point-to-leaf batch: " << queries.size() << " queries, "
                  << (error.empty() ? "passed" : "failed") << ". This executes reconstructed original X/Z node lookup only.\n";
        return error.empty() ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
