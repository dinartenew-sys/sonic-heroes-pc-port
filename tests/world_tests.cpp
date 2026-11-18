#include "port/world.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using Bytes = std::vector<std::uint8_t>;
int checks = 0, failures = 0;
void Check(bool value,const char* text) { ++checks; if (!value) { ++failures; std::cerr << "FAIL: " << text << '\n'; } }
void Word(Bytes& bytes,std::uint32_t value) { for (unsigned int shift = 0; shift < 32; shift += 8) bytes.push_back(static_cast<std::uint8_t>(value >> shift)); }
void Float(Bytes& bytes,float value) { std::uint32_t bits; std::memcpy(&bits,&value,4); Word(bytes,bits); }
void SetWord(Bytes& bytes,std::size_t at,std::uint32_t value) { for (unsigned int byte = 0; byte < 4; ++byte) bytes.at(at+byte) = static_cast<std::uint8_t>(value >> (byte*8)); }
void SetHalf(Bytes& bytes,std::size_t at,std::uint32_t value) { bytes.at(at) = static_cast<std::uint8_t>(value); bytes.at(at+1) = static_cast<std::uint8_t>(value >> 8); }
std::uint32_t GetWord(const Bytes& bytes,std::size_t at) { return bytes.at(at) | static_cast<std::uint32_t>(bytes.at(at+1)) << 8 | static_cast<std::uint32_t>(bytes.at(at+2)) << 16 | static_cast<std::uint32_t>(bytes.at(at+3)) << 24; }
void Chunk(Bytes& target,std::uint32_t type,const Bytes& body) { Word(target,type); Word(target,static_cast<std::uint32_t>(body.size())); Word(target,0x1004ffff); target.insert(target.end(),body.begin(),body.end()); }
std::size_t Path(const Bytes& bytes,std::initializer_list<std::uint32_t> path)
{
    std::size_t begin = 0,end = bytes.size();
    for (const auto type : path) {
        bool found = false;
        for (std::size_t at = begin; at+12 <= end; at += 12+GetWord(bytes,at+4)) if (GetWord(bytes,at) == type) { begin = at+12; end = begin+GetWord(bytes,at+4); found = true; break; }
        if (!found) throw std::runtime_error("Authored world fixture path absent.");
    }
    return begin;
}
Bytes Name(const std::string& name) { Bytes bytes(name.begin(),name.end()); bytes.push_back(0); while (bytes.size()%4) bytes.push_back(0); return bytes; }
Bytes Material(std::uint8_t red)
{
    Bytes structure; Word(structure,0); structure.insert(structure.end(),{red,255,255,255}); Word(structure,0); Word(structure,1); for (int index = 0; index < 3; ++index) Float(structure,1);
    Bytes texture,settings; Word(settings,0x1101); Chunk(texture,1,settings); Chunk(texture,2,Name("authored_rgba_test")); Chunk(texture,2,Name("")); Chunk(texture,3,{});
    Bytes result; Chunk(result,1,structure); Chunk(result,6,texture); Chunk(result,3,{}); return result;
}
Bytes Leaf(bool right,bool empty,bool normals)
{
    Bytes structure; Word(structure,right ? 1u : 0u); Word(structure,empty ? 0u : 1u); Word(structure,empty ? 0u : 3u);
    for (const auto value : {right ? 1.0f : -3.0f,-1.0f,-1.0f,right ? 3.0f : -1.0f,1.0f,1.0f}) Float(structure,value);
    Word(structure,0x18); Word(structure,0);
    if (!empty) {
        const float center = right ? 2.0f : -2.0f;
        for (const auto& position : std::array<std::array<float,3>,3>{{{center-1,-1,-1},{center+1,-1,-1},{center,1,1}}}) for (const auto value : position) Float(structure,value);
        if (normals) for (int vertex = 0; vertex < 3; ++vertex) structure.insert(structure.end(),{0,0,127,0});
        for (int vertex = 0; vertex < 3; ++vertex) structure.insert(structure.end(),{static_cast<std::uint8_t>(vertex == 1 ? 128 : 255),255,255,255});
        for (const auto& uv : std::array<std::array<float,2>,3>{{{0,0},{1,0},{.5f,1}}}) for (const auto value : uv) Float(structure,value);
        // World triangles store four halfwords(material,a,b,c), not DFF order.
        structure.insert(structure.end(),{0,0,0,0,1,0,2,0});
    }
    Bytes result; Chunk(result,1,structure); Chunk(result,3,{}); return result;
}
Bytes Fixture(bool emptyLeft = false,bool normals = false)
{
    Bytes header; Word(header,0); for (float value : {-10.0f,-20.0f,-30.0f}) Float(header,value);
    Word(header,emptyLeft ? 1u : 2u); Word(header,emptyLeft ? 3u : 6u); Word(header,1); Word(header,2); Word(header,0); Word(header,normals ? 0x4001001d : 0x4001000d);
    for (float value : {3.0f,1.0f,1.0f,-3.0f,-1.0f,-1.0f}) Float(header,value);
    Bytes materials,materialHeader; Word(materialHeader,2); Word(materialHeader,0xffffffffu); Word(materialHeader,0xffffffffu);
    Chunk(materials,1,materialHeader); Chunk(materials,7,Material(255)); Chunk(materials,7,Material(128));
    Bytes planeHeader; Word(planeHeader,0); Float(planeHeader,0); Word(planeHeader,1); Word(planeHeader,1); Float(planeHeader,0); Float(planeHeader,0);
    Bytes plane; Chunk(plane,1,planeHeader); Chunk(plane,9,Leaf(false,emptyLeft,normals)); Chunk(plane,9,Leaf(true,false,normals));
    Bytes world; Chunk(world,1,header); Chunk(world,8,materials); Chunk(world,10,plane); Chunk(world,3,{});
    Bytes file; Chunk(file,11,world); return file;
}
void PutFile(const std::filesystem::path& path,const Bytes& bytes)
{
    if (!path.parent_path().empty()) std::filesystem::create_directories(path.parent_path());
    std::ofstream file(path,std::ios::binary); file.write(reinterpret_cast<const char*>(bytes.data()),static_cast<std::streamsize>(bytes.size())); if (!file) throw std::runtime_error("Could not write authored world fixture.");
}
} // namespace

int wmain(int argc,wchar_t* argv[])
{
    using namespace port::world;
    try {
        std::filesystem::path fixturePath;
        if (argc == 3 && std::wstring(argv[1]) == L"--write-fixture") fixturePath = argv[2]; else if (argc != 1) throw std::runtime_error("Usage: world_tests [--write-fixture world.bsp]");
        const auto fixture = Fixture(); const auto decoded = DecodeWorldMemory(fixture.data(),fixture.size());
        Check(decoded.ok,"Authored two-leaf world decoded"); if (!decoded.ok) throw std::runtime_error(decoded.error);
        Check(decoded.model.vertices.size() == 6 && decoded.model.indices.size() == 6 && decoded.plane_count == 1 && decoded.sectors.size() == 2,"World counts and iterative sector traversal retained");
        Check(decoded.model.indices == std::vector<std::uint32_t>{0,1,2,3,4,5},"World material,a,b,c triangle serialization decoded");
        Check(decoded.model.meshes.size() == 2 && decoded.model.meshes[1].material_index == 1 && decoded.sectors[1].material_window_base == 1,"Nonzero material-window base applied as explicit host contract");
        Check(decoded.inverse_world_origin == std::array<float,3>{-10,-20,-30} && decoded.model.vertices[0].position[0] == -3,"Stored positions preserved independently of nonzero origin metadata");
        Check(decoded.model.bounds_min == std::array<float,3>{-3,-1,-1} && decoded.model.bounds_max == std::array<float,3>{3,1,1},"Model bounds computed from world positions");
        Check(decoded.sectors[0].bounds_min == std::array<float,3>{-3,-1,-1} && decoded.sectors[0].bounds_max == std::array<float,3>{-1,1,1},"Sector bounding vectors normalized to min/max");
        Check(decoded.model.vertices[1].uv[0] == 1 && decoded.model.vertices[2].uv[1] == 1,"World texture coordinates retained");
        Check(decoded.model.vertices[1].color[0] == 128.0f/255 && decoded.model.materials[1].color[0] == 128,"Prelit vertex and material colors retained");
        Check(decoded.model.materials[0].texture_name == "authored_rgba_test","Named world texture references decoded");
        auto empty = Fixture(true); const auto withEmpty = DecodeWorldMemory(empty.data(),empty.size());
        Check(withEmpty.ok && withEmpty.sectors.size() == 2 && withEmpty.sectors[0].vertex_count == 0 && withEmpty.model.vertices.size() == 3,"Valid empty leaf retained alongside visible geometry");
        auto normals = Fixture(false,true); const auto withNormals = DecodeWorldMemory(normals.data(),normals.size());
        Check(withNormals.ok && withNormals.model.vertices[1].uv[0] == 1,"Packed normal storage skipped without shifting color/UV arrays");
        const auto header = Path(fixture,{11,1}), plane = Path(fixture,{11,10,1}), leaf = Path(fixture,{11,10,9,1});
        auto bad = fixture; bad.pop_back(); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"Truncated world rejected");
        Check(!DecodeWorldMemory(nullptr,fixture.size()).ok,"Null input rejected");
        bad = fixture; SetWord(bad,0,16); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"DFF clump cannot masquerade as world");
        bad = fixture; SetWord(bad,header+36,0x4101000d); const auto native = DecodeWorldMemory(bad.data(),bad.size());
        Check(!native.ok && native.error.find("Native GX") != std::string::npos,"Native RG1 sector flag rejected explicitly");
        for (const std::uint32_t nativeFlag : {0x02000000u,0x04000000u,0x08000000u}) {
            bad = fixture; SetWord(bad,header+36,0x4001000du | nativeFlag);
            const auto unsupportedNative = DecodeWorldMemory(bad.data(),bad.size());
            Check(!unsupportedNative.ok && unsupportedNative.model.vertices.empty() && unsupportedNative.error.find("Native GX") != std::string::npos,
                "Native-family layouts rejected before portable geometry is returned");
        }
        bad = fixture; SetWord(bad,header,1); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"Root leaf flag must match sector type");
        bad = fixture; SetWord(bad,header+16,3); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"Declared triangle total mismatch rejected");
        bad = fixture; SetWord(bad,header+20,7); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"Declared vertex total mismatch rejected");
        bad = fixture; SetWord(bad,header+24,2); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"Declared plane total mismatch rejected");
        bad = fixture; SetWord(bad,header+28,3); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"Declared leaf total mismatch rejected");
        bad = fixture; SetWord(bad,plane,1); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"Invalid plane axis rejected");
        bad = fixture; SetWord(bad,plane+8,0); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"Plane child type flags checked");
        bad = fixture; SetWord(bad,plane+4,0x7fc00000); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"Nonfinite split plane rejected");
        bad = fixture; SetWord(bad,leaf+44,0x7f800000); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"Nonfinite world vertex rejected");
        bad = fixture; SetWord(bad,leaf+92,0x7fc00000); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"Nonfinite world UV rejected");
        bad = fixture; SetHalf(bad,leaf+118,3); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"World triangle index outside leaf rejected");
        bad = fixture; SetWord(bad,leaf,0xffffffffu); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"Material-window offset cannot wrap into table");
        bad = fixture; SetHalf(bad,leaf+116,2); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"World triangle material outside table rejected");
        bad = fixture; SetWord(bad,header+32,1); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"Unsupported embedded collision bytes rejected");
        bad = fixture; SetWord(bad,header+36,0x4002000d); Check(!DecodeWorldMemory(bad.data(),bad.size()).ok,"Multiple world UV sets rejected explicitly");
        Limits small; small.max_vertices = 5; Check(!DecodeWorldMemory(fixture.data(),fixture.size(),small).ok,"Vertex budget enforced before arrays");
        small = {}; small.max_triangles = 1; Check(!DecodeWorldMemory(fixture.data(),fixture.size(),small).ok,"Triangle budget enforced");
        small = {}; small.max_sectors = 1; Check(!DecodeWorldMemory(fixture.data(),fixture.size(),small).ok,"Sector budget enforced");
        small = {}; small.max_planes = 0; Check(!DecodeWorldMemory(fixture.data(),fixture.size(),small).ok,"Plane budget enforced");
        small = {}; small.max_materials = 1; Check(!DecodeWorldMemory(fixture.data(),fixture.size(),small).ok,"Material budget enforced");
        small = {}; small.max_file_bytes = fixture.size()-1; Check(!DecodeWorldMemory(fixture.data(),fixture.size(),small).ok,"Input byte budget enforced");
        const auto temp = std::filesystem::temp_directory_path() / ("heroes-authored-world-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".bsp");
        PutFile(temp,fixture); Check(DecodeWorldFile(temp).ok,"Binary world file reader consumes authored fixture"); std::filesystem::remove(temp); Check(!DecodeWorldFile(temp).ok,"Absent world file rejected");
        if (!fixturePath.empty()) PutFile(fixturePath,fixture);
        std::cout << "Portable RWWorld host decoder: " << checks << " checks, " << failures << " failures\n"; return failures == 0 ? 0 : 1;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
