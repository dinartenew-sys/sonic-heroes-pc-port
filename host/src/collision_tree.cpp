#include "port/collision_tree.hpp"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <stdexcept>
#include <utility>

#ifndef PORT_OCTREE_SOURCE
#error Define PORT_OCTREE_SOURCE as the pinned upstream src/game/octree.cpp path
#endif

// Compile the complete unchanged source. Scope its header guards, types.h
// macros, and allocator symbol; no Windows/CRT header enters this scope.
#pragma push_macro("GAME_OCTREE_H")
#pragma push_macro("TYPES_H")
#pragma push_macro("NULL")
#pragma push_macro("TRUE")
#pragma push_macro("FALSE")
#pragma push_macro("ASM")
#pragma push_macro("DECL_SECT")
#pragma push_macro("lbl_8042C9A4")
#undef GAME_OCTREE_H
#undef TYPES_H
#undef NULL
#undef TRUE
#undef FALSE
#undef ASM
#undef DECL_SECT
#undef lbl_8042C9A4
#define lbl_8042C9A4 port_collision_tree_host_allocator
namespace port::collision_tree::original {
#include PORT_OCTREE_SOURCE
} // namespace port::collision_tree::original
#pragma pop_macro("lbl_8042C9A4")
#pragma pop_macro("DECL_SECT")
#pragma pop_macro("ASM")
#pragma pop_macro("FALSE")
#pragma pop_macro("TRUE")
#pragma pop_macro("NULL")
#pragma pop_macro("TYPES_H")
#pragma pop_macro("GAME_OCTREE_H")

namespace port::collision_tree {
namespace {
static_assert(sizeof(void*) == 4 && sizeof(original::OCTREE) == 0x18c);
static_assert(sizeof(original::ONODE) == 0x20 && sizeof(original::OCTREE_FILE_HEADER) == 0x28);
static_assert(sizeof(original::POLYDATA) == 0x20 && sizeof(original::RwV3d) == 12);
static_assert(sizeof(original::ColliPolyLinearListNode) == 0x30);
static_assert(offsetof(original::ONODE, polyIndex) == 0x10 && offsetof(original::ONODE, depth) == 0x18);
static_assert(offsetof(original::OctreeAllocator, allocate) == 0x134 &&
              offsetof(original::OctreeAllocator, release) == 0x138 &&
              offsetof(original::OctreeAllocator, allocateZeroed) == 0x140);
static_assert(sizeof(original::u16) == 2 && sizeof(original::u32) == 4 &&
              std::numeric_limits<float>::is_iec559 && std::numeric_limits<float>::digits == 24);

// A failed original constructor never runs its destructor. Track its header
// and two real calloc buffers until construction commits, then let the original
// destructor release all three. Throwing callbacks avoid its partial-return path
// with indeterminate ownership fields. The ledger itself never allocates.
struct AllocationScope;
thread_local AllocationScope* activeScope = nullptr;
#ifdef PORT_COLLISION_TREE_TESTING
thread_local std::size_t failAfter = (std::numeric_limits<std::size_t>::max)();
thread_local std::size_t allocationAttempts = 0;
std::atomic<std::size_t> liveAllocations{0};
#endif
void Release(void* value) noexcept;
struct AllocationScope {
    AllocationScope* previous = activeScope;
    std::array<void*, 3> allocations{};
    std::size_t count = 0;
    AllocationScope() noexcept { activeScope = this; }
    ~AllocationScope() { while (count) Release(allocations[count - 1]); activeScope = previous; }
    void Forget(void* value) noexcept {
        for (std::size_t i = 0; i < count; ++i)
            if (allocations[i] == value) { allocations[i] = allocations[--count]; return; }
    }
    void Commit() noexcept { count = 0; }
};
void* AllocateBytes(std::size_t count, std::size_t size, bool zeroed) {
    if (count && size > (std::numeric_limits<std::size_t>::max)() / count) throw std::bad_alloc();
#ifdef PORT_COLLISION_TREE_TESTING
    ++allocationAttempts;
    if (failAfter != (std::numeric_limits<std::size_t>::max)() && failAfter-- == 0) throw std::bad_alloc();
#endif
    if (activeScope && activeScope->count == activeScope->allocations.size()) throw std::bad_alloc();
    void* value = zeroed ? std::calloc(count, size) : std::malloc(count * size);
    if (!value) throw std::bad_alloc();
    if (activeScope) activeScope->allocations[activeScope->count++] = value;
#ifdef PORT_COLLISION_TREE_TESTING
    ++liveAllocations;
#endif
    return value;
}
void* Allocate(original::u32 size) { return AllocateBytes(1, size, false); }
void* AllocateZeroed(original::u32 size, original::u32 count) { return AllocateBytes(count, size, true); }
void Release(void* value) noexcept {
    if (!value) return;
    if (activeScope) activeScope->Forget(value);
    std::free(value);
#ifdef PORT_COLLISION_TREE_TESTING
    --liveAllocations;
#endif
}
original::OctreeAllocator allocator = {{}, Allocate, Release, {}, AllocateZeroed};
original::RwV3d Native(const std::array<float, 3>& value) { return {value[0], value[1], value[2]}; }

float Preflight(const collision::Resource& data) {
    std::uint32_t bits = 0;
    std::memcpy(&bits, &data.header.root_length, sizeof(bits));
    bits &= ~0xfffu;
    float length = 0;
    std::memcpy(&length, &bits, sizeof(length));
    if (!(length > 0) || data.header.file_size > static_cast<std::uint32_t>((std::numeric_limits<int>::max)()))
        throw std::runtime_error("Native octree needs a positive masked root length and signed-size-compatible input.");
    const float half = 0.5f * length;
    const float minX = data.header.root_center[0] - half, minZ = data.header.root_center[2] - half;
    const float scale = length * (1.0f / static_cast<float>(1 << data.header.max_depth));
    if (!std::isfinite(minX) || !std::isfinite(minZ) || !std::isfinite(scale))
        throw std::runtime_error("Native octree root arithmetic would be non-finite.");
    std::array<float, 16> halves{};
    halves[0] = half;
    for (std::size_t i = 1; i <= data.header.max_depth; ++i) halves[i] = 0.5f * halves[i - 1];
    for (const auto& node : data.nodes) {
        const float gridX = static_cast<float>(node.grid_x) * scale, gridZ = static_cast<float>(node.grid_z) * scale;
        const float offsetX = gridX + halves[node.depth], offsetZ = gridZ + halves[node.depth];
        if (!std::isfinite(gridX) || !std::isfinite(gridZ) || !std::isfinite(offsetX) || !std::isfinite(offsetZ) ||
            !std::isfinite(minX + offsetX) || !std::isfinite(minZ + offsetZ))
            throw std::runtime_error("Native octree grid arithmetic would produce a non-finite center or split.");
    }
    return length;
}
} // namespace

namespace original {
extern "C" { OctreeAllocator* port_collision_tree_host_allocator = &allocator; }
} // namespace original

struct Tree::Impl {
    collision::Header header;
    float effectiveLength = 0;
    std::vector<collision::Node> metadata;
    std::vector<original::ONODE> nodes;
    std::vector<original::POLYDATA> polygons;
    std::vector<original::RwV3d> vertices;
    std::vector<original::u16> references;
    // Last member is destroyed first, while every native table remains alive.
    std::unique_ptr<original::OCTREE> native;
};
Tree::Tree() noexcept = default;
Tree::~Tree() = default;
Tree::Tree(Tree&&) noexcept = default;
Tree& Tree::operator=(Tree&&) noexcept = default;
Tree::Tree(std::unique_ptr<Impl> impl) noexcept : impl_(std::move(impl)) {}
Tree::operator bool() const noexcept { return impl_ != nullptr; }
collision::Header Tree::HeaderMetadata() const noexcept { return impl_ ? impl_->header : collision::Header{}; }
float Tree::EffectiveRootLength() const noexcept { return impl_ ? impl_->effectiveLength : 0.0f; }

ReadResult Tree::Build(collision::ReadResult&& parsed) {
    if (!parsed.ok) return {false, {}, std::move(parsed.error)};
    try {
        auto& data = parsed.resource;
        const float effectiveLength = Preflight(data); // Before any native allocation.
        auto impl = std::make_unique<Impl>();
        impl->header = data.header; impl->effectiveLength = effectiveLength;
        impl->nodes.resize(data.nodes.size()); impl->polygons.resize(data.polygons.size());
        impl->vertices.reserve(data.positions.size()); impl->references.reserve(data.reference_occurrences);
        for (const auto& position : data.positions) impl->vertices.push_back(Native(position));
        for (std::size_t i = 0; i < data.polygons.size(); ++i) {
            const auto& source = data.polygons[i]; auto& target = impl->polygons[i];
            std::copy(source.indices.begin(), source.indices.end(), target.vertexIndexNo);
            std::copy(source.neighbors.begin(), source.neighbors.end(), target.neighbor);
            target.norm = Native(source.normal); target.attribute = source.attribute; target.groupIndexNo = source.group;
            std::copy(source.reserved.begin(), source.reserved.end(), target.dummy);
        }
        for (std::size_t i = 0; i < data.nodes.size(); ++i) {
            const auto& source = data.nodes[i]; auto& target = impl->nodes[i];
            target.nodeNo = source.number; target.parentNo = source.parent; target.childNo = source.first_child;
            std::copy(source.neighbors.begin(), source.neighbors.end(), target.neighborNo);
            target.numPoly = source.reference_count; target.nx = source.grid_x; target.nz = source.grid_z; target.depth = source.depth;
            std::copy(source.reserved.begin(), source.reserved.end(), target.dummy);
            if (source.reference_count < 3) {
                // The original 32-bit pointer word is deliberately numeric for inline IDs.
                target.polyIndex = reinterpret_cast<original::u16*>(static_cast<std::uintptr_t>(source.raw_reference_word));
            } else {
                const auto start = impl->references.size();
                impl->references.insert(impl->references.end(), source.references.begin(), source.references.end());
                target.polyIndex = impl->references.data() + start;
            }
        }
        impl->metadata = std::move(data.nodes);
        AllocationScope scope;
        auto* header = ::new (Allocate(sizeof(original::OCTREE_FILE_HEADER))) original::OCTREE_FILE_HEADER{
                   data.header.file_size, impl->nodes.data(), impl->polygons.data(), impl->vertices.data(),
                   Native(data.header.root_center), data.header.root_length, data.header.max_depth,
                   data.header.polygon_count, data.header.position_count, data.header.node_count};
        impl->native = std::make_unique<original::OCTREE>(header);
        scope.Commit();
        return {true, Tree(std::move(impl)), {}};
    } catch (const std::exception& error) { return {false, {}, error.what()}; }
}
ReadResult ReadMemory(const std::uint8_t* bytes, std::size_t size, collision::Limits limits) {
    return Tree::Build(collision::ReadMemory(bytes, size, limits));
}
ReadResult ReadFile(const std::filesystem::path& path, collision::Limits limits) {
    return Tree::Build(collision::ReadFile(path, limits));
}
LookupResult Tree::LocateNode(const std::array<float, 3>& point) const {
    if (!impl_) return {false, {}, {}, "Native octree is empty or moved from."};
    for (const float value : point)
        if (!std::isfinite(value)) return {false, {}, {}, "Native octree point must have finite X/Y/Z components."};
    try {
        const auto input = Native(point);
        const auto* node = impl_->native->GetNodeFromPosition(&input);
        if (!node) return {false, {}, {}, "Original octree lookup returned no node."};
        LookupResult result;
        result.node = impl_->metadata[static_cast<std::size_t>(node - impl_->nodes.data())];
        result.node.references.clear();
        for (original::u16 i = 0; i < node->numPoly; ++i) {
            const auto word = reinterpret_cast<std::uintptr_t>(node->polyIndex);
            result.node.references.push_back(node->numPoly < 3 ? static_cast<original::u16>((word >> (16u * i)) & 0x7fffu) : node->polyIndex[i]);
        }
        original::RwV3d center{0, input.y, 0};
        impl_->native->GetCenterPosition(node, &center);
        result.center = {center.x, center.y, center.z}; result.ok = true;
        return result;
    } catch (const std::exception& error) { return {false, {}, {}, error.what()}; }
}

#ifdef PORT_COLLISION_TREE_TESTING
namespace testing {
void FailNativeAllocationAfter(std::size_t successful) noexcept { failAfter = successful; }
std::size_t LiveNativeAllocations() noexcept { return liveAllocations.load(); }
std::size_t NativeAllocationAttempts() noexcept { return allocationAttempts; }
} // namespace testing
#endif
} // namespace port::collision_tree
