#pragma once

#include "port/model.hpp"

#include <memory>
#include <utility>

namespace port::model {
using PoseMatrix = std::array<float, 12>;
using Position = std::array<float, 3>;
struct CharacterRig;

class CharacterModel {
public:
    static CharacterModel Load(const std::filesystem::path& path, Limits limits = {});
    static CharacterModel Decode(const std::uint8_t* bytes, std::size_t size, Limits limits = {});
    std::vector<Position> Deform(const std::vector<PoseMatrix>& local_pose) const;
    std::size_t BoneCount() const;
    Model bind_model;
private:
    explicit CharacterModel(std::shared_ptr<const CharacterRig> rig) : rig_(std::move(rig)) {}
    std::shared_ptr<const CharacterRig> rig_;
};
} // namespace port::model
