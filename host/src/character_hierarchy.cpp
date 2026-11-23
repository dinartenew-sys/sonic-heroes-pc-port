#include "port/character_hierarchy.hpp"

#include <cstring>
#include <map>
#include <stdexcept>

namespace port::character {
namespace {
constexpr std::size_t maxFrames = 65536; // same ceiling as the host's DFF frame list
constexpr std::uint32_t popParent = 1;
constexpr std::uint32_t pushParent = 2;

std::uint32_t Word(const std::uint8_t* p) {
    return p[0] | (static_cast<std::uint32_t>(p[1]) << 8) |
           (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}

std::int32_t SignedWord(const std::uint8_t* p) {
    const auto bits = Word(p);
    std::int32_t result;
    std::memcpy(&result, &bits, sizeof(result));
    return result;
}

// Walk the frame graph independently of HAnim, including untagged intermediates
// and parents stored later in the frame list. Memoize the nearest bone at or
// above each frame so a long chain is visited only once.
std::vector<std::int32_t> NearestBones(const std::vector<std::int32_t>& parents,
                                       const std::vector<std::int32_t>& boneAtFrame) {
    std::vector<std::int32_t> nearest(parents.size(), -1);
    std::vector<std::uint8_t> state(parents.size(), 0);
    std::vector<std::size_t> path;
    for (std::size_t i = 0; i < parents.size(); ++i) {
        if (state[i] == 2) continue;
        auto current = static_cast<std::int32_t>(i);
        while (current != -1) {
            if (current < 0 || static_cast<std::size_t>(current) >= parents.size())
                throw std::runtime_error("Character frame parent is out of range.");
            const auto f = static_cast<std::size_t>(current);
            if (state[f] == 2) break;
            if (state[f] == 1) throw std::runtime_error("Character frame hierarchy contains a cycle.");
            state[f] = 1;
            path.push_back(f);
            current = parents[f];
        }
        auto bone = current == -1 ? -1 : nearest[static_cast<std::size_t>(current)];
        while (!path.empty()) {
            const auto f = path.back();
            path.pop_back();
            if (boneAtFrame[f] != -1) bone = boneAtFrame[f];
            nearest[f] = bone;
            state[f] = 2;
        }
    }
    return nearest;
}
} // namespace

FrameTag ParseFrameTag(const std::uint8_t* payload, std::size_t size) {
    if (!payload || size < 12 || Word(payload) != 0x100)
        throw std::runtime_error("Character HAnim frame tag is truncated or has an unsupported version.");
    FrameTag tag;
    tag.id = SignedWord(payload + 4);
    const auto count = Word(payload + 8);
    if (count == 0) {
        if (size != 12) throw std::runtime_error("Character HAnim frame tag has trailing data.");
        return tag;
    }
    if (count > maxFrames || size != 20 + 12ull * count)
        throw std::runtime_error("Character HAnim hierarchy size disagrees with its node count.");
    if (Word(payload + 12) != 0 || Word(payload + 16) != 36)
        throw std::runtime_error("Character HAnim hierarchy flags or keyframe size are unsupported.");
    tag.nodes.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const auto* node = payload + 20 + 12 * i;
        tag.nodes.push_back({SignedWord(node), Word(node + 4), Word(node + 8)});
    }
    return tag;
}

Hierarchy ResolveHierarchy(const std::vector<std::int32_t>& frameParents,
                           const std::vector<FrameTag>& tags) {
    if (frameParents.size() != tags.size() || tags.empty() || tags.size() > maxFrames)
        throw std::runtime_error("Character frame parents and tags require one bounded common size.");
    std::map<std::int32_t, std::uint32_t> frameById;
    const FrameTag* owner = nullptr;
    for (std::size_t f = 0; f < tags.size(); ++f) {
        const auto& tag = tags[f];
        if (tag.id && !frameById.emplace(*tag.id, static_cast<std::uint32_t>(f)).second)
            throw std::runtime_error("Character frames share an HAnim node ID.");
        if (!tag.nodes.empty()) {
            if (owner || !tag.id) throw std::runtime_error("Character hierarchy requires one tagged owner.");
            owner = &tag;
        }
    }
    if (!owner || owner->nodes.size() != frameById.size() || *owner->id != owner->nodes.front().id)
        throw std::runtime_error("Character hierarchy root or number of tagged frames disagrees.");

    Hierarchy hierarchy;
    hierarchy.frames.reserve(owner->nodes.size());
    hierarchy.parents.reserve(owner->nodes.size());
    std::vector<std::int32_t> boneAtFrame(tags.size(), -1);
    // Push/pop order follows the pinned fn_8013EFA0.cpp parent-index traversal
    // (Jovinull/sonicheroes, MIT). The final leaf returns to the root sentinel.
    std::vector<std::int32_t> stack{-1};
    std::int32_t parent = -1;
    for (const auto& node : owner->nodes) {
        const auto frame = frameById.find(node.id);
        const auto i = hierarchy.frames.size();
        if (node.index != i || frame == frameById.end() || boneAtFrame[frame->second] != -1)
            throw std::runtime_error("Character HAnim node ID or palette index disagrees with frame tags.");
        if ((node.flags & ~(pushParent | popParent)) != 0 || (i != 0 && parent == -1))
            throw std::runtime_error("Character HAnim traversal flags or root order are invalid.");
        hierarchy.frames.push_back(frame->second);
        hierarchy.parents.push_back(parent);
        boneAtFrame[frame->second] = static_cast<std::int32_t>(i);
        if (node.flags & pushParent) stack.push_back(parent);
        if (node.flags & popParent) {
            if (stack.empty()) throw std::runtime_error("Character HAnim parent stack underflowed.");
            parent = stack.back();
            stack.pop_back();
        } else {
            parent = static_cast<std::int32_t>(i);
        }
    }
    if (!stack.empty() || parent != -1)
        throw std::runtime_error("Character HAnim traversal does not close at its final node.");

    const auto nearest = NearestBones(frameParents, boneAtFrame);
    for (std::size_t i = 0; i < hierarchy.frames.size(); ++i) {
        const auto p = frameParents[hierarchy.frames[i]];
        if ((p == -1 ? -1 : nearest[static_cast<std::size_t>(p)]) != hierarchy.parents[i])
            throw std::runtime_error("Character HAnim parent disagrees with its DFF frame ancestry.");
    }
    return hierarchy;
}
} // namespace port::character
