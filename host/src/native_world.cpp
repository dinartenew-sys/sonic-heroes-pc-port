#include "port/native_world.hpp"
#include "port/resource_stream.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <map>
#include <stdexcept>
#include <system_error>

namespace port::native_world {
namespace {
struct View { const std::uint8_t* bytes; std::size_t size; };
struct Chunk { std::uint32_t type; View body; };
[[noreturn]] void Fail(const char* text) { throw std::runtime_error(text); }
std::uint32_t U32(const std::uint8_t* p) { return p[0] | (static_cast<std::uint32_t>(p[1]) << 8) | (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24); }
std::uint16_t BE16(const std::uint8_t* p) { return static_cast<std::uint16_t>((static_cast<std::uint32_t>(p[0]) << 8) | p[1]); }
std::uint32_t BE32(const std::uint8_t* p) { return (static_cast<std::uint32_t>(p[0]) << 24) | (static_cast<std::uint32_t>(p[1]) << 16) | (static_cast<std::uint32_t>(p[2]) << 8) | p[3]; }
float BEFloat(const std::uint8_t* p) { const auto bits = BE32(p); float value; std::memcpy(&value,&bits,4); if (!std::isfinite(value)) Fail("Native world contains a non-finite attribute."); return value; }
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
struct MeshInfo { std::uint32_t index_count, material; };
std::vector<MeshInfo> BinMesh(const Chunk& chunk, Limits limits)
{
    Reader reader{chunk.body};
    const auto flags = reader.Word(), count = reader.Word(), total = reader.Word();
    if (flags > 1 || count > limits.max_display_lists || reader.view.size != 12ull + count*8ull)
        Fail("Native BinMesh flags, count or size are unsupported.");
    std::vector<MeshInfo> meshes; meshes.reserve(count); std::uint64_t sum = 0;
    for (std::uint32_t index = 0; index < count; ++index) {
        MeshInfo mesh{reader.Word(),reader.Word()}; sum += mesh.index_count; meshes.push_back(mesh);
    }
    reader.Finish(); if (sum != total) Fail("Native BinMesh index counts disagree.");
    return meshes;
}
struct Attribute {
    std::uint32_t offset = 0;
    std::size_t end = 0;
    std::uint8_t type = 0, stride = 0, index_type = 0;
};
struct Range { std::uint32_t offset, length; };
bool Overlaps(std::size_t a, std::size_t an, std::size_t b, std::size_t bn)
{
    return a < b+bn && b < a+an;
}
void Native(const Chunk& plugin, const std::vector<MeshInfo>& meshes, std::uint32_t materialBase,
            std::uint32_t uvSets, DecodeResult& result, Limits limits, bool& hasBounds)
{
    const auto nested = Children(plugin.body,limits);
    if (nested.size() != 1 || nested[0].type != 1) Fail("Native data requires exactly one struct.");
    Reader wrapper{nested[0].body};
    const auto platform = wrapper.Word(), headerBytes = wrapper.Word(), dataBytes = wrapper.Word();
    if (platform != 6) Fail("Only GameCube platform 6 native data is implemented.");
    if (headerBytes < 12 || static_cast<std::uint64_t>(headerBytes)+dataBytes != wrapper.view.size-wrapper.offset)
        Fail("Native header/data lengths disagree with their struct.");
    const auto* header = wrapper.Take(headerBytes); const auto* data = wrapper.Take(dataBytes); wrapper.Finish();
    result.native_headers.push_back({BE16(header),BE16(header+2),BE32(header+4)});
    const auto attributeCount = BE32(header+8);
    const std::uint32_t expectedAttributes = 1u + (result.flags & 8 ? 1u : 0u) + uvSets;
    if (attributeCount != expectedAttributes || headerBytes != 12ull + attributeCount*8ull + meshes.size()*8ull)
        Fail("Native attribute/mesh descriptor counts disagree with the supported world flags.");
    std::vector<Attribute> attributes; attributes.reserve(attributeCount);
    std::uint8_t previous = 0;
    for (std::uint32_t index = 0; index < attributeCount; ++index) {
        const auto* record = header+12+index*8;
        Attribute attribute; attribute.offset = BE32(record); attribute.type = record[4]; attribute.stride = record[5]; attribute.index_type = record[6];
        std::uint32_t componentBytes = 0;
        if (attribute.type == 9) componentBytes = 12;
        else if (attribute.type == 11 && (result.flags & 8)) componentBytes = 4;
        else if (attribute.type == 13 && uvSets == 1) componentBytes = 8;
        else Fail("Native attribute semantic or encoding is unsupported.");
        if ((index == 0 && attribute.type != 9) || attribute.type <= previous || attribute.stride < componentBytes ||
            (attribute.index_type != 2 && attribute.index_type != 3) || record[7] != 0 || attribute.offset >= dataBytes)
            Fail("Native attribute descriptor is invalid or unsupported.");
        previous = attribute.type; attributes.push_back(attribute);
    }
    // Arrays have no explicit counts. Bound each by the next resource start;
    // then validate every indexed component with its declared byte stride.
    if (meshes.size() > limits.max_display_lists-result.display_list_count) Fail("Native display-list budget exceeded.");
    std::vector<Range> ranges; ranges.reserve(meshes.size());
    for (std::size_t index = 0; index < meshes.size(); ++index) {
        const auto* record = header+12+attributeCount*8+index*8;
        Range range{BE32(record),BE32(record+4)};
        if (range.length == 0 || range.offset > dataBytes || range.length > dataBytes-range.offset)
            Fail("Native display-list range is outside its data blob.");
        ranges.push_back(range);
    }
    auto sortedRanges = ranges;
    std::sort(sortedRanges.begin(),sortedRanges.end(),[](const Range& a,const Range& b) { return a.offset < b.offset; });
    for (std::size_t index = 1; index < sortedRanges.size(); ++index)
        if (Overlaps(sortedRanges[index-1].offset,sortedRanges[index-1].length,sortedRanges[index].offset,sortedRanges[index].length))
            Fail("Native display-list ranges overlap.");
    for (auto& attribute : attributes) {
        attribute.end = dataBytes;
        for (const auto& other : attributes) {
            if (&attribute != &other && other.offset == attribute.offset) Fail("Native attribute arrays share an ambiguous start.");
            if (other.offset > attribute.offset) attribute.end = (std::min)(attribute.end,static_cast<std::size_t>(other.offset));
        }
        for (const auto& range : ranges) {
            if (attribute.offset >= range.offset && attribute.offset < static_cast<std::size_t>(range.offset)+range.length)
                Fail("Native attribute array starts inside a display list.");
            if (range.offset > attribute.offset) attribute.end = (std::min)(attribute.end,static_cast<std::size_t>(range.offset));
        }
    }
    std::map<std::array<std::uint32_t,3>,std::uint32_t> expanded;
    for (std::size_t meshIndex = 0; meshIndex < ranges.size(); ++meshIndex) {
        if (result.display_list_count == limits.max_display_lists) Fail("Native display-list budget exceeded.");
        ++result.display_list_count;
        const std::uint64_t material = static_cast<std::uint64_t>(materialBase)+meshes[meshIndex].material;
        if (material >= result.model.materials.size()) Fail("Native BinMesh material window/index is invalid.");
        const auto firstIndex = static_cast<std::uint32_t>(result.model.indices.size());
        const auto& range = ranges[meshIndex]; Reader commands{{data+range.offset,range.length}};
        while (commands.offset != commands.view.size) {
            const auto opcode = *commands.Take(1);
            if (opcode == 0) continue; // GX_NOP/padding has no payload.
            if (opcode != 0x90 && opcode != 0x98 && opcode != 0xa0)
                Fail("Native GX command or vertex-format index is unsupported.");
            const auto count = BE16(commands.Take(2));
            if (count < 3 || count > limits.max_primitive_vertices || (opcode == 0x90 && count%3 != 0))
                Fail("Native GX primitive vertex count is invalid or exceeds its budget.");
            if (result.primitive_count == limits.max_primitives) Fail("Native primitive budget exceeded.");
            ++result.primitive_count;
            std::size_t cornerBytes = 0; for (const auto& attribute : attributes) cornerBytes += attribute.index_type == 2 ? 1u : 2u;
            if (count > (commands.view.size-commands.offset)/cornerBytes) Fail("Native GX corner indices exceed the display-list range.");
            std::vector<std::uint32_t> corners; corners.reserve(count);
            for (std::uint32_t corner = 0; corner < count; ++corner) {
                std::array<std::uint32_t,3> key{{0xffffffffu,0xffffffffu,0xffffffffu}};
                for (std::size_t index = 0; index < attributes.size(); ++index) {
                    const auto& attribute = attributes[index];
                    const auto* encoded = commands.Take(attribute.index_type == 2 ? 1u : 2u);
                    key[index] = attribute.index_type == 2 ? *encoded : BE16(encoded);
                }
                const auto existing = expanded.find(key);
                if (existing != expanded.end()) { corners.push_back(existing->second); continue; }
                if (result.model.vertices.size() == limits.max_vertices) Fail("Native expanded-vertex budget exceeded.");
                model::Vertex vertex;
                for (std::size_t index = 0; index < attributes.size(); ++index) {
                    const auto& attribute = attributes[index];
                    const std::uint64_t start = static_cast<std::uint64_t>(attribute.offset)+static_cast<std::uint64_t>(key[index])*attribute.stride;
                    const std::size_t width = attribute.type == 9 ? 12u : (attribute.type == 11 ? 4u : 8u);
                    if (start > attribute.end || width > attribute.end-start) Fail("Native GX index exceeds its attribute array window.");
                    const auto* value = data+static_cast<std::size_t>(start);
                    if (attribute.type == 9) for (std::size_t axis = 0; axis < 3; ++axis) vertex.position[axis] = BEFloat(value+axis*4);
                    else if (attribute.type == 11) for (std::size_t channel = 0; channel < 4; ++channel) vertex.color[channel] = value[channel]/255.0f;
                    else for (std::size_t axis = 0; axis < 2; ++axis) vertex.uv[axis] = BEFloat(value+axis*4);
                }
                if (!hasBounds) { result.model.bounds_min = result.model.bounds_max = vertex.position; hasBounds = true; }
                for (std::size_t axis = 0; axis < 3; ++axis) {
                    result.model.bounds_min[axis] = (std::min)(result.model.bounds_min[axis],vertex.position[axis]);
                    result.model.bounds_max[axis] = (std::max)(result.model.bounds_max[axis],vertex.position[axis]);
                }
                const auto output = static_cast<std::uint32_t>(result.model.vertices.size());
                expanded.emplace(key,output); result.model.vertices.push_back(vertex); corners.push_back(output);
            }
            const auto emit = [&](std::uint32_t a,std::uint32_t b,std::uint32_t c) {
                if (static_cast<std::uint64_t>(result.emitted_triangles)+result.degenerate_triangles == limits.max_triangles)
                    Fail("Native candidate-triangle budget exceeded.");
                const auto& pa = result.model.vertices[a].position; const auto& pb = result.model.vertices[b].position; const auto& pc = result.model.vertices[c].position;
                if (pa == pb || pb == pc || pc == pa) { ++result.degenerate_triangles; return; }
                result.model.indices.insert(result.model.indices.end(),{a,b,c}); ++result.emitted_triangles;
            };
            if (opcode == 0x90) for (std::size_t index = 0; index < corners.size(); index += 3) emit(corners[index],corners[index+1],corners[index+2]);
            else for (std::size_t index = 2; index < corners.size(); ++index) {
                if (opcode == 0xa0) emit(corners[0],corners[index-1],corners[index]);
                else if (index%2 == 0) emit(corners[index-2],corners[index-1],corners[index]);
                else emit(corners[index-1],corners[index-2],corners[index]);
            }
        }
        const auto indexCount = static_cast<std::uint32_t>(result.model.indices.size())-firstIndex;
        if (indexCount != 0) result.model.meshes.push_back({firstIndex,indexCount,static_cast<std::uint32_t>(material)});
    }
}
DecodeResult Decode(View input, Limits limits)
{
    constexpr auto u32max = (std::numeric_limits<std::uint32_t>::max)();
    if (limits.max_vertices == 0 || limits.max_vertices > u32max || limits.max_triangles == 0 || limits.max_triangles > u32max/3 ||
        limits.max_sectors == 0 || limits.max_sectors > 65536 || limits.max_planes > 65536 || limits.max_materials == 0 ||
        limits.max_display_lists == 0 || limits.max_display_lists > u32max || limits.max_primitives == 0 || limits.max_primitives > u32max ||
        limits.max_primitive_vertices < 3 || limits.max_primitive_vertices > 65535)
        Fail("Native world limits are invalid.");
    const auto top = Children(input,limits); if (top.size() != 1 || top[0].type != 11) Fail("Expected one RenderWare world.");
    const auto contents = Children(top[0].body,limits); Allowed(contents,{1,8,9,10,3});
    Reader header{One(contents,1).body}; if (header.view.size != 64) Fail("Only the 64-byte native world header is implemented.");
    const auto rootIsLeaf = header.Word(); DecodeResult result; result.inverse_world_origin = header.Vector();
    result.declared_triangles = header.Word(); result.declared_vertices = header.Word();
    const auto declaredPlanes = header.Word(), declaredSectors = header.Word(), collisionBytes = header.Word(); result.flags = header.Word();
    result.declared_bounds_max = header.Vector(); result.declared_bounds_min = header.Vector(); header.Finish();
    if (rootIsLeaf > 1 || result.declared_triangles > limits.max_triangles || result.declared_vertices > limits.max_vertices ||
        declaredPlanes > limits.max_planes || declaredSectors == 0 || declaredSectors > limits.max_sectors)
        Fail("Native world declared counts exceed the supported range.");
    if ((result.flags & 0x0f000000u) != 0x01000000u) Fail("Expected the supported native-sector family flag.");
    if (collisionBytes != 0 || (result.flags & 0x10)) Fail("Native collision data and normal streams are not implemented.");
    std::uint32_t uvSets = result.flags >> 16 & 255u; if (uvSets == 0) uvSets = result.flags & 4 ? 1u : (result.flags & 0x80 ? 2u : 0u);
    if (uvSets > 1) Fail("Only one native world UV set is implemented.");
    result.model.materials = Materials(One(contents,8),limits);
    for (const auto& material : result.model.materials) if (!material.texture_name.empty() && uvSets == 0) Fail("Native textured material has no UV set.");
    std::vector<Chunk> pending; for (const auto& chunk : contents) if (chunk.type == 9 || chunk.type == 10) pending.push_back(chunk);
    if (pending.size() != 1 || pending[0].type != (rootIsLeaf ? 9u : 10u)) Fail("Native world root sector disagrees with its header.");
    std::uint64_t sourceTriangles = 0, sourceVertices = 0; bool hasBounds = false;
    while (!pending.empty()) {
        const auto container = pending.back(); pending.pop_back(); const auto children = Children(container.body,limits);
        if (container.type == 10) {
            Allowed(children,{1,9,10,3});
            if (++result.plane_count > declaredPlanes) Fail("Native world contains more planes than declared.");
            Reader plane{One(children,1).body}; if (plane.view.size != 24) Fail("Native world plane header size is unsupported.");
            const auto axis = plane.Word(); plane.Float(); const auto left = plane.Word(), right = plane.Word(); plane.Float(); plane.Float(); plane.Finish();
            if ((axis != 0 && axis != 4 && axis != 8) || left > 1 || right > 1) Fail("Native world plane axis/child flags are invalid.");
            std::vector<Chunk> branches; for (const auto& child : children) if (child.type == 9 || child.type == 10) branches.push_back(child);
            if (branches.size() != 2 || branches[0].type != (left ? 9u : 10u) || branches[1].type != (right ? 9u : 10u)) Fail("Native plane branches disagree with their header.");
            pending.push_back(branches[1]); pending.push_back(branches[0]); continue;
        }
        Allowed(children,{1,3});
        if (++result.sector_count > declaredSectors) Fail("Native world contains more leaves than declared.");
        Reader leaf{One(children,1).body}; if (leaf.view.size != 44) Fail("Only 44-byte native leaf metadata is implemented.");
        const auto materialBase = leaf.Word(), triangles = leaf.Word(), vertices = leaf.Word();
        leaf.Vector(); leaf.Vector(); leaf.Word(); leaf.Word(); leaf.Finish();
        sourceTriangles += triangles; sourceVertices += vertices;
        if (sourceTriangles > result.declared_triangles || sourceVertices > result.declared_vertices || (vertices == 0 && triangles != 0))
            Fail("Native leaf counts exceed the world declaration.");
        const auto extensions = Children(One(children,3).body,limits);
        const auto meshes = BinMesh(One(extensions,0x50e),limits);
        if (vertices == 0) {
            if (!meshes.empty()) Fail("Empty native leaf has nonempty BinMesh data.");
            for (const auto& extension : extensions) if (extension.type == 0x510) Fail("Empty native leaf unexpectedly contains native data.");
            continue;
        }
        if (meshes.empty()) Fail("Populated native leaf has no display-list descriptors.");
        ++result.populated_sector_count;
        Native(One(extensions,0x510),meshes,materialBase,uvSets,result,limits,hasBounds);
    }
    if (result.plane_count != declaredPlanes || result.sector_count != declaredSectors || sourceTriangles != result.declared_triangles || sourceVertices != result.declared_vertices)
        Fail("Native world traversed counts disagree with its header.");
    if (!hasBounds || result.model.indices.empty()) Fail("Native world contains no supported nondegenerate triangles.");
    result.ok = true; return result;
}
} // namespace

DecodeResult DecodeMemory(const std::uint8_t* bytes, std::size_t size, Limits limits)
{
    try { if (!bytes || size == 0 || size > limits.max_file_bytes) Fail("Native world input is empty or exceeds its byte budget."); return Decode({bytes,size},limits); }
    catch (const std::exception& error) { DecodeResult result; result.error = error.what(); return result; }
}
DecodeResult DecodeFile(const std::filesystem::path& path, Limits limits)
{
    try {
        std::error_code error; const auto size = std::filesystem::file_size(path,error);
        if (error || size == 0 || size > limits.max_file_bytes || size > (std::numeric_limits<std::size_t>::max)()) Fail("Native world file is absent, empty or exceeds its byte budget.");
        std::ifstream file(path,std::ios::binary); if (!file) Fail("Native world file could not be opened.");
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size)); file.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(bytes.size()));
        if (!file || file.gcount() != static_cast<std::streamsize>(bytes.size()) || file.peek() != std::char_traits<char>::eof()) Fail("Native world file changed or could not be read completely.");
        return DecodeMemory(bytes.data(),bytes.size(),limits);
    } catch (const std::exception& error) { DecodeResult result; result.error = error.what(); return result; }
}
} // namespace port::native_world
