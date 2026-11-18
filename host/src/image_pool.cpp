#include "port/image_pool.hpp"
#include <stdexcept>
#include <utility>

namespace port::preview {
ImagePool::ImagePool(std::size_t max_unique_bytes, std::size_t max_images)
    : max_bytes_(max_unique_bytes), max_images_(max_images)
{
    if (max_bytes_ == 0 || max_images_ == 0 || max_images_ > 4096) {
        throw std::invalid_argument("Invalid preview image-pool budget.");
    }
}
std::shared_ptr<const texture::Image> ImagePool::Intern(texture::Image image)
{
    if (image.width == 0 || image.height == 0 || image.width > 1024 || image.height > 1024 ||
        static_cast<std::uint64_t>(image.width) * image.height * 4 != image.rgba.size()) {
        throw std::invalid_argument("Invalid preview RGBA image dimensions or payload.");
    }
    std::uint32_t hash = 2166136261u;
    const auto byte = [&](std::uint8_t value) { hash = (hash ^ value) * 16777619u; };
    for (auto dimension : {image.width, image.height}) {
        for (unsigned int shift = 0; shift < 32; shift += 8) { byte(static_cast<std::uint8_t>(dimension >> shift)); }
    }
    for (auto value : image.rgba) { byte(value); }
    auto found = buckets_.find(hash);
    if (found != buckets_.end()) {
        for (const auto& existing : found->second) {
            if (existing->width == image.width && existing->height == image.height && existing->rgba == image.rgba) { return existing; }
        }
    }
    if (count_ == max_images_ || image.rgba.size() > max_bytes_ - bytes_) {
        throw std::length_error("Unique preview textures exceed the image-pool budget.");
    }
    const auto size = image.rgba.size();
    auto result = std::make_shared<const texture::Image>(std::move(image));
    if (found == buckets_.end()) { buckets_.emplace(hash, std::vector<std::shared_ptr<const texture::Image>>{result}); }
    else { found->second.push_back(result); }
    bytes_ += size; ++count_;
    return result;
}
} // namespace port::preview
