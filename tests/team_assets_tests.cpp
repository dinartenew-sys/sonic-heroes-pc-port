#include "port/team_assets.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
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
using Entries = std::vector<std::pair<std::string, Bytes>>;
void Archive(const fs::path& path, const Entries& entries) {
    Bytes names(256 * 64);
    // Non-retail IDs ensure the loader follows the names.
    constexpr std::size_t first = 8;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const auto& name = entries[i].first;
        std::copy(name.begin(), name.end(), names.data() + (first + i) * 64);
    }
    Bytes body, file;
    Chunk(body, 1, names);
    for (std::size_t i = 0; i < entries.size(); ++i)
        Chunk(body, static_cast<std::uint32_t>(first + i), LiteralStream(entries[i].second));
    Chunk(file, 0, body);
    Write(path, file);
}

void Float(Bytes& bytes, float value) {
    std::uint32_t word;
    std::memcpy(&word, &value, sizeof(word));
    Word(bytes, word);
}

Bytes JumpAnimation(unsigned tracks = 2, float duration = .25f, float reach = 2.f) {
    Bytes payload, file;
    for (auto word : {0x100u, 1u, 2 * tracks, 0u}) Word(payload, word);
    Float(payload, duration);
    for (int frame = 0; frame < 2; ++frame) {
        for (unsigned bone = 0; bone < tracks; ++bone) {
            // The authored airborne pose lifts the root and extends the child sideways.
            for (float value : {frame * duration, 0.f, 0.f, 0.f, 1.f, bone ? reach : 0.f,
                                bone ? 0.f : 1.f + frame, 0.f})
                Float(payload, value);
            Word(payload, frame ? bone * 36 : 0xffffffffu);
        }
    }
    Chunk(file, 0x1b, payload);
    return file;
}

struct FixtureMember {
    const char* name;
    const char* archive;
    const char* model;
    const char* clip_prefix;
    const char* idle;
    const char* move;
    std::size_t bones;
    int jump_frames_at_60hz;
    const char* action;
};

constexpr FixtureMember teams[4][3] = {
    {{"Sonic","so","SONIC","SN","IDLE","MID_RUN",57,15,"ATC_DASH"},
     {"Knuckles","kn","KNUCKLES","KN","IDLE","MID_RUN",45,15,"ATC_01"},
     {"Tails","ta","TAILS","TA","IDLE","MID_RUN",49,15,"FLY_UP"}},
    {{"Shadow","sh","SHADOW","SH","IDLE_HALF","MID_SKATE",54,14,"ATC_DASH"},
     {"Omega","om","OMEGA","OM","IDLE","MID_RUN",58,14,"ATC_A"},
     {"Rouge","ro","ROUGE","RO","IDLE","MID_RUN",46,15,"FLY_UP"}},
    {{"Amy","am","AMY","AM","IDLE_HALF","MID_RUN",48,14,"TOP_RUN"},
     {"Big","bi","BIG","BI","IDLE_HALF","MID_RUN",48,14,"ATC_BATT"},
     {"Cream","cr","CREAM","CR","IDLE_HALF","MID_RUN",56,14,"FLY_UP"}},
    {{"Espio","es","ESPIO","ES","IDLE_HALF","MID_RUN",44,15,"TOP_RUN"},
     {"Vector","ve","VECTOR","VE","IDLE_HALF","MID_RUN",51,14,"ATC_A"},
     {"Charmy","be","BEE","BE","IDLE","MID_RUN",47,14,"FLY_UP"}}
};

void WriteTeam(const fs::path& dir, std::uint8_t team, const Bytes& dff, const Bytes& anm, bool with_jumps,
               bool with_actions = false) {
    for (std::size_t i = 0; i < 3; ++i) {
        const auto& member = teams[team][i];
        const std::string base = member.archive;
        const std::string prefix = std::string(member.clip_prefix) + "_";
        const std::string model = std::string(member.model) + "_LOCATOR.DFF";
        Archive(dir / (base + "_dff.one"), {{"K_" + model, {0,1}}, {model, dff}});
        Entries clips{{prefix + member.move + ".ANM", anm}, {prefix + member.idle + ".ANM", anm}};
        if (with_jumps) clips.emplace_back(prefix + "FW_JUMP.ANM", JumpAnimation());
        if (with_actions) {
            clips.emplace_back(prefix + member.action + ".ANM", JumpAnimation(2, .5f, 5.f));
            clips.emplace_back(prefix + "FLY_IDLE.ANM", JumpAnimation(2, .5f, -3.f));
        }
        Archive(dir / (base + "_anm.one"), clips);
        // Authored meshes are untextured. Keep a dictionary input for alias checks.
        Bytes body, dictionary;
        Chunk(body, 1, {0,0,0,0});
        Chunk(dictionary, 0x16, body);
        Write(dir / (base + ".txd"), dictionary);
    }
}

void Rejection(const fs::path& dir, const char* expected, std::uint8_t team = 0) {
    try { (void)port::team_assets::Load(dir, team); }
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
        for (std::uint8_t team = 0; team < 4; ++team) {
            const auto paths = port::team_assets::InputPaths(directory, team);
            for (std::size_t role = 0; role < 3; ++role) {
                const std::string base = teams[team][role].archive;
                Check(paths[role*3] == directory / (base + "_dff.one") &&
                      paths[role*3+1] == directory / (base + "_anm.one") &&
                      paths[role*3+2] == directory / (base + ".txd"),
                      "Team input paths differ from the selected roster.");
            }
        }
        for (const auto team : std::array<std::uint8_t, 2>{4, 255}) {
            bool paths_rejected = false, load_rejected = false;
            try { (void)port::team_assets::InputPaths(directory, team); }
            catch (const std::invalid_argument&) { paths_rejected = true; }
            try { (void)port::team_assets::Load(directory, team); }
            catch (const std::invalid_argument&) { load_rejected = true; }
            Check(paths_rejected && load_rejected, "Invalid team must fail before archive access.");
        }
        const auto paths = port::team_assets::InputPaths(directory, 0);
        Rejection(directory, "so_dff.one");
        Archive(paths[0], {{"K_SONIC_LOCATOR.DFF", {0,1}}});
        Rejection(directory, "Missing team asset: SONIC_LOCATOR.DFF");
        Archive(paths[0], {{"SONIC_LOCATOR.DFF", {0,1}}, {"SONIC_LOCATOR.DFF", {0,1}}});
        Rejection(directory, "Ambiguous team asset: SONIC_LOCATOR.DFF");
        Rejection(directory, "sh_dff.one", 1);
    } catch (...) {
        fs::remove(directory / "so_dff.one");
        fs::remove(directory);
        throw;
    }
    fs::remove(directory / "so_dff.one");
    fs::remove(directory);
}

void VerifyMembers(const fs::path& dir, bool originals, const std::array<bool, 3>& has_jump, std::uint8_t team = 0,
                   const std::array<bool, 3>& has_action = {}, const std::array<bool, 3>& has_flight = {}) {
    const auto members = port::team_assets::Load(dir, team);
    for (std::size_t i = 0; i < members.size(); ++i) {
        const auto& member = members[i];
        const auto& expected = teams[team][i];
        Check(member.name == expected.name, "Unexpected team member order.");
        Check(member.textures == dir / (std::string(expected.archive) + ".txd"), "Wrong member texture dictionary.");
        Check(member.model.BoneCount() == (originals ? expected.bones : 2u),
              "Team member skeleton differs.");
        for (const auto* clip : {&member.idle, &member.move}) {
            const auto pose = port::character::SamplePose(*clip, clip->duration * 0.5f);
            Check(member.model.Deform(pose).size() == member.model.bind_model.vertices.size(),
                  "Team clip must deform the complete visible model.");
        }
        Check(member.forward_jump.has_value() == has_jump[i], "Optional jump clip presence differs.");
        if (member.forward_jump) {
            const auto& jump = *member.forward_jump;
            const float duration = originals ? expected.jump_frames_at_60hz / 60.f : .25f;
            Check(std::abs(jump.duration - duration) < .000001f && jump.tracks.size() == member.model.BoneCount(),
                  "Wrong forward-jump clip duration or rig.");
            const auto first = member.model.Deform(port::character::SamplePose(jump, 0));
            const auto mid = member.model.Deform(port::character::SamplePose(jump, jump.duration * .5f));
            const auto run = member.model.Deform(port::character::SamplePose(member.move, jump.duration * .5f));
            Check(mid.size() == member.model.bind_model.vertices.size() && first != mid && mid != run,
                  "Forward jump must animate and have a distinct pose from running.");
        }
        Check(member.role_action.has_value() == has_action[i] && member.flight.has_value() == has_flight[i],
              "Optional action and flight clip presence differs.");
        for (const auto* optional : {&member.role_action, &member.flight}) {
            if (!*optional) continue;
            const auto& clip = **optional;
            Check(clip.tracks.size() == member.model.BoneCount(), "Action clip skeleton differs.");
            for (float phase : {0.f, .25f, .5f, .75f, 1.f}) {
                const auto posed = member.model.Deform(port::character::SamplePose(clip, phase * clip.duration));
                Check(posed.size() == member.model.bind_model.vertices.size(), "Action clip lost model vertices.");
                for (const auto& p : posed) for (float axis : p)
                    Check(std::isfinite(axis), "Action clip produced a non-finite vertex.");
            }
        }
        std::cout << member.name << ": " << member.model.BoneCount() << " bones; idle "
                  << member.idle.duration << "s, move " << member.move.duration << "s";
        if (member.role_action) std::cout << ", action " << member.role_action->duration << "s";
        if (member.flight) std::cout << ", flight " << member.flight->duration << "s";
        std::cout << '\n';
    }
}

void CheckOptionalEntries(const Bytes& dff, const Bytes& ground_clip) {
    const auto dir = fs::temp_directory_path() / ("heroes-team-jump-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Check(fs::create_directory(dir), "Could not create private jump test directory.");
    const auto paths = port::team_assets::InputPaths(dir, 0);
    auto cleanup = [&] {
        for (const auto& path : paths) fs::remove(path);
        fs::remove(dir);
    };
    try {
        WriteTeam(dir, 0, dff, ground_clip, false);
        Entries entries{{"TA_IDLE.ANM",ground_clip}, {"TA_MID_RUN.ANM",ground_clip},
                        {"TA_FW_JUMP_TA.ANM",JumpAnimation(1)}};
        Archive(paths[7], entries);
        VerifyMembers(dir, false, {false, false, false});
        entries.emplace_back("TA_FW_JUMP.ANM", JumpAnimation());
        Archive(paths[7], entries);
        VerifyMembers(dir, false, {false, false, true});
        entries.back().second = JumpAnimation(1);
        Archive(paths[7], entries);
        Rejection(dir, "TA_FW_JUMP.ANM: track count differs");
        entries.back().second = {0,1};
        Archive(paths[7], entries);
        Rejection(dir, "TA_FW_JUMP.ANM: ");
        entries.emplace_back("TA_FW_JUMP.ANM", JumpAnimation());
        Archive(paths[7], entries);
        Rejection(dir, "Ambiguous team asset: TA_FW_JUMP.ANM");
    } catch (...) { cleanup(); throw; }
    cleanup();
}

void CheckOptionalActions(const Bytes& dff, const Bytes& ground_clip) {
    const auto dir = fs::temp_directory_path() / ("heroes-team-action-" +
        std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    Check(fs::create_directory(dir), "Could not create private action test directory.");
    const auto paths = port::team_assets::InputPaths(dir, 0);
    auto cleanup = [&] {
        for (const auto& path : paths) fs::remove(path);
        fs::remove(dir);
    };
    try {
        WriteTeam(dir, 0, dff, ground_clip, true);
        const Entries base{{"TA_IDLE.ANM",ground_clip}, {"TA_MID_RUN.ANM",ground_clip},
                           {"TA_FW_JUMP.ANM",JumpAnimation()}, {"TA_FLY_UP_TA.ANM",JumpAnimation(1)}};
        Archive(paths[7], base);
        VerifyMembers(dir, false, {true,true,true});
        for (bool carried : {false,true}) {
            const char* name = carried ? "TA_FLY_IDLE.ANM" : "TA_FLY_UP.ANM";
            auto entries = base;
            entries.emplace_back(name, JumpAnimation(2, .5f, 5.f));
            Archive(paths[7], entries);
            VerifyMembers(dir, false, {true,true,true}, 0, {false,false,!carried}, {false,false,carried});
            entries.back().second = JumpAnimation(1);
            Archive(paths[7], entries);
            Rejection(dir, (std::string(name) + ": track count differs").c_str());
            entries.back().second = {0,1};
            Archive(paths[7], entries);
            Rejection(dir, (std::string(name) + ": ").c_str());
            entries.emplace_back(name, JumpAnimation());
            Archive(paths[7], entries);
            Rejection(dir, (std::string("Ambiguous team asset: ") + name).c_str());
        }
    } catch (...) { cleanup(); throw; }
    cleanup();
}
} // namespace

int wmain(int argc, wchar_t** argv) {
    try {
        RejectInvalid();
        if (argc == 5 && (std::wstring(argv[1]) == L"--write-fixtures" ||
                          std::wstring(argv[1]) == L"--write-jump-fixtures" ||
                          std::wstring(argv[1]) == L"--write-roster-fixtures" ||
                          std::wstring(argv[1]) == L"--write-action-fixtures")) {
            const bool with_actions = std::wstring(argv[1]) == L"--write-action-fixtures";
            const bool all_teams = with_actions || std::wstring(argv[1]) == L"--write-roster-fixtures";
            const bool with_jumps = std::wstring(argv[1]) != L"--write-fixtures";
            const auto dff = ReadFixture(argv[3]);
            const auto anm = ReadFixture(argv[4]);
            if (with_jumps && !all_teams) CheckOptionalEntries(dff, anm);
            if (with_actions) CheckOptionalActions(dff, anm);
            fs::create_directories(argv[2]);
            Check(fs::is_empty(argv[2]), "Team test fixture output requires an empty directory.");
            for (std::uint8_t team = 0; team < (all_teams ? 4 : 1); ++team) {
                WriteTeam(argv[2], team, dff, anm, with_jumps, with_actions);
                VerifyMembers(argv[2], false, {with_jumps, with_jumps, with_jumps}, team,
                              {with_actions,with_actions,with_actions}, {with_actions,with_actions,with_actions});
            }
        } else if (argc == 3 && (std::wstring(argv[1]) == L"--check-real" ||
                                 std::wstring(argv[1]) == L"--check-real-rosters")) {
            const bool all_teams = std::wstring(argv[1]) == L"--check-real-rosters";
            for (std::uint8_t team = 0; team < (all_teams ? 4 : 1); ++team)
                VerifyMembers(argv[2], true, {true, true, true}, team, {true,true,true}, {true,true,true});
        } else if (argc != 1) {
            throw std::runtime_error("Usage: team_assets_tests [--write-fixtures|--write-jump-fixtures|--write-roster-fixtures|--write-action-fixtures dir model.dff clip.anm | --check-real|--check-real-rosters playmodel]");
        }
        std::cout << "Team asset selection checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
