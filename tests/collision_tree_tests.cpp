#include "port/collision_tree.hpp"

#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <utility>

#ifndef PORT_COLLISION_TREE_TESTING
#error This isolated ownership test requires the private allocation fault hooks
#endif
namespace port::collision_tree::testing {
void FailNativeAllocationAfter(std::size_t) noexcept;
std::size_t LiveNativeAllocations() noexcept;
std::size_t NativeAllocationAttempts() noexcept;
}
namespace {
using Bytes = std::vector<std::uint8_t>;
using namespace port::collision_tree;
int checks = 0, failures = 0;
void Check(bool condition, const char* label) {
    ++checks;
    if (!condition) { ++failures; std::cerr << "FAIL: " << label << '\n'; }
}
void U16(Bytes& bytes, std::size_t at, std::uint16_t value) {
    bytes.at(at) = static_cast<std::uint8_t>(value >> 8); bytes.at(at + 1) = static_cast<std::uint8_t>(value);
}
void U32(Bytes& bytes, std::size_t at, std::uint32_t value) {
    for (unsigned int i = 0; i < 4; ++i) bytes.at(at + i) = static_cast<std::uint8_t>(value >> (24u - 8u * i));
}
void F32(Bytes& bytes, std::size_t at, float value) {
    std::uint32_t bits = 0; std::memcpy(&bits, &value, sizeof(bits)); U32(bytes, at, bits);
}
constexpr std::size_t NodeBase = 48;
std::size_t NodeAt(std::size_t node) { return NodeBase + node * 32; }
Bytes Fixture(unsigned int levels = 1, bool unsignedReference = false) {
    // Entirely authored: root square [-4,4] on X/Z, maxDepth is a grid
    // parameter independent of deepest node; one branch optionally splits.
    const std::uint16_t nodeCount = levels == 0 ? 1 : levels == 1 ? 5 : 9;
    const std::uint16_t polyCount = unsignedReference ? 32770 : 3;
    const auto polyAt = NodeAt(nodeCount), positionAt = polyAt + static_cast<std::size_t>(polyCount) * 32;
    Bytes bytes(positionAt + 36, 0);
    U32(bytes, 0, static_cast<std::uint32_t>(bytes.size())); U32(bytes, 4, static_cast<std::uint32_t>(NodeBase));
    U32(bytes, 8, static_cast<std::uint32_t>(polyAt)); U32(bytes, 12, static_cast<std::uint32_t>(positionAt));
    F32(bytes, 20, 13); F32(bytes, 28, 8); U16(bytes, 32, 3); U16(bytes, 34, polyCount);
    U16(bytes, 36, 3); U16(bytes, 38, nodeCount);
    U16(bytes, 40, unsignedReference ? 32769 : 2); U16(bytes, 42, 0); U16(bytes, 44, 1);
    for (std::uint16_t i = 0; i < nodeCount; ++i) {
        const auto at = NodeAt(i);
        U16(bytes, at, i); U16(bytes, at + 2, i >= 5 ? 1 : 0);
        U16(bytes, at + 4, i == 0 && levels ? 1 : i == 1 && levels == 2 ? 5 : 0);
        bytes[at + 24] = static_cast<std::uint8_t>(i == 0 ? 0 : i >= 5 ? 2 : 1);
        // depth-one offsets: grid units = 8/2^3 = 1; children are width 4.
        const unsigned int quadrant = i >= 5 ? i - 5u : i ? i - 1u : 0;
        U16(bytes, at + 20, static_cast<std::uint16_t>((quadrant & 1u) ? (i >= 5 ? 2 : 4) : 0));
        U16(bytes, at + 22, static_cast<std::uint16_t>((quadrant & 2u) ? (i >= 5 ? 2 : 4) : 0));
        for (std::size_t j = 0; j < 7; ++j) bytes[at + 25 + j] = static_cast<std::uint8_t>(0xa0u + j);
    }
    const auto single = levels ? NodeAt(1) : NodeAt(0);
    U16(bytes, single + 14, 1); U32(bytes, single + 16, 0xbeef8002u);
    if (levels) {
        U16(bytes, NodeAt(2) + 14, 2); U32(bytes, NodeAt(2) + 16, 0x80028001u);
        U16(bytes, NodeAt(3) + 14, 3); U32(bytes, NodeAt(3) + 16, 40);
        U32(bytes, NodeAt(4) + 16, 0xdeadbeefu); // Ignored zero-count word.
    }
    for (std::size_t i = 0; i < polyCount; ++i) {
        const auto at = polyAt + i * 32;
        U16(bytes, at + 2, 1); U16(bytes, at + 4, 2);
        for (std::size_t j = 0; j < 3; ++j) U16(bytes, at + 6 + j * 2, 0xffff);
        F32(bytes, at + 16, 1);
    }
    F32(bytes, positionAt + 12, 1); F32(bytes, positionAt + 32, 1);
    return bytes;
}
ReadResult Load(const Bytes& bytes) { return ReadMemory(bytes.data(), bytes.size()); }
void RejectBeforeAllocation(const Bytes& bytes, const char* label) {
    const auto attempts = testing::NativeAllocationAttempts();
    auto result = Load(bytes);
    Check(!result.ok && !result.tree && !result.error.empty(), label);
    Check(testing::NativeAllocationAttempts() == attempts, "invalid input rejected before native allocator");
}
void LookupCases() {
    auto bytes = Fixture(); auto result = Load(bytes);
    Check(result.ok && result.tree, "construct original native OCTREE");
    Check(testing::LiveNativeAllocations() == 3, "header and two original flag buffers owned");
    Check(result.tree.HeaderMetadata().root_center[1] == 13 && result.tree.EffectiveRootLength() == 8,
          "header values preserved and effective root exposed");
    const std::array<std::array<float, 3>, 4> points{{{-1,7,-1}, {1,8,-1}, {-1,9,1}, {1,10,1}}};
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto found = result.tree.LocateNode(points[i]);
        Check(found.ok && found.node.number == i + 1 && found.node.parent == 0 && found.node.depth == 1,
              "unchanged source selects quadrant leaf");
        Check(found.center == std::array<float,3>{(i & 1u) ? 2.0f : -2.0f, points[i][1], (i & 2u) ? 2.0f : -2.0f},
              "original center X/Z and explicit host center Y");
        Check(found.node.reserved == std::array<std::uint8_t,7>{0xa0,0xa1,0xa2,0xa3,0xa4,0xa5,0xa6}, "stored node opaque metadata preserved");
    }
    Check(result.tree.LocateNode({-1,0,-1}).node.references == std::vector<std::uint16_t>{2}, "native inline single ID masks low 15 bits");
    Check(result.tree.LocateNode({1,0,-1}).node.references == std::vector<std::uint16_t>{1,2}, "native inline pair masks in low/high order");
    Check(result.tree.LocateNode({-1,0,1}).node.references == std::vector<std::uint16_t>{2,0,1}, "native external list pointers own IDs");
    Check(result.tree.LocateNode({1,0,1}).node.references.empty(), "zero-count encoded pointer never dereferenced");
    const float below = std::nextafter(0.0f, -1.0f), above = std::nextafter(0.0f, 1.0f);
    Check(result.tree.LocateNode({0,0,below}).node.number == 2, "X split equality takes positive half");
    Check(result.tree.LocateNode({below,0,0}).node.number == 3, "Z split equality takes positive half");
    Check(result.tree.LocateNode({0,0,0}).node.number == 4, "both exact split ties select child three");
    Check(result.tree.LocateNode({below,0,above}).node.number == 3, "adjacent representable split sides");
    for (const float magnitude : {4.0f, 5.0f, (std::numeric_limits<float>::max)()}) {
        Check(result.tree.LocateNode({-magnitude,0,-magnitude}).node.number == 1, "negative root boundary/outside follows source policy");
        Check(result.tree.LocateNode({magnitude,0,magnitude}).node.number == 4, "positive root boundary/outside follows source policy");
    }
    for (std::size_t axis = 0; axis < 3; ++axis) {
        std::array<float,3> point{}; point[axis] = std::numeric_limits<float>::quiet_NaN();
        Check(!result.tree.LocateNode(point).ok, "NaN point rejected");
        point[axis] = std::numeric_limits<float>::infinity(); Check(!result.tree.LocateNode(point).ok, "infinite point rejected");
    }
    std::fill(bytes.begin(), bytes.end(), std::uint8_t{0}); bytes.clear(); bytes.shrink_to_fit();
    Check(result.tree.LocateNode({-1,0,1}).node.references == std::vector<std::uint16_t>{2,0,1}, "owned native data survives source byte mutation/destruction");
    auto snapshot = result.tree.LocateNode({-1,0,1}); snapshot.node.references[0] = 99;
    Check(result.tree.LocateNode({-1,0,1}).node.references[0] == 2, "returned snapshot cannot mutate live tree");
    Tree moved(std::move(result.tree));
    Check(moved && !result.tree && !result.tree.LocateNode({0,0,0}).ok, "move constructor transfers lifetime");
    auto other = Load(Fixture(0)); Check(testing::LiveNativeAllocations() == 6, "two independent native tree lifetimes");
    other.tree = std::move(moved);
    Check(!moved && other.tree.LocateNode({0,0,0}).node.number == 4 && testing::LiveNativeAllocations() == 3,
          "move assignment destroys replaced tree exactly once");
}
void MoreTreesAndFailures(const std::filesystem::path& fixturePath) {
    Bytes empty(72, 0); U32(empty, 0, 72); U32(empty, 4, 40); U32(empty, 8, 72); U32(empty, 12, 72);
    F32(empty, 28, 1); U16(empty, 38, 1);
    auto emptyTree = Load(empty);
    Check(emptyTree.ok && emptyTree.tree.LocateNode({100,3,-100}).node.references.empty(), "one native root with no polygon or vertex arrays");
    Check(emptyTree.tree.LocateNode({100,3,-100}).center == std::array<float,3>{0,3,0}, "zero-geometry source root center");
    auto bytes = Fixture(0); U16(bytes, 32, 0);
    auto leaf = Load(bytes); Check(leaf.ok && leaf.tree.LocateNode({999,17,-999}).node.number == 0, "one node at header depth zero");
    Check(leaf.tree.LocateNode({999,17,-999}).center == std::array<float,3>{0,17,0}, "root center X/Z from source with host Y");
    bytes = Fixture(2); auto deep = Load(bytes);
    const std::array<std::array<float,3>,4> points{{{-3,0,-3}, {-1,0,-3}, {-3,0,-1}, {-1,0,-1}}};
    for (std::size_t i = 0; i < points.size(); ++i)
        Check(deep.ok && deep.tree.LocateNode(points[i]).node.number == i + 5, "two-level source lookup quadrants");
    Check(deep.tree.LocateNode({-2,0,-2}).node.number == 8, "deeper center ties preserve source ordering");
    bytes = Fixture(1, true); auto unsignedTree = Load(bytes);
    Check(unsignedTree.ok && unsignedTree.tree.LocateNode({-1,0,1}).node.references == std::vector<std::uint16_t>{32769,0,1}, "external unsigned ID is never compact-masked");
    bytes = Fixture(0); F32(bytes, 28, 8.0009765625f); auto masked = Load(bytes);
    Check(masked.ok && masked.tree.HeaderMetadata().root_length == 8.0009765625f && masked.tree.EffectiveRootLength() == 8,
          "original root mask changes only native copy");
    bytes = Fixture(0); U16(bytes, 32, 15); auto maxDepth = Load(bytes);
    Check(maxDepth.ok && maxDepth.tree.LocateNode({0,0,0}).ok, "maximum supported constructor depth");
    { std::ofstream stream(fixturePath, std::ios::binary); stream.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())); }
    auto file = ReadFile(fixturePath); Check(file.ok && file.tree.LocateNode({0,3,0}).center[1] == 3, "checked file factory executes original lookup");
    Check(!ReadFile(fixturePath.string() + ".absent").ok, "absent path rejected");
}
void InvalidAndAllocationFailures() {
    auto bytes = Fixture(); U16(bytes, NodeAt(0) + 4, 3); RejectBeforeAllocation(bytes, "child range rejected");
    bytes = Fixture(); U16(bytes, NodeAt(1) + 4, 1); RejectBeforeAllocation(bytes, "cycle/shared child graph rejected");
    bytes = Fixture(); bytes[NodeAt(1) + 24] = 16; RejectBeforeAllocation(bytes, "unsafe node depth rejected");
    bytes = Fixture(); U16(bytes, 32, 16); RejectBeforeAllocation(bytes, "unsafe header depth rejected");
    bytes = Fixture(); U16(bytes, NodeAt(3) + 16 + 2, 0xffff); RejectBeforeAllocation(bytes, "external reference extent rejected");
    bytes = Fixture(); U32(bytes, NodeAt(2) + 16, 0x80038001u); RejectBeforeAllocation(bytes, "inline out-of-range reference rejected");
    bytes = Fixture(); U16(bytes, 40, 3); RejectBeforeAllocation(bytes, "external out-of-range reference rejected");
    bytes = Fixture(); U32(bytes, 28, 1); RejectBeforeAllocation(bytes, "positive subnormal masked to zero rejected");
    bytes = Fixture(); F32(bytes, 28, (std::numeric_limits<float>::max)()); F32(bytes, 16, -(std::numeric_limits<float>::max)());
    RejectBeforeAllocation(bytes, "finite root subtraction overflow rejected");
    bytes = Fixture(); F32(bytes, 28, (std::numeric_limits<float>::max)()); U16(bytes, NodeAt(1) + 20, 65535);
    RejectBeforeAllocation(bytes, "finite grid multiplication overflow rejected");
    bytes = Fixture(); F32(bytes, 16, std::numeric_limits<float>::quiet_NaN()); RejectBeforeAllocation(bytes, "nonfinite serialized root rejected");
    bytes = Fixture();
    port::collision::Limits limits; limits.max_references = 1;
    const auto attempts = testing::NativeAllocationAttempts();
    Check(!port::collision_tree::ReadMemory(bytes.data(), bytes.size(), limits).ok && testing::NativeAllocationAttempts() == attempts, "reference budget rejected before native allocation");
    for (std::size_t fail = 0; fail < 3; ++fail) {
        const auto baseline = testing::LiveNativeAllocations(); testing::FailNativeAllocationAfter(fail);
        auto result = Load(bytes);
        testing::FailNativeAllocationAfter((std::numeric_limits<std::size_t>::max)());
        Check(!result.ok && !result.tree && !result.error.empty(), "header/first-calloc/second-calloc allocation failure reported");
        Check(testing::LiveNativeAllocations() == baseline, "partial original constructor failure cleaned exactly once");
    }
    Check(Load(bytes).ok, "successful construction after injected failures");
}
} // namespace
int main(int argc, char** argv) {
    if (argc != 2) { std::cerr << "Pass an authored fixture output path\n"; return 2; }
    LookupCases(); Check(testing::LiveNativeAllocations() == 0, "all move-test native allocations released");
    MoreTreesAndFailures(argv[1]); Check(testing::LiveNativeAllocations() == 0, "all fixture native allocations released");
    InvalidAndAllocationFailures(); Check(testing::LiveNativeAllocations() == 0, "all failure-test native allocations released");
    std::cout << checks << " authored native octree checks, " << failures << " failures\n";
    return failures ? 1 : 0;
}
