#include "port/team_assets.hpp"
#include "port/archive.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace port::team_assets {
namespace {
struct AssetNames {
    const char* member;
    const char* prefix;
    const char* model;
    const char* idle;
    const char* move;
    const char* forward_jump;
};

constexpr std::array<AssetNames, 3> names{{
    {"Sonic", "so", "SONIC_LOCATOR.DFF", "SN_IDLE.ANM", "SN_MID_RUN.ANM", "SN_FW_JUMP.ANM"},
    {"Knuckles", "kn", "KNUCKLES_LOCATOR.DFF", "KN_IDLE.ANM", "KN_MID_RUN.ANM", "KN_FW_JUMP.ANM"},
    {"Tails", "ta", "TAILS_LOCATOR.DFF", "TA_IDLE.ANM", "TA_MID_RUN.ANM", "TA_FW_JUMP.ANM"}
}};

archive::IndexResult Index(const std::filesystem::path& path)
{
    auto index = archive::ReadOneFile(path);
    if (!index.ok) throw std::runtime_error(path.filename().u8string() + ": " + index.error);
    return index;
}

std::vector<std::uint8_t> Extract(const std::filesystem::path& path, const archive::IndexResult& index,
                                  const std::string& name)
{
    const archive::Entry* found = nullptr;
    for (const auto& entry : index.entries) {
        if (entry.name != name) continue;
        if (found) throw std::runtime_error("Ambiguous team asset: " + name);
        found = &entry;
    }
    if (!found) throw std::runtime_error("Missing team asset: " + name);
    auto asset = archive::ExtractOneEntryFile(path, found->id);
    if (!asset.ok) throw std::runtime_error(name + ": " + asset.error);
    if (asset.entry.name != name) throw std::runtime_error("Team archive changed while reading " + name);
    return std::move(asset.bytes);
}

using Inputs = std::array<std::filesystem::path, 9>;
Member LoadMember(const Inputs& paths, std::size_t role)
{
    const auto& source = names[role];
    const auto& models = paths[role * 3];
    const auto& animations = paths[role * 3 + 1];
    const auto& textures = paths[role * 3 + 2];
    auto model = [&] {
        const auto bytes = Extract(models, Index(models), source.model);
        return model::CharacterModel::Decode(bytes.data(), bytes.size());
    }();
    const auto index = Index(animations);
    auto clip = [&](const char* name) {
        const auto bytes = Extract(animations, index, name);
        character::Animation result;
        try { result = character::DecodeAnimation(bytes.data(), bytes.size()); }
        catch (const std::runtime_error& error) { throw std::runtime_error(std::string(name) + ": " + error.what()); }
        if (result.tracks.size() != model.BoneCount())
            throw std::runtime_error(std::string(name) + ": track count differs from team member's skeleton.");
        return result;
    };
    auto idle = clip(source.idle);
    auto move = clip(source.move);
    std::optional<character::Animation> forward_jump;
    if (std::any_of(index.entries.begin(), index.entries.end(), [&](const archive::Entry& entry) {
            return entry.name == source.forward_jump;
        }))
        forward_jump = clip(source.forward_jump);
    return {source.member, std::move(model), std::move(idle), std::move(move), textures, std::move(forward_jump)};
}
} // namespace

std::array<std::filesystem::path, 9> SonicInputPaths(const std::filesystem::path& playmodel)
{
    Inputs paths;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const std::string prefix = names[i].prefix;
        paths[i * 3] = playmodel / (prefix + "_dff.one");
        paths[i * 3 + 1] = playmodel / (prefix + "_anm.one");
        paths[i * 3 + 2] = playmodel / (prefix + ".txd");
    }
    return paths;
}

std::array<Member, 3> LoadSonic(const std::filesystem::path& playmodel)
{
    const auto paths = SonicInputPaths(playmodel);
    return {{LoadMember(paths, 0), LoadMember(paths, 1), LoadMember(paths, 2)}};
}
} // namespace port::team_assets
