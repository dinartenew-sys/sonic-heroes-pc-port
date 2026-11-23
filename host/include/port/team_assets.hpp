#pragma once

#include "port/character_animation.hpp"
#include "port/character_model.hpp"

#include <array>
#include <cstdint>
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
    // Optional body clips for the host role action and carried flight pose.
    std::optional<character::Animation> role_action, flight;
};

// Story teams 0..3, in speed, power and fly order. The caller binds the material dictionaries.
std::array<Member, 3> Load(const std::filesystem::path& playmodel, std::uint8_t team);
std::array<std::filesystem::path, 9> InputPaths(const std::filesystem::path& playmodel, std::uint8_t team);

std::array<Member, 3> LoadSonic(const std::filesystem::path& playmodel);
std::array<std::filesystem::path, 9> SonicInputPaths(const std::filesystem::path& playmodel);
} // namespace port::team_assets
