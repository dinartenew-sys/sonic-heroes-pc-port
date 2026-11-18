#include "port/set_layout.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
std::string JsonString(const std::string& value)
{
    constexpr char hex[] = "0123456789abcdef";
    std::string result = "\"";
    for (unsigned char byte : value) {
        if (byte == '"' || byte == '\\') { result += '\\'; result += static_cast<char>(byte); }
        else if (byte < 0x20) { result += "\\u00"; result += hex[byte >> 4]; result += hex[byte & 15]; }
        else { result += static_cast<char>(byte); }
    }
    return result + '"';
}
template<typename T, std::size_t N>
void Array(std::ostream& output, const std::array<T, N>& values)
{
    output << '[';
    for (std::size_t index = 0; index < N; ++index) {
        if (index) { output << ','; }
        output << +values[index];
    }
    output << ']';
}
void Dump(std::ostream& output, const port::set_layout::Layout& layout)
{
    output << std::setprecision(std::numeric_limits<float>::max_digits10)
           << "{\n\"input_bytes\":" << layout.input_bytes << ",\n\"raw_slots\":[";
    for (std::size_t index = 0; index < layout.raw_slots.size(); ++index) {
        if (index) { output << ','; } output << '\n'; Array(output, layout.raw_slots[index]);
    }
    output << "],\n\"objects\":[";
    for (std::size_t index = 0; index < layout.objects.size(); ++index) {
        if (index) { output << ','; }
        const auto& object = layout.objects[index];
        output << "\n{\"slot_index\":" << object.slot_index << ",\"position\":"; Array(output, object.position);
        output << ",\"rotation\":"; Array(output, object.rotation);
        output << ",\"raw_groups\":[";
        for (std::size_t group = 0; group < object.raw_groups.size(); ++group) {
            if (group) { output << ','; } Array(output, object.raw_groups[group]);
        }
        output << "],\"list\":" << +object.list << ",\"type\":" << +object.type
               << ",\"communication_id\":" << +object.communication_id << ",\"range\":" << +object.range
               << ",\"object_id\":" << object.object_id << ",\"misc_index\":" << object.misc_index
               << ",\"misc_payload_offset\":" << object.misc_payload_offset << '}';
    }
    output << "],\n\"misc_records\":[";
    for (std::size_t index = 0; index < layout.misc_records.size(); ++index) {
        if (index) { output << ','; }
        const auto& record = layout.misc_records[index];
        output << "\n{\"header\":"; Array(output, record.header);
        output << ",\"bytes\":"; Array(output, record.bytes); output << '}';
    }
    output << "]\n}\n";
}
std::string Report(const std::filesystem::path& input, const port::set_layout::ReadResult& result)
{
    std::ostringstream output;
    output << "{\n  \"schema_version\":1,\n  \"check\":\"Bounded SET serialization; no object behavior or stage boot\",\n"
           << "  \"input_name\":" << JsonString(input.filename().u8string())
           << ",\n  \"passed\":" << (result.ok ? "true" : "false")
           << ",\n  \"input_bytes\":" << result.layout.input_bytes
           << ",\n  \"slot_count\":" << result.layout.raw_slots.size()
           << ",\n  \"object_count\":" << result.layout.objects.size()
           << ",\n  \"misc_count\":" << result.layout.misc_records.size()
           << ",\n  \"object_ids\":[";
    std::map<std::uint16_t, std::size_t> counts;
    for (const auto& object : result.layout.objects) { ++counts[object.object_id]; }
    bool first = true;
    for (const auto& count : counts) {
        if (!first) { output << ','; } first = false;
        output << "{\"id\":" << count.first << ",\"count\":" << count.second << '}';
    }
    output << "],\n  \"error\":" << JsonString(result.error) << "\n}\n";
    return output.str();
}
bool SameFile(const std::filesystem::path& first, const std::filesystem::path& second)
{
    if (first.empty() || second.empty()) { return false; }
    return std::filesystem::weakly_canonical(first) == std::filesystem::weakly_canonical(second) ||
        (std::filesystem::exists(first) && std::filesystem::exists(second) && std::filesystem::equivalent(first, second));
}
std::ofstream OpenOutput(const std::filesystem::path& path)
{
    if (!path.parent_path().empty()) { std::filesystem::create_directories(path.parent_path()); }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) { throw std::runtime_error("Could not open SET output."); }
    return file;
}
} // namespace

int wmain(int argc, wchar_t* argv[])
{
    try {
        std::filesystem::path input, report, dump;
        for (int index = 1; index < argc; ++index) {
            const std::wstring option = argv[index];
            if ((option == L"--input" || option == L"--report" || option == L"--dump") && index + 1 < argc) {
                auto& destination = option == L"--input" ? input : (option == L"--report" ? report : dump);
                if (!destination.empty()) { throw std::runtime_error("Duplicate option."); }
                destination = argv[++index];
            } else { throw std::runtime_error("Usage: HeroesSetInspect --input file [--report summary.json] [--dump private-layout.json]"); }
        }
        if (input.empty()) { throw std::runtime_error("An explicit --input file is required."); }
        if ((!report.empty() && report.extension() != L".json") || (!dump.empty() && dump.extension() != L".json")) {
            throw std::runtime_error("SET outputs must use .json extensions.");
        }
        if (SameFile(input, report) || SameFile(input, dump) || SameFile(report, dump)) {
            throw std::runtime_error("SET outputs must not overwrite their input or each other.");
        }
        const auto decoded = port::set_layout::ReadFile(input);
        const auto summary = Report(input, decoded);
        if (!report.empty()) { auto output = OpenOutput(report); if (!(output << summary)) { throw std::runtime_error("SET report write failed."); } }
        std::cout << summary;
        if (!decoded.ok) { return 1; }
        if (!dump.empty()) { auto output = OpenOutput(dump); Dump(output, decoded.layout); if (!output) { throw std::runtime_error("SET dump write failed."); } }
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 2; }
}
