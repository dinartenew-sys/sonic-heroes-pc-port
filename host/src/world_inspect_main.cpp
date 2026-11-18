#include "port/world.hpp"
#include "port/native_world.hpp"

#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <set>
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
                result += "\\u00"; result += hex[byte >> 4]; result += hex[byte & 15];
            } else { result += static_cast<char>(byte); }
        }
    }
    return result + '"';
}

template<typename T, std::size_t N>
void Array(std::ostream& output, const std::array<T, N>& values)
{
    output << '[';
    for (std::size_t index = 0; index < N; ++index) {
        if (index != 0) { output << ','; }
        output << +values[index];
    }
    output << ']';
}

std::size_t SectorCount(const port::world::DecodeResult& decoded) { return decoded.sectors.size(); }
std::size_t SectorCount(const port::native_world::DecodeResult& decoded) { return decoded.sector_count; }
void NativeMetadata(std::ostream&, const port::world::DecodeResult&) {}
void NativeMetadata(std::ostream& output, const port::native_world::DecodeResult& decoded)
{
    output << "  \"native\": true,\n  \"populated_sector_count\":" << decoded.populated_sector_count
           << ",\n  \"display_list_count\":" << decoded.display_list_count
           << ",\n  \"primitive_count\":" << decoded.primitive_count
           << ",\n  \"declared_vertices\":" << decoded.declared_vertices
           << ",\n  \"declared_triangles\":" << decoded.declared_triangles
           << ",\n  \"emitted_triangles\":" << decoded.emitted_triangles
           << ",\n  \"degenerate_triangles\":" << decoded.degenerate_triangles << ",\n";
}
template<typename Result>
std::string Report(const std::filesystem::path& input, const Result& decoded)
{
    const auto& model = decoded.model;
    std::set<std::string> names;
    for (const auto& material : model.materials) { if (!material.texture_name.empty()) { names.insert(material.texture_name); } }
    std::ostringstream output;
    output << std::setprecision(std::numeric_limits<float>::max_digits10)
           << "{\n  \"schema_version\": 1,\n"
           << "  \"check\": \"Bounded static RWWorld conversion; no game stage boot\",\n"
           << "  \"input_name\": " << JsonString(input.filename().u8string()) << ",\n"
           << "  \"passed\": " << (decoded.ok ? "true" : "false") << ",\n"
           << "  \"flags\": " << decoded.flags << ",\n"
           << "  \"plane_count\": " << decoded.plane_count << ",\n"
           << "  \"sector_count\": " << SectorCount(decoded) << ",\n"
           << "  \"inverse_origin\": "; Array(output, decoded.inverse_world_origin);
    output << ",\n  \"declared_bounds_min\": "; Array(output, decoded.declared_bounds_min);
    output << ",\n  \"declared_bounds_max\": "; Array(output, decoded.declared_bounds_max);
    output << ",\n  \"frame_count\": " << model.frame_count << ",\n"
           << "  \"geometry_count\": " << model.geometry_count << ",\n"
           << "  \"atomic_count\": " << model.atomic_count << ",\n"
           << "  \"vertex_count\": " << model.vertices.size() << ",\n"
           << "  \"triangle_count\": " << model.indices.size() / 3 << ",\n"
           << "  \"mesh_count\": " << model.meshes.size() << ",\n"
           << "  \"material_count\": " << model.materials.size() << ",\n"
           << "  \"bounds_min\": "; Array(output, model.bounds_min);
    output << ",\n  \"bounds_max\": "; Array(output, model.bounds_max);
    output << ",\n  \"texture_names\": [";
    bool first = true;
    for (const auto& name : names) { if (!first) { output << ','; } output << JsonString(name); first = false; }
    output << "],\n"; NativeMetadata(output, decoded);
    output << "  \"error\": " << JsonString(decoded.error) << "\n}\n";
    return output.str();
}

void Dump(std::ostream& output, const port::model::Model& model)
{
    output << std::setprecision(std::numeric_limits<float>::max_digits10)
           << "{\n\"frame_count\":" << model.frame_count
           << ",\"geometry_count\":" << model.geometry_count << ",\"atomic_count\":" << model.atomic_count
           << ",\"bounds_min\":"; Array(output, model.bounds_min);
    output << ",\"bounds_max\":"; Array(output, model.bounds_max);
    output << ",\n\"vertices\":[";
    for (std::size_t index = 0; index < model.vertices.size(); ++index) {
        if (index != 0) { output << ','; }
        const auto& vertex = model.vertices[index];
        output << "\n[" << vertex.position[0] << ',' << vertex.position[1] << ',' << vertex.position[2]
               << ',' << vertex.uv[0] << ',' << vertex.uv[1]
               << ',' << vertex.color[0] << ',' << vertex.color[1] << ',' << vertex.color[2] << ',' << vertex.color[3] << ']';
    }
    output << "],\n\"indices\":[";
    for (std::size_t index = 0; index < model.indices.size(); ++index) {
        if (index != 0) { output << ','; } output << model.indices[index];
    }
    output << "],\n\"meshes\":[";
    for (std::size_t index = 0; index < model.meshes.size(); ++index) {
        if (index != 0) { output << ','; }
        const auto& mesh = model.meshes[index];
        output << "{\"first_index\":" << mesh.first_index << ",\"index_count\":" << mesh.index_count
               << ",\"material_index\":" << mesh.material_index << '}';
    }
    output << "],\n\"materials\":[";
    for (std::size_t index = 0; index < model.materials.size(); ++index) {
        if (index != 0) { output << ','; }
        const auto& material = model.materials[index];
        output << "{\"color\":"; Array(output, material.color);
        output << ",\"texture_name\":" << JsonString(material.texture_name)
               << ",\"mask_name\":" << JsonString(material.mask_name)
               << ",\"filter_addressing\":" << material.filter_addressing << '}';
    }
    output << "]\n}\n";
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
    if (!file) { throw std::runtime_error("Could not open model output."); }
    return file;
}
} // namespace

int wmain(int argc, wchar_t* argv[])
{
    try {
        std::filesystem::path input, report, dump;
        bool native = false;
        for (int index = 1; index < argc; ++index) {
            const std::wstring option = argv[index];
            if (option == L"--native" && !native) { native = true; }
            else if ((option == L"--input" || option == L"--report" || option == L"--dump") && index + 1 < argc) {
                auto& destination = option == L"--input" ? input : (option == L"--report" ? report : dump);
                if (!destination.empty()) { throw std::runtime_error("Duplicate option."); }
                destination = argv[++index];
            } else { throw std::runtime_error("Usage: HeroesWorldInspect [--native] --input file [--report summary.json] [--dump private-model.json]"); }
        }
        if (input.empty()) { throw std::runtime_error("An explicit --input file is required."); }
        if ((!report.empty() && report.extension() != L".json") || (!dump.empty() && dump.extension() != L".json")) {
            throw std::runtime_error("Model outputs must use .json extensions.");
        }
        if (SameFile(input, report) || SameFile(input, dump) || SameFile(report, dump)) {
            throw std::runtime_error("Model outputs must not overwrite their input or each other.");
        }
        const auto inspect = [&](const auto& decoded) {
            const auto summary = Report(input, decoded);
            if (!report.empty()) { auto output = OpenOutput(report); if (!(output << summary)) { throw std::runtime_error("Model report write failed."); } }
            if (decoded.ok && !dump.empty()) {
                auto output = OpenOutput(dump); Dump(output, decoded.model);
                if (!output) { throw std::runtime_error("Private model dump write failed."); }
            }
            std::cout << summary;
            return decoded.ok ? 0 : 1;
        };
        return native ? inspect(port::native_world::DecodeFile(input)) : inspect(port::world::DecodeWorldFile(input));
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 2; }
}
