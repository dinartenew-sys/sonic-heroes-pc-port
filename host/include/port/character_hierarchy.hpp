#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace port::character {

struct HierarchyNode {
    std::int32_t id;
    std::uint32_t index;
    std::uint32_t flags;
};

struct FrameTag {
    std::optional<std::int32_t> id;
    std::vector<HierarchyNode> nodes;
};

struct Hierarchy {
    std::vector<std::uint32_t> frames; // palette index -> DFF frame
    std::vector<std::int32_t> parents; // palette index -> parent palette index, -1 at root
};

// Little-endian payload of one frame's HAnim extension (0x11e).
FrameTag ParseFrameTag(const std::uint8_t* payload, std::size_t size);

// Resolves one complete hierarchy. Each frame lacking the plugin has an empty tag.
// Malformed and unsupported inputs throw std::runtime_error.
Hierarchy ResolveHierarchy(const std::vector<std::int32_t>& frameParents,
                           const std::vector<FrameTag>& tags);

} // namespace port::character
