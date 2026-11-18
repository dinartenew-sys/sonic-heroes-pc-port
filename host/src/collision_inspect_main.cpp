#include "port/collision.hpp"
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
std::string JsonString(const std::string& value) {
    constexpr char hex[] = "0123456789abcdef"; std::string result = "\"";
    for (unsigned char byte : value) {
        if (byte == '"' || byte == '\\') { result += '\\'; result += static_cast<char>(byte); }
        else if (byte < 32) { result += "\\u00"; result += hex[byte >> 4]; result += hex[byte & 15]; }
        else { result += static_cast<char>(byte); }
    }
    return result + '"';
}
template<class Values> void Array(std::ostream& output, const Values& values) {
    output << '['; bool first = true;
    for (const auto& value : values) { if (!first) { output << ','; } first = false; output << +value; }
    output << ']';
}
void Dump(std::ostream& output, const port::collision::Resource& resource) {
    const auto& h = resource.header;
    output << std::setprecision(std::numeric_limits<float>::max_digits10)
           << "{\n\"format\":\"sonic-heroes-collision-v1\",\n\"header\":{\"file_size\":" << h.file_size
           << ",\"node_offset\":" << h.node_offset << ",\"polygon_offset\":" << h.polygon_offset
           << ",\"position_offset\":" << h.position_offset << ",\"root_center\":"; Array(output, h.root_center);
    output << ",\"root_length\":" << h.root_length << ",\"max_depth\":" << h.max_depth
           << ",\"polygon_count\":" << h.polygon_count << ",\"position_count\":" << h.position_count << ",\"node_count\":" << h.node_count << "},\n\"positions\":[";
    bool first = true;
    for (const auto& position : resource.positions) { if (!first) { output << ','; } first = false; output << '\n'; Array(output, position); }
    output << "],\n\"polygons\":["; first = true;
    for (const auto& polygon : resource.polygons) {
        if (!first) { output << ','; } first = false;
        output << "\n{\"indices\":"; Array(output, polygon.indices);
        output << ",\"neighbors\":"; Array(output, polygon.neighbors);
        output << ",\"normal\":"; Array(output, polygon.normal);
        output << ",\"attribute\":" << polygon.attribute << ",\"group\":" << polygon.group << ",\"reserved\":"; Array(output, polygon.reserved); output << '}';
    }
    output << "],\n\"nodes\":["; first = true;
    for (const auto& node : resource.nodes) {
        if (!first) { output << ','; } first = false;
        output << "\n{\"number\":" << node.number << ",\"parent\":" << node.parent << ",\"first_child\":" << node.first_child << ",\"neighbors\":"; Array(output, node.neighbors);
        output << ",\"reference_count\":" << node.reference_count << ",\"raw_reference_word\":" << node.raw_reference_word
               << ",\"grid_x\":" << node.grid_x << ",\"grid_z\":" << node.grid_z << ",\"depth\":" << +node.depth << ",\"reserved\":"; Array(output, node.reserved);
        output << ",\"references\":"; Array(output, node.references); output << '}';
    }
    output << "],\n\"raw_bytes\":"; Array(output, resource.raw_bytes); output << "\n}\n";
}
std::string Summary(const std::filesystem::path& input, const port::collision::ReadResult& decoded) {
    const auto& r = decoded.resource; std::map<std::uint32_t, std::size_t> attributes; std::set<std::uint16_t> groups;
    for (const auto& polygon : r.polygons) { ++attributes[polygon.attribute]; groups.insert(polygon.group); }
    std::ostringstream output;
    output << std::setprecision(std::numeric_limits<float>::max_digits10)
           << "{\n\"schema_version\":1,\n\"check\":\"Bounded collision serialization and tree validation; no original collision behavior\",\n\"input_name\":" << JsonString(input.filename().u8string())
           << ",\n\"passed\":" << (decoded.ok ? "true" : "false") << ",\n\"input_bytes\":" << r.raw_bytes.size()
           << ",\n\"position_count\":" << r.positions.size() << ",\n\"polygon_count\":" << r.polygons.size()
           << ",\n\"node_count\":" << r.nodes.size() << ",\n\"reference_occurrences\":" << r.reference_occurrences
           << ",\n\"referenced_polygon_count\":" << r.referenced_polygon_count
           << ",\n\"header_max_depth\":" << r.header.max_depth << ",\n\"deepest_node\":" << +r.deepest_node
           << ",\n\"bounds_min\":"; Array(output, r.bounds_min); output << ",\n\"bounds_max\":"; Array(output, r.bounds_max);
    output << ",\n\"group_count\":" << groups.size() << ",\n\"attributes\":["; bool first = true;
    for (const auto& entry : attributes) { if (!first) { output << ','; } first = false; output << "{\"attribute\":" << entry.first << ",\"count\":" << entry.second << '}'; }
    output << "],\n\"error\":" << JsonString(decoded.error) << "\n}\n"; return output.str();
}
bool SameFile(const std::filesystem::path& a, const std::filesystem::path& b) {
    if (a.empty() || b.empty()) { return false; }
    const auto first = std::filesystem::weakly_canonical(a).native();
    const auto second = std::filesystem::weakly_canonical(b).native();
    // Reject case-only aliases conservatively even before outputs exist.
    return CompareStringOrdinal(first.c_str(), -1, second.c_str(), -1, TRUE) == CSTR_EQUAL ||
        (std::filesystem::exists(a) && std::filesystem::exists(b) && std::filesystem::equivalent(a, b));
}
std::ofstream Output(const std::filesystem::path& path) {
    if (!path.parent_path().empty()) { std::filesystem::create_directories(path.parent_path()); }
    std::ofstream output(path, std::ios::binary | std::ios::trunc); if (!output) { throw std::runtime_error("Collision output could not be opened."); } return output;
}
}
int wmain(int argc, wchar_t* argv[]) {
    try {
        std::filesystem::path input, report, dump;
        for (int index = 1; index < argc; ++index) {
            const std::wstring option = argv[index];
            if ((option == L"--input" || option == L"--report" || option == L"--dump") && index + 1 < argc) {
                auto& path = option == L"--input" ? input : option == L"--report" ? report : dump;
                if (!path.empty()) { throw std::runtime_error("Duplicate collision inspector option."); } path = argv[++index];
            } else { throw std::runtime_error("Usage: HeroesCollisionInspect --input file [--report summary.json] [--dump private-data.json]"); }
        }
        if (input.empty() || (!report.empty() && report.extension() != L".json") || (!dump.empty() && dump.extension() != L".json") ||
            SameFile(input, report) || SameFile(input, dump) || SameFile(report, dump)) { throw std::runtime_error("Require collision input and distinct JSON outputs."); }
        const auto decoded = port::collision::ReadFile(input); const auto summary = Summary(input, decoded);
        if (!report.empty()) { auto output = Output(report); if (!(output << summary)) { throw std::runtime_error("Collision report write failed."); } }
        if (decoded.ok && !dump.empty()) {
            if (SameFile(input, dump) || SameFile(report, dump)) { throw std::runtime_error("Collision dump aliases an input or created report."); }
            auto output = Output(dump); Dump(output, decoded.resource); if (!output) { throw std::runtime_error("Private collision dump write failed."); }
        }
        std::cout << summary; return decoded.ok ? 0 : 1;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 2; }
}
