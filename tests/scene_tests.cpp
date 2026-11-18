#include "port/scene.hpp"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
int checks = 0, failures = 0;
void Check(bool condition, const char* description)
{
    ++checks;
    if (!condition) { ++failures; std::cerr << "FAIL: " << description << '\n'; }
}
bool Near(const std::array<float, 3>& value, std::array<float, 3> expected)
{
    for (std::size_t axis = 0; axis < 3; ++axis) { if (std::abs(value[axis] - expected[axis]) > .0001f) { return false; } }
    return true;
}
void Write(const std::filesystem::path& path, const std::string& text)
{
    if (!path.parent_path().empty()) { std::filesystem::create_directories(path.parent_path()); }
    std::ofstream file(path, std::ios::binary);
    if (!file || !(file << text)) { throw std::runtime_error("Authored scene fixture write failed."); }
}
struct Scratch {
    std::filesystem::path root = std::filesystem::temp_directory_path() /
        ("heroes-scene-tests-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Scratch() {
        if (!std::filesystem::create_directory(root)) { throw std::runtime_error("Scene test scratch already exists."); }
        std::filesystem::create_directory(root / "assets");
        Write(root / "assets/a.dff", "authored placeholder");
        Write(root / "assets/a.txd", "authored placeholder");
        Write(root / "assets/a.bsp", "authored portable-world placeholder");
        Write(root / "assets/native.RG1", "authored native-world placeholder");
        Write(root / "assets/native.bsp", "authored native-world placeholder");
        Write(root / "assets/upper.DFF", "authored uppercase model placeholder");
        Write(root / "assets/upper.BSP", "authored uppercase world placeholder");
        Write(root / "assets/upper.TXD", "authored uppercase texture placeholder");
        Write(root / "outside.dff", "authored outside-root placeholder");
        Write(root / "outside.bsp", "authored outside-root placeholder");
        Write(root / "outside.RG1", "authored outside-root placeholder");
    }
    ~Scratch() {
        std::error_code error;
        for (const auto* name : {L"assets/a.dff", L"assets/a.txd", L"assets/a.bsp", L"assets/native.RG1", L"assets/native.bsp",
            L"assets/upper.DFF", L"assets/upper.BSP", L"assets/upper.TXD", L"outside.dff", L"outside.bsp", L"outside.RG1", L"test.scene"}) {
            std::filesystem::remove(root / name, error);
        }
        std::filesystem::remove(root / "assets", error); std::filesystem::remove(root, error);
    }
    port::scene::LoadResult Parse(const std::string& text, port::scene::Limits limits = {}) {
        const auto path = root / "test.scene"; Write(path, text); return port::scene::LoadFile(path, limits);
    }
};
constexpr const char* kHeader = "heroes_scene 1\nassets \"assets\"\n";
constexpr const char* kWorldHeader = "heroes_scene 2\nassets \"assets\"\n";
constexpr const char* kObject = "object \"first\" \"a.dff\" \"a.txd\" 1 2 3 0 90 0 2\n";
constexpr const char* kWorld = "world \"portable\" \"a.bsp\" \"a.txd\" -4 5 6 10 20 30 3\n";
constexpr const char* kNativeWorld = "native_world \"native\" \"native.RG1\" \"a.txd\" 4 0 0 0 0 0 1\n";
} // namespace

int wmain(int argc, wchar_t* argv[])
{
    using namespace port::scene;
    try {
        std::filesystem::path fixture;
        bool worldFixture = false;
        if (argc == 3 && std::wstring(argv[1]) == L"--write-fixture") { fixture = argv[2]; }
        else if (argc == 3 && std::wstring(argv[1]) == L"--write-world-fixture") { fixture = argv[2]; worldFixture = true; }
        else if (argc != 1) { throw std::runtime_error("Usage: scene_tests [--write-fixture path | --write-world-fixture path]"); }
        Object object;
        Check(object.source_kind == SourceKind::Model, "Programmatically authored entries default to model sources");
        std::array<float, 3> output{{8, 8, 8}};
        Check(TransformPosition(object, {1, 2, 3}, output) && Near(output, {1, 2, 3}), "Identity transform");
        object.scale = 2; object.translation = {1, 2, 3}; object.rotation_degrees = {0, 90, 0};
        Check(TransformPosition(object, {1, 0, 0}, output) && Near(output, {1, 2, 1}), "Scale then Y rotation then translation");
        object = {}; object.rotation_degrees = {90, 90, 0};
        Check(TransformPosition(object, {0, 1, 0}, output) && Near(output, {1, 0, 0}), "Noncommutative X then Y order");
        object = {}; object.rotation_degrees[2] = 90;
        Check(TransformPosition(object, {1, 0, 0}, output) && Near(output, {0, 1, 0}), "Z rotation orientation");
        object.rotation_degrees[2] = 450;
        Check(TransformPosition(object, {1, 0, 0}, output) && Near(output, {0, 1, 0}), "Wrapped degree angles");
        output = {1, 0, 0};
        Check(TransformPosition(object, output, output) && Near(output, {0, 1, 0}), "In-place transformation");
        const auto unchanged = output;
        object.scale = 0;
        Check(!TransformPosition(object, {1, 2, 3}, output) && output == unchanged, "Zero scale fails without partial output");
        object.scale = -1;
        Check(!TransformPosition(object, {1, 2, 3}, output), "Mirrored scale explicitly unsupported");
        object = {}; object.rotation_degrees[0] = (std::numeric_limits<float>::infinity)();
        Check(!TransformPosition(object, {1, 2, 3}, output), "Non-finite angles rejected");
        object = {}; object.scale = 10000;
        Check(!TransformPosition(object, {(std::numeric_limits<float>::max)(), 0, 0}, output) && output == unchanged, "Position overflow fails without partial output");
        object = {};
        Check(!TransformPosition(object, {(std::numeric_limits<float>::quiet_NaN)(), 0, 0}, output), "Non-finite positions rejected");
        Scratch scratch;
        const std::string valid = std::string(kHeader) + kObject;
        auto parsed = scratch.Parse(valid);
        Check(parsed.ok && parsed.scene.objects.size() == 1, "Authored scene parsed");
        Check(parsed.ok && parsed.scene.objects[0].name == "first" && parsed.scene.objects[0].rotation_degrees[1] == 90 && parsed.scene.objects[0].scale == 2, "Object transform fields preserved");
        Check(parsed.ok && parsed.scene.objects[0].model_path == std::filesystem::weakly_canonical(scratch.root / "assets/a.dff"), "Asset paths anchored to explicit root");
        Check(parsed.ok && parsed.scene.objects[0].source_kind == SourceKind::Model, "Version 1 entries retain explicit model source kind");
        Check(scratch.Parse(std::string("# comment\r\n") + kHeader + kObject + "# trailing comment\n").ok, "Comments and CRLF accepted");
        Check(scratch.Parse(std::string(kHeader) + kObject + "object second a.dff a.txd -1 0 0 0 0 0 1 # end\n").ok, "Multiple objects preserve source coordinates");
        Check(!scratch.Parse("heroes_scene 3\nassets assets\n" + std::string(kObject)).ok, "Unknown manifest version rejected");
        Check(!scratch.Parse(std::string(kHeader)).ok, "Empty scenes rejected");
        Check(!scratch.Parse(std::string("heroes_scene 1\n") + kObject).ok, "Objects require an asset root");
        Check(!scratch.Parse(std::string(kHeader) + "assets assets\n" + kObject).ok, "Duplicate roots rejected");
        Check(!scratch.Parse(valid + kObject).ok, "Duplicate object names rejected");
        Check(!scratch.Parse(std::string(kHeader) + "object first ../outside.dff a.txd 0 0 0 0 0 0 1\n").ok, "Assets cannot escape the root");
        Check(!scratch.Parse(std::string(kHeader) + "object first a.txd a.txd 0 0 0 0 0 0 1\n").ok, "Wrong asset types rejected");
        Check(!scratch.Parse(std::string(kHeader) + "object first missing.dff a.txd 0 0 0 0 0 0 1\n").ok, "Missing asset rejected");
        Check(!scratch.Parse(std::string(kHeader) + "object first a.dff a.txd 0 0 0 0 0 0 -1\n").ok, "Invalid manifest scale rejected");
        Check(!scratch.Parse(std::string(kHeader) + "object first a.dff a.txd 0 0\n").ok, "Incomplete objects rejected");
        Check(!scratch.Parse(valid + "unknown directive\n").ok, "Unknown directives rejected");
        Check(!scratch.Parse(std::string(kHeader) + "object first a.dff a.txd 0 0 0 0 0 0 1 extra\n").ok, "Trailing fields rejected");
        Limits small; small.max_file_bytes = 1;
        Check(!scratch.Parse(valid, small).ok, "Manifest byte budget enforced");
        small = {}; small.max_objects = 1;
        Check(!scratch.Parse(valid + "object second a.dff a.txd 0 0 0 0 0 0 1\n", small).ok, "Object budget enforced");
        std::string embedded = valid; embedded[5] = '\0';
        Check(!scratch.Parse(embedded).ok, "Embedded zero bytes rejected");
        Check(!LoadFile(scratch.root / "absent.scene").ok, "Missing manifest rejected");
        parsed = scratch.Parse(std::string(kWorldHeader) + kObject + kWorld + kNativeWorld);
        Check(parsed.ok && parsed.scene.objects.size() == 3, "Version 2 accepts mixed model, portable-world and native-world entries");
        if (parsed.ok && parsed.scene.objects.size() == 3) {
            Check(parsed.scene.objects[0].source_kind == SourceKind::Model && parsed.scene.objects[1].source_kind == SourceKind::World &&
                parsed.scene.objects[2].source_kind == SourceKind::NativeWorld, "Explicit source kinds and manifest order retained");
            Check(parsed.scene.objects[1].model_path == std::filesystem::weakly_canonical(scratch.root / "assets/a.bsp") &&
                parsed.scene.objects[2].model_path == std::filesystem::weakly_canonical(scratch.root / "assets/native.RG1"), "World geometry paths anchored to asset root");
            Check(parsed.scene.objects[1].translation == std::array<float, 3>{{-4, 5, 6}} &&
                parsed.scene.objects[1].rotation_degrees == std::array<float, 3>{{10, 20, 30}} && parsed.scene.objects[1].scale == 3,
                "World transform fields retained without interpretation");
        }
        Check(scratch.Parse(std::string(kWorldHeader) + kObject).ok, "Version 2 permits existing model directives");
        Check(!scratch.Parse(std::string(kHeader) + kWorld).ok, "Version 1 rejects portable-world directives");
        Check(!scratch.Parse(std::string(kHeader) + kNativeWorld).ok, "Version 1 rejects native-world directives");
        Check(!scratch.Parse(std::string(kWorldHeader)).ok, "Version 2 empty scene rejected");
        Check(!scratch.Parse(std::string("heroes_scene 2\n") + kWorld).ok, "World entries require an asset root");
        Check(!scratch.Parse(std::string("heroes_scene 2\n") + kNativeWorld).ok, "Native-world entries require an asset root");
        Check(scratch.Parse(std::string(kWorldHeader) + "object upper upper.DFF upper.TXD 0 0 0 0 0 0 1\n").ok, "Model and texture extensions accept uppercase ASCII");
        Check(scratch.Parse(std::string(kWorldHeader) + "world upper upper.BSP upper.TXD 0 0 0 0 0 0 1\n").ok, "Portable world extension accepts uppercase ASCII");
        Check(scratch.Parse(std::string(kWorldHeader) + "native_world authored native.bsp a.txd 0 0 0 0 0 0 1\n").ok, "Native source kind permits authored BSP fixture extension");
        Check(scratch.Parse(std::string(kWorldHeader) + "native_world authored upper.BSP upper.TXD 0 0 0 0 0 0 1\n").ok, "Native authored BSP fixture extension accepts uppercase ASCII");
        Check(!scratch.Parse(std::string(kWorldHeader) + "world wrong a.dff a.txd 0 0 0 0 0 0 1\n").ok, "Portable-world directive rejects DFF resource types");
        Check(!scratch.Parse(std::string(kWorldHeader) + "world wrong native.RG1 a.txd 0 0 0 0 0 0 1\n").ok, "Portable-world directive rejects native RG1 resource types");
        Check(!scratch.Parse(std::string(kWorldHeader) + "native_world wrong a.dff a.txd 0 0 0 0 0 0 1\n").ok, "Native-world directive rejects DFF resource types");
        Check(!scratch.Parse(std::string(kWorldHeader) + "object wrong a.bsp a.txd 0 0 0 0 0 0 1\n").ok, "Model directive rejects world resource types");
        Check(!scratch.Parse(std::string(kWorldHeader) + "world wrong a.bsp a.dff 0 0 0 0 0 0 1\n").ok, "World texture binding requires a TXD path");
        Check(!scratch.Parse(std::string(kWorldHeader) + "native_world wrong native.RG1 a.bsp 0 0 0 0 0 0 1\n").ok, "Native-world texture binding requires a TXD path");
        Check(!scratch.Parse(std::string(kWorldHeader) + "world first a.bsp a.txd 0 0 0 0 0 0 1\n" + kObject).ok, "Names are unique across model and world directives");
        Check(!scratch.Parse(std::string(kWorldHeader) + kWorld + "native_world portable native.RG1 a.txd 0 0 0 0 0 0 1\n").ok,
            "Names are unique across both world source kinds");
        Check(!scratch.Parse(std::string(kWorldHeader) + "world outside ../outside.bsp a.txd 0 0 0 0 0 0 1\n").ok, "Portable-world paths cannot escape asset root");
        Check(!scratch.Parse(std::string(kWorldHeader) + "native_world outside ../outside.RG1 a.txd 0 0 0 0 0 0 1\n").ok, "Native-world paths cannot escape asset root");
        const auto absoluteWorld = (scratch.root / "assets/a.bsp").generic_u8string();
        Check(!scratch.Parse(std::string(kWorldHeader) + "world absolute \"" + absoluteWorld + "\" a.txd 0 0 0 0 0 0 1\n").ok,
            "Existing world asset still requires a relative path");
        Check(!scratch.Parse(std::string(kWorldHeader) + "world missing missing.bsp a.txd 0 0 0 0 0 0 1\n").ok, "Missing world asset rejected");
        Check(!scratch.Parse(std::string(kWorldHeader) + "native_world missing missing.RG1 a.txd 0 0 0 0 0 0 1\n").ok, "Missing native asset rejected");
        Check(!scratch.Parse(std::string(kWorldHeader) + "world bad a.bsp a.txd 0 0 0 0 0 0 0\n").ok, "Invalid world transform rejected");
        Check(!scratch.Parse(std::string(kWorldHeader) + "native_world bad native.RG1 a.txd 0 0 0 0 0 1000001 1\n").ok, "Invalid native-world transform rejected");
        Check(!scratch.Parse(std::string(kWorldHeader) + "world short a.bsp a.txd 0 0\n").ok, "Incomplete world fields rejected");
        Check(!scratch.Parse(std::string(kWorldHeader) + "native_world short native.RG1 a.txd 0 0\n").ok, "Incomplete native-world fields rejected");
        Check(!scratch.Parse(std::string(kWorldHeader) + kWorld + "assets assets\n").ok, "Asset root cannot change after a world entry");
        small = {}; small.max_objects = 2;
        Check(!scratch.Parse(std::string(kWorldHeader) + kObject + kWorld + kNativeWorld, small).ok, "Shared count budget covers all source kinds");
        small = {}; small.max_objects = 0;
        Check(!scratch.Parse(valid, small).ok, "Zero entry budget rejected");
        small.max_objects = 4097;
        Check(!scratch.Parse(valid, small).ok, "Entry budget above hard limit rejected");
        std::string many = kWorldHeader;
        for (int index = 0; index < 65; ++index) {
            many += "native_world leaf" + std::to_string(index) + " native.RG1 a.txd 0 0 0 0 0 0 1\n";
        }
        Check(scratch.Parse(many).ok, "Default entry budget accommodates more than 64 world resources");
        for (int index = 65; index < 128; ++index) {
            many += "native_world leaf" + std::to_string(index) + " native.RG1 a.txd 0 0 0 0 0 0 1\n";
        }
        Check(scratch.Parse(many).ok, "Default entry budget accepts exactly 128 resources");
        many += "native_world leaf128 native.RG1 a.txd 0 0 0 0 0 0 1\n";
        parsed = scratch.Parse(many);
        Check(!parsed.ok && parsed.scene.objects.empty(), "Default 128-entry limit fails without exposing a partial scene");
        if (!fixture.empty()) {
            const std::string generated = worldFixture ? "heroes_scene 2\nassets \".\"\n"
                "world portable synthetic-world.bsp synthetic-texture.txd -4 0 0 0 0 0 1\n"
                "native_world native synthetic-native-world.bsp synthetic-texture.txd 4 0 0 0 0 0 1\n" :
                "heroes_scene 1\nassets \".\"\n"
                "object left synthetic-model.dff synthetic-texture.txd -4 0 0 0 0 0 1\n"
                "object right synthetic-model.dff synthetic-texture.txd 4 0 0 0 60 0 1\n";
            Write(fixture, generated);
            Check(LoadFile(fixture).ok, "Generated scene uses authored geometry and texture fixtures");
        }
        std::cout << "Host preview scenes: " << checks << " checks, " << failures << " failures\n";
        return failures == 0 ? 0 : 1;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
