#include "port/character_skin.hpp"

#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;
using port::character::ParseSkin;

int checks = 0;
int failures = 0;

void Check(bool pass, const char* detail)
{
    ++checks;
    if (!pass) {
        ++failures;
        std::cerr << "FAIL: " << detail << '\n';
    }
}

void PutWord(Bytes& bytes, std::size_t offset, std::uint32_t word)
{
    for (unsigned int byte = 0; byte < 4; ++byte)
        bytes.at(offset + byte) = static_cast<std::uint8_t>(word >> (8 * byte));
}

void PutFloat(Bytes& bytes, std::size_t offset, float value)
{
    std::uint32_t word;
    std::memcpy(&word, &value, sizeof(word));
    PutWord(bytes, offset, word);
}

constexpr std::size_t weightOffset = 14; // Header, two used bones and two sets of four indices.
constexpr std::size_t matrixOffset = weightOffset + 32;

Bytes Fixture()
{
    Bytes skin{3,2,2,0, 2,1, 2,1,0,0, 1,0,0,0};
    skin.resize(matrixOffset + 3 * 64 + 12);
    PutFloat(skin, weightOffset, 0.75f);
    PutFloat(skin, weightOffset + 4, 0.25f);
    PutFloat(skin, weightOffset + 16, 1.0f);
    for (std::size_t bone = 0; bone < 3; ++bone)
        for (std::size_t row = 0; row < 4; ++row) {
            const auto offset = matrixOffset + bone * 64 + row * 16;
            for (std::size_t col = 0; col < 3; ++col)
                PutFloat(skin, offset + col * 4, static_cast<float>(100 * bone + 10 * row + col));
            PutWord(skin, offset + 12, 0x7fc00000); // Ignored matrix flag/padding word.
        }
    return skin;
}

bool Rejected(const Bytes& data, std::size_t count = 2)
{
    try {
        (void)ParseSkin(data.data(), data.size(), count);
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}
} // namespace

int main()
{
    const auto fixture = Fixture();
    const auto skin = ParseSkin(fixture.data(), fixture.size(), 2);
    Check(skin.influences.size() == 2 && skin.inverse_bind.size() == 3, "geometry and bone counts");
    Check(skin.influences[0].bones == std::array<std::uint8_t,4>{{2,1,0,0}} &&
          skin.influences[1].bones[0] == 1, "indices select global bones, independent of palette order");
    Check(skin.influences[0].weights == std::array<float,4>{{0.75f,0.25f,0,0}} &&
          skin.influences[1].weights[0] == 1, "planar little-endian float weights");
    Check(skin.inverse_bind[2][9] == 230 && skin.inverse_bind[1][11] == 132 &&
          skin.inverse_bind[0][4] == 11, "affine rows skip all four padding words");

    auto badByte = [&](std::size_t offset, std::uint8_t value, const char* detail) {
        auto bad = fixture;
        bad.at(offset) = value;
        Check(Rejected(bad), detail);
    };
    badByte(0, 1, "used count exceeds bone count");
    badByte(1, 0, "legacy skin header");
    badByte(2, 0, "zero influence limit");
    badByte(2, 5, "excessive influence limit");
    badByte(3, 1, "unknown header flag");
    badByte(4, 1, "repeated used bone");
    badByte(5, 3, "out-of-range used bone");
    badByte(6, 3, "out-of-range weighted bone");
    badByte(8, 3, "out-of-range zero-weight bone");
    badByte(7, 0, "weighted bone missing from palette");
    badByte(2, 1, "positive weight beyond declared lane count");
    badByte(fixture.size() - 12, 1, "unsupported split metadata");
    for (const float value : {-0.1f, 1.1f, std::numeric_limits<float>::infinity(),
                              std::numeric_limits<float>::quiet_NaN(), 0.5f}) {
        auto bad = fixture;
        PutFloat(bad, weightOffset, value);
        Check(Rejected(bad), "invalid weights or non-unit sum");
    }
    auto badMatrix = fixture;
    PutWord(badMatrix, matrixOffset + 16, 0x7fc00000);
    Check(Rejected(badMatrix), "non-finite matrix coefficient");
    auto trailing = fixture;
    trailing.push_back(0);
    Check(Rejected(trailing), "trailing data");
    Check(Rejected(fixture, 0) && Rejected(fixture, 3) &&
          Rejected(fixture, (std::numeric_limits<std::size_t>::max)()), "invalid geometry sizes");
    bool allTruncationsRejected = true;
    for (std::size_t length = 0; length < fixture.size(); ++length) {
        auto truncated = fixture;
        truncated.resize(length);
        if (!Rejected(truncated)) allTruncationsRejected = false;
    }
    Check(allTruncationsRejected, "every strict prefix is rejected");
    std::cout << checks << " character skin checks, " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}
