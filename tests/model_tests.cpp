#include "port/model.hpp"

#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;
int checks = 0, failures = 0;
void Check(bool value, const char* message) { ++checks; if (!value) { ++failures; std::cerr << "FAIL: " << message << '\n'; } }
void Word(Bytes& bytes, std::uint32_t value) { for (unsigned int shift = 0; shift < 32; shift += 8) bytes.push_back(static_cast<std::uint8_t>(value >> shift)); }
void Float(Bytes& bytes, float value) { std::uint32_t bits; std::memcpy(&bits, &value, 4); Word(bytes, bits); }
void SetWord(Bytes& bytes, std::size_t offset, std::uint32_t value) { for (unsigned int byte = 0; byte < 4; ++byte) bytes.at(offset + byte) = static_cast<std::uint8_t>(value >> (byte * 8)); }
std::uint32_t GetWord(const Bytes& bytes, std::size_t offset) { return bytes.at(offset) | (static_cast<std::uint32_t>(bytes.at(offset + 1)) << 8) | (static_cast<std::uint32_t>(bytes.at(offset + 2)) << 16) | (static_cast<std::uint32_t>(bytes.at(offset + 3)) << 24); }
void Chunk(Bytes& parent, std::uint32_t type, const Bytes& body) { Word(parent, type); Word(parent, static_cast<std::uint32_t>(body.size())); Word(parent, 0x1003ffff); parent.insert(parent.end(), body.begin(), body.end()); }
std::size_t Path(const Bytes& bytes, std::initializer_list<std::uint32_t> path)
{
    std::size_t start = 0, end = bytes.size();
    for (auto type : path) {
        bool found = false;
        for (std::size_t offset = start; offset + 12 <= end; offset += 12 + GetWord(bytes, offset + 4)) {
            if (GetWord(bytes, offset) == type) { start = offset + 12; end = start + GetWord(bytes, offset + 4); found = true; break; }
        }
        if (!found) throw std::runtime_error("Authored fixture path absent.");
    }
    return start;
}
Bytes Name(const std::string& value) { Bytes bytes(value.begin(), value.end()); bytes.push_back(0); while (bytes.size() % 4) bytes.push_back(0); return bytes; }
Bytes Fixture(bool reuseMaterial = false, bool duplicateAtomic = false, bool skin = false, bool trailing = false)
{
    Bytes materialStruct;
    Word(materialStruct, 0); materialStruct.insert(materialStruct.end(), {255, 255, 255, 255}); Word(materialStruct, 0); Word(materialStruct, 1);
    for (int index = 0; index < 3; ++index) Float(materialStruct, 1);
    Bytes texture, textureSettings;
    Word(textureSettings, 0x1106); Chunk(texture, 1, textureSettings); Chunk(texture, 2, Name("authored_rgba_test")); Chunk(texture, 2, Name("")); Chunk(texture, 3, {});
    Bytes material; Chunk(material, 1, materialStruct); Chunk(material, 6, texture); Chunk(material, 3, {});
    Bytes materialList, materialListStruct; Word(materialListStruct, reuseMaterial ? 2u : 1u); Word(materialListStruct, 0xffffffffu);
    if (reuseMaterial) Word(materialListStruct, 0);
    Chunk(materialList, 1, materialListStruct); Chunk(materialList, 7, material);
    Bytes geometryStruct;
    Word(geometryStruct, 0x1000e); Word(geometryStruct, 4); Word(geometryStruct, 4); Word(geometryStruct, 1);
    for (int index = 0; index < 4; ++index) geometryStruct.insert(geometryStruct.end(), {static_cast<std::uint8_t>(index == 1 ? 128 : 255), 255, 255, 255});
    for (const auto& uv : std::array<std::array<float, 2>, 4>{{{0,0},{1,0},{.5f,1},{.5f,.5f}}}) for (const auto value : uv) Float(geometryStruct, value);
    const std::array<std::array<std::uint32_t, 3>, 4> triangles{{{0,1,2},{0,3,1},{1,3,2},{2,3,0}}};
    for (std::size_t index = 0; index < triangles.size(); ++index) {
        Word(geometryStruct, triangles[index][0] << 16 | triangles[index][1]);
        Word(geometryStruct, triangles[index][2] << 16 | ((reuseMaterial && index == 3) ? 1u : 0u));
    }
    for (float value : {0.0f, 0.0f, 0.0f, 2.0f}) Float(geometryStruct, value);
    Word(geometryStruct, 1); Word(geometryStruct, 0);
    for (const auto& position : std::array<std::array<float, 3>, 4>{{{-1,-1,-1},{1,-1,-1},{0,1,-1},{0,0,1}}}) for (const auto value : position) Float(geometryStruct, value);
    if (trailing) Word(geometryStruct, 0);
    Bytes geometry, extensions;
    if (skin) Chunk(extensions, 0x116, {0,0,0,0});
    Chunk(geometry, 1, geometryStruct); Chunk(geometry, 8, materialList); Chunk(geometry, 3, extensions);
    Bytes geometries, geometryListStruct; Word(geometryListStruct, 1); Chunk(geometries, 1, geometryListStruct); Chunk(geometries, 0xf, geometry);
    Bytes frameStruct; Word(frameStruct, 2);
    for (float value : {0.0f,1.0f,0.0f, -1.0f,0.0f,0.0f, 0.0f,0.0f,1.0f, 3.0f,4.0f,5.0f}) Float(frameStruct, value);
    Word(frameStruct, 0xffffffffu); Word(frameStruct, 0);
    for (float value : {1.0f,0.0f,0.0f, 0.0f,1.0f,0.0f, 0.0f,0.0f,1.0f, 2.0f,0.0f,0.0f}) Float(frameStruct, value);
    Word(frameStruct, 0); Word(frameStruct, 0);
    Bytes frames; Chunk(frames, 1, frameStruct); Chunk(frames, 3, {}); Chunk(frames, 3, {});
    Bytes atomicStruct; Word(atomicStruct, 1); Word(atomicStruct, 0); Word(atomicStruct, 5); Word(atomicStruct, 0);
    Bytes atomic; Chunk(atomic, 1, atomicStruct); Chunk(atomic, 3, {});
    Bytes clumpStruct; Word(clumpStruct, duplicateAtomic ? 2u : 1u); Word(clumpStruct, 0); Word(clumpStruct, 0);
    Bytes clump; Chunk(clump, 1, clumpStruct); Chunk(clump, 0xe, frames); Chunk(clump, 0x1a, geometries); Chunk(clump, 0x14, atomic);
    if (duplicateAtomic) Chunk(clump, 0x14, atomic);
    Chunk(clump, 3, {});
    Bytes file; Chunk(file, 0x10, clump); return file;
}
bool Near(float a, float b) { return std::abs(a - b) < 0.00001f; }
void PutFile(const std::filesystem::path& path, const Bytes& bytes)
{
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary); file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) throw std::runtime_error("Could not write authored model fixture.");
}
} // namespace

int wmain(int argc, wchar_t* argv[])
{
    using namespace port::model;
    try {
        std::filesystem::path fixturePath;
        if (argc == 3 && std::wstring(argv[1]) == L"--write-fixture") fixturePath = argv[2];
        else if (argc != 1) throw std::runtime_error("Usage: model_tests [--write-fixture file.dff]");
        const auto fixture = Fixture();
        const auto decoded = DecodeDffMemory(fixture.data(), fixture.size());
        Check(decoded.ok && decoded.model.vertices.size() == 4 && decoded.model.indices.size() == 12, "Authored tetrahedron geometry decoded");
        if (!decoded.ok) throw std::runtime_error(decoded.error);
        const auto& model = decoded.model;
        Check(model.frame_count == 2 && model.geometry_count == 1 && model.atomic_count == 1, "Clump source counts retained");
        Check(Near(model.vertices[0].position[0], 4) && Near(model.vertices[0].position[1], 5) && Near(model.vertices[0].position[2], 4), "Child translation composed before rotated parent and baked into position");
        Check(model.bounds_min == std::array<float,3>{2,5,4} && model.bounds_max == std::array<float,3>{4,7,6}, "World-space bounds cover transformed vertices");
        Check(model.indices[0] == 0 && model.indices[1] == 1 && model.indices[2] == 2 && model.indices[3] == 0 && model.indices[4] == 3, "RenderWare packed triangle word order preserved");
        Check(model.meshes.size() == 1 && model.meshes[0].first_index == 0 && model.meshes[0].index_count == 12 && model.meshes[0].material_index == 0, "Material mesh index range decoded");
        Check(model.materials.size() == 1 && model.materials[0].texture_name == "authored_rgba_test" && model.materials[0].filter_addressing == 0x1106, "Named texture reference and sampler bits retained");
        Check(Near(model.vertices[1].uv[0], 1) && Near(model.vertices[2].uv[1], 1), "Texture coordinates retained");
        Check(Near(model.vertices[1].color[0], 128.0f/255) && Near(model.vertices[1].color[3], 1), "Prelit RGBA normalized without changing alpha");
        Check(!DecodeDffMemory(nullptr, fixture.size()).ok, "Null input rejected");
        auto bad = fixture; bad.pop_back(); Check(!DecodeDffMemory(bad.data(), bad.size()).ok, "Truncated enclosing chunk rejected");
        const auto geometry = Path(fixture, {0x10,0x1a,0xf,1});
        const auto frames = Path(fixture, {0x10,0xe,1});
        const auto atomic = Path(fixture, {0x10,0x14,1});
        const auto matList = Path(fixture, {0x10,0x1a,0xf,8,1});
        bad = fixture; SetWord(bad, geometry, 0x0101000e); Check(!DecodeDffMemory(bad.data(), bad.size()).ok, "Native GX geometry rejected explicitly");
        bad = fixture; SetWord(bad, geometry+12, 2); Check(!DecodeDffMemory(bad.data(), bad.size()).ok, "Multiple morph targets rejected");
        bad = fixture; SetWord(bad, geometry+64, 99u<<16|1u); Check(!DecodeDffMemory(bad.data(), bad.size()).ok, "Triangle vertex outside geometry rejected");
        bad = fixture; SetWord(bad, geometry+68, 2u<<16|9u); Check(!DecodeDffMemory(bad.data(), bad.size()).ok, "Triangle material outside list rejected");
        bad = fixture; SetWord(bad, geometry+120, 0x7fc00000); Check(!DecodeDffMemory(bad.data(), bad.size()).ok, "Nonfinite position rejected");
        bad = fixture; SetWord(bad, geometry+32, 0x7f800000); Check(!DecodeDffMemory(bad.data(), bad.size()).ok, "Nonfinite UV rejected");
        bad = fixture; SetWord(bad, frames+4, 0x7fc00000); Check(!DecodeDffMemory(bad.data(), bad.size()).ok, "Nonfinite frame rejected");
        bad = fixture; SetWord(bad, frames+108, 1); Check(!DecodeDffMemory(bad.data(), bad.size()).ok, "Frame parent cycle rejected");
        bad = fixture; SetWord(bad, frames+108, 0xfffffffe); Check(!DecodeDffMemory(bad.data(), bad.size()).ok, "Invalid negative frame parent rejected");
        bad = fixture; SetWord(bad, atomic, 2); Check(!DecodeDffMemory(bad.data(), bad.size()).ok, "Atomic frame index outside list rejected");
        bad = fixture; SetWord(bad, atomic+4, 1); Check(!DecodeDffMemory(bad.data(), bad.size()).ok, "Atomic geometry index outside list rejected");
        bad = fixture; SetWord(bad, atomic+8, 1); Check(!DecodeDffMemory(bad.data(), bad.size()).ok, "Clump without render-enabled triangles rejected");
        bad = fixture; SetWord(bad, matList, 2); Check(!DecodeDffMemory(bad.data(), bad.size()).ok, "Material count mismatch rejected");
        bad = fixture; SetWord(bad, matList+4, 0); Check(!DecodeDffMemory(bad.data(), bad.size()).ok, "Material reuse cannot refer forward or to itself");
        auto skin = Fixture(false,false,true); Check(!DecodeDffMemory(skin.data(), skin.size()).ok, "Skin plugin rejected instead of silently drawn as static");
        auto tail = Fixture(false,false,false,true); Check(!DecodeDffMemory(tail.data(), tail.size()).ok, "Unexpected geometry struct tail rejected");
        Limits small; small.max_vertices = 3; Check(!DecodeDffMemory(fixture.data(), fixture.size(), small).ok, "Vertex count budget enforced");
        small = {}; small.max_triangles = 3; Check(!DecodeDffMemory(fixture.data(), fixture.size(), small).ok, "Triangle count budget enforced");
        small = {}; small.max_frames = 1; Check(!DecodeDffMemory(fixture.data(), fixture.size(), small).ok, "Frame count budget enforced");
        small = {}; small.max_file_bytes = fixture.size()-1; Check(!DecodeDffMemory(fixture.data(), fixture.size(), small).ok, "File byte budget enforced");
        const auto reuse = Fixture(true); const auto reused = DecodeDffMemory(reuse.data(), reuse.size());
        Check(reused.ok && reused.model.materials.size() == 2 && reused.model.meshes.size() == 2 && reused.model.materials[1].texture_name == "authored_rgba_test", "Material reuse resolves prior entries and groups triangle ranges");
        const auto instances = Fixture(false,true); const auto instanced = DecodeDffMemory(instances.data(), instances.size());
        Check(instanced.ok && instanced.model.vertices.size() == 8 && instanced.model.indices.size() == 24, "Two atomics instance one geometry with global vertex indices");
        small = {}; small.max_vertices = 4; Check(!DecodeDffMemory(instances.data(), instances.size(), small).ok, "Expanded atomic vertex budget enforced");
        const auto temp = std::filesystem::temp_directory_path() / ("heroes-authored-model-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".dff");
        PutFile(temp, fixture); Check(DecodeDffFile(temp).ok, "Binary file decoder consumes authored DFF"); std::filesystem::remove(temp);
        Check(!DecodeDffFile(temp).ok, "Absent model file rejected");
        if (!fixturePath.empty()) PutFile(fixturePath, fixture);
        std::cout << "Static DFF host decoder: " << checks << " checks, " << failures << " failures\n";
        return failures == 0 ? 0 : 1;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
