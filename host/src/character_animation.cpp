#include "port/character_animation.hpp"
#include "port/resource_stream.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <stdexcept>

namespace port::character {
namespace {
constexpr std::size_t keyBytes = 36;
constexpr std::size_t headerBytes = 32; // chunk header plus type-1 animation header
constexpr std::size_t maxKeys = 1u << 20;
constexpr std::size_t maxTracks = 4096;
constexpr std::size_t maxBytes = headerBytes + keyBytes * maxKeys;

std::uint32_t Word(const std::uint8_t* p) {
    return std::uint32_t(p[0]) | (std::uint32_t(p[1]) << 8) |
           (std::uint32_t(p[2]) << 16) | (std::uint32_t(p[3]) << 24);
}

float Number(const std::uint8_t* p) {
    const auto bits = Word(p);
    float value;
    std::memcpy(&value, &bits, sizeof(value));
    if (!std::isfinite(value)) throw std::runtime_error("ANM contains a non-finite number.");
    return value;
}

using Quat = std::array<float, 4>;

double Dot(const Quat& a, const Quat& b) {
    double sum = 0;
    for (std::size_t i = 0; i < 4; ++i) sum += static_cast<double>(a[i]) * b[i];
    return sum;
}

Quat Unit(Quat q) {
    const double norm = std::sqrt(Dot(q, q));
    for (auto& component : q) component = static_cast<float>(component / norm);
    return q;
}

AnimationKey ReadKey(const std::uint8_t* p) {
    AnimationKey key{};
    key.time = Number(p);
    for (std::size_t i = 0; i < 4; ++i) key.rotation[i] = Number(p + 4 + i * 4);
    for (std::size_t i = 0; i < 3; ++i) key.translation[i] = Number(p + 20 + i * 4);
    // Quantized source quaternions can differ slightly from unit length.
    if (std::abs(Dot(key.rotation, key.rotation) - 1.0) > 0.01)
        throw std::runtime_error("ANM quaternion is outside the supported unit-length tolerance.");
    key.rotation = Unit(key.rotation);
    return key;
}

Quat Blend(const Quat& a, Quat b, double t) {
    double cosine = Dot(a, b);
    if (cosine < 0) {
        for (auto& component : b) component = -component;
        cosine = -cosine;
    }
    double w0 = 1.0 - t, w1 = t;
    if (cosine < 0.999999) {
        const double angle = std::acos(cosine);
        const double denominator = std::sin(angle);
        w0 = std::sin(w0 * angle) / denominator;
        w1 = std::sin(w1 * angle) / denominator;
    }
    Quat result{};
    for (std::size_t i = 0; i < 4; ++i)
        result[i] = static_cast<float>(w0 * a[i] + w1 * b[i]);
    return Unit(result);
}

std::array<float, 12> Matrix(const Quat& q, const std::array<float, 3>& t) {
    const float x = q[0], y = q[1], z = q[2], w = q[3];
    return {{1 - 2*(y*y + z*z), 2*(x*y + w*z), 2*(x*z - w*y),
             2*(x*y - w*z), 1 - 2*(x*x + z*z), 2*(y*z + w*x),
             2*(x*z + w*y), 2*(y*z - w*x), 1 - 2*(x*x + y*y),
             t[0], t[1], t[2]}};
}
} // namespace

Animation DecodeAnimation(const std::uint8_t* bytes, std::size_t size) {
    const auto chunks = resource::InspectMemory(bytes, size, {maxBytes, 1});
    if (!chunks.ok) throw std::runtime_error(chunks.error);
    if (chunks.chunks.size() != 1 || chunks.chunks[0].type != 0x1b ||
        chunks.chunks[0].version < 0x31000 || chunks.chunks[0].version > 0x35000 ||
        size < headerBytes)
        throw std::runtime_error("Expected one supported RenderWare animation chunk.");
    if (Word(bytes + 12) != 0x100 || Word(bytes + 16) != 1 || Word(bytes + 24) != 0)
        throw std::runtime_error("Unsupported ANM version, interpolation scheme or flags.");
    const std::size_t count = Word(bytes + 20);
    if (count < 2 || count > maxKeys || size - headerBytes != count * keyBytes)
        throw std::runtime_error("ANM key count and payload length disagree.");
    Animation clip;
    clip.duration = Number(bytes + 28);
    if (clip.duration <= 0) throw std::runtime_error("ANM requires a positive duration.");

    const auto* keys = bytes + headerBytes;
    std::size_t nodes = 0;
    while (nodes < count && Number(keys + nodes * keyBytes) == 0) ++nodes;
    if (nodes == 0 || nodes > maxTracks || nodes > count / 2)
        throw std::runtime_error("ANM has invalid first and second key blocks.");
    clip.tracks.resize(nodes);
    std::vector<std::size_t> owners(count), tails(nodes);
    const auto firstLink = Word(keys + 32);
    for (std::size_t i = 0; i < count; ++i) {
        const auto* record = keys + i * keyBytes;
        const AnimationKey key = ReadKey(record);
        std::size_t node = i;
        if (i >= nodes) {
            const auto offset = Word(record + 32);
            std::size_t previous = offset / keyBytes;
            // The interpolator pairs the second block by node position. Some
            // grinding clips repeat the unused seed placeholder in this block.
            if (i < 2 * nodes && firstLink >= 0x80000000u && offset == firstLink) {
                previous = i - nodes;
            } else if (offset % keyBytes != 0 || previous >= i) {
                throw std::runtime_error("ANM predecessor is misaligned or outside earlier keys.");
            }
            node = owners[previous];
            if ((i < 2 * nodes && node != i - nodes) || tails[node] != previous)
                throw std::runtime_error("ANM keys fork a track or violate the second key order.");
            if (key.time <= clip.tracks[node].back().time || key.time > clip.duration)
                throw std::runtime_error("ANM track times must increase within the clip.");
        }
        owners[i] = node;
        tails[node] = i;
        clip.tracks[node].push_back(key);
    }
    for (std::size_t node = 0; node < nodes; ++node) {
        if (clip.tracks[node].back().time != clip.duration)
            throw std::runtime_error("ANM track ends before the declared duration.");
        // Heroes writes a shared negative placeholder for seed predecessors.
        // A cyclic stream may instead point each seed back to its own final key.
        const std::uint32_t link = Word(keys + node * keyBytes + 32);
        if (firstLink >= 0x80000000u ? link != firstLink : link != tails[node] * keyBytes)
            throw std::runtime_error("ANM seed predecessor disagrees with its track.");
    }
    return clip;
}

Animation LoadAnimation(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto length = file.tellg();
    if (length <= 0 || length > static_cast<std::streamoff>(maxBytes))
        throw std::runtime_error("ANM file is absent, empty or exceeds its byte limit.");
    std::vector<std::uint8_t> buffer(static_cast<std::size_t>(length));
    file.seekg(0);
    if (!file.read(reinterpret_cast<char*>(buffer.data()), static_cast<std::streamsize>(buffer.size())) ||
        file.peek() != std::char_traits<char>::eof())
        throw std::runtime_error("ANM file changed or could not be read completely.");
    return DecodeAnimation(buffer.data(), buffer.size());
}

std::vector<std::array<float, 12>> SamplePose(const Animation& clip, float seconds) {
    if (!std::isfinite(seconds) || !(clip.duration > 0) || clip.tracks.empty())
        throw std::runtime_error("ANM sampling requires a decoded clip and finite time.");
    const float time = std::clamp(seconds, 0.f, clip.duration);
    std::vector<std::array<float, 12>> result;
    result.reserve(clip.tracks.size());
    for (const auto& track : clip.tracks) {
        const auto next = std::lower_bound(track.begin(), track.end(), time,
            [](const AnimationKey& key, float target) { return key.time < target; });
        if (next == track.end()) throw std::runtime_error("ANM track has no covering key.");
        if (next == track.begin() || next->time == time) {
            result.push_back(Matrix(next->rotation, next->translation));
            continue;
        }
        const auto& before = *(next - 1);
        const double t = (static_cast<double>(time) - before.time) /
                         (static_cast<double>(next->time) - before.time);
        std::array<float, 3> translation{};
        for (std::size_t i = 0; i < 3; ++i)
            translation[i] = static_cast<float>((1.0 - t) * before.translation[i] + t * next->translation[i]);
        result.push_back(Matrix(Blend(before.rotation, next->rotation, t), translation));
    }
    return result;
}
} // namespace port::character
