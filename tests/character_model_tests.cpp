#include "port/character_animation.hpp"
#include "port/character_model.hpp"

#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using Bytes = std::vector<std::uint8_t>;
using port::model::Position;
constexpr float duration = 0.25f;

void Word(Bytes& data, std::uint32_t value)
{
    for (unsigned int shift = 0; shift < 32; shift += 8)
        data.push_back(static_cast<std::uint8_t>(value >> shift));
}

void Float(Bytes& data, float value)
{
    std::uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    Word(data, bits);
}

void Chunk(Bytes& parent, std::uint32_t type, const Bytes& payload)
{
    Word(parent, type);
    Word(parent, static_cast<std::uint32_t>(payload.size()));
    Word(parent, 0x1003ffff);
    parent.insert(parent.end(), payload.begin(), payload.end());
}

Bytes Words(std::initializer_list<std::uint32_t> words)
{
    Bytes result;
    for (const auto word : words) Word(result, word);
    return result;
}

void TranslationMatrix(Bytes& data, float x, bool padded)
{
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 3; ++col)
            Float(data, row == col ? 1.f : (row == 3 && col == 0 ? x : 0.f));
        if (padded) Word(data, 0);
    }
}

Bytes Frames()
{
    // Static clump root, animated root, animated child at x=1, rigid mount at child x=.5.
    Bytes frameStruct = Words({4});
    int parent = -1;
    for (const float x : {0.f, 0.f, 1.f, 0.5f}) {
        TranslationMatrix(frameStruct, x, false);
        Word(frameStruct, static_cast<std::uint32_t>(parent++));
        Word(frameStruct, 0);
    }
    Bytes frames, rootTag, childTag;
    Chunk(frames, 1, frameStruct);
    Chunk(frames, 3, {});
    Chunk(rootTag, 0x11e, Words({0x100, 73, 2, 0, 36, 73, 0, 0, 12, 1, 1}));
    Chunk(childTag, 0x11e, Words({0x100, 12, 0}));
    Chunk(frames, 3, rootTag);
    Chunk(frames, 3, childTag);
    Chunk(frames, 3, {});
    return frames;
}

Bytes MaterialList()
{
    Bytes materialStruct = Words({0, 0xffffffff, 0, 0});
    for (int i = 0; i < 3; ++i) Float(materialStruct, 1);
    Bytes material, materials;
    Chunk(material, 1, materialStruct);
    Chunk(material, 3, {});
    Chunk(materials, 1, Words({1, 0xffffffff}));
    Chunk(materials, 7, material);
    return materials;
}

Bytes Geometry(bool skinned)
{
    Bytes structure = Words({2, 1, 3, 1, 1, 2u << 16});
    for (const float value : {0.f,0.f,0.f,4.f}) Float(structure, value);
    Word(structure, 1);
    Word(structure, 0);
    const std::array<Position,3> points = skinned ?
        std::array<Position,3>{{{-1,-1,0},{3,0,0},{1,2,0}}} :
        std::array<Position,3>{{{0,0,0},{.5f,0,0},{0,.5f,0}}};
    for (const auto& point : points)
        for (const float axis : point) Float(structure, axis);
    Bytes geometry, extensions;
    if (skinned) {
        Bytes skin{2,2,2,0, 0,1, 0,0,0,0, 0,1,0,0, 1,0,0,0};
        for (const float weight : {1.f,0.f,0.f,0.f, .25f,.75f,0.f,0.f, 1.f,0.f,0.f,0.f})
            Float(skin, weight);
        TranslationMatrix(skin, 0, true);
        TranslationMatrix(skin, -1, true);
        skin.resize(skin.size() + 12);
        Chunk(extensions, 0x116, skin);
    }
    Chunk(geometry, 1, structure);
    Chunk(geometry, 8, MaterialList());
    Chunk(geometry, 3, extensions);
    return geometry;
}

Bytes Atomic(std::uint32_t frame, std::uint32_t geometry, std::uint32_t flags = 5)
{
    Bytes result;
    Chunk(result, 1, Words({frame, geometry, flags, 0}));
    Chunk(result, 3, {});
    return result;
}

Bytes ModelFile(bool weighted, std::uint32_t bodyFrame, std::uint32_t mountFrame,
                std::uint32_t mountFlags = 5)
{
    Bytes geometries, clump, file;
    Chunk(geometries, 1, Words({2}));
    Chunk(geometries, 15, Geometry(weighted));
    Chunk(geometries, 15, Geometry(false));
    Chunk(clump, 1, Words({2, 0, 0}));
    Chunk(clump, 14, Frames());
    Chunk(clump, 26, geometries);
    Chunk(clump, 20, Atomic(bodyFrame, 0));
    Chunk(clump, 20, Atomic(mountFrame, 1, mountFlags));
    Chunk(clump, 3, {});
    Chunk(file, 16, clump);
    return file;
}

void Key(Bytes& data, float t, float z, float w, Position offset, std::uint32_t previous)
{
    for (const float value : {t, 0.f, 0.f, z, w, offset[0], offset[1], offset[2]})
        Float(data, value);
    Word(data, previous);
}

Bytes AnimationFile()
{
    Bytes payload = Words({0x100, 1, 4, 0});
    Float(payload, duration);
    Key(payload, 0, 0, 1, {0,0,0}, 0xffffffff);
    Key(payload, 0, 0, 1, {1,0,0}, 0xffffffff);
    Key(payload, duration, 0, 1, {2,0,0}, 0);
    const float halfTurnComponent = std::sqrt(0.5f);
    Key(payload, duration, halfTurnComponent, halfTurnComponent, {1,2,0}, 36);
    Bytes file;
    Chunk(file, 0x1b, payload);
    return file;
}

void Write(const std::filesystem::path& path, const Bytes& data)
{
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    out.close();
    if (!out) throw std::runtime_error("Could not write authored character fixture.");
}

int checks = 0;
void Check(bool pass, const char* detail)
{
    ++checks;
    if (!pass) throw std::runtime_error(detail);
}

bool Near(const Position& actual, const Position& expected)
{
    for (std::size_t i = 0; i < 3; ++i)
        if (!(std::abs(actual[i] - expected[i]) <= 0.00001f)) return false;
    return true;
}

void CheckRigidCharacters(const port::character::Animation& clip)
{
    const auto endPose = port::character::SamplePose(clip, duration);
    const auto bones = ModelFile(false, 1, 2);
    const auto direct = port::model::CharacterModel::Decode(bones.data(), bones.size()).Deform(endPose);
    Check(direct.size() == 6 && Near(direct[0], {2,0,0}) && Near(direct[3], {3,2,0}) &&
          Near(direct[4], {3,2.5f,0}), "Rigid parts must follow their individual bone transforms.");

    const auto mount = ModelFile(false, 0, 3);
    const auto indirect = port::model::CharacterModel::Decode(mount.data(), mount.size()).Deform(endPose);
    Check(indirect.size() == 6 && Near(indirect[0], {0,0,0}) && Near(indirect[1], {.5f,0,0}) &&
          Near(indirect[3], {3,2.5f,0}), "An untagged mount must follow its bone while detached geometry stays fixed.");

    // The only bone-mounted part is hidden. A visible static clump alone cannot animate.
    const auto detached = ModelFile(false, 0, 3, 1);
    bool rejected = false;
    try { (void)port::model::CharacterModel::Decode(detached.data(), detached.size()); }
    catch (const std::runtime_error& error) {
        rejected = std::string(error.what()) == "Character has no visible geometry attached to its skeleton.";
    }
    Check(rejected, "The skeleton must drive at least one render-enabled part.");
}
}

int wmain(int argc, wchar_t** argv)
{
    try {
        if (argc != 1 && (argc != 4 || std::wstring(argv[1]) != L"--write-fixtures"))
            throw std::runtime_error("Usage: character_model_tests [--write-fixtures file.dff file.anm]");
        const auto dff = ModelFile(true, 0, 3);
        const auto anm = AnimationFile();
        const auto model = port::model::CharacterModel::Decode(dff.data(), dff.size());
        const auto clip = port::character::DecodeAnimation(anm.data(), anm.size());
        CheckRigidCharacters(clip);
        Check(model.BoneCount() == 2 && model.bind_model.atomic_count == 2 &&
              model.bind_model.vertices.size() == 6 && model.bind_model.indices.size() == 6,
              "Expected two bones, two triangles, and both atomics.");
        const auto sample = [&](float time) { return model.Deform(port::character::SamplePose(clip, time)); };
        const auto bind = sample(0);
        Check(bind.size() == 6, "Deformed output must preserve the vertex count.");
        for (std::size_t i = 0; i < bind.size(); ++i)
            Check(Near(bind[i], model.bind_model.vertices[i].position), "Bind sample must match the static mesh.");
        const auto end = sample(duration);
        Check(Near(end[0], {1,-1,0}), "Root-weighted point must follow root translation.");
        Check(Near(end[1], {3.5f,3,0}), "Mixed point must blend separate root and pivoted-child positions.");
        Check(Near(end[2], {1,2,0}), "Child-weighted point must rotate about the moving pivot.");
        Check(Near(end[3], {3,2.5f,0}) && Near(end[4], {3,3,0}) && Near(end[5], {2.5f,2.5f,0}),
              "Rigid triangle must follow the untagged mount on the animated child.");
        // Root translation is one, child translation is (1,1), and the hinge has turned 45 degrees.
        const float diagonal = std::sqrt(2.f);
        const auto mid = sample(duration / 2);
        Check(Near(mid[1], {1.f + .75f * (2.f + diagonal), .75f * (1.f + diagonal), 0}),
              "Half-time vertex must follow the sampled hinge arc and unequal blend.");
        Check(sample(0) == bind, "Earlier poses must be reproducible after subsequent samples.");
        bool mismatch = false;
        try { (void)model.Deform({}); } catch (const std::runtime_error&) { mismatch = true; }
        Check(mismatch, "Missing bone channels must fail.");
        if (argc == 4) {
            Write(argv[2], dff);
            Write(argv[3], anm);
        }
        std::cout << checks << " authored character pipeline checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
