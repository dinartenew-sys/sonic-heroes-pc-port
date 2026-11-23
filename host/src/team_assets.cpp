#include "port/team_assets.hpp"
#include "port/archive.hpp"

#include <algorithm>
#include <iterator>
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
    const char* role_action;
    const char* flight;
};

using Roster = std::array<AssetNames, 3>;
constexpr Roster rosters[] = {
    {{
        {"Sonic", "so", "SONIC_LOCATOR.DFF", "SN_IDLE.ANM", "SN_MID_RUN.ANM", "SN_FW_JUMP.ANM", "SN_ATC_DASH.ANM", "SN_FLY_IDLE.ANM"},
        {"Knuckles", "kn", "KNUCKLES_LOCATOR.DFF", "KN_IDLE.ANM", "KN_MID_RUN.ANM", "KN_FW_JUMP.ANM", "KN_ATC_01.ANM", "KN_FLY_IDLE.ANM"},
        {"Tails", "ta", "TAILS_LOCATOR.DFF", "TA_IDLE.ANM", "TA_MID_RUN.ANM", "TA_FW_JUMP.ANM", "TA_FLY_UP.ANM", "TA_FLY_IDLE.ANM"}
    }},
    {{
        {"Shadow", "sh", "SHADOW_LOCATOR.DFF", "SH_IDLE_HALF.ANM", "SH_MID_SKATE.ANM", "SH_FW_JUMP.ANM", "SH_ATC_DASH.ANM", "SH_FLY_IDLE.ANM"},
        {"Omega", "om", "OMEGA_LOCATOR.DFF", "OM_IDLE.ANM", "OM_MID_RUN.ANM", "OM_FW_JUMP.ANM", "OM_ATC_A.ANM", "OM_FLY_IDLE.ANM"},
        {"Rouge", "ro", "ROUGE_LOCATOR.DFF", "RO_IDLE.ANM", "RO_MID_RUN.ANM", "RO_FW_JUMP.ANM", "RO_FLY_UP.ANM", "RO_FLY_IDLE.ANM"}
    }},
    {{
        {"Amy", "am", "AMY_LOCATOR.DFF", "AM_IDLE_HALF.ANM", "AM_MID_RUN.ANM", "AM_FW_JUMP.ANM", "AM_TOP_RUN.ANM", "AM_FLY_IDLE.ANM"},
        {"Big", "bi", "BIG_LOCATOR.DFF", "BI_IDLE_HALF.ANM", "BI_MID_RUN.ANM", "BI_FW_JUMP.ANM", "BI_ATC_BATT.ANM", "BI_FLY_IDLE.ANM"},
        {"Cream", "cr", "CREAM_LOCATOR.DFF", "CR_IDLE_HALF.ANM", "CR_MID_RUN.ANM", "CR_FW_JUMP.ANM", "CR_FLY_UP.ANM", "CR_FLY_IDLE.ANM"}
    }},
    {{
        {"Espio", "es", "ESPIO_LOCATOR.DFF", "ES_IDLE_HALF.ANM", "ES_MID_RUN.ANM", "ES_FW_JUMP.ANM", "ES_TOP_RUN.ANM", "ES_FLY_IDLE.ANM"},
        {"Vector", "ve", "VECTOR_LOCATOR.DFF", "VE_IDLE_HALF.ANM", "VE_MID_RUN.ANM", "VE_FW_JUMP.ANM", "VE_ATC_A.ANM", "VE_FLY_IDLE.ANM"},
        {"Charmy", "be", "BEE_LOCATOR.DFF", "BE_IDLE.ANM", "BE_MID_RUN.ANM", "BE_FW_JUMP.ANM", "BE_FLY_UP.ANM", "BE_FLY_IDLE.ANM"}
    }}
};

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
Member LoadMember(const Inputs& paths, std::size_t role, const AssetNames& source)
{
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
    auto optional = [&](const char* name) -> std::optional<character::Animation> {
        if (std::any_of(index.entries.begin(), index.entries.end(), [&](const archive::Entry& entry) {
                return entry.name == name;
            })) return clip(name);
        return std::nullopt;
    };
    auto forward_jump = optional(source.forward_jump);
    auto action = optional(source.role_action);
    auto flight = optional(source.flight);
    return {source.member, std::move(model), std::move(idle), std::move(move), textures,
            std::move(forward_jump), std::move(action), std::move(flight)};
}
} // namespace

std::array<std::filesystem::path, 9> InputPaths(const std::filesystem::path& playmodel, std::uint8_t team)
{
    if (team >= std::size(rosters)) throw std::invalid_argument("Unknown story team for character assets.");
    const auto& names = rosters[team];
    Inputs paths;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const std::string prefix = names[i].prefix;
        paths[i * 3] = playmodel / (prefix + "_dff.one");
        paths[i * 3 + 1] = playmodel / (prefix + "_anm.one");
        paths[i * 3 + 2] = playmodel / (prefix + ".txd");
    }
    return paths;
}

std::array<Member, 3> Load(const std::filesystem::path& playmodel, std::uint8_t team)
{
    const auto paths = InputPaths(playmodel, team);
    const auto& names = rosters[team];
    return {{LoadMember(paths, 0, names[0]), LoadMember(paths, 1, names[1]), LoadMember(paths, 2, names[2])}};
}

std::array<Member, 3> LoadSonic(const std::filesystem::path& playmodel)
{
    return Load(playmodel, 0);
}

std::array<std::filesystem::path, 9> SonicInputPaths(const std::filesystem::path& playmodel)
{
    return InputPaths(playmodel, 0);
}
} // namespace port::team_assets
