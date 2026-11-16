#include "port/texture.hpp"

#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
int checks = 0, failures = 0;
void Check(bool condition, const char* message)
{
    ++checks;
    if (!condition) { ++failures; std::cerr << "FAIL: " << message << '\n'; }
}
bool Pixel(const port::texture::DecodeResult& result, std::size_t index,
           std::array<std::uint8_t, 4> expected)
{
    if (!result.ok || index * 4 + 4 > result.image.rgba.size()) return false;
    for (std::size_t channel = 0; channel < 4; ++channel)
        if (result.image.rgba[index * 4 + channel] != expected[channel]) return false;
    return true;
}
void LE32(std::vector<std::uint8_t>& bytes, std::uint32_t value)
{
    for (unsigned int shift = 0; shift < 32; shift += 8) bytes.push_back(static_cast<std::uint8_t>(value >> shift));
}
void BE32(std::vector<std::uint8_t>& bytes, std::uint32_t value)
{
    for (int shift = 24; shift >= 0; shift -= 8) bytes.push_back(static_cast<std::uint8_t>(value >> shift));
}
void Chunk(std::vector<std::uint8_t>& output, std::uint32_t type, const std::vector<std::uint8_t>& body)
{
    LE32(output, type); LE32(output, static_cast<std::uint32_t>(body.size())); LE32(output, 0x1400ffff);
    output.insert(output.end(), body.begin(), body.end());
}
std::vector<std::uint8_t> Fixture()
{
    // Entirely authored C8/RGB5A3 data: opaque, partial and zero alpha colors.
    std::vector<std::uint8_t> native;
    BE32(native, 6); BE32(native, 0x1101);
    for (int field = 0; field < 4; ++field) BE32(native, 0);
    const std::string name = "authored_rgba_test";
    native.insert(native.end(), name.begin(), name.end()); native.resize(88, 0);
    BE32(native, 0x2104);
    native.insert(native.end(), {0,8,0,4,8,1,9,2}); BE32(native, 0);
    const std::array<std::uint16_t, 4> palette = {0x0f00, 0x83e0, 0x400f, 0xffff};
    for (auto word : palette) { native.push_back(static_cast<std::uint8_t>(word >> 8)); native.push_back(static_cast<std::uint8_t>(word)); }
    native.resize(104 + 512, 0);
    BE32(native, 32);
    for (unsigned int index = 0; index < 32; ++index) native.push_back(static_cast<std::uint8_t>(index % 4));
    std::vector<std::uint8_t> nativeChunks;
    Chunk(nativeChunks, 1, native); Chunk(nativeChunks, 3, {});
    std::vector<std::uint8_t> dictionary;
    Chunk(dictionary, 1, {1,0,0,0}); Chunk(dictionary, 0x15, nativeChunks); Chunk(dictionary, 3, {});
    std::vector<std::uint8_t> file;
    Chunk(file, 0x16, dictionary);
    return file;
}
void PutFile(const std::filesystem::path& path, const std::vector<std::uint8_t>& bytes)
{
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file) throw std::runtime_error("Could not write authored fixture.");
}
} // namespace

int wmain(int argc, wchar_t* argv[])
{
    using namespace port::texture;
    try {
        std::filesystem::path fixturePath;
        if (argc == 3 && std::wstring(argv[1]) == L"--write-fixture") fixturePath = argv[2];
        else if (argc != 1) throw std::runtime_error("Usage: texture_tests [--write-fixture file.txd]");
        std::array<std::uint8_t, 64> data{};
        data[0] = 0xf8; data[1] = 0;
        Check(Pixel(DecodeGxLevel(data.data(), 32, 4, 4, 4), 0, {255,0,0,255}), "RGB565 big-endian endpoint");
        data[0] = 0x83; data[1] = 0xe0;
        Check(Pixel(DecodeGxLevel(data.data(), 32, 4, 4, 5), 0, {0,255,0,255}), "RGB5A3 opaque branch");
        data[0] = 0x40; data[1] = 0x0f;
        Check(Pixel(DecodeGxLevel(data.data(), 32, 4, 4, 5), 0, {0,0,255,146}), "RGB5A3 3-bit alpha replication");
        data[0] = 0x12; data[1] = 0x34;
        Check(Pixel(DecodeGxLevel(data.data(), 32, 4, 4, 3), 0, {52,52,52,18}), "IA8 source alpha precedes intensity");
        data[0] = 0xa3;
        Check(Pixel(DecodeGxLevel(data.data(), 32, 8, 4, 2), 0, {51,51,51,170}), "IA4 alpha and intensity nibbles");
        data[0] = 0x4f;
        auto four = DecodeGxLevel(data.data(), 32, 8, 8, 0);
        Check(Pixel(four, 0, {68,68,68,68}) && Pixel(four, 1, {255,255,255,255}), "I4 high nibble first with intensity alpha");
        data[0] = 91;
        Check(Pixel(DecodeGxLevel(data.data(), 32, 8, 4, 1), 0, {91,91,91,91}), "I8 intensity alpha");
        data = {}; data[0] = 11; data[1] = 22; data[32] = 33; data[33] = 44;
        Check(Pixel(DecodeGxLevel(data.data(), 64, 4, 4, 6), 0, {22,33,44,11}), "RGBA8 separated AR and GB planes");
        data = {}; data[0] = 0xf8; data[1] = 0; data[2] = 0; data[3] = 0x1f; data[4] = 0x1b;
        auto cmpr = DecodeGxLevel(data.data(), 32, 8, 8, 14);
        Check(Pixel(cmpr, 0, {255,0,0,255}) && Pixel(cmpr, 1, {0,0,255,255}), "CMPR selector order and big-endian endpoints");
        Check(Pixel(cmpr, 2, {159,0,95,255}) && Pixel(cmpr, 3, {95,0,159,255}), "CMPR uses GX 5/8 and 3/8 rather than BC1 thirds");
        data = {}; data[0] = 0; data[1] = 0x1f; data[2] = 0xf8; data[3] = 0; data[4] = 0xff;
        cmpr = DecodeGxLevel(data.data(), 32, 8, 8, 14);
        Check(Pixel(cmpr, 0, {127,0,128,0}), "CMPR transparent entry retains RGB and midpoint rounds toward first");
        data = {}; data[8] = 0x07; data[9] = 0xe0; data[16] = 0xf8; data[17] = 0; data[24] = 0; data[25] = 0x1f;
        cmpr = DecodeGxLevel(data.data(), 32, 8, 8, 14);
        Check(Pixel(cmpr, 4, {0,255,0,255}) && Pixel(cmpr, 32, {255,0,0,255}) && Pixel(cmpr, 36, {0,0,255,255}), "CMPR four-subblock placement");
        Check(DecodeGxLevel(data.data(), 32, 3, 2, 14).image.rgba.size() == 24, "Padded edge tiles are clipped to dimensions");
        Check(!DecodeGxLevel(data.data(), 31, 8, 8, 14).ok, "Truncated base level rejected");
        Check(!DecodeGxLevel(data.data(), 32, 0, 8, 14).ok && !DecodeGxLevel(data.data(), 32, 0xffffffffu, 8, 14).ok, "Zero or overflowing dimensions rejected");
        Check(!DecodeGxLevel(data.data(), 32, 8, 8, 7).ok, "Unsupported GX format rejected");
        Check(!DecodeGxLevel(data.data(), 32, 8, 4, 9).ok, "Absent C8 palette rejected");
        std::array<std::uint8_t, 512> palette{}; palette[2] = 0xf8;
        data = {}; data[0] = 1;
        Check(Pixel(DecodeGxLevel(data.data(), 32, 8, 4, 9, palette.data(), palette.size(), 1), 0, {255,0,0,255}), "C8 palette lookup");
        Check(!DecodeGxLevel(data.data(), 32, 8, 4, 9, palette.data(), 510, 1).ok, "Incomplete palette rejected");
        data[0] = 0x10;
        Check(Pixel(DecodeGxLevel(data.data(), 32, 8, 8, 8, palette.data(), 32, 1), 0, {255,0,0,255}), "C4 high-nibble palette lookup");
        const auto fixture = Fixture();
        const auto decoded = DecodeTxdMemory(fixture.data(), fixture.size());
        Check(decoded.ok && decoded.image.name == "authored_rgba_test" && decoded.image.width == 8 && decoded.image.height == 4, "Native TXD headers and selected texture decoded");
        Check(Pixel(decoded, 0, {255,0,0,0}) && Pixel(decoded, 1, {0,255,0,255}) && Pixel(decoded, 2, {0,0,255,146}), "TXD C8 RGB5A3 transparency and palette bytes");
        Check(!DecodeTxdMemory(fixture.data(), fixture.size(), 1).ok, "Texture index bounds");
        auto bad = fixture; bad.pop_back();
        Check(!DecodeTxdMemory(bad.data(), bad.size()).ok, "Truncated dictionary rejected");
        bad = fixture; bad[24] = 2;
        Check(!DecodeTxdMemory(bad.data(), bad.size()).ok, "Dictionary count mismatch rejected");
        bad = fixture; bad[55] = 5;
        Check(!DecodeTxdMemory(bad.data(), bad.size()).ok, "Wrong native platform rejected");
        bad = fixture; bad[144] = 0; bad[145] = 0;
        Check(!DecodeTxdMemory(bad.data(), bad.size()).ok, "Zero raster width rejected");
        bad = fixture; bad[151] = 4;
        Check(!DecodeTxdMemory(bad.data(), bad.size()).ok, "Unsupported palette format rejected");
        Limits small; small.max_pixels = 1;
        Check(!DecodeTxdMemory(fixture.data(), fixture.size(), 0, small).ok, "Pixel budget enforced before allocation");
        const auto temp = std::filesystem::temp_directory_path() / ("heroes-authored-texture-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".txd");
        PutFile(temp, fixture);
        Check(DecodeTxdFile(temp).ok, "Binary file decoder consumes authored TXD");
        std::filesystem::remove(temp);
        Check(!DecodeTxdFile(temp).ok, "Missing texture file rejected");
        if (!fixturePath.empty()) PutFile(fixturePath, fixture);
        std::cout << "Native TXD/GX host decoder: " << checks << " checks, " << failures << " failures\n";
        return failures == 0 ? 0 : 1;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; return 1;
    }
}
