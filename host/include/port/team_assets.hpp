#pragma once

#include "port/character_animation.hpp"
#include "port/character_model.hpp"

#include <array>
#include <filesystem>
#include <optional>
#include <string>

namespace port::team_assets {
struct Member {
    std::string name;
    model::CharacterModel model;
    character::Animation idle, move;
    std::filesystem::path textures;
    std::optional<character::Animation> forward_jump;
};

// Speed, power and fly order. The caller binds the material dictionaries.
std::array<Member, 3> LoadSonic(const std::filesystem::path& playmodel);
std::array<std::filesystem::path, 9> SonicInputPaths(const std::filesystem::path& playmodel);
} // namespace port::team_assets
