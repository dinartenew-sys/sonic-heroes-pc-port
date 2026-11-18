#include "port/scene.hpp"

#include <cmath>
#include <fstream>
#include <iomanip>
#include <initializer_list>
#include <locale>
#include <set>
#include <sstream>
#include <stdexcept>
#include <system_error>

namespace port::scene {
namespace {
bool ValidTransform(const Object& object) noexcept
{
    if (!std::isfinite(object.scale) || object.scale < 0.0001f || object.scale > 10000.0f) { return false; }
    for (float value : object.translation) { if (!std::isfinite(value)) { return false; } }
    for (float value : object.rotation_degrees) { if (!std::isfinite(value) || std::abs(value) > 1000000.0f) { return false; } }
    return true;
}
bool Within(const std::filesystem::path& root, const std::filesystem::path& candidate)
{
    const auto relative = candidate.lexically_relative(root);
    if (relative.empty() || relative.is_absolute()) { return false; }
    for (const auto& component : relative) { if (component == L"..") { return false; } }
    return true;
}
std::filesystem::path AssetPath(const std::filesystem::path& root, const std::string& value,
                                std::initializer_list<const char*> extensions)
{
    const auto relative = std::filesystem::u8path(value);
    auto extension = relative.extension().string();
    for (auto& character : extension) {
        if (character >= 'A' && character <= 'Z') { character = static_cast<char>(character - 'A' + 'a'); }
    }
    bool expectedType = false;
    for (const auto* expected : extensions) { if (extension == expected) { expectedType = true; } }
    if (relative.empty() || relative.is_absolute() || relative.has_root_name() || relative.has_root_directory() || !expectedType) {
        throw std::runtime_error("Scene asset must be a relative path of the expected type.");
    }
    const auto resolved = std::filesystem::weakly_canonical(root / relative);
    if (!Within(root, resolved) || !std::filesystem::is_regular_file(resolved)) {
        throw std::runtime_error("Scene asset is absent or resolves outside the explicit asset root.");
    }
    return resolved;
}
void EndOfLine(std::istringstream& line)
{
    line >> std::ws;
    if (!line.eof() && line.peek() != '#') { throw std::runtime_error("Scene line has unexpected trailing fields."); }
}
} // namespace

bool TransformPosition(const Object& object, const std::array<float, 3>& input,
                       std::array<float, 3>& output) noexcept
{
    if (!ValidTransform(object)) { return false; }
    for (float value : input) { if (!std::isfinite(value)) { return false; } }
    constexpr double radians = 3.14159265358979323846 / 180.0;
    double x = static_cast<double>(input[0]) * object.scale;
    double y = static_cast<double>(input[1]) * object.scale;
    double z = static_cast<double>(input[2]) * object.scale;
    const double ax = std::remainder(static_cast<double>(object.rotation_degrees[0]), 360.0) * radians;
    const double ay = std::remainder(static_cast<double>(object.rotation_degrees[1]), 360.0) * radians;
    const double az = std::remainder(static_cast<double>(object.rotation_degrees[2]), 360.0) * radians;
    const double rotatedY = y * std::cos(ax) - z * std::sin(ax);
    z = y * std::sin(ax) + z * std::cos(ax); y = rotatedY;
    const double rotatedX = x * std::cos(ay) + z * std::sin(ay);
    z = -x * std::sin(ay) + z * std::cos(ay); x = rotatedX;
    const double finalX = x * std::cos(az) - y * std::sin(az);
    y = x * std::sin(az) + y * std::cos(az); x = finalX;
    const std::array<float, 3> result{{static_cast<float>(x + object.translation[0]),
        static_cast<float>(y + object.translation[1]), static_cast<float>(z + object.translation[2])}};
    for (float value : result) { if (!std::isfinite(value)) { return false; } }
    output = result;
    return true;
}

LoadResult LoadFile(const std::filesystem::path& path, Limits limits)
{
    try {
        if (limits.max_objects == 0 || limits.max_objects > 4096) { throw std::runtime_error("Scene object limit must be between 1 and 4096."); }
        std::error_code error;
        const auto size = std::filesystem::file_size(path, error);
        if (error || size == 0 || size > limits.max_file_bytes) { throw std::runtime_error("Scene manifest is absent, empty or exceeds its byte budget."); }
        std::ifstream input(path, std::ios::binary);
        if (!input) { throw std::runtime_error("Scene manifest could not be opened."); }
        std::string text(static_cast<std::size_t>(size), '\0');
        input.read(text.data(), static_cast<std::streamsize>(text.size()));
        if (!input || input.gcount() != static_cast<std::streamsize>(text.size()) || input.peek() != std::char_traits<char>::eof()) {
            throw std::runtime_error("Scene manifest changed or could not be read completely.");
        }
        if (text.find('\0') != std::string::npos) { throw std::runtime_error("Scene manifest contains embedded zero bytes."); }
        std::istringstream lines(text);
        lines.imbue(std::locale::classic());
        std::string record;
        bool header = false;
        unsigned int version = 0;
        std::filesystem::path assetRoot;
        Scene result;
        std::set<std::string> names;
        while (std::getline(lines, record)) {
            std::istringstream line(record); line.imbue(std::locale::classic());
            line >> std::ws;
            if (line.eof() || line.peek() == '#') { continue; }
            std::string kind; line >> kind;
            if (!header) {
                if (kind != "heroes_scene" || !(line >> version) || (version != 1 && version != 2)) { throw std::runtime_error("Expected heroes_scene version 1 or 2."); }
                EndOfLine(line); header = true;
            } else if (kind == "assets") {
                std::string value;
                if (!assetRoot.empty() || !result.objects.empty() || !(line >> std::quoted(value)) || value.empty()) {
                    throw std::runtime_error("Scene requires one asset root before its objects.");
                }
                EndOfLine(line);
                auto selected = std::filesystem::u8path(value);
                if (!selected.is_absolute()) { selected = path.parent_path() / selected; }
                assetRoot = std::filesystem::weakly_canonical(selected);
                if (!std::filesystem::is_directory(assetRoot)) { throw std::runtime_error("Scene asset root is not a directory."); }
            } else if (kind == "object" || kind == "world" || kind == "native_world") {
                if (version == 1 && kind != "object") { throw std::runtime_error("World directives require heroes_scene version 2."); }
                if (assetRoot.empty() || result.objects.size() == limits.max_objects) { throw std::runtime_error("Scene object has no root or exceeds the object budget."); }
                Object object;
                if (kind == "world") { object.source_kind = SourceKind::World; }
                else if (kind == "native_world") { object.source_kind = SourceKind::NativeWorld; }
                std::string model, texture;
                if (!(line >> std::quoted(object.name) >> std::quoted(model) >> std::quoted(texture)
                    >> object.translation[0] >> object.translation[1] >> object.translation[2]
                    >> object.rotation_degrees[0] >> object.rotation_degrees[1] >> object.rotation_degrees[2] >> object.scale)) {
                    throw std::runtime_error("Scene object fields are incomplete or invalid.");
                }
                EndOfLine(line);
                if (object.name.empty() || object.name.size() > 128 || !names.insert(object.name).second || !ValidTransform(object)) {
                    throw std::runtime_error("Scene object name or transform is invalid.");
                }
                if (object.source_kind == SourceKind::Model) { object.model_path = AssetPath(assetRoot, model, {".dff"}); }
                else if (object.source_kind == SourceKind::World) { object.model_path = AssetPath(assetRoot, model, {".bsp"}); }
                else { object.model_path = AssetPath(assetRoot, model, {".rg1", ".bsp"}); }
                object.texture_path = AssetPath(assetRoot, texture, {".txd"});
                result.objects.push_back(std::move(object));
            } else { throw std::runtime_error("Scene manifest has an unknown directive."); }
        }
        if (!header || assetRoot.empty() || result.objects.empty()) { throw std::runtime_error("Scene manifest has no complete object scene."); }
        return {true, std::move(result), {}};
    } catch (const std::exception& error) { return {false, {}, error.what()}; }
}
} // namespace port::scene
