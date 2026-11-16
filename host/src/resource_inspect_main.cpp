#include "port/resource_stream.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {
std::string JsonString(const std::string& value)
{
    constexpr char hex[] = "0123456789abcdef";
    std::string result = "\"";
    for (unsigned char byte : value) {
        switch (byte) {
        case '"': result += "\\\""; break;
        case '\\': result += "\\\\"; break;
        case '\n': result += "\\n"; break;
        case '\r': result += "\\r"; break;
        case '\t': result += "\\t"; break;
        default:
            if (byte < 0x20) {
                result += "\\u00";
                result += hex[byte >> 4];
                result += hex[byte & 15];
            } else {
                result += static_cast<char>(byte);
            }
        }
    }
    return result + '"';
}

std::string MakeReport(const std::filesystem::path& input,
                       const port::resource::Inspection& inspection)
{
    std::ostringstream output;
    output << "{\n  \"schema_version\": 1,\n"
           << "  \"check\": \"Top-level RenderWare headers through reconstructed code; no payload decoding\",\n"
           << "  \"input_name\": " << JsonString(input.filename().u8string()) << ",\n"
           << "  \"passed\": " << (inspection.ok ? "true" : "false") << ",\n"
           << "  \"input_bytes\": " << inspection.input_bytes << ",\n"
           << "  \"error\": " << JsonString(inspection.error) << ",\n"
           << "  \"chunks\": [";
    for (std::size_t index = 0; index < inspection.chunks.size(); ++index) {
        const auto& chunk = inspection.chunks[index];
        output << (index == 0 ? "\n" : ",\n")
               << "    {\"header_offset\": " << chunk.header_offset
               << ", \"type\": " << chunk.type
               << ", \"payload_size\": " << chunk.payload_size
               << ", \"version\": " << chunk.version
               << ", \"build\": " << chunk.build
               << ", \"source_classification\": " << (chunk.is_complex ? "true" : "false") << '}';
    }
    output << "\n  ]\n}\n";
    return output.str();
}
} // namespace

int wmain(int argc, wchar_t* argv[])
{
    try {
        std::filesystem::path input;
        std::filesystem::path report;
        for (int index = 1; index < argc; ++index) {
            const std::wstring option = argv[index];
            if ((option == L"--input" || option == L"--report") && index + 1 < argc) {
                auto& destination = option == L"--input" ? input : report;
                if (!destination.empty()) { throw std::runtime_error("Duplicate option."); }
                destination = argv[++index];
            } else {
                throw std::runtime_error("Usage: HeroesResourceInspect --input file [--report metadata.json]");
            }
        }
        if (input.empty()) { throw std::runtime_error("An explicit --input file is required."); }
        if (!report.empty()) {
            if (report.extension() != L".json") { throw std::runtime_error("Report must use a .json extension."); }
            const auto inputPath = std::filesystem::weakly_canonical(input);
            const auto reportPath = std::filesystem::weakly_canonical(report);
            if (inputPath == reportPath ||
                (std::filesystem::exists(report) && std::filesystem::equivalent(input, report))) {
                throw std::runtime_error("Report must not overwrite the input file.");
            }
        }
        const auto inspection = port::resource::InspectFile(input);
        const auto json = MakeReport(input, inspection);
        if (!report.empty()) {
            if (!report.parent_path().empty()) { std::filesystem::create_directories(report.parent_path()); }
            std::ofstream file(report, std::ios::binary | std::ios::trunc);
            if (!file || !(file << json)) { throw std::runtime_error("Could not write metadata report."); }
        }
        std::cout << json;
        return inspection.ok ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
