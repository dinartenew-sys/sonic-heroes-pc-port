#include "port/world.hpp"
#include "port/resource_stream.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>
#include <system_error>

namespace port::world {
namespace {
struct View { const std::uint8_t* bytes; std::size_t size; };
struct Chunk { std::uint32_t type; View body; };
[[noreturn]] void Fail(const char* text) { throw std::runtime_error(text); }
std::uint32_t U32(const std::uint8_t* p) { return p[0] | (static_cast<std::uint32_t>(p[1]) << 8) | (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24); }
std::uint32_t U16(const std::uint8_t* p) { return p[0] | (static_cast<std::uint32_t>(p[1]) << 8); }
float F32(const std::uint8_t* p) { auto bits = U32(p); float value; std::memcpy(&value,&bits,4); if (!std::isfinite(value)) Fail("World contains a non-finite value."); return value; }
struct Reader {
    View view; std::size_t offset = 0;
    const std::uint8_t* Take(std::size_t count) { if (count > view.size - offset) Fail("World structure is truncated."); const auto* p = view.bytes + offset; offset += count; return p; }
    std::uint32_t Word() { return U32(Take(4)); }
    float Float() { return F32(Take(4)); }
    std::array<float,3> Vector() { return {Float(),Float(),Float()}; }
    void Finish() const { if (offset != view.size) Fail("World structure has an unsupported trailing layout."); }
};
std::vector<Chunk> Children(View view, Limits limits)
{
    const auto result = resource::InspectMemory(view.bytes,view.size,{limits.max_file_bytes,65536});
    if (!result.ok) throw std::runtime_error(result.error);
    std::vector<Chunk> chunks; chunks.reserve(result.chunks.size());
    for (const auto& entry : result.chunks) {
        if (entry.version < 0x31000 || entry.version > 0x35000) Fail("World chunk version is unsupported.");
        chunks.push_back({entry.type,{view.bytes + static_cast<std::size_t>(entry.header_offset) + 12,entry.payload_size}});
    }
    return chunks;
}
const Chunk& One(const std::vector<Chunk>& chunks, std::uint32_t type)
{
    const Chunk* found = nullptr;
    for (const auto& chunk : chunks) if (chunk.type == type) { if (found) Fail("World contains a duplicate required chunk."); found = &chunk; }
    if (!found) Fail("World is missing a required chunk."); return *found;
}
void Allowed(const std::vector<Chunk>& chunks, std::initializer_list<std::uint32_t> types)
{
    for (const auto& chunk : chunks) if (std::find(types.begin(),types.end(),chunk.type) == types.end()) Fail("World contains an unsupported structural chunk.");
}
std::string Name(View view)
{
    if (view.size == 0 || view.size > 256) Fail("World texture name size is unsupported.");
    const auto* end = static_cast<const std::uint8_t*>(std::memchr(view.bytes,0,view.size));
    if (!end) Fail("World texture name is unterminated.");
    return std::string(reinterpret_cast<const char*>(view.bytes),static_cast<std::size_t>(end-view.bytes));
}
model::Material Material(const Chunk& chunk, Limits limits)
{
    const auto children = Children(chunk.body,limits); Allowed(children,{1,6,3});
    Reader reader{One(children,1).body};
    reader.Word(); const auto* color = reader.Take(4); model::Material result;
    std::copy(color,color+4,result.color.begin()); reader.Word(); const bool textured = reader.Word() != 0;
    for (int property = 0; property < 3; ++property) reader.Float(); reader.Finish();
    std::size_t textureCount = 0; for (const auto& child : children) if (child.type == 6) ++textureCount;
    if (textureCount > 1 || textured != (textureCount == 1)) Fail("World material texture flag disagrees with its chunks.");
    if (textured) {
        const auto texture = Children(One(children,6).body,limits); Allowed(texture,{1,2,3});
        Reader settings{One(texture,1).body}; result.filter_addressing = settings.Word(); settings.Finish();
        std::vector<View> names; for (const auto& child : texture) if (child.type == 2) names.push_back(child.body);
        if (names.size() != 2) Fail("World texture reference requires its name and mask.");
        result.texture_name = Name(names[0]); result.mask_name = Name(names[1]);
        if (result.texture_name.empty()) Fail("World textured material has an empty name.");
    }
    return result;
}
std::vector<model::Material> Materials(const Chunk& container, Limits limits)
{
    const auto children = Children(container.body,limits); Allowed(children,{1,7});
    Reader reader{One(children,1).body}; const auto count = reader.Word();
    if (count == 0 || count > limits.max_materials || count > 65536 || reader.view.size != 4ull + count * 4ull) Fail("World material count is invalid or exceeds its budget.");
    std::vector<const Chunk*> originals; for (const auto& child : children) if (child.type == 7) originals.push_back(&child);
    std::vector<model::Material> result; result.reserve(count); std::size_t next = 0;
    for (std::uint32_t index = 0; index < count; ++index) {
        const auto previous = reader.Word();
        if (previous == 0xffffffffu) { if (next == originals.size()) Fail("World material list has too few chunks."); result.push_back(Material(*originals[next++],limits)); }
        else { if (previous >= result.size()) Fail("World material reuse index is invalid."); result.push_back(result[previous]); }
    }
    if (next != originals.size()) Fail("World material list has extra chunks."); return result;
}
DecodeResult Decode(View input, Limits limits)
{
    if (limits.max_vertices == 0 || limits.max_triangles == 0 || limits.max_sectors == 0 || limits.max_materials == 0 || limits.max_sectors > 65536 || limits.max_planes > 65536)
        Fail("World limits are invalid.");
    const auto top = Children(input,limits); if (top.size() != 1 || top[0].type != 11) Fail("Expected one RenderWare world.");
    const auto contents = Children(top[0].body,limits); Allowed(contents,{1,8,9,10,3});
    Reader header{One(contents,1).body}; if (header.view.size != 64) Fail("Only the 64-byte world header is implemented.");
    const auto rootIsLeaf = header.Word();
    DecodeResult result; result.inverse_world_origin = header.Vector();
    const auto declaredTriangles = header.Word(), declaredVertices = header.Word(), declaredPlanes = header.Word(), declaredSectors = header.Word();
    const auto collisionBytes = header.Word(); result.flags = header.Word();
    result.declared_bounds_max = header.Vector(); result.declared_bounds_min = header.Vector(); header.Finish();
    if (rootIsLeaf > 1 || declaredTriangles > limits.max_triangles || declaredVertices > limits.max_vertices || declaredPlanes > limits.max_planes || declaredSectors == 0 || declaredSectors > limits.max_sectors)
        Fail("World declared counts exceed the supported range.");
    if (result.flags & 0x0f000000u) Fail("Native GX world sectors and instanced layouts are not implemented.");
    if (collisionBytes != 0) Fail("Embedded world collision-sector data is not implemented.");
    std::uint32_t uvSets = result.flags >> 16 & 255u; if (uvSets == 0) uvSets = result.flags & 4 ? 1u : (result.flags & 0x80 ? 2u : 0u);
    if (uvSets > 1) Fail("Only one world UV set is implemented.");
    result.model.materials = Materials(One(contents,8),limits);
    for (const auto& material : result.model.materials) if (!material.texture_name.empty() && uvSets == 0) Fail("World textured material has no UV set.");
    std::vector<Chunk> pending;
    for (const auto& chunk : contents) if (chunk.type == 9 || chunk.type == 10) pending.push_back(chunk);
    if (pending.size() != 1 || pending[0].type != (rootIsLeaf ? 9u : 10u)) Fail("World root sector type disagrees with its header.");
    bool hasBounds = false;
    while (!pending.empty()) {
        const auto container = pending.back(); pending.pop_back();
        const auto children = Children(container.body,limits);
        if (container.type == 10) {
            Allowed(children,{1,9,10,3});
            if (++result.plane_count > declaredPlanes) Fail("World contains more plane sectors than declared.");
            Reader plane{One(children,1).body}; if (plane.view.size != 24) Fail("World plane-sector header size is unsupported.");
            const auto axis = plane.Word(); plane.Float(); const auto left = plane.Word(), right = plane.Word(); plane.Float(); plane.Float(); plane.Finish();
            if ((axis != 0 && axis != 4 && axis != 8) || left > 1 || right > 1) Fail("World plane axis or child flags are invalid.");
            std::vector<Chunk> branches; for (const auto& child : children) if (child.type == 9 || child.type == 10) branches.push_back(child);
            if (branches.size() != 2 || branches[0].type != (left ? 9u : 10u) || branches[1].type != (right ? 9u : 10u)) Fail("World plane branches disagree with their header.");
            pending.push_back(branches[1]); pending.push_back(branches[0]);
            continue;
        }
        Allowed(children,{1,3});
        if (result.sectors.size() == declaredSectors) Fail("World contains more leaf sectors than declared.");
        Reader sector{One(children,1).body};
        Sector metadata; metadata.material_window_base = sector.Word(); const auto triangles = sector.Word(), vertices = sector.Word();
        const auto boxA = sector.Vector(), boxB = sector.Vector(); sector.Word(); sector.Word(); // legacy opaque fields
        for (std::size_t axis = 0; axis < 3; ++axis) { metadata.bounds_min[axis] = (std::min)(boxA[axis],boxB[axis]); metadata.bounds_max[axis] = (std::max)(boxA[axis],boxB[axis]); }
        const auto currentVertices = result.model.vertices.size(), currentTriangles = result.model.indices.size()/3;
        if (vertices > declaredVertices-currentVertices || triangles > declaredTriangles-currentTriangles || (vertices == 0 && triangles != 0)) Fail("World sector counts exceed the remaining declared geometry.");
        const std::uint64_t attributeBytes = 12u + (result.flags & 0x10 ? 4u : 0u) + (result.flags & 8 ? 4u : 0u) + uvSets*8u;
        if (static_cast<std::uint64_t>(vertices)*attributeBytes + static_cast<std::uint64_t>(triangles)*8 != sector.view.size-sector.offset) Fail("World sector array sizes disagree with its struct.");
        metadata.first_vertex = static_cast<std::uint32_t>(currentVertices); metadata.vertex_count = vertices;
        metadata.first_index = static_cast<std::uint32_t>(result.model.indices.size()); metadata.index_count = triangles*3;
        result.model.vertices.resize(currentVertices+vertices);
        for (std::size_t vertex = currentVertices; vertex < result.model.vertices.size(); ++vertex) {
            auto& output = result.model.vertices[vertex]; output.position = sector.Vector();
            if (!hasBounds) { result.model.bounds_min = result.model.bounds_max = output.position; hasBounds = true; }
            for (std::size_t axis = 0; axis < 3; ++axis) { result.model.bounds_min[axis] = (std::min)(result.model.bounds_min[axis],output.position[axis]); result.model.bounds_max[axis] = (std::max)(result.model.bounds_max[axis],output.position[axis]); }
        }
        if (result.flags & 0x10) sector.Take(static_cast<std::size_t>(vertices)*4); // packed signed-byte normals: retained only as validated storage
        if (result.flags & 8) for (std::size_t vertex = currentVertices; vertex < result.model.vertices.size(); ++vertex) {
            const auto* color = sector.Take(4); for (std::size_t channel = 0; channel < 4; ++channel) result.model.vertices[vertex].color[channel] = color[channel]/255.0f;
        }
        if (uvSets) for (std::size_t vertex = currentVertices; vertex < result.model.vertices.size(); ++vertex) for (auto& coordinate : result.model.vertices[vertex].uv) coordinate = sector.Float();
        // World sectors serialize material,a,b,c, unlike DFF's packed order.
        std::map<std::uint32_t,std::vector<std::uint32_t>> grouped;
        for (std::uint32_t triangle = 0; triangle < triangles; ++triangle) {
            const auto* indices = sector.Take(8); const auto localMaterial = U16(indices);
            const std::uint64_t globalMaterial = static_cast<std::uint64_t>(metadata.material_window_base)+localMaterial;
            if (globalMaterial >= result.model.materials.size()) Fail("World triangle material window/index is invalid.");
            for (std::size_t index = 0; index < 3; ++index) { const auto vertex = U16(indices+2+index*2); if (vertex >= vertices) Fail("World triangle vertex index is invalid."); grouped[static_cast<std::uint32_t>(globalMaterial)].push_back(metadata.first_vertex+vertex); }
        }
        sector.Finish();
        for (const auto& group : grouped) {
            result.model.meshes.push_back({static_cast<std::uint32_t>(result.model.indices.size()),static_cast<std::uint32_t>(group.second.size()),group.first});
            result.model.indices.insert(result.model.indices.end(),group.second.begin(),group.second.end());
        }
        result.sectors.push_back(metadata);
    }
    if (result.plane_count != declaredPlanes || result.sectors.size() != declaredSectors || result.model.vertices.size() != declaredVertices || result.model.indices.size()/3 != declaredTriangles)
        Fail("World traversed counts disagree with its header.");
    if (!hasBounds || result.model.indices.empty()) Fail("World contains no portable triangles.");
    result.ok = true; return result;
}
} // namespace

DecodeResult DecodeWorldMemory(const std::uint8_t* bytes, std::size_t size, Limits limits)
{
    try { if (!bytes || size == 0 || size > limits.max_file_bytes) Fail("World input is empty or exceeds its byte budget."); return Decode({bytes,size},limits); }
    catch (const std::exception& error) { DecodeResult result; result.error = error.what(); return result; }
}
DecodeResult DecodeWorldFile(const std::filesystem::path& path, Limits limits)
{
    try {
        std::error_code error; const auto size = std::filesystem::file_size(path,error);
        if (error || size == 0 || size > limits.max_file_bytes || size > (std::numeric_limits<std::size_t>::max)()) Fail("World file is absent, empty or exceeds its byte budget.");
        std::ifstream file(path,std::ios::binary); if (!file) Fail("World file could not be opened.");
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size)); file.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
        if (!file || file.gcount() != static_cast<std::streamsize>(bytes.size()) || file.peek() != std::char_traits<char>::eof()) Fail("World file changed or could not be read completely.");
        return DecodeWorldMemory(bytes.data(),bytes.size(),limits);
    } catch (const std::exception& error) { DecodeResult result; result.error = error.what(); return result; }
}
} // namespace port::world
