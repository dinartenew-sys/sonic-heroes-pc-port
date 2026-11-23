#include "port/character_animation.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace {
using Bytes = std::vector<std::uint8_t>;
using Quat = std::array<float, 4>;
using Vec = std::array<float, 3>;
constexpr std::size_t header = 32, stride = 36;
int checks = 0;

void Check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
    ++checks;
}

void Write(Bytes& bytes, std::size_t at, std::uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) bytes[at + i] = static_cast<std::uint8_t>(value >> (8*i));
}

void Float(Bytes& bytes, std::size_t at, float value) {
    std::uint32_t bits;
    std::memcpy(&bits, &value, sizeof(bits));
    Write(bytes, at, bits);
}

void Key(Bytes& bytes, std::size_t index, float time, Quat q, Vec t, std::uint32_t previous) {
    const std::size_t begin = header + index * stride;
    Float(bytes, begin, time);
    for (std::size_t i = 0; i < q.size(); ++i) Float(bytes, begin + 4 + i*4, q[i]);
    for (std::size_t i = 0; i < t.size(); ++i) Float(bytes, begin + 20 + i*4, t[i]);
    Write(bytes, begin + 32, previous);
}

Bytes Fixture() {
    Bytes bytes(header + 5*stride);
    Write(bytes, 0, 0x1b);
    Write(bytes, 4, static_cast<std::uint32_t>(bytes.size() - 12));
    Write(bytes, 8, 0x1400ffffu);
    Write(bytes, 12, 0x100);
    Write(bytes, 16, 1);
    Write(bytes, 20, 5);
    Float(bytes, 28, 2);
    constexpr Quat identity{0, 0, 0, 1};
    // Equivalent signs at keys 2 and 4. Right rotates 120 degrees about Z.
    const float s = std::sqrt(0.75f);
    Key(bytes, 0, 0, identity, {0, 0, 0}, 0xfffe0000u);
    Key(bytes, 1, 0, identity, {0, 1, 0}, 0xfffe0000u);
    Key(bytes, 2, 1, {0, 0, -s, -0.5f}, {10, 4, -8}, 0);
    Key(bytes, 3, 2, {1, 0, 0, 0}, {0, 5, 0}, 36);
    Key(bytes, 4, 2, {0, 0, s, 0.5f}, {20, 4, 0}, 72);
    return bytes;
}

bool Near(float a, float b) { return std::abs(a-b) < 0.00002f; }

void Poses() {
    auto bytes = Fixture();
    const auto clip = port::character::DecodeAnimation(bytes.data(), bytes.size());
    Check(clip.duration == 2 && clip.tracks.size() == 2 &&
          clip.tracks[0].size() == 3 && clip.tracks[1].size() == 2,
          "non-contiguous records must be grouped by predecessor in palette order");
    const auto quarter = SamplePose(clip, 0.25f);
    Check(Near(quarter[0][0], std::sqrt(0.75f)) && Near(quarter[0][1], 0.5f) &&
          Near(quarter[0][3], -0.5f) && Near(quarter[0][8], 1),
          "slerp must take the shortest arc and produce RenderWare row-vector rotation");
    Check(Near(quarter[0][9], 2.5f) && Near(quarter[0][10], 1) && Near(quarter[0][11], -2) &&
          Near(quarter[1][10], 1.5f), "linear translation must use each track's key times");
    const auto midpoint = SamplePose(clip, 1.5f);
    Check(Near(midpoint[0][0], -0.5f) && Near(midpoint[0][1], std::sqrt(0.75f)) &&
          Near(midpoint[0][9], 15), "antipodal keys must preserve their common rotation");
    const auto last = SamplePose(clip, 2);
    Check(last == SamplePose(clip, 3) && Near(last[1][4], -1) && Near(last[1][8], -1),
          "sampling past the end must clamp to the exact final key");
    Check(SamplePose(clip, -1) == SamplePose(clip, 0), "sampling before zero must clamp");
    Write(bytes, header + 3 * stride + 32, 0xfffe0000u);
    const auto paired = port::character::DecodeAnimation(bytes.data(), bytes.size());
    Check(SamplePose(paired, 0.25f) == quarter,
          "second block can use the seed placeholder and pair by position");
    Write(bytes, header + 3 * stride + 32, 36);
    Write(bytes, header + 32, 4 * 36);
    Write(bytes, header + stride + 32, 3 * 36);
    const auto cyclic = port::character::DecodeAnimation(bytes.data(), bytes.size());
    Check(SamplePose(cyclic, 0.25f) == quarter, "cyclic seed predecessors must resolve to their own tail");
    bool threw = false;
    try { (void)SamplePose(clip, std::numeric_limits<float>::quiet_NaN()); }
    catch (const std::runtime_error&) { threw = true; }
    Check(threw, "sampling a non-finite time must fail");
}

void Reject(const Bytes& bytes, const char* message) {
    bool threw = false;
    try { (void)port::character::DecodeAnimation(bytes.data(), bytes.size()); }
    catch (const std::runtime_error&) { threw = true; }
    Check(threw, message);
}

void InvalidData() {
    const auto original = Fixture();
    for (std::size_t length = 0; length < original.size(); ++length) {
        Reject(Bytes(original.begin(), original.begin() + length), "truncation must fail");
    }
    const auto corrupt = [&](std::size_t at, std::uint32_t value, const char* message) {
        auto bytes = original;
        Write(bytes, at, value);
        Reject(bytes, message);
    };
    corrupt(0, 0x10, "DFF wrapper must fail");
    corrupt(12, 0x200, "unrecognized header must fail");
    corrupt(16, 0x15, "other interpolation types must fail");
    corrupt(24, 2, "unsupported flags must fail");
    corrupt(20, 0xffffffffu, "unbounded key count must fail");
    corrupt(28, 0, "zero duration must fail");
    corrupt(header + 2*stride + 32, 1, "misaligned previous key offset must fail");
    corrupt(header + 2*stride + 32, 36, "second key block must link its own seed");
    corrupt(header + 4*stride + 32, 0, "forked predecessor must fail");
    corrupt(header + 4*stride + 32, 144, "self-link outside a seed must fail");
    corrupt(header + 4*stride + 32, 0xfffe0000u, "placeholder after second block must fail");
    corrupt(header + stride + 32, 144, "mismatched seed link must fail");
    corrupt(header + 16, 0, "degenerate quaternion must fail");
    corrupt(header + 20, 0x7f800000u, "non-finite translation must fail");
    corrupt(header + 4*stride, 0x3f800000, "repeated key time must fail");
    corrupt(header + 3*stride, 0x3f800000, "track ending early must fail");
}
}

int main() {
    try {
        Poses();
        InvalidData();
        std::printf("Type-1 ANM decode and pose: %d checks passed\n", checks);
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Animation check failed: %s\n", e.what());
        return 1;
    }
}
