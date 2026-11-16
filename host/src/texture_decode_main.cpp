#include "port/texture.hpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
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

bool SameFile(const std::filesystem::path& first, const std::filesystem::path& second)
{
    if (first.empty() || second.empty()) { return false; }
    return std::filesystem::weakly_canonical(first) == std::filesystem::weakly_canonical(second) ||
        (std::filesystem::exists(first) && std::filesystem::exists(second) && std::filesystem::equivalent(first, second));
}

void WriteFile(const std::filesystem::path& path, const char* bytes, std::size_t size)
{
    if (path.empty()) { return; }
    if (!path.parent_path().empty()) { std::filesystem::create_directories(path.parent_path()); }
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file || !file.write(bytes, static_cast<std::streamsize>(size))) { throw std::runtime_error("Could not write texture output."); }
}

std::string MakeReport(const std::filesystem::path& input, std::size_t index,
                       const port::texture::DecodeResult& decoded)
{
    const auto& image = decoded.image;
    std::size_t transparent = 0, partial = 0;
    for (std::size_t offset = 3; offset < image.rgba.size(); offset += 4) {
        transparent += image.rgba[offset] == 0 ? 1u : 0u;
        partial += image.rgba[offset] != 0 && image.rgba[offset] != 255 ? 1u : 0u;
    }
    std::ostringstream output;
    output << "{\n  \"schema_version\": 1,\n"
           << "  \"check\": \"Bounded GameCube TXD base-level conversion; no game scene\",\n"
           << "  \"input_name\": " << JsonString(input.filename().u8string()) << ",\n"
           << "  \"texture_index\": " << index << ",\n"
           << "  \"passed\": " << (decoded.ok ? "true" : "false") << ",\n"
           << "  \"name\": " << JsonString(image.name) << ",\n"
           << "  \"mask\": " << JsonString(image.mask) << ",\n"
           << "  \"width\": " << image.width << ",\n"
           << "  \"height\": " << image.height << ",\n"
           << "  \"gx_format\": " << image.gx_format << ",\n"
           << "  \"palette_format\": " << image.palette_format << ",\n"
           << "  \"mip_levels\": " << image.mip_levels << ",\n"
           << "  \"rgba_bytes\": " << image.rgba.size() << ",\n"
           << "  \"transparent_pixels\": " << transparent << ",\n"
           << "  \"partial_alpha_pixels\": " << partial << ",\n"
           << "  \"error\": " << JsonString(decoded.error) << "\n}\n";
    return output.str();
}
} // namespace

int wmain(int argc, wchar_t* argv[])
{
    try {
        std::filesystem::path input, report, rgba;
        std::size_t index = 0;
        bool indexSpecified = false;
        for (int argument = 1; argument < argc; ++argument) {
            const std::wstring option = argv[argument];
            if (argument + 1 >= argc) { throw std::runtime_error("An option value is missing."); }
            const std::wstring value = argv[++argument];
            if (option == L"--input" || option == L"--report" || option == L"--rgba") {
                auto& destination = option == L"--input" ? input : (option == L"--report" ? report : rgba);
                if (!destination.empty()) { throw std::runtime_error("Duplicate option."); }
                destination = value;
            } else if (option == L"--index") {
                if (indexSpecified || value.empty() || value.find_first_not_of(L"0123456789") != std::wstring::npos) {
                    throw std::runtime_error("Texture index must be an unsigned integer specified once.");
                }
                std::size_t used = 0;
                const auto parsed = std::stoull(value, &used);
                if (used != value.size() || parsed > (std::numeric_limits<std::size_t>::max)()) {
                    throw std::runtime_error("Texture index exceeds the host size limit.");
                }
                index = static_cast<std::size_t>(parsed);
                indexSpecified = true;
            } else {
                throw std::runtime_error("Usage: HeroesTextureDecode --input file [--index N] [--rgba output.rgba] [--report metadata.json]");
            }
        }
        if (input.empty()) { throw std::runtime_error("An explicit --input file is required."); }
        if ((!report.empty() && report.extension() != L".json") || (!rgba.empty() && rgba.extension() != L".rgba")) {
            throw std::runtime_error("Metadata must use .json and pixel output must use .rgba.");
        }
        if (SameFile(input, report) || SameFile(input, rgba) || SameFile(report, rgba)) {
            throw std::runtime_error("Texture outputs must not overwrite the input or each other.");
        }
        const auto decoded = port::texture::DecodeTxdFile(input, index);
        const auto json = MakeReport(input, index, decoded);
        WriteFile(report, json.data(), json.size());
        if (decoded.ok) { WriteFile(rgba, reinterpret_cast<const char*>(decoded.image.rgba.data()), decoded.image.rgba.size()); }
        std::cout << json;
        return decoded.ok ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 2;
    }
}
