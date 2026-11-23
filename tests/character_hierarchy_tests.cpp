#include "port/character_hierarchy.hpp"

#include <cstdio>
#include <initializer_list>
#include <stdexcept>

namespace {
using namespace port::character;
int checks = 0;
int failures = 0;

void Check(bool pass, const char* detail) {
    ++checks;
    if (!pass) {
        std::fprintf(stderr, "FAIL: %s\n", detail);
        ++failures;
    }
}

template<class F> void Reject(F action, const char* detail) {
    try {
        action();
        Check(false, detail);
    } catch (const std::runtime_error&) {
        Check(true, detail);
    }
}

std::vector<std::uint8_t> Words(std::initializer_list<std::uint32_t> words) {
    std::vector<std::uint8_t> bytes;
    for (auto word : words) {
        for (unsigned shift = 0; shift < 32; shift += 8)
            bytes.push_back(static_cast<std::uint8_t>(word >> shift));
    }
    return bytes;
}

FrameTag Tag(std::initializer_list<std::uint32_t> words) {
    const auto bytes = Words(words);
    return ParseFrameTag(bytes.data(), bytes.size());
}

void WireFormat() {
    const auto tag = Tag({0x100, 0xfffffffeu, 0});
    Check(tag.id && *tag.id == -2 && tag.nodes.empty(), "signed node ID is decoded little-endian");
    auto full = Words({0x100, 0x20ab, 1, 0, 36, 0x20ab, 0, 1});
    const auto root = ParseFrameTag(full.data(), full.size());
    Check(root.id == 0x20ab && root.nodes.size() == 1 && root.nodes[0].id == *root.id &&
              root.nodes[0].index == 0 && root.nodes[0].flags == 1,
          "root stream retains all node fields");
    for (std::size_t length = 0; length < full.size(); ++length)
        Reject([&] { ParseFrameTag(full.data(), length); }, "truncated HAnim stream is rejected");
    Reject([&] { ParseFrameTag(nullptr, full.size()); }, "null payload");
    full.push_back(0);
    Reject([&] { ParseFrameTag(full.data(), full.size()); }, "trailing hierarchy bytes");
    Reject([] { Tag({1, 2, 0}); }, "unsupported version");
    Reject([] { Tag({0x100, 2, 0, 0}); }, "trailing ID-only tag bytes");
    Reject([] { Tag({0x100, 2, 0xffffffffu}); }, "excessive count");
    Reject([] { Tag({0x100, 2, 1, 1, 36, 2, 0, 1}); }, "unsupported hierarchy flags");
    Reject([] { Tag({0x100, 2, 1, 0, 0, 2, 0, 1}); }, "unsupported keyframe size");
}

void Resolve() {
    // The palette visits 90,30,70,5. Frame order is independent and includes
    // untagged intermediates above the root and on the way to the final leaf.
    const std::vector<std::int32_t> parents{5, 0, 0, 4, 0, -1};
    std::vector<FrameTag> tags(6);
    tags[0] = Tag({0x100, 90, 4, 0, 36, 90, 0, 0, 30, 1, 3, 70, 2, 3, 5, 3, 1});
    tags[1] = Tag({0x100, 70, 0});
    tags[2] = Tag({0x100, 30, 0});
    tags[3] = Tag({0x100, 5, 0});
    const auto hierarchy = ResolveHierarchy(parents, tags);
    Check(hierarchy.frames == std::vector<std::uint32_t>{0, 2, 1, 3},
          "palette IDs resolve independently of frame order");
    Check(hierarchy.parents == std::vector<std::int32_t>{-1, 0, 0, 0},
          "combined push/pop flags retain siblings through untagged intermediates");

    auto bad = tags;
    bad[1].id = 30;
    Reject([&] { ResolveHierarchy(parents, bad); }, "ambiguous frame ID");
    bad = tags;
    bad[1].id = 42;
    Reject([&] { ResolveHierarchy(parents, bad); }, "node without a matching frame");
    bad = tags;
    bad[0].nodes[1].id = 90;
    Reject([&] { ResolveHierarchy(parents, bad); }, "node repeated in palette");
    bad = tags;
    bad[0].nodes[1].index = 2;
    Reject([&] { ResolveHierarchy(parents, bad); }, "out-of-order palette");
    bad = tags;
    bad[0].nodes[1].flags = 8;
    Reject([&] { ResolveHierarchy(parents, bad); }, "unknown traversal bits");
    bad = tags;
    bad[0].nodes[1].flags = 1;
    Reject([&] { ResolveHierarchy(parents, bad); }, "early root closure");
    bad = tags;
    bad[0].nodes.back().flags = 0;
    Reject([&] { ResolveHierarchy(parents, bad); }, "unclosed traversal");
    bad = tags;
    bad[2].nodes = {{30, 0, 1}};
    Reject([&] { ResolveHierarchy(parents, bad); }, "multiple owners");
    bad = tags;
    bad[0].nodes.clear();
    Reject([&] { ResolveHierarchy(parents, bad); }, "missing hierarchy");
    bad = tags;
    std::swap(bad[0].nodes, bad[1].nodes);
    Reject([&] { ResolveHierarchy(parents, bad); }, "owner differs from root record");
    bad = tags;
    bad[5].id = 20;
    Reject([&] { ResolveHierarchy(parents, bad); }, "frame ID outside hierarchy");
    auto wrongParents = parents;
    wrongParents[3] = 2;
    Reject([&] { ResolveHierarchy(wrongParents, tags); }, "edge disagrees with nearest tagged ancestor");
    wrongParents = parents;
    wrongParents[4] = 3;
    Reject([&] { ResolveHierarchy(wrongParents, tags); }, "DFF cycle");
    wrongParents = parents;
    wrongParents[4] = 6;
    Reject([&] { ResolveHierarchy(wrongParents, tags); }, "DFF parent past end");
    wrongParents[4] = -2;
    Reject([&] { ResolveHierarchy(wrongParents, tags); }, "invalid negative parent");
    wrongParents.pop_back();
    Reject([&] { ResolveHierarchy(wrongParents, tags); }, "parent/tag count mismatch");
}

void DeepPath() {
    constexpr std::size_t n = 65536;
    std::vector<std::int32_t> parents(n, -1);
    for (std::size_t i = 0; i + 1 < n; ++i) parents[i] = static_cast<std::int32_t>(i + 1);
    std::vector<FrameTag> tags(n);
    tags.back() = Tag({0x100, 900, 2, 0, 36, 900, 0, 0, 600, 1, 1});
    tags[0] = Tag({0x100, 600, 0});
    const auto hierarchy = ResolveHierarchy(parents, tags);
    Check(hierarchy.frames == std::vector<std::uint32_t>{65535, 0} &&
              hierarchy.parents == std::vector<std::int32_t>{-1, 0},
          "maximum-size forward-parent chain resolves iteratively");
}
} // namespace

int main() {
    WireFormat();
    Resolve();
    DeepPath();
    std::printf("Character hierarchy: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
