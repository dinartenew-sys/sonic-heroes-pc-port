#pragma once

#include "port/collision.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>

namespace port::collision_tree {
struct LookupResult {
    bool ok = false;
    collision::Node node;
    // Original GetCenterPosition writes X/Z only. The host copies input Y.
    std::array<float, 3> center{};
    std::string error;
};
struct ReadResult;

// Windows native ownership and original X/Z point-to-leaf lookup only.
// No line/sphere traversal, response, registration, or retail parity claim.
class Tree final {
public:
    Tree() noexcept;
    ~Tree();
    Tree(Tree&&) noexcept;
    Tree& operator=(Tree&&) noexcept;
    Tree(const Tree&) = delete;
    Tree& operator=(const Tree&) = delete;
    explicit operator bool() const noexcept;
    collision::Header HeaderMetadata() const noexcept;
    float EffectiveRootLength() const noexcept;
    // Finite points outside the root retain the original quadrant policy.
    // Returned metadata and reference IDs are values; no native pointer escapes.
    LookupResult LocateNode(const std::array<float, 3>& point) const;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    explicit Tree(std::unique_ptr<Impl>) noexcept;
    static ReadResult Build(collision::ReadResult&&);
    friend ReadResult ReadMemory(const std::uint8_t*, std::size_t, collision::Limits);
    friend ReadResult ReadFile(const std::filesystem::path&, collision::Limits);
};
struct ReadResult { bool ok = false; Tree tree; std::string error; };

// Always parse and validate serialized bytes; caller-created Resources cannot
// bypass graph, depth, extent, index, reference, or allocation-budget checks.
ReadResult ReadMemory(const std::uint8_t* bytes, std::size_t size, collision::Limits limits = {});
ReadResult ReadFile(const std::filesystem::path& path, collision::Limits limits = {});
} // namespace port::collision_tree
