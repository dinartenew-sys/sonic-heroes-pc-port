#pragma once

#include "port/texture.hpp"
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <vector>

namespace port::preview {
// Per-preview immutable upload payloads. Identity is dimensions and exact RGBA;
// material names and samplers remain separate. No global or file-system cache.
class ImagePool {
public:
    explicit ImagePool(std::size_t max_unique_bytes = 128u * 1024u * 1024u,
                       std::size_t max_images = 4096);
    std::shared_ptr<const texture::Image> Intern(texture::Image image);
    std::size_t UniqueBytes() const noexcept { return bytes_; }
    std::size_t UniqueCount() const noexcept { return count_; }
private:
    std::size_t max_bytes_, max_images_, bytes_ = 0, count_ = 0;
    std::unordered_map<std::uint32_t, std::vector<std::shared_ptr<const texture::Image>>> buckets_;
};
} // namespace port::preview
