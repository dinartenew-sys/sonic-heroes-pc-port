#include "port/team_assets.hpp"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;

void Check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void Word(Bytes& bytes, std::uint32_t word) {
    for (unsigned shift = 0; shift < 32; shift += 8)
        bytes.push_back(static_cast<std::uint8_t>(word >> shift));
}

void Chunk(Bytes& bytes, std::uint32_t type, const Bytes& payload) {
    Word(bytes, type);
    Word(bytes, static_cast<std::uint32_t>(payload.size()));
    Word(bytes, 0x1400ffff);
    bytes.insert(bytes.end(), payload.begin(), payload.end());
}

Bytes LiteralStream(const Bytes& payload) {
    Bytes bytes;
    std::size_t control = 0;
    unsigned bit = 8;
    auto addBit = [&](unsigned value) {
        if (bit == 8) {
            control = bytes.size();
            bytes.push_back(0);
            bit = 0;
        }
        bytes[control] |= static_cast<std::uint8_t>(value << bit++);
    };
    for (auto byte : payload) {
        addBit(1);
        bytes.push_back(byte);
    }
    addBit(0);
    addBit(1);
    bytes.insert(bytes.end(), {0, 0});
    while (bytes.size() % 4) bytes.push_back(0);
    return bytes;
}

void Write(const fs::path& path, const Bytes& bytes) {
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    Check(!!file, "Could not write a team test fixture.");
}
Bytes ReadFixture(const fs::path& path) {
    const auto size = fs::file_size(path);
    Check(size > 0 && size < 1024 * 1024, "Unexpected authored model or animation fixture size.");
    Bytes result(static_cast<std::size_t>(size));
    std::ifstream file(path, std::ios::binary);
    file.read(reinterpret_cast<char*>(result.data()), static_cast<std::streamsize>(result.size()));
    Check(!!file, "Could not read authored team fixture input.");
    return result;
}
void Archive(const fs::path& path, const std::vector<std::string>& entries, const Bytes& data) {
    Bytes names(256 * 64);
    // Non-retail IDs ensure the loader follows the names.
    constexpr std::size_t first = 8;
    for (std::size_t i = 0; i < entries.size(); ++i)
        std::copy(entries[i].begin(), entries[i].end(), names.data() + (first + i) * 64);
    Bytes body, file;
    Chunk(body, 1, names);
    const auto compressed = LiteralStream(data);
    for (std::size_t i = 0; i < entries.size(); ++i)
        Chunk(body, static_cast<std::uint32_t>(first + i), compressed);
    Chunk(file, 0, body);
    Write(path, file);
}

void WriteTeam(const fs::path& dir, const Bytes& dff, const Bytes& anm) {
    fs::create_directories(dir);
    Check(fs::is_empty(dir), "Team test fixture output requires an empty directory.");
    const auto paths = port::team_assets::SonicInputPaths(dir);
    const char* models[] = {"SONIC_LOCATOR.DFF", "KNUCKLES_LOCATOR.DFF", "TAILS_LOCATOR.DFF"};
    const char* prefixes[] = {"SN", "KN", "TA"};
    for (std::size_t i = 0; i < 3; ++i) {
        Archive(paths[3*i], {models[i]}, dff);
        const std::string prefix = prefixes[i];
        Archive(paths[3*i + 1], {prefix + "_MID_RUN.ANM", prefix + "_IDLE.ANM"}, anm);
        // Authored meshes are untextured. Keep a dictionary input for alias checks.
        Bytes body, dictionary;
        Chunk(body, 1, {0,0,0,0});
        Chunk(dictionary, 0x16, body);
        Write(paths[3*i + 2], dictionary);
    }
}

void Rejection(const fs::path& dir, const char* expected) {
    try { (void)port::team_assets::LoadSonic(dir); }
    catch (const std::runtime_error& error) {
        if (std::string(error.what()).find(expected) == std::string::npos) throw;
        return;
    }
    throw std::runtime_error("Invalid archive unexpectedly loaded.");
}

void RejectInvalid() {
    const auto directory = fs::temp_directory_path() / ("heroes-team-assets-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Check(fs::create_directory(directory), "Could not create private team test directory.");
    try {
        const auto paths = port::team_assets::SonicInputPaths(directory);
        Check(paths.front() == directory / "so_dff.one" && paths.back() == directory / "ta.txd",
              "Team inputs must include the speed archive and fly textures.");
        Rejection(directory, "so_dff.one");
        Archive(paths[0], {"K_SONIC_LOCATOR.DFF"}, {0,1});
        Rejection(directory, "Missing team asset: SONIC_LOCATOR.DFF");
        Archive(paths[0], {"SONIC_LOCATOR.DFF", "SONIC_LOCATOR.DFF"}, {0,1});
        Rejection(directory, "Ambiguous team asset: SONIC_LOCATOR.DFF");
    } catch (...) {
        fs::remove(directory / "so_dff.one");
        fs::remove(directory);
        throw;
    }
    fs::remove(directory / "so_dff.one");
    fs::remove(directory);
}

void VerifyMembers(const fs::path& dir, bool originals) {
    const auto members = port::team_assets::LoadSonic(dir);
    const std::array<std::size_t, 3> originalBones{57, 45, 49};
    const std::array<std::string, 3> names{"Sonic", "Knuckles", "Tails"};
    for (std::size_t i = 0; i < members.size(); ++i) {
        const auto& member = members[i];
        Check(member.name == names[i], "Unexpected team member order.");
        Check(member.model.BoneCount() == (originals ? originalBones[i] : 2u),
              "Team member skeleton differs.");
        for (const auto* clip : {&member.idle, &member.move}) {
            const auto pose = port::character::SamplePose(*clip, clip->duration * 0.5f);
            Check(member.model.Deform(pose).size() == member.model.bind_model.vertices.size(),
                  "Team clip must deform the complete visible model.");
        }
        std::cout << member.name << ": " << member.model.BoneCount() << " bones; idle "
                  << member.idle.duration << "s, move " << member.move.duration << "s\n";
    }
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    try {
        RejectInvalid();
        if (argc == 5 && std::wstring(argv[1]) == L"--write-fixtures") {
            WriteTeam(argv[2], ReadFixture(argv[3]), ReadFixture(argv[4]));
            VerifyMembers(argv[2], false);
        } else if (argc == 3 && std::wstring(argv[1]) == L"--check-real") {
            VerifyMembers(argv[2], true);
        } else if (argc != 1) {
            throw std::runtime_error("Usage: team_assets_tests [--write-fixtures dir model.dff clip.anm | --check-real playmodel]");
        }
        std::cout << "Team asset selection checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
