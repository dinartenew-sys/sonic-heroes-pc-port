#include "port/archive.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
std::string JsonString(const std::string& value)
{
    const char hex[] = "0123456789abcdef";
    std::string result = "\"";
    for (unsigned char byte : value) {
        if (byte == '"') { result += "\\\""; }
        else if (byte == '\\') { result += "\\\\"; }
        else if (byte < 32) { result += "\\u00"; result += hex[byte >> 4]; result += hex[byte & 15]; }
        else { result += static_cast<char>(byte); }
    }
    return result + '"';
}
bool SameFile(const std::filesystem::path& first, const std::filesystem::path& second)
{
    if (first.empty() || second.empty()) { return false; }
    return std::filesystem::weakly_canonical(first) == std::filesystem::weakly_canonical(second) ||
        (std::filesystem::exists(first) && std::filesystem::exists(second) && std::filesystem::equivalent(first, second));
}
void WriteBytes(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes)
{
    if (std::filesystem::exists(path)) {
        if (std::filesystem::file_size(path) != bytes.size()) { throw std::runtime_error("A different extraction output already exists; preserve it first."); }
        std::ifstream existing(path, std::ios::binary);
        if (!existing || !std::equal(bytes.begin(), bytes.end(), std::istreambuf_iterator<char>(existing),
            [](std::uint8_t first, char second) { return first == static_cast<std::uint8_t>(second); })) {
            throw std::runtime_error("A different extraction output already exists; preserve it first.");
        }
        return;
    }
    if (!path.parent_path().empty()) { std::filesystem::create_directories(path.parent_path()); }
    std::ofstream output(path, std::ios::binary);
    if (!output || !output.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()))) {
        throw std::runtime_error("Extraction output write failed.");
    }
}
void EntryJson(std::ostream& output, const port::archive::Entry& entry)
{
    output << "{\"id\":" << entry.id << ",\"name\":" << JsonString(entry.name)
           << ",\"compressed_offset\":" << entry.compressed_offset << ",\"compressed_size\":" << entry.compressed_size
           << ",\"version\":" << entry.version << '}';
}
} // namespace

int wmain(int argc, wchar_t* argv[])
{
    try {
        std::filesystem::path input, outputPath, report;
        std::uint32_t id = 0;
        for (int index = 1; index < argc; ++index) {
            const std::wstring option = argv[index];
            if (index + 1 >= argc) { throw std::runtime_error("An option value is missing."); }
            const std::wstring value = argv[++index];
            if (option == L"--input" || option == L"--output" || option == L"--report") {
                auto& destination = option == L"--input" ? input : (option == L"--output" ? outputPath : report);
                if (!destination.empty()) { throw std::runtime_error("Duplicate option."); }
                destination = value;
            } else if (option == L"--entry") {
                if (id != 0 || value.empty() || value.find_first_not_of(L"0123456789") != std::wstring::npos) { throw std::runtime_error("Invalid entry ID."); }
                const auto number = std::stoul(value);
                if (number < 2 || number > 255) { throw std::runtime_error("Entry ID must be between 2 and 255."); }
                id = static_cast<std::uint32_t>(number);
            } else { throw std::runtime_error("Usage: HeroesArchive --input archive.one [--entry N --output private-file] [--report metadata.json]"); }
        }
        if (input.empty() || (!outputPath.empty() && id == 0)) { throw std::runtime_error("Archive input and an entry ID for extraction are required."); }
        if (!report.empty() && report.extension() != L".json") { throw std::runtime_error("Archive report must use .json."); }
        if (SameFile(input, outputPath) || SameFile(input, report) || SameFile(outputPath, report)) {
            throw std::runtime_error("Archive outputs must not overwrite their input or each other.");
        }
        const auto index = port::archive::ReadOneFile(input);
        port::archive::ExtractResult extraction;
        if (index.ok && id != 0) { extraction = port::archive::ExtractOneEntryFile(input, id); }
        const bool passed = index.ok && (id == 0 || extraction.ok);
        if (passed && id != 0 && !outputPath.empty()) { WriteBytes(outputPath, extraction.bytes); }
        std::ostringstream json;
        json << "{\n\"schema_version\":1,\n\"check\":\"Bounded ONE index and Expand2/PRS extraction; no game resource execution\",\n"
             << "\"input_name\":" << JsonString(input.filename().u8string()) << ",\n\"passed\":" << (passed ? "true" : "false")
             << ",\n\"input_bytes\":" << index.input_bytes << ",\n\"entry_count\":" << index.entries.size() << ",\n\"entries\":[";
        for (std::size_t number = 0; number < index.entries.size(); ++number) { if (number != 0) { json << ','; } EntryJson(json, index.entries[number]); }
        json << "],\n\"entry\":";
        if (id != 0 && extraction.entry.id != 0) { EntryJson(json, extraction.entry); } else { json << "null"; }
        json << ",\n\"expanded_bytes\":" << extraction.bytes.size() << ",\n\"consumed_input\":" << extraction.consumed_input
             << ",\n\"error\":" << JsonString(index.ok ? extraction.error : index.error) << "\n}\n";
        if (!report.empty()) {
            if (!report.parent_path().empty()) { std::filesystem::create_directories(report.parent_path()); }
            std::ofstream file(report, std::ios::binary);
            if (!file || !(file << json.str())) { throw std::runtime_error("Archive metadata report write failed."); }
        }
        std::cout << json.str();
        return passed ? 0 : 1;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 2; }
}
