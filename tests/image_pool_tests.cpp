#include "port/image_pool.hpp"
#include <iostream>
#include <stdexcept>
#include <type_traits>

namespace {
int checks = 0, failures = 0;
void Check(bool value, const char* message) { ++checks; if (!value) { ++failures; std::cerr << message << '\n'; } }
template<class Error, class Work> bool Throws(Work work) {
    try { work(); } catch (const Error&) { return true; } catch (...) {} return false;
}
port::texture::Image Image() {
    port::texture::Image image; image.name = "authored"; image.width = 2; image.height = 1;
    image.rgba = {1,2,3,4,5,6,7,8}; return image;
}
}
int main() {
    using port::preview::ImagePool;
    using port::texture::Image;
    ImagePool pool;
    auto source = ::Image(); auto first = pool.Intern(source);
    static_assert(std::is_const_v<std::remove_reference_t<decltype(*first)>>, "Pool payload is immutable");
    Check(pool.UniqueBytes() == 8 && pool.UniqueCount() == 1, "One unique image counted");
    source.rgba[0] = 99;
    Check(first->rgba[0] == 1, "Caller mutation cannot alter stored payload");
    auto renamed = ::Image(); renamed.name = "different metadata"; renamed.gx_format = 14;
    Check(pool.Intern(renamed) == first, "Identical upload payload shares despite metadata");
    Check(first->name == "authored", "First payload metadata is retained");
    Check(pool.Intern(source) != first && pool.UniqueBytes() == 16, "Different pixel data cannot alias");
    auto shape = ::Image(); shape.width = 1; shape.height = 2;
    Check(pool.Intern(shape) != first && pool.UniqueCount() == 3, "Dimensions distinguish equal byte payloads");
    ImagePool tight(8, 1); auto tightFirst = tight.Intern(::Image());
    Check(tight.Intern(::Image()) == tightFirst, "Duplicate works at full budgets");
    Check(Throws<std::length_error>([&] { tight.Intern(source); }), "Unique image-count budget enforced");
    Check(tight.UniqueBytes() == 8 && tight.UniqueCount() == 1 && tight.Intern(::Image()) == tightFirst, "Failed insertion preserves existing pool");
    ImagePool bytes(7, 4);
    Check(Throws<std::length_error>([&] { bytes.Intern(::Image()); }) && bytes.UniqueCount() == 0, "Unique byte budget enforced without partial insertion");
    for (const auto dimensions : {std::pair<unsigned int,unsigned int>{0,1}, {1,0}, {1025,1}, {1,1025}}) {
        auto invalid = ::Image(); invalid.width = dimensions.first; invalid.height = dimensions.second;
        Check(Throws<std::invalid_argument>([&] { pool.Intern(invalid); }), "Invalid dimensions rejected");
    }
    auto invalid = ::Image(); invalid.rgba.pop_back();
    Check(Throws<std::invalid_argument>([&] { pool.Intern(invalid); }), "Truncated payload rejected");
    invalid = ::Image(); invalid.rgba.push_back(0);
    Check(Throws<std::invalid_argument>([&] { pool.Intern(invalid); }), "Extra payload bytes rejected");
    Check(Throws<std::invalid_argument>([] { ImagePool invalidPool(0); }), "Zero byte budget rejected");
    Check(Throws<std::invalid_argument>([] { ImagePool invalidPool(8, 0); }), "Zero image budget rejected");
    Check(Throws<std::invalid_argument>([] { ImagePool invalidPool(8, 4097); }), "Oversized image budget rejected");
    // Authored two-pixel payloads collide under this pool's dimension-prefixed
    // FNV-1a key (0xbb5b9868). Full equality must still separate the images.
    auto collisionA = ::Image(), collisionB = ::Image();
    collisionA.rgba = {0x1b,0x21,0x01,0x00,0xab,0xa6,0x3a,0x50};
    collisionB.rgba = {0x71,0x93,0x02,0x00,0x21,0x5a,0xbf,0xa4};
    ImagePool collisions; auto a = collisions.Intern(collisionA), b = collisions.Intern(collisionB);
    Check(a != b && a->rgba == collisionA.rgba && b->rgba == collisionB.rgba, "Hash collisions cannot alias different RGBA");
    Check(collisions.Intern(collisionA) == a && collisions.Intern(collisionB) == b, "Both collision bucket members remain reusable");
    Check(collisions.UniqueCount() == 2 && collisions.UniqueBytes() == 16, "Collision bucket accounting is exact");
    std::cout << "Preview RGBA image pool: " << checks << " checks, " << failures << " failures\n";
    return failures ? 1 : 0;
}
