#include "port/model.hpp"
#include "port/character_model.hpp"
#include "port/character_hierarchy.hpp"
#include "port/character_skin.hpp"
#include "port/resource_stream.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace port::model {
struct CharacterRig {
    struct Part {
        std::vector<Position> positions;
        std::shared_ptr<const character::Skin> skin;
        std::uint32_t frame;
    };
    character::Hierarchy hierarchy;
    std::vector<PoseMatrix> local;
    std::vector<std::int32_t> parents, frame_bones;
    std::vector<std::uint32_t> frame_order;
    std::vector<Part> parts;
};
namespace {
struct View { const std::uint8_t* data; std::size_t size; };
struct Chunk { std::uint32_t type, version; View body; };
using Matrix = std::array<float, 12>; // basis rows right/up/at, then translation
struct Frame { Matrix local{}, world{}; std::int32_t parent = -1; bool follows_bone = false; };
struct Triangle { std::array<std::uint32_t, 3> vertices; std::uint32_t material; };
struct Geometry { std::vector<Vertex> vertices; std::vector<Triangle> triangles; std::vector<Material> materials; bool has_uv = false; std::shared_ptr<const character::Skin> skin; };
struct Atomic { std::uint32_t frame, geometry, flags; };

[[noreturn]] void Fail(const char* message) { throw std::runtime_error(message); }
std::uint32_t U32(const std::uint8_t* p)
{
    return p[0] | (static_cast<std::uint32_t>(p[1]) << 8) |
        (static_cast<std::uint32_t>(p[2]) << 16) | (static_cast<std::uint32_t>(p[3]) << 24);
}
std::int32_t I32(const std::uint8_t* p)
{
    const auto value = U32(p);
    std::int32_t result;
    std::memcpy(&result, &value, sizeof(result));
    return result;
}
std::uint32_t U16(const std::uint8_t* p) { return p[0] | (static_cast<std::uint32_t>(p[1]) << 8); }
float F32(const std::uint8_t* p)
{
    const auto word = U32(p);
    float result;
    std::memcpy(&result, &word, sizeof(result));
    if (!std::isfinite(result)) Fail("Model contains a non-finite numeric value.");
    return result;
}
struct Reader {
    View view; std::size_t offset = 0;
    const std::uint8_t* Take(std::size_t count) {
        if (count > view.size - offset) Fail("Model structure is truncated.");
        const auto* data = view.data + offset; offset += count; return data;
    }
    std::uint32_t Word() { return U32(Take(4)); }
    float Float() { return F32(Take(4)); }
    void Finish() const { if (offset != view.size) Fail("Model structure has an unsupported trailing layout."); }
};
bool Version(std::uint32_t version) { return version >= 0x31000 && version <= 0x35000; }
std::vector<Chunk> Children(View view, Limits limits)
{
    const auto inspected = resource::InspectMemory(view.data, view.size, {limits.max_file_bytes, 65536});
    if (!inspected.ok) throw std::runtime_error(inspected.error);
    std::vector<Chunk> chunks;
    chunks.reserve(inspected.chunks.size());
    for (const auto& source : inspected.chunks) {
        if (!Version(source.version)) Fail("Model chunk version is unsupported.");
        chunks.push_back({source.type, source.version,
            {view.data + static_cast<std::size_t>(source.header_offset) + 12, source.payload_size}});
    }
    return chunks;
}
const Chunk& One(const std::vector<Chunk>& chunks, std::uint32_t type)
{
    const Chunk* found = nullptr;
    for (const auto& chunk : chunks) if (chunk.type == type) {
        if (found) Fail("Model contains a duplicate required chunk.");
        found = &chunk;
    }
    if (!found) Fail("Model is missing a required chunk.");
    return *found;
}
void Allowed(const std::vector<Chunk>& chunks, std::initializer_list<std::uint32_t> kinds)
{
    for (const auto& chunk : chunks)
        if (std::find(kinds.begin(), kinds.end(), chunk.type) == kinds.end()) Fail("Model contains an unsupported structural chunk.");
}
std::string String(View view)
{
    if (view.size == 0 || view.size > 256) Fail("Model texture name size is unsupported.");
    const auto* end = static_cast<const std::uint8_t*>(std::memchr(view.data, 0, view.size));
    if (!end) Fail("Model texture name is not terminated.");
    return std::string(reinterpret_cast<const char*>(view.data), static_cast<std::size_t>(end - view.data));
}
Matrix Product(const Matrix& a, const Matrix& b)
{
    Matrix result{};
    for (std::size_t row = 0; row < 4; ++row) for (std::size_t column = 0; column < 3; ++column) {
        double value = row == 3 ? b[9 + column] : 0.0;
        for (std::size_t inner = 0; inner < 3; ++inner)
            value += static_cast<double>(a[row * 3 + inner]) * b[inner * 3 + column];
        result[row * 3 + column] = static_cast<float>(value);
        if (!std::isfinite(result[row * 3 + column])) Fail("Model frame composition overflowed.");
    }
    return result;
}
std::array<float, 3> Transform(const std::array<float, 3>& point, const Matrix& matrix)
{
    std::array<float, 3> result{};
    for (std::size_t column = 0; column < 3; ++column) {
        double value = matrix[9 + column];
        for (std::size_t inner = 0; inner < 3; ++inner) value += static_cast<double>(point[inner]) * matrix[inner * 3 + column];
        result[column] = static_cast<float>(value);
        if (!std::isfinite(result[column])) Fail("Model transformed position overflowed.");
    }
    return result;
}
std::vector<Frame> Frames(const Chunk& container, Limits limits, CharacterRig* rig)
{
    const auto chunks = Children(container.body, limits);
    Allowed(chunks, {1, 3});
    Reader reader{One(chunks, 1).body};
    const auto count = reader.Word();
    if (count == 0 || count > limits.max_frames || count > 65536) Fail("Model frame count exceeds the supported range.");
    if (reader.view.size != 4ull + static_cast<std::uint64_t>(count) * 56) Fail("Model frame list size disagrees with its count.");
    if (chunks.size() != static_cast<std::size_t>(count) + 1) Fail("Model requires one extension per frame.");
    std::vector<Frame> frames(count);
    for (auto& frame : frames) {
        for (auto& value : frame.local) value = reader.Float();
        frame.parent = I32(reader.Take(4));
        reader.Take(4); // serialized matrix flags do not change the explicit basis
        if (frame.parent < -1 || (frame.parent >= 0 && static_cast<std::size_t>(frame.parent) >= frames.size())) Fail("Model frame parent is outside the frame list.");
    }
    reader.Finish();
    if (rig) {
        if (chunks.front().type != 1) Fail("Character frame extensions must follow the frame list.");
        std::vector<character::FrameTag> tags(count);
        for (std::size_t i = 0; i < frames.size(); ++i) {
            rig->parents.push_back(frames[i].parent);
            rig->local.push_back(frames[i].local);
            const auto& ext = chunks[i + 1].body;
            if (!ext.size) continue;
            bool tagged = false;
            for (const auto& plugin : Children(ext, limits)) if (plugin.type == 0x11e) {
                if (tagged) Fail("Duplicate character frame hierarchy tag.");
                tags[i] = character::ParseFrameTag(plugin.body.data, plugin.body.size);
                tagged = true;
            }
        }
        rig->hierarchy = character::ResolveHierarchy(rig->parents, tags);
        rig->frame_bones.assign(count, -1);
        for (std::size_t bone = 0; bone < rig->hierarchy.frames.size(); ++bone)
            rig->frame_bones[rig->hierarchy.frames[bone]] = static_cast<std::int32_t>(bone);
    }
    std::vector<std::uint8_t> state(count, 0);
    for (std::size_t initial = 0; initial < frames.size(); ++initial) {
        if (state[initial] == 2) continue;
        std::vector<std::size_t> path;
        std::size_t current = initial;
        for (;;) {
            if (state[current] == 2) break;
            if (state[current] == 1) Fail("Model frame hierarchy contains a cycle.");
            state[current] = 1; path.push_back(current);
            if (frames[current].parent == -1) break;
            current = static_cast<std::size_t>(frames[current].parent);
        }
        for (auto item = path.rbegin(); item != path.rend(); ++item) {
            auto& frame = frames[*item];
            frame.world = frame.parent == -1 ? frame.local : Product(frame.local, frames[static_cast<std::size_t>(frame.parent)].world);
            state[*item] = 2;
            if (rig) {
                frame.follows_bone = rig->frame_bones[*item] >= 0 ||
                    (frame.parent >= 0 && frames[frame.parent].follows_bone);
                rig->frame_order.push_back(static_cast<std::uint32_t>(*item));
            }
        }
    }
    return frames;
}
Material ReadMaterial(const Chunk& container, Limits limits)
{
    const auto chunks = Children(container.body, limits);
    Allowed(chunks, {1, 6, 3});
    const auto& structure = One(chunks, 1);
    Reader reader{structure.body};
    reader.Word();
    Material material;
    const auto* color = reader.Take(4);
    std::copy(color, color + 4, material.color.begin());
    reader.Word();
    const bool textured = reader.Word() != 0;
    if (structure.version > 0x30400) for (int property = 0; property < 3; ++property) reader.Float();
    reader.Finish();
    const auto textures = static_cast<std::size_t>(std::count_if(chunks.begin(), chunks.end(), [](const Chunk& chunk) { return chunk.type == 6; }));
    if (textured != (textures == 1) || textures > 1) Fail("Model material texture flag disagrees with its chunks.");
    if (textured) {
        const auto texture = Children(One(chunks, 6).body, limits);
        Allowed(texture, {1, 2, 3});
        Reader settings{One(texture, 1).body};
        material.filter_addressing = settings.Word(); settings.Finish();
        std::vector<View> names;
        for (const auto& chunk : texture) if (chunk.type == 2) names.push_back(chunk.body);
        if (names.size() != 2) Fail("Model texture reference requires a name and mask name.");
        material.texture_name = String(names[0]); material.mask_name = String(names[1]);
        if (material.texture_name.empty()) Fail("Model textured material has an empty name.");
    }
    return material;
}
std::vector<Material> Materials(const Chunk& container, Limits limits)
{
    const auto chunks = Children(container.body, limits);
    Allowed(chunks, {1, 7});
    Reader reader{One(chunks, 1).body};
    const auto count = reader.Word();
    if (count == 0 || count > limits.max_materials || count > 65536) Fail("Model material count exceeds the supported range.");
    if (reader.view.size != 4ull + static_cast<std::uint64_t>(count) * 4) Fail("Model material list size disagrees with its count.");
    std::vector<const Chunk*> newMaterials;
    for (const auto& chunk : chunks) if (chunk.type == 7) newMaterials.push_back(&chunk);
    std::size_t next = 0;
    std::vector<Material> result;
    result.reserve(count);
    for (std::uint32_t index = 0; index < count; ++index) {
        const auto previous = I32(reader.Take(4));
        if (previous == -1) {
            if (next == newMaterials.size()) Fail("Model material list has too few material chunks.");
            result.push_back(ReadMaterial(*newMaterials[next++], limits));
        } else {
            if (previous < 0 || static_cast<std::size_t>(previous) >= result.size()) Fail("Model material reuse index is invalid.");
            result.push_back(result[static_cast<std::size_t>(previous)]);
        }
    }
    if (next != newMaterials.size()) Fail("Model material list has extra material chunks.");
    return result;
}
Geometry ReadGeometry(const Chunk& container, Limits limits, const CharacterRig* rig)
{
    const auto chunks = Children(container.body, limits);
    Allowed(chunks, {1, 8, 3});
    const auto& structure = One(chunks, 1);
    Reader reader{structure.body};
    const auto flags = reader.Word(), triangleCount = reader.Word(), vertexCount = reader.Word(), morphCount = reader.Word();
    if (flags & 0x01000000u) Fail("Native GX model geometry is not implemented.");
    if (morphCount != 1) Fail("Only one static model morph target is implemented.");
    if (vertexCount == 0 || vertexCount > limits.max_vertices || triangleCount == 0 || triangleCount > limits.max_triangles)
        Fail("Model geometry counts exceed the supported range.");
    std::uint32_t uvSets = (flags >> 16) & 0xff;
    if (uvSets == 0) uvSets = (flags & 4) ? 1u : ((flags & 0x80) ? 2u : 0u);
    if (uvSets > 1) Fail("Only one model texture-coordinate set is implemented.");
    if (structure.version < 0x34000) for (int property = 0; property < 3; ++property) reader.Float();
    // Exact byte budgets are checked before allocating count-sized arrays.
    const std::uint64_t minimum = static_cast<std::uint64_t>(vertexCount) * ((flags & 8 ? 4u : 0u) + uvSets * 8u + 12u) +
        static_cast<std::uint64_t>(triangleCount) * 8 + 24;
    if (minimum > reader.view.size - reader.offset) Fail("Model geometry arrays exceed their struct.");
    Geometry geometry;
    geometry.vertices.resize(vertexCount); geometry.triangles.resize(triangleCount); geometry.has_uv = uvSets != 0;
    if (flags & 8) for (auto& vertex : geometry.vertices) {
        const auto* color = reader.Take(4);
        for (std::size_t channel = 0; channel < 4; ++channel) vertex.color[channel] = color[channel] / 255.0f;
    }
    if (uvSets) for (auto& vertex : geometry.vertices) for (auto& coordinate : vertex.uv) coordinate = reader.Float();
    for (auto& triangle : geometry.triangles) {
        const auto* words = reader.Take(8);
        triangle.vertices = {U16(words + 2), U16(words), U16(words + 6)};
        triangle.material = U16(words + 4);
        for (const auto vertex : triangle.vertices) if (vertex >= vertexCount) Fail("Model triangle vertex index is invalid.");
    }
    for (int sphereValue = 0; sphereValue < 4; ++sphereValue) reader.Float();
    const auto hasPositions = reader.Word(), hasNormals = reader.Word();
    if (hasPositions != 1 || hasNormals > 1) Fail("Model static morph arrays have unsupported presence flags.");
    for (auto& vertex : geometry.vertices) for (auto& coordinate : vertex.position) coordinate = reader.Float();
    if (hasNormals) for (std::uint32_t vertex = 0; vertex < vertexCount; ++vertex) for (int component = 0; component < 3; ++component) reader.Float();
    reader.Finish();
    geometry.materials = Materials(One(chunks, 8), limits);
    for (const auto& triangle : geometry.triangles) if (triangle.material >= geometry.materials.size()) Fail("Model triangle material index is invalid.");
    for (const auto& material : geometry.materials) if (!material.texture_name.empty() && !geometry.has_uv) Fail("Model textured geometry has no UV set.");
    for (const auto& extension : chunks) if (extension.type == 3 && extension.body.size != 0) {
        const auto plugins = Children(extension.body, limits);
        for (const auto& plugin : plugins) if (plugin.type == 0x116) {
            if (!rig) Fail("Skinned geometry requires a character animation.");
            if (geometry.skin) Fail("Character geometry has duplicate skins.");
            geometry.skin = std::make_shared<character::Skin>(
                character::ParseSkin(plugin.body.data, plugin.body.size, vertexCount));
            if (geometry.skin->inverse_bind.size() != rig->hierarchy.frames.size())
                Fail("Character skin and skeleton bone counts differ.");
        }
    }
    return geometry;
}
Model DecodeClump(View input, Limits limits, CharacterRig* rig)
{
    if (limits.max_vertices == 0 || limits.max_triangles == 0 || limits.max_materials == 0 || limits.max_atomics == 0)
        Fail("Model limits must be nonzero.");
    const auto top = Children(input, limits);
    if (top.size() != 1 || top[0].type != 0x10) Fail("Expected one RenderWare clump.");
    const auto clump = Children(top[0].body, limits);
    Allowed(clump, {1, 0xe, 0x1a, 0x14, 3});
    Reader header{One(clump, 1).body};
    const auto atomicCount = header.Word();
    if (header.view.size == 12) { if (header.Word() != 0 || header.Word() != 0) Fail("Model clump lights/cameras are not implemented."); }
    header.Finish();
    if (atomicCount == 0 || atomicCount > limits.max_atomics || atomicCount > 65536) Fail("Model atomic count exceeds the supported range.");
    const auto frames = Frames(One(clump, 0xe), limits, rig);
    const auto geometryChunks = Children(One(clump, 0x1a).body, limits);
    Allowed(geometryChunks, {1, 0xf});
    Reader geometryHeader{One(geometryChunks, 1).body};
    const auto geometryCount = geometryHeader.Word(); geometryHeader.Finish();
    if (geometryCount == 0 || geometryCount > limits.max_geometries || geometryCount > 65536) Fail("Model geometry count exceeds the supported range.");
    std::vector<Geometry> geometries;
    std::size_t vertices = 0, triangles = 0, materials = 0;
    for (const auto& chunk : geometryChunks) if (chunk.type == 0xf) {
        if (geometries.size() >= geometryCount) Fail("Model has extra geometry chunks.");
        auto geometry = ReadGeometry(chunk, limits, rig);
        if (geometry.vertices.size() > limits.max_vertices - vertices || geometry.triangles.size() > limits.max_triangles - triangles ||
            geometry.materials.size() > limits.max_materials - materials) Fail("Model aggregate geometry counts exceed their limits.");
        vertices += geometry.vertices.size(); triangles += geometry.triangles.size(); materials += geometry.materials.size();
        geometries.push_back(std::move(geometry));
    }
    if (geometries.size() != geometryCount) Fail("Model geometry count disagrees with its chunks.");
    std::vector<Atomic> atomics;
    for (const auto& chunk : clump) if (chunk.type == 0x14) {
        const auto children = Children(chunk.body, limits);
        Allowed(children, {1, 3});
        Reader reader{One(children, 1).body};
        Atomic atomic{reader.Word(), reader.Word(), reader.Word()}; reader.Word(); reader.Finish();
        if (atomic.frame >= frames.size() || atomic.geometry >= geometries.size()) Fail("Model atomic frame/geometry index is invalid.");
        atomics.push_back(atomic);
        if (atomics.size() > atomicCount) Fail("Model has extra atomic chunks.");
    }
    if (atomics.size() != atomicCount) Fail("Model atomic count disagrees with its chunks.");
    Model result;
    result.frame_count = static_cast<std::uint32_t>(frames.size()); result.geometry_count = geometryCount; result.atomic_count = atomicCount;
    bool hasBounds = false;
    bool hasAnimatedPart = false;
    for (const auto& atomic : atomics) {
        if (!(atomic.flags & 4)) continue; // RenderWare render-enable bit; no invisible atomic is fabricated.
        const auto& geometry = geometries[atomic.geometry];
        if (geometry.vertices.size() > limits.max_vertices - result.vertices.size() ||
            geometry.triangles.size() > limits.max_triangles - result.indices.size() / 3 ||
            geometry.materials.size() > limits.max_materials - result.materials.size()) Fail("Model instance expansion exceeds its output budget.");
        const auto baseVertex = static_cast<std::uint32_t>(result.vertices.size());
        const auto baseMaterial = static_cast<std::uint32_t>(result.materials.size());
        if (rig) {
            if (geometry.skin || frames[atomic.frame].follows_bone) hasAnimatedPart = true;
            CharacterRig::Part part{{}, geometry.skin, atomic.frame};
            part.positions.reserve(geometry.vertices.size());
            for (const auto& vertex : geometry.vertices) part.positions.push_back(vertex.position);
            rig->parts.push_back(std::move(part));
        }
        for (const auto& source : geometry.vertices) {
            auto vertex = source; vertex.position = Transform(vertex.position, frames[atomic.frame].world);
            if (!hasBounds) { result.bounds_min = result.bounds_max = vertex.position; hasBounds = true; }
            for (std::size_t component = 0; component < 3; ++component) {
                result.bounds_min[component] = (std::min)(result.bounds_min[component], vertex.position[component]);
                result.bounds_max[component] = (std::max)(result.bounds_max[component], vertex.position[component]);
            }
            result.vertices.push_back(vertex);
        }
        std::vector<std::vector<std::uint32_t>> grouped(geometry.materials.size());
        for (const auto& triangle : geometry.triangles)
            for (const auto vertex : triangle.vertices) grouped[triangle.material].push_back(baseVertex + vertex);
        for (std::size_t material = 0; material < grouped.size(); ++material) if (!grouped[material].empty()) {
            result.meshes.push_back({static_cast<std::uint32_t>(result.indices.size()), static_cast<std::uint32_t>(grouped[material].size()), baseMaterial + static_cast<std::uint32_t>(material)});
            result.indices.insert(result.indices.end(), grouped[material].begin(), grouped[material].end());
        }
        result.materials.insert(result.materials.end(), geometry.materials.begin(), geometry.materials.end());
    }
    if (result.vertices.empty() || result.indices.empty()) Fail("Model has no render-enabled static triangles.");
    if (rig && !hasAnimatedPart) Fail("Character has no visible geometry attached to its skeleton.");
    return result;
}
} // namespace

DecodeResult DecodeDffMemory(const std::uint8_t* bytes, std::size_t size, Limits limits)
{
    try {
        if (!bytes || size == 0 || size > limits.max_file_bytes) return {false, {}, "Model input is empty or exceeds its byte limit."};
        return {true, DecodeClump({bytes, size}, limits, nullptr), {}};
    } catch (const std::exception& error) { return {false, {}, error.what()}; }
}
static std::vector<std::uint8_t> ReadDffFile(const std::filesystem::path& path, Limits limits)
{
    std::error_code error;
    const auto size = std::filesystem::file_size(path, error);
    if (error || size == 0 || size > limits.max_file_bytes || size > (std::numeric_limits<std::size_t>::max)())
        Fail("Model file is absent, empty or exceeds its byte limit.");
    std::ifstream file(path, std::ios::binary);
    if (!file) Fail("Model file could not be opened.");
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    if (!file || file.gcount() != static_cast<std::streamsize>(bytes.size()) || file.peek() != std::char_traits<char>::eof())
        Fail("Model file changed or could not be read completely.");
    return bytes;
}
DecodeResult DecodeDffFile(const std::filesystem::path& path, Limits limits)
{
    try {
        const auto bytes = ReadDffFile(path, limits);
        return DecodeDffMemory(bytes.data(), bytes.size(), limits);
    } catch (const std::exception& error) { return {false, {}, error.what()}; }
}

CharacterModel CharacterModel::Decode(const std::uint8_t* bytes, std::size_t size, Limits limits)
{
    if (!bytes || !size || size > limits.max_file_bytes) Fail("Invalid character DFF byte count.");
    auto rig = std::make_shared<CharacterRig>();
    CharacterModel character(rig);
    character.bind_model = DecodeClump({bytes, size}, limits, rig.get());
    return character;
}
CharacterModel CharacterModel::Load(const std::filesystem::path& path, Limits limits)
{
    const auto bytes = ReadDffFile(path, limits);
    return Decode(bytes.data(), bytes.size(), limits);
}
std::size_t CharacterModel::BoneCount() const { return rig_->hierarchy.frames.size(); }

std::vector<Position> CharacterModel::Deform(const std::vector<PoseMatrix>& pose) const
{
    if (pose.size() != BoneCount()) Fail("Animation track count differs from character bone count.");
    const auto& rig = *rig_;
    std::vector<PoseMatrix> world(rig.local.size());
    for (const auto frame : rig.frame_order) {
        auto parent = rig.parents[frame];
        const auto bone = rig.frame_bones[frame];
        const auto& local = bone < 0 ? rig.local[frame] : pose[bone];
        if (bone >= 0 && rig.hierarchy.parents[bone] >= 0)
            parent = static_cast<std::int32_t>(rig.hierarchy.frames[rig.hierarchy.parents[bone]]);
        world[frame] = parent < 0 ? local : Product(local, world[parent]);
    }
    std::vector<Position> result;
    for (const auto& part : rig.parts) {
        if (!part.skin) {
            for (const auto& point : part.positions) result.push_back(Transform(point, world[part.frame]));
            continue;
        }
        const auto& skin = *part.skin;
        std::vector<PoseMatrix> matrices(BoneCount());
        for (std::size_t bone = 0; bone < matrices.size(); ++bone)
            matrices[bone] = Product(skin.inverse_bind[bone], world[rig.hierarchy.frames[bone]]);
        for (std::size_t vertex = 0; vertex < part.positions.size(); ++vertex) {
            const auto& influence = skin.influences[vertex];
            Position blended{};
            for (std::size_t lane = 0; lane < influence.weights.size(); ++lane) {
                const auto weight = influence.weights[lane];
                if (weight == 0) continue;
                const auto point = Transform(part.positions[vertex], matrices[influence.bones[lane]]);
                for (std::size_t axis = 0; axis < 3; ++axis) blended[axis] += weight * point[axis];
            }
            for (const auto value : blended) if (!std::isfinite(value)) Fail("Character skin blend overflowed.");
            result.push_back(blended);
        }
    }
    return result;
}
} // namespace port::model
