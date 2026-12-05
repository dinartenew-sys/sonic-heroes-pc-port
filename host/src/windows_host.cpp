#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <dxgi.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <exception>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <unordered_map>
#include <vector>

// The bridge preserves the host's NULL macro around the reconstructed header.
#include "port/math_bridge.hpp"
#include "port/image_pool.hpp"
#include "port/model.hpp"
#include "port/character_model.hpp"
#include "port/character_animation.hpp"
#include "port/team_assets.hpp"
#include "port/collision.hpp"
#include "port/resource_stream.hpp"
#include "port/scene.hpp"
#include "port/stage_session.hpp"
#include "port/stage_ground.hpp"
#include "port/texture.hpp"
#include "port/world.hpp"
#include "port/native_world.hpp"
#include "port/preview_input.hpp"
#include "port/xinput.hpp"

namespace {
using Microsoft::WRL::ComPtr;

struct Vertex {
    float position[3];
    float color[3];
};
static_assert(sizeof(Vertex) == 24, "Diagnostic vertex layout");

struct StageMeshVertex {
    // The shader reads parameters.z as the mesh type. Springs use xy for
    // cosine/sine, and switches for the moving corner flag and plate shade.
    std::array<float,3> position, color, parameters;
};

struct StageInstance {
    std::array<float,3> position, right, up, at;
    // Ring sine/cosine, spring horizontal/vertical scale, or switch height.
    std::array<float,2> parameters;
    std::array<float,3> color;
};
static_assert(sizeof(StageMeshVertex) == 36 && sizeof(StageInstance) == 68, "Stage instance layout");

struct StageMesh {
    ComPtr<ID3D11Buffer> vertices, instances;
    UINT vertexCount = 0, instanceCount = 0, instanceCapacity = 0;
};

constexpr float kBackground[4] = {0.035f, 0.055f, 0.09f, 1.0f};
constexpr std::array<RwV3d, 8> kCube = {{
    {-1.0f,-1.0f,-1.0f}, {1.0f,-1.0f,-1.0f}, {1.0f,1.0f,-1.0f}, {-1.0f,1.0f,-1.0f},
    {-1.0f,-1.0f,1.0f}, {1.0f,-1.0f,1.0f}, {1.0f,1.0f,1.0f}, {-1.0f,1.0f,1.0f}
}};
constexpr std::array<std::uint16_t, 36> kIndices = {{
    0,2,1, 0,3,2, 4,5,6, 4,6,7, 0,1,5, 0,5,4,
    3,7,6, 3,6,2, 0,4,7, 0,7,3, 1,2,6, 1,6,5
}};

std::string HResultText(HRESULT value) {
    std::ostringstream out;
    out << "HRESULT 0x" << std::hex << static_cast<unsigned long>(value);
    return out.str();
}
void Check(HRESULT value, const char* operation) {
    if (FAILED(value)) throw std::runtime_error(std::string(operation) + ": " + HResultText(value));
}
std::string Utf8(const wchar_t* value) {
    const int count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1, nullptr, 0, nullptr, nullptr);
    if (count <= 0) throw std::runtime_error("Converting adapter name to UTF-8 failed");
    std::vector<char> bytes(static_cast<std::size_t>(count));
    if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, -1, bytes.data(), count, nullptr, nullptr))
        throw std::runtime_error("Converting adapter name to UTF-8 failed");
    return bytes.data();
}
std::string JsonString(const std::string& value) {
    std::ostringstream out;
    out << '"';
    for (unsigned char c : value) {
        if (c == '"') out << "\\\"";
        else if (c == '\\') out << "\\\\";
        else if (c == '\n') out << "\\n";
        else if (c == '\r') out << "\\r";
        else if (c == '\t') out << "\\t";
        else if (c < 32) {
            const char digits[] = "0123456789abcdef";
            out << "\\u00" << digits[c >> 4] << digits[c & 15];
        } else out << static_cast<char>(c);
    }
    return out.str() + '"';
}

enum class TeamClip { Idle, Move, ForwardJump, SpeedDash, PowerStrike, Flight, CarriedFlight };
const char* TeamClipName(TeamClip clip) {
    switch (clip) {
        case TeamClip::Idle: return "idle";
        case TeamClip::Move: return "move";
        case TeamClip::ForwardJump: return "forward_jump";
        case TeamClip::SpeedDash: return "speed_dash";
        case TeamClip::PowerStrike: return "power_strike";
        case TeamClip::Flight: return "flight";
        case TeamClip::CarriedFlight: return "carried_flight";
    }
    throw std::logic_error("Unknown team animation");
}

struct Report {
    bool passed = false;
    bool software = false;
    unsigned int featureLevel = 0;
    unsigned int width = 0, height = 0;
    unsigned int frames = 0;
    std::uint64_t stageTickMicroseconds = 0;
    std::string teamInput;
    std::optional<std::size_t> cameraChangedPixels;
    std::size_t groundTriangles = 0;
    std::optional<std::size_t> groundPixels;
    std::optional<std::size_t> solidPixels;
    std::vector<port::stage_solids::Body> solids;
    std::array<std::uint64_t, 3> teamMoveTicks{}, teamIdleTicks{}, teamJumpClipTicks{}, teamSamples{};
    std::array<std::uint64_t, 3> teamActionClipTicks{}, teamCarryClipTicks{};
    std::array<TeamClip, 3> teamClips{};
    std::array<float, 3> teamClipSeconds{};
    std::optional<port::stage_session::SummaryData> stage;
    std::optional<std::size_t> springPixels, springDeformedPixels;
    std::optional<std::size_t> switchPixels;
    std::optional<std::size_t> ringPixels, ringHudPixels;
    std::optional<std::size_t> targetPixels;
    std::size_t coloredPixels = 0, changedPixels = 0;
    bool hasTexture = false;
    unsigned int textureWidth = 0, textureHeight = 0, textureFormat = 0;
    std::size_t comparedPixels = 0, mismatchedPixels = 0, transparentPixels = 0;
    std::string textureName;
    bool hasModel = false;
    std::size_t modelVertices = 0, modelTriangles = 0, modelMeshes = 0;
    std::size_t texturedMaterials = 0, textureEffectPixels = 0, verifiedTextureBytes = 0;
    std::size_t uniqueTextureUploads = 0, textureBindings = 0;
    unsigned int modelFrames = 0, modelGeometries = 0, modelAtomics = 0;
    std::size_t animationBones = 0, animationTracks = 0, animationMovedVertices = 0;
    unsigned int animationSampledFrames = 0;
    float animationDuration = 0, animationFinalSeconds = 0;
    std::size_t animationChangedPixels = 0, animationPixelsCompared = 0;
    std::vector<std::string> modelTextureNames;
    bool hasScene = false;
    std::size_t sceneObjects = 0;
    std::size_t sceneModels = 0, sceneWorlds = 0, sceneNativeWorlds = 0;
    std::vector<std::string> sceneObjectNames;
    std::vector<std::size_t> objectContributionPixels;
    bool hasWorld = false;
    bool nativeWorld = false;
    std::size_t worldSectors = 0, worldPlanes = 0, worldMaterials = 0;
    unsigned int worldFlags = 0;
    std::array<float, 3> worldInverseOrigin{};
    bool hasCollision = false;
    std::size_t collisionPositions = 0, collisionPolygons = 0, collisionNodes = 0;
    std::size_t collisionReferenceOccurrences = 0, collisionReferencedPolygons = 0;
    unsigned int collisionHeaderMaxDepth = 0, collisionDeepestNode = 0;
    std::array<float, 3> collisionBoundsMin{}, collisionBoundsMax{};
    float cameraPitch = -4500, cameraPanX = 0, cameraPanY = 0, cameraDistance = 3.2f;
    std::string adapter;
    std::string error;
    std::vector<std::string> checks;
};
void MakeParent(const std::filesystem::path& path) {
    if (path.has_parent_path()) std::filesystem::create_directories(path.parent_path());
}
void WriteReport(const std::filesystem::path& path, const Report& report) {
    if (path.empty()) return;
    MakeParent(path);
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("Opening JSON report failed");
    out << "{\n  \"milestone\": " << JsonString(!report.teamInput.empty() ?
            "Story team movement and animated formations in the native stage task loop" : report.animationSampledFrames ?
            (report.stage ? "Animated character in the native stage task frame loop" :
                            "Animated character in the Windows D3D11 preview") : report.stage ?
            "Native stage task frames using the team start locator and SET generator" : report.hasCollision ?
            "Static collision triangle diagnostic in D3D11; no original collision behavior or gameplay" : report.hasWorld ?
            "Static GameCube BSP world-chunk geometry and textured D3D11 display; no level boot" : report.hasScene ?
            "Authored multiobject scene with GameCube static assets; no game stage boot" : report.hasModel ?
            "Static GameCube model geometry and textured D3D11 display; no game boot" : report.hasTexture ?
            "GameCube texture decoding and native D3D11 display; no game boot" :
            "Windows matrix and D3D11 bootstrap; no game content") << ",\n"
        << "  \"passed\": " << (report.passed ? "true" : "false") << ",\n"
        << "  \"software_renderer\": " << (report.software ? "true" : "false") << ",\n"
        << "  \"adapter\": " << JsonString(report.adapter) << ",\n"
        << "  \"feature_level\": " << report.featureLevel << ",\n"
        << "  \"width\": " << report.width << ",\n  \"height\": " << report.height << ",\n"
        << "  \"frames\": " << report.frames << ",\n";
    if (report.stage) {
        const auto& s = *report.stage;
        // Preserve sub-unit motion at distant stage positions in diagnostics.
        const auto precision = out.precision(std::numeric_limits<float>::max_digits10);
        if (s.camera) {
            const auto& camera = *s.camera;
            out << "  \"team_camera\": {\"eye\":[" << camera.eye.x << ',' << camera.eye.y << ',' << camera.eye.z
                << "],\"look\":[" << camera.look.x << ',' << camera.look.y << ',' << camera.look.z
                << "],\"focus\":[" << camera.focus.x << ',' << camera.focus.y << ',' << camera.focus.z
                << "],\"leader\":" << +camera.leader << ",\"ticks\":" << camera.updates
                << ",\"obstruction_polygon\":";
            if (camera.obstruction_polygon) out << *camera.obstruction_polygon; else out << "null";
            out << ",\"view_changed_pixels\":";
            if (report.cameraChangedPixels) out << *report.cameraChangedPixels; else out << "null";
            out << "},\n";
        }
        if (!report.teamInput.empty()) {
            const auto& formation = s.formation;
            out << "  \"team_control\": {\"input_mode\":" << JsonString(report.teamInput)
                << ",\"leader\":" << +formation.leader << ",\"switch_count\":" << formation.switches
                << ",\"switch_transition\":" << +formation.switch_transition
                << ",\"yaw\":" << formation.yaw << ",\"member_names\":[";
            for (std::size_t i = 0; i < 3; ++i) out << (i ? "," : "") << JsonString(report.sceneObjectNames.at(i));
            out << "],\"member_positions\":[";
            for (std::size_t i = 0; i < 3; ++i) {
                const auto& p = formation.positions[i];
                out << (i ? ",[" : "[") << p.x << ',' << p.y << ',' << p.z << ']';
            }
            out << "],\"move_ticks\":[" << report.teamMoveTicks[0] << ',' << report.teamMoveTicks[1] << ',' << report.teamMoveTicks[2]
                << "],\"idle_ticks\":[" << report.teamIdleTicks[0] << ',' << report.teamIdleTicks[1] << ',' << report.teamIdleTicks[2]
                << "],\"jump_clip_ticks\":[" << report.teamJumpClipTicks[0] << ',' << report.teamJumpClipTicks[1] << ',' << report.teamJumpClipTicks[2]
                << "],\"action_clip_ticks\":[" << report.teamActionClipTicks[0] << ',' << report.teamActionClipTicks[1] << ',' << report.teamActionClipTicks[2]
                << "],\"carry_clip_ticks\":[" << report.teamCarryClipTicks[0] << ',' << report.teamCarryClipTicks[1] << ',' << report.teamCarryClipTicks[2]
                << "],\"sample_frames\":[" << report.teamSamples[0] << ',' << report.teamSamples[1] << ',' << report.teamSamples[2]
                << "],\"final_clips\":[";
            for (std::size_t i = 0; i < 3; ++i) out << (i ? "," : "") << JsonString(TeamClipName(report.teamClips[i]));
            out << "],\"final_clip_seconds\":[" << report.teamClipSeconds[0] << ',' << report.teamClipSeconds[1]
                << ',' << report.teamClipSeconds[2] << "]},\n";
            out << "  \"team_action\": {\"name\":" << JsonString(port::stage_team::ActionName(formation.action))
                << ",\"character\":" << JsonString(port::stage_team::CharacterName(formation.characters[formation.leader]))
                << ",\"tick\":" << formation.action_tick << ",\"flight_remaining\":" << formation.flight_remaining
                << ",\"strike_active\":" << (formation.strike_active ? "true" : "false") << ",\"starts\":[";
            for (std::size_t i = 0; i < 3; ++i) out << (i ? "," : "") << formation.action_starts[i];
            out << "],\"ticks\":[";
            for (std::size_t i = 0; i < 3; ++i) out << (i ? "," : "") << formation.action_ticks[i];
            out << "]},\n";
            if (formation.terrain_enabled) {
                out << "  \"team_ground\": {\"source_triangles\":" << report.groundTriangles
                    << ",\"visible_pixels\":";
                if (report.groundPixels) out << *report.groundPixels; else out << "null";
                out << ",\"solid_visible_pixels\":";
                if (report.solidPixels) out << *report.solidPixels; else out << "null";
                out << ",\"solids\":[";
                for (std::size_t i=0;i<report.solids.size();++i) {
                    if (i) out << ',';
                    const auto& body=report.solids[i];
                    out << "{\"id\":" << body.id << ",\"position\":[" << body.current[0] << ','
                        << body.current[1] << ',' << body.current[2] << "]}";
                }
                out << ']';
                out << ",\"grounded\":[";
                for (std::size_t i = 0; i < 3; ++i)
                    out << (i ? "," : "") << (formation.grounded[i] ? "true" : "false");
                out << "],\"ground_polygon\":[";
                for (std::size_t i = 0; i < 3; ++i) {
                    if (i) out << ',';
                    if (formation.ground_polygon[i]) out << *formation.ground_polygon[i]; else out << "null";
                }
                out << "],\"solid\":[";
                for (std::size_t i=0;i<3;++i) {
                    if (i) out << ',';
                    if (!formation.ground_solid[i]) { out << "null"; continue; }
                    const auto& support=*formation.ground_solid[i];
                    out << "{\"id\":" << support.id << ",\"local\":[" << support.local[0] << ','
                        << support.local[1] << ',' << support.local[2] << "]}";
                }
                out << "],\"surface\":[";
                for (std::size_t i=0;i<3;++i) {
                    if (i) out << ',';
                    if (!formation.ground_surface[i]) { out << "null"; continue; }
                    const auto& surface = *formation.ground_surface[i];
                    out << "{\"attribute\":" << surface.attribute << ",\"group\":" << surface.group
                        << ",\"normal\":[" << surface.normal[0] << ',' << surface.normal[1] << ',' << surface.normal[2] << "]}";
                }
                out << "],\"vertical_speed\":[" << formation.vertical_speed[0] << ',' << formation.vertical_speed[1]
                    << ',' << formation.vertical_speed[2] << "],\"jumps\":" << formation.jumps
                    << ",\"landings\":" << formation.landings << ",\"carried_landings\":" << formation.carried_landings << ",\"rescues\":" << formation.rescues << ",\"airborne_ticks\":" << formation.airborne_ticks
                    << ",\"void_recoveries\":" << formation.void_recoveries << ",\"companion_jumps\":[";
                for (std::size_t i = 0; i < 3; ++i) out << (i ? "," : "") << formation.companion_jumps[i];
                out << "],\"pending_companion_jump\":[";
                for (std::size_t i = 0; i < 3; ++i)
                    out << (i ? "," : "") << (formation.pending_companion_jump[i] ? "true" : "false");
                out << "],\"wall_contacts\":[";
                for (std::size_t i = 0; i < 3; ++i) out << (i ? "," : "") << formation.wall_contacts[i];
                out << "],\"ceiling_contacts\":[";
                for (std::size_t i = 0; i < 3; ++i) out << (i ? "," : "") << formation.ceiling_contacts[i];
                out << "],\"body_limits\":" << formation.body_limits << ",\"body_overlap\":[";
                for (std::size_t i=0;i<3;++i) {
                    if (i) out << ',';
                    if (!formation.body_overlap[i]) { out << "null"; continue; }
                    const auto& overlap=*formation.body_overlap[i];
                    out << "{\"object\":" << overlap.id << ",\"depth\":" << overlap.hit.penetration
                        << ",\"normal\":[" << overlap.hit.normal[0] << ',' << overlap.hit.normal[1]
                        << ',' << overlap.hit.normal[2] << "]}";
                }
                out << "],\"body_overlap_ticks\":[";
                for (std::size_t i=0;i<3;++i) out << (i ? "," : "") << formation.body_overlap_ticks[i];
                out << "],\"body_recoveries\":[";
                for (std::size_t i=0;i<3;++i) out << (i ? "," : "") << formation.body_recoveries[i];
                out << "]},\n";
            }
        }
        if (s.target) {
            const auto& t = *s.target;
            out << "  \"stage_target\": {\"position\":[" << t.position[0] << ',' << t.position[1] << ',' << t.position[2]
                << "],\"broken\":" << (t.broken ? "true" : "false") << ",\"hit_frame\":" << t.hit_frame
                << ",\"visible_pixels\":";
            if (report.targetPixels) out << *report.targetPixels; else out << "null";
            out << "},\n";
        }
        if (s.formation.terrain_enabled) {
            out << "  \"stage_switches\": {\"visible_pixels\":";
            if (report.switchPixels) out << *report.switchPixels; else out << "null";
            out << ",\"live\":[";
            for (std::size_t i=0;i<s.switches.live.size();++i) {
                const auto& entry=s.switches.live[i]; const auto& v=entry.state;
                out << (i?",{":"{") << "\"slot\":" << entry.slot << ",\"group\":" << unsigned(entry.group)
                    << ",\"type\":" << v.parameters.type << ",\"state\":" << v.logic.state
                    << ",\"pressed\":" << (v.logic.pressed?"true":"false")
                    << ",\"visible\":" << (v.visible?"true":"false") << ",\"transitions\":" << v.transitions
                    << ",\"position\":[" << v.position[0] << ',' << v.position[1] << ',' << v.position[2] << "]}";
            }
            out << "]},\n";
            out << "  \"stage_goal\": {\"live\":[";
            for (std::size_t i = 0; i < s.goal.live.size(); ++i) {
                const auto& g = s.goal.live[i];
                out << (i ? ",{" : "{") << "\"slot\":" << g.slot << ",\"state\":" << unsigned(g.state)
                    << ",\"position\":[" << g.position[0] << ',' << g.position[1] << ',' << g.position[2] << "]}";
            }
            out << "],\"clear\":";
            if (s.clear) out << "{\"frame\":" << s.clear->frame << ",\"member\":" << s.clear->member
                             << ",\"rings\":" << s.clear->rings << ",\"slot\":" << s.clear->slot << '}';
            else out << "null";
            out << "},\n";
            out << "  \"stage_jump_panels\": {\"total_launches\":" << s.jump_panels.total_launches << ",\"live\":[";
            for (std::size_t i = 0; i < s.jump_panels.live.size(); ++i) {
                const auto& j = s.jump_panels.live[i];
                out << (i ? ",{" : "{") << "\"slot\":" << j.slot << ",\"launches\":" << j.state.launches
                    << ",\"position\":[" << j.state.position[0] << ',' << j.state.position[1] << ','
                    << j.state.position[2] << "]}";
            }
            out << "]},\n";
            out << "  \"stage_dash_panels\": {\"total_launches\":" << s.dash_panels.total_launches
                << ",\"member_dashes\":[" << s.formation.panel_dashes[0] << ',' << s.formation.panel_dashes[1] << ','
                << s.formation.panel_dashes[2] << "],\"live\":" << s.dash_panels.live.size() << "},\n";
            out << "  \"stage_dash_rings\": {\"total_launches\":" << s.dash_rings.total_launches
                << ",\"member_launches\":[" << s.formation.ring_launches[0] << ',' << s.formation.ring_launches[1]
                << ',' << s.formation.ring_launches[2] << "],\"live\":" << s.dash_rings.live.size() << "},\n";
            out << "  \"stage_cannons\": {\"total_catches\":" << s.cannons.total_catches
                << ",\"total_shots\":" << s.cannons.total_shots << ",\"live\":[";
            for (std::size_t i = 0; i < s.cannons.live.size(); ++i) {
                const auto& c = s.cannons.live[i];
                out << (i ? ",{" : "{") << "\"slot\":" << c.slot << ",\"phase\":" << unsigned(c.state.phase)
                    << ",\"catches\":" << c.state.catches << ",\"launches\":" << c.state.launches
                    << ",\"position\":[" << c.state.position[0] << ',' << c.state.position[1] << ','
                    << c.state.position[2] << "]}";
            }
            out << "]},\n";
            out << "  \"stage_balloons\": {\"total_bursts\":" << s.balloons.total_bursts
                << ",\"item_rings\":" << s.balloons.item_rings << ",\"items\":[";
            for (std::size_t i = 0; i < s.balloons.items.size(); ++i) out << (i ? "," : "") << s.balloons.items[i];
            out << "],\"live\":[";
            for (std::size_t i = 0; i < s.balloons.live.size(); ++i) {
                const auto& b = s.balloons.live[i];
                out << (i ? ",{" : "{") << "\"slot\":" << b.slot << ",\"item\":" << int(b.parameters.item)
                    << ",\"size\":" << b.parameters.size << ",\"position\":[" << b.position[0] << ','
                    << b.position[1] << ',' << b.position[2] << "]}";
            }
            out << "]},\n";
            out << "  \"stage_item_boxes\": {\"total_opened\":" << s.item_boxes.total_opened
                << ",\"item_rings\":" << s.item_boxes.item_rings << ",\"items\":[";
            for (std::size_t i = 0; i < s.item_boxes.items.size(); ++i) out << (i ? "," : "") << s.item_boxes.items[i];
            out << "],\"live\":" << s.item_boxes.live.size() << "},\n";
            out << "  \"stage_signals\": {\"steps\":" << s.signals.steps << ",\"live\":" << s.signals.live.size()
                << "},\n";
            out << "  \"stage_set_collisions\": {\"live\":" << s.set_collisions.live.size()
                << ",\"records\":" << s.volume_records << ",\"unmodelled_frames\":" << s.volume_unmodelled_frames
                << ",\"engine_overflow\":" << s.engine_overflow << "},\n";
            out << "  \"stage_enemies\": {\"live\":" << s.enemies.live.size() << ",\"total_defeats\":"
                << s.enemies.total_defeats << ",\"score\":" << s.enemies.score << ",\"touch_frames\":"
                << s.enemies.touch_frames << ",\"hurts\":" << s.hurts << ",\"rings_lost\":" << s.rings_lost
                << ",\"protection\":" << s.protection << "},\n";
            out << "  \"stage_object_solids\": {\"engine_records\":" << s.object_records << ",\"host_solids\":"
                << s.host_solids << ",\"host_overflow\":" << s.host_overflow << ",\"host_pushes\":" << s.host_pushes
                << "},\n";
            out << "  \"stage_form_gates\": {\"total_passes\":" << s.form_gates.total_passes << ",\"live\":[";
            for (std::size_t i = 0; i < s.form_gates.live.size(); ++i) {
                const auto& g = s.form_gates.live[i];
                out << (i ? ",{" : "{") << "\"slot\":" << g.slot << ",\"kind\":" << unsigned(g.parameters.kind)
                    << ",\"half_width\":" << (port::stage_form_gate::kBoxHalfX + g.parameters.width)
                    << ",\"passed\":" << (g.passed ? "true" : "false") << ",\"position\":[" << g.position[0] << ','
                    << g.position[1] << ',' << g.position[2] << "]}";
            }
            out << "]},\n";
            out << "  \"stage_breakables\": {\"total_breaks\":" << s.breakables.total_breaks
                << ",\"total_ended\":" << s.breakables.total_ended << ",\"score\":" << s.breakables.score
                << ",\"live\":[";
            for (std::size_t i = 0; i < s.breakables.live.size(); ++i) {
                const auto& w = s.breakables.live[i];
                out << (i ? ",{" : "{") << "\"slot\":" << w.slot << ",\"phase\":" << unsigned(w.phase)
                    << ",\"position\":[" << w.position[0] << ',' << w.position[1] << ',' << w.position[2] << "]}";
            }
            out << "]},\n";
            out << "  \"stage_checkpoints\": {\"live\":[";
            for (std::size_t i = 0; i < s.checkpoints.live.size(); ++i) {
                const auto& c = s.checkpoints.live[i];
                out << (i ? ",{" : "{") << "\"slot\":" << c.slot << ",\"state\":" << unsigned(c.state)
                    << ",\"position\":[" << c.position[0] << ',' << c.position[1] << ',' << c.position[2] << "]}";
            }
            out << "],\"passes\":" << s.checkpoints.passes << ",\"latest\":";
            if (const auto& l = s.checkpoints.latest)
                out << "{\"slot\":" << l->slot << ",\"member\":" << l->member << ",\"frame\":" << l->generator_frame
                    << ",\"yaw\":" << l->save.yaw << ",\"kind\":" << l->save.kind << ",\"position\":["
                    << l->save.position[0] << ',' << l->save.position[1] << ',' << l->save.position[2] << "]}";
            else out << "null";
            out << ",\"deaths\":" << s.deaths << ",\"restarts\":" << s.formation.restarts
                << ",\"death_polygons\":" << s.death_polygons << ",\"last_death\":";
            if (const auto& d = s.last_death)
                out << "{\"frame\":" << d->frame << ",\"member\":" << d->member << ",\"cause\":\""
                    << (d->cause == port::stage_session::DeathCause::Void ? "void"
                        : d->cause == port::stage_session::DeathCause::Enemy ? "enemy" : "surface")
                    << "\",\"polygon\":" << d->polygon << ",\"checkpoint\":"
                    << (d->checkpoint ? std::to_string(*d->checkpoint) : std::string("null")) << '}';
            else out << "null";
            out << "},\n";
            out << "  \"stage_rings\": {\"count\":" << s.rings.counter.rings
                << ",\"collected\":" << s.rings.counter.collected << ",\"member_collected\":[";
            for (unsigned i = 0; i < 3; ++i) out << (i ? "," : "") << s.rings.counter.members[i];
            out << "],\"visible_pixels\":";
            if (report.ringPixels) out << *report.ringPixels; else out << "null";
            out << ",\"hud_pixels\":";
            if (report.ringHudPixels) out << *report.ringHudPixels; else out << "null";
            out << ",\"live\":[";
            for (std::size_t i = 0; i < s.rings.live.size(); ++i) {
                const auto& ring = s.rings.live[i];
                out << (i ? ",{" : "{") << "\"slot\":" << ring.slot << ",\"index\":" << ring.index
                    << ",\"position\":[" << ring.position[0] << ',' << ring.position[1] << ',' << ring.position[2] << "]}";
            }
            out << "]},\n";
            out << "  \"stage_springs\": {\"total_launches\":" << s.springs.total_launches
                << ",\"visible_pixels\":";
            if (report.springPixels) out << *report.springPixels; else out << "null";
            out << ",\"deformed_pixels\":";
            if (report.springDeformedPixels) out << *report.springDeformedPixels; else out << "null";
            out << ",\"member_launches\":[";
            for (unsigned i = 0; i < 3; ++i) out << (i ? "," : "") << s.formation.spring_launches[i];
            out << "],\"no_control_ticks\":[";
            for (unsigned i = 0; i < 3; ++i) out << (i ? "," : "") << s.formation.spring_no_control[i];
            out << "],\"planar_velocity\":[";
            for (unsigned i = 0; i < 3; ++i) {
                const auto& v = s.formation.spring_planar_velocity[i];
                out << (i ? ",[" : "[") << v.x << ',' << v.z << ']';
            }
            out << "],\"airborne\":[";
            for (unsigned i = 0; i < 3; ++i) out << (i ? "," : "") << (s.formation.spring_airborne[i] ? "true" : "false");
            out << "],\"live\":[";
            for (std::size_t i = 0; i < s.springs.live.size(); ++i) {
                const auto& spring = s.springs.live[i];
                const auto& v = spring.state;
                out << (i ? ",{" : "{") << "\"slot\":" << spring.slot << ",\"position\":["
                    << v.position[0] << ',' << v.position[1] << ',' << v.position[2]
                    << "],\"angles\":[" << v.angles[0] << ',' << v.angles[1] << ',' << v.angles[2]
                    << "],\"axis\":[" << v.basis[1][0] << ',' << v.basis[1][1] << ',' << v.basis[1][2]
                    << "],\"scale_y\":" << v.scale_y << ",\"scale_xz\":" << v.scale_xz
                    << ",\"launches\":" << v.launches << ",\"cooldown\":["
                    << +v.cooldown[0] << ',' << +v.cooldown[1] << ',' << +v.cooldown[2] << "]}";
            }
            out << "]},\n";
        }
        out << "  \"stage\": {\"stage_id\":" << s.stage_id << ",\"team\":" << +s.team
            << ",\"frames\":" << s.frames << ",\"leader_history_head\":" << +s.leader_history_head
            << ",\"leader_position\":[" << s.leader_position.x << ',' << s.leader_position.y
            << ',' << s.leader_position.z << "],\"imported_slots\":" << s.imported_slots
            << ",\"requests\":" << s.requests << ",\"creations\":" << s.creations
            << ",\"retirements\":" << s.retirements << ",\"object_execs\":" << s.object_execs
            << ",\"live_objects\":" << s.live_objects << ",\"ccl_engine_frames\":" << s.ccl_engine_frames
            << ",\"shutdown_clean\":"
            << (s.shutdown_clean ? "true" : "false") << ",\"tick_elapsed_microseconds\":"
            << report.stageTickMicroseconds << "},\n";
        out.precision(precision);
    }
    out << "  \"colored_pixels\": " << report.coloredPixels << ",\n"
        << "  \"changed_pixels\": " << report.changedPixels << ",\n"
        << "  \"texture_name\": " << JsonString(report.textureName) << ",\n"
        << "  \"texture_format\": " << report.textureFormat << ",\n"
        << "  \"texture_width\": " << report.textureWidth << ",\n"
        << "  \"texture_height\": " << report.textureHeight << ",\n"
        << "  \"compared_pixels\": " << report.comparedPixels << ",\n"
        << "  \"mismatched_pixels\": " << report.mismatchedPixels << ",\n"
        << "  \"transparent_pixels\": " << report.transparentPixels << ",\n"
        << "  \"model_vertices\": " << report.modelVertices << ",\n"
        << "  \"model_triangles\": " << report.modelTriangles << ",\n"
        << "  \"model_meshes\": " << report.modelMeshes << ",\n"
        << "  \"model_frames\": " << report.modelFrames << ",\n"
        << "  \"model_geometries\": " << report.modelGeometries << ",\n"
        << "  \"model_atomics\": " << report.modelAtomics << ",\n"
        << "  \"animation_bones\": " << report.animationBones << ",\n"
        << "  \"animation_tracks\": " << report.animationTracks << ",\n"
        << "  \"animation_sampled_frames\": " << report.animationSampledFrames << ",\n"
        << "  \"animation_duration_seconds\": " << report.animationDuration << ",\n"
        << "  \"animation_final_seconds\": " << report.animationFinalSeconds << ",\n"
        << "  \"animation_moved_vertices\": " << report.animationMovedVertices << ",\n"
        << "  \"animation_changed_pixels\": " << report.animationChangedPixels << ",\n"
        << "  \"animation_pixels_compared\": " << report.animationPixelsCompared << ",\n"
        << "  \"textured_materials\": " << report.texturedMaterials << ",\n"
        << "  \"texture_effect_pixels\": " << report.textureEffectPixels << ",\n"
        << "  \"verified_texture_bytes\": " << report.verifiedTextureBytes << ",\n"
        << "  \"unique_texture_uploads\": " << report.uniqueTextureUploads << ",\n"
        << "  \"texture_bindings\": " << report.textureBindings << ",\n"
        << "  \"model_texture_names\": [";
    for (std::size_t i = 0; i < report.modelTextureNames.size(); ++i) {
        if (i) out << ',';
        out << JsonString(report.modelTextureNames[i]);
    }
    out << "],\n  \"scene_objects\": " << report.sceneObjects << ",\n"
        << "  \"scene_models\": " << report.sceneModels << ",\n"
        << "  \"scene_worlds\": " << report.sceneWorlds << ",\n"
        << "  \"scene_native_worlds\": " << report.sceneNativeWorlds << ",\n"
        << "  \"scene_object_names\": [";
    for (std::size_t i = 0; i < report.sceneObjectNames.size(); ++i) {
        if (i) out << ',';
        out << JsonString(report.sceneObjectNames[i]);
    }
    out << "],\n  \"object_contribution_pixels\": [";
    for (std::size_t i = 0; i < report.objectContributionPixels.size(); ++i) {
        if (i) out << ',';
        out << report.objectContributionPixels[i];
    }
    out << "],\n  \"camera_pitch_units\": " << report.cameraPitch << ",\n"
        << "  \"camera_pan_x\": " << report.cameraPanX << ",\n"
        << "  \"camera_pan_y\": " << report.cameraPanY << ",\n"
        << "  \"camera_distance\": " << report.cameraDistance << ",\n"
        << "  \"world_sectors\": " << report.worldSectors << ",\n"
        << "  \"world_planes\": " << report.worldPlanes << ",\n"
        << "  \"world_materials\": " << report.worldMaterials << ",\n"
        << "  \"world_flags\": " << report.worldFlags << ",\n"
        << "  \"native_world\": " << (report.nativeWorld ? "true" : "false") << ",\n"
        << "  \"world_inverse_origin\": [" << report.worldInverseOrigin[0] << ',' << report.worldInverseOrigin[1] << ',' << report.worldInverseOrigin[2] << "],\n"
        << "  \"collision_preview\": " << (report.hasCollision ? "true" : "false") << ",\n"
        << "  \"collision_positions\": " << report.collisionPositions << ",\n"
        << "  \"collision_polygons\": " << report.collisionPolygons << ",\n"
        << "  \"collision_nodes\": " << report.collisionNodes << ",\n"
        << "  \"collision_reference_occurrences\": " << report.collisionReferenceOccurrences << ",\n"
        << "  \"collision_referenced_polygons\": " << report.collisionReferencedPolygons << ",\n"
        << "  \"collision_header_max_depth\": " << report.collisionHeaderMaxDepth << ",\n"
        << "  \"collision_deepest_node\": " << report.collisionDeepestNode << ",\n"
        << "  \"collision_bounds_min\": [" << report.collisionBoundsMin[0] << ',' << report.collisionBoundsMin[1] << ',' << report.collisionBoundsMin[2] << "],\n"
        << "  \"collision_bounds_max\": [" << report.collisionBoundsMax[0] << ',' << report.collisionBoundsMax[1] << ',' << report.collisionBoundsMax[2] << "],\n"
        << "  \"error\": " << JsonString(report.error) << ",\n  \"checks\": [";
    for (std::size_t i = 0; i < report.checks.size(); ++i) {
        if (i) out << ',';
        out << "\n    " << JsonString(report.checks[i]);
    }
    out << "\n  ]\n}\n";
    if (!out) throw std::runtime_error("Writing JSON report failed");
}

struct Pixels {
    unsigned int width = 0, height = 0;
    std::vector<std::uint8_t> rgba;
};
struct LoadedModel {
    port::model::Model geometry;
    std::vector<std::shared_ptr<const port::texture::Image>> materialImages;
    std::vector<std::string> resolvedNames;
    std::size_t texturedMaterials = 0;
    struct ObjectRange { std::size_t first_mesh = 0, mesh_count = 0; };
    std::vector<ObjectRange> objectRanges;
    std::vector<std::string> objectNames;
    std::size_t sceneModels = 0, sceneWorlds = 0, sceneNativeWorlds = 0;
    bool isWorld = false;
    bool nativeWorld = false;
    std::size_t worldSectors = 0, worldPlanes = 0;
    unsigned int worldFlags = 0;
    std::array<float, 3> worldInverseOrigin{};
    bool isCollision = false;
    std::size_t collisionPositions = 0, collisionPolygons = 0, collisionNodes = 0;
    std::size_t collisionReferenceOccurrences = 0, collisionReferencedPolygons = 0;
    unsigned int collisionHeaderMaxDepth = 0, collisionDeepestNode = 0;
    std::array<float, 3> collisionBoundsMin{}, collisionBoundsMax{};
};
struct ModelVertex {
    float clip[4];
    float uv[2];
    float color[4];
};
static_assert(sizeof(ModelVertex) == 40, "Static model vertex layout");
void WriteBmp(const std::filesystem::path& path, const Pixels& pixels) {
    if (path.empty()) return;
    const std::uint64_t byteCount = static_cast<std::uint64_t>(pixels.width) * pixels.height * 4;
    if (!pixels.width || !pixels.height || byteCount != pixels.rgba.size() ||
        byteCount > std::numeric_limits<DWORD>::max() - sizeof(BITMAPFILEHEADER) - sizeof(BITMAPINFOHEADER))
        throw std::runtime_error("Invalid BMP dimensions");
    MakeParent(path);
    std::ofstream out(path, std::ios::binary);
    if (!out) throw std::runtime_error("Opening BMP capture failed");
    BITMAPFILEHEADER file = {};
    file.bfType = 0x4d42;
    file.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    file.bfSize = file.bfOffBits + static_cast<DWORD>(byteCount);
    BITMAPINFOHEADER info = {};
    info.biSize = sizeof(info);
    info.biWidth = static_cast<LONG>(pixels.width);
    info.biHeight = -static_cast<LONG>(pixels.height); // top-down rows
    info.biPlanes = 1;
    info.biBitCount = 32;
    info.biCompression = BI_RGB;
    info.biSizeImage = static_cast<DWORD>(byteCount);
    std::vector<std::uint8_t> bgra = pixels.rgba;
    for (std::size_t i = 0; i < bgra.size(); i += 4) std::swap(bgra[i], bgra[i+2]);
    out.write(reinterpret_cast<const char*>(&file), sizeof(file));
    out.write(reinterpret_cast<const char*>(&info), sizeof(info));
    out.write(reinterpret_cast<const char*>(bgra.data()), static_cast<std::streamsize>(bgra.size()));
    if (!out) throw std::runtime_error("Writing BMP capture failed");
}

class Renderer {
public:
    void Initialize(HWND window, unsigned int width, unsigned int height, bool forceWarp) {
        const D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0 };
        const auto create = [&](D3D_DRIVER_TYPE driver) {
            return D3D11CreateDevice(nullptr, driver, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
                levels, static_cast<UINT>(std::size(levels)), D3D11_SDK_VERSION,
                device_.ReleaseAndGetAddressOf(), &featureLevel_, context_.ReleaseAndGetAddressOf());
        };
        HRESULT result = create(forceWarp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE);
        software_ = forceWarp;
        if (FAILED(result) && !forceWarp) { result = create(D3D_DRIVER_TYPE_WARP); software_ = true; }
        Check(result, "D3D11CreateDevice");
        ComPtr<IDXGIDevice> dxgiDevice;
        Check(device_.As(&dxgiDevice), "Query IDXGIDevice");
        ComPtr<IDXGIAdapter> adapter;
        Check(dxgiDevice->GetAdapter(&adapter), "Get DXGI adapter");
        DXGI_ADAPTER_DESC description = {};
        Check(adapter->GetDesc(&description), "Get adapter description");
        adapter_ = Utf8(description.Description);
        if (window) {
            ComPtr<IDXGIFactory> factory;
            Check(adapter->GetParent(IID_PPV_ARGS(&factory)), "Get DXGI factory");
            DXGI_SWAP_CHAIN_DESC desc = {};
            desc.BufferDesc.Width = width; desc.BufferDesc.Height = height;
            desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            desc.SampleDesc.Count = 1;
            desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
            desc.BufferCount = 1; desc.OutputWindow = window; desc.Windowed = TRUE;
            desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
            Check(factory->CreateSwapChain(device_.Get(), &desc, &swapChain_), "Create swap chain");
            Check(factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER), "Set window association");
        }
        CreatePipeline();
        Resize(width, height);
    }
    bool Ready() const noexcept { return device_ && colorTarget_; }
    void Resize(unsigned int width, unsigned int height) {
        if (!width || !height || width > 16384 || height > 16384) throw std::runtime_error("Invalid renderer size");
        context_->OMSetRenderTargets(0, nullptr, nullptr);
        colorTarget_.Reset(); depthTarget_.Reset(); colorTexture_.Reset(); depthTexture_.Reset();
        if (swapChain_) {
            Check(swapChain_->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0), "Resize swap chain");
            Check(swapChain_->GetBuffer(0, IID_PPV_ARGS(&colorTexture_)), "Get swap-chain image");
        } else {
            D3D11_TEXTURE2D_DESC desc = {};
            desc.Width = width; desc.Height = height; desc.MipLevels = desc.ArraySize = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; desc.SampleDesc.Count = 1;
            desc.Usage = D3D11_USAGE_DEFAULT; desc.BindFlags = D3D11_BIND_RENDER_TARGET;
            Check(device_->CreateTexture2D(&desc, nullptr, &colorTexture_), "Create offscreen image");
        }
        Check(device_->CreateRenderTargetView(colorTexture_.Get(), nullptr, &colorTarget_), "Create color target");
        D3D11_TEXTURE2D_DESC depth = {};
        depth.Width = width; depth.Height = height; depth.MipLevels = depth.ArraySize = 1;
        depth.Format = DXGI_FORMAT_D24_UNORM_S8_UINT; depth.SampleDesc.Count = 1;
        depth.Usage = D3D11_USAGE_DEFAULT; depth.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        Check(device_->CreateTexture2D(&depth, nullptr, &depthTexture_), "Create depth image");
        Check(device_->CreateDepthStencilView(depthTexture_.Get(), nullptr, &depthTarget_), "Create depth target");
        width_ = width; height_ = height;
    }
    void Draw(std::int32_t angle) {
        std::array<RwV3d, 8> transformed = {};
        RwMatrixTag model = {};
        UnitMatrix(&model);
        RotateY(&model, angle);
        RotateX(&model, angle / 2);
        CalcPoints(&model, kCube.data(), transformed.data(), static_cast<u32>(transformed.size()));
        std::array<Vertex, 8> vertices = {};
        const float aspect = static_cast<float>(width_) / static_cast<float>(height_);
        for (std::size_t i = 0; i < transformed.size(); ++i) {
            const auto& p = transformed[i];
            const float z = p.z + 5.0f;
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(z) || z <= .1f)
                throw std::runtime_error("Ported matrix produced invalid diagnostic geometry");
            // This simple diagnostic camera is new host code, not the game's camera.
            vertices[i] = {{p.x * 1.8f / (z * aspect), p.y * 1.8f / z, (z-.1f)/9.9f},
                {(kCube[i].x+1.0f)*.4f+.15f, (kCube[i].y+1.0f)*.4f+.15f, (kCube[i].z+1.0f)*.4f+.15f}};
        }
        D3D11_MAPPED_SUBRESOURCE mapped = {};
        Check(context_->Map(vertexBuffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped), "Map diagnostic vertices");
        std::memcpy(mapped.pData, vertices.data(), sizeof(vertices));
        context_->Unmap(vertexBuffer_.Get(), 0);
        const auto color = colorTarget_.Get();
        context_->OMSetRenderTargets(1, &color, depthTarget_.Get());
        context_->ClearRenderTargetView(color, kBackground);
        context_->ClearDepthStencilView(depthTarget_.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.0f, 0);
        D3D11_VIEWPORT viewport = {0, 0, static_cast<float>(width_), static_cast<float>(height_), 0, 1};
        context_->RSSetViewports(1, &viewport);
        context_->RSSetState(rasterState_.Get());
        context_->OMSetDepthStencilState(depthState_.Get(), 0);
        context_->IASetInputLayout(inputLayout_.Get());
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        const UINT stride = sizeof(Vertex), offset = 0;
        const auto buffer = vertexBuffer_.Get();
        context_->IASetVertexBuffers(0, 1, &buffer, &stride, &offset);
        context_->IASetIndexBuffer(indexBuffer_.Get(), DXGI_FORMAT_R16_UINT, 0);
        context_->VSSetShader(vertexShader_.Get(), nullptr, 0);
        context_->PSSetShader(pixelShader_.Get(), nullptr, 0);
        context_->DrawIndexed(static_cast<UINT>(kIndices.size()), 0, 0);
    }
    void SetTexture(const Pixels& image) {
        const auto bytes = static_cast<std::uint64_t>(image.width) * image.height * 4;
        if (!image.width || !image.height || image.width > 16384 || image.height > 16384 ||
            bytes != image.rgba.size())
            throw std::runtime_error("Invalid decoded texture dimensions");
        D3D11_TEXTURE2D_DESC texture = {};
        texture.Width = image.width; texture.Height = image.height;
        texture.MipLevels = texture.ArraySize = 1;
        texture.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        texture.SampleDesc.Count = 1; texture.Usage = D3D11_USAGE_IMMUTABLE;
        texture.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data = {};
        data.pSysMem = image.rgba.data(); data.SysMemPitch = image.width * 4;
        Check(device_->CreateTexture2D(&texture, &data, &assetTexture_), "Upload decoded game texture");
        Check(device_->CreateShaderResourceView(assetTexture_.Get(), nullptr, &assetView_), "Create game texture view");
        textureWidth_ = image.width; textureHeight_ = image.height;
        CreateTexturePipeline();
    }
    void SetModel(const LoadedModel& source) {
        const auto& geometry = source.geometry;
        if (geometry.vertices.empty() || geometry.indices.empty() || geometry.indices.size() % 3 != 0 ||
            geometry.meshes.empty() || geometry.materials.empty() || geometry.materials.size() > 4096 ||
            source.materialImages.size() != geometry.materials.size() ||
            geometry.vertices.size() > (std::numeric_limits<UINT>::max)() / sizeof(ModelVertex) ||
            geometry.indices.size() > (std::numeric_limits<UINT>::max)() / sizeof(std::uint32_t))
            throw std::runtime_error("Model exceeds the static renderer's bounds");
        for (auto index : geometry.indices)
            if (index >= geometry.vertices.size()) throw std::runtime_error("Model index exceeds vertex count");
        for (const auto& mesh : geometry.meshes) {
            if (mesh.material_index >= geometry.materials.size() || mesh.index_count % 3 != 0 ||
                mesh.first_index > geometry.indices.size() || mesh.index_count > geometry.indices.size() - mesh.first_index)
                throw std::runtime_error("Model mesh range or material is invalid");
        }
        modelGeometry_ = geometry;
        modelObjectRanges_ = source.objectRanges;
        modelPositions_.resize(geometry.vertices.size());
        double radiusSquared = 0;
        for (std::size_t axis = 0; axis < 3; ++axis)
            modelCenter_[axis] = (static_cast<double>(geometry.bounds_min[axis]) + geometry.bounds_max[axis]) * .5;
        for (const auto& vertex : geometry.vertices) {
            double squared = 0;
            for (std::size_t axis = 0; axis < 3; ++axis) {
                const double delta = static_cast<double>(vertex.position[axis]) - modelCenter_[axis];
                squared += delta * delta;
            }
            radiusSquared = (std::max)(radiusSquared, squared);
        }
        modelRadius_ = std::sqrt(radiusSquared);
        if (!std::isfinite(modelRadius_) || modelRadius_ <= 1e-12) throw std::runtime_error("Model has empty or invalid bounds");
        for (std::size_t index = 0; index < geometry.vertices.size(); ++index)
            modelPositions_[index] = NormalizePosition(geometry.vertices[index].position);
        transformedModel_.resize(geometry.vertices.size());
        projectedModel_.resize(geometry.vertices.size());
        D3D11_BUFFER_DESC vertices = {};
        vertices.ByteWidth = static_cast<UINT>(geometry.vertices.size() * sizeof(ModelVertex));
        vertices.Usage = D3D11_USAGE_DYNAMIC; vertices.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        vertices.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        Check(device_->CreateBuffer(&vertices, nullptr, modelVertexBuffer_.ReleaseAndGetAddressOf()), "Create model vertices");
        D3D11_BUFFER_DESC indices = {};
        indices.ByteWidth = static_cast<UINT>(geometry.indices.size() * sizeof(std::uint32_t));
        indices.Usage = D3D11_USAGE_IMMUTABLE; indices.BindFlags = D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA indexData = {}; indexData.pSysMem = geometry.indices.data();
        Check(device_->CreateBuffer(&indices, &indexData, modelIndexBuffer_.ReleaseAndGetAddressOf()), "Create model indices");
        CreateModelPipeline();
        modelMaterials_.clear(); modelMaterials_.resize(geometry.materials.size());
        modelVerifiedTextureBytes_ = 0;
        modelUniqueTextureUploads_ = 0;
        std::unordered_map<const port::texture::Image*, std::size_t> uploaded;
        for (std::size_t index = 0; index < modelMaterials_.size(); ++index) {
            if (!source.materialImages[index]) throw std::runtime_error("Missing immutable material image");
            const auto& image = *source.materialImages[index];
            auto& material = modelMaterials_[index];
            const auto shared = uploaded.find(&image);
            if (shared != uploaded.end()) {
                material.texture = modelMaterials_[shared->second].texture;
                material.view = modelMaterials_[shared->second].view;
            } else {
                UploadModelImage(image, material.texture, material.view);
                if (ReadTexture(material.texture.Get(), image.width, image.height).rgba != image.rgba)
                    throw std::runtime_error("Uploaded model texture differs from decoded RGBA");
                modelVerifiedTextureBytes_ += image.rgba.size(); ++modelUniqueTextureUploads_;
                uploaded.emplace(&image, index);
            }
            D3D11_SAMPLER_DESC sampler = {};
            const auto flags = geometry.materials[index].filter_addressing;
            sampler.Filter = (flags & 0xffu) == 1 ? D3D11_FILTER_MIN_MAG_MIP_POINT : D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            const auto addressing = [](unsigned int mode) {
                switch (mode) {
                case 0: case 1: return D3D11_TEXTURE_ADDRESS_WRAP;
                case 2: return D3D11_TEXTURE_ADDRESS_MIRROR;
                case 3: return D3D11_TEXTURE_ADDRESS_CLAMP;
                case 4: return D3D11_TEXTURE_ADDRESS_BORDER;
                default: throw std::runtime_error("Unsupported model sampler addressing");
                }
            };
            sampler.AddressU = addressing((flags >> 8) & 15);
            sampler.AddressV = addressing((flags >> 12) & 15);
            sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            sampler.ComparisonFunc = D3D11_COMPARISON_NEVER; sampler.MaxLOD = 0;
            Check(device_->CreateSamplerState(&sampler, &material.sampler), "Create model material sampler");
        }
        port::texture::Image white;
        white.width = white.height = 1; white.rgba = {255,255,255,255};
        UploadModelImage(white, modelWhiteTexture_, modelWhiteView_);
    }
    std::size_t VerifiedModelTextureBytes() const noexcept { return modelVerifiedTextureBytes_; }
    std::size_t UniqueModelTextureUploads() const noexcept { return modelUniqueTextureUploads_; }
    void SetPose(const std::vector<port::model::Position>& positions) {
        if (positions.size() != modelPositions_.size()) throw std::runtime_error("Pose and render vertex counts differ");
        for (std::size_t i = 0; i < positions.size(); ++i) {
            const auto& p = positions[i];
            modelPositions_[i] = followCamera_ ? RwV3d{p[0],p[1],p[2]} : NormalizePosition(p);
        }
    }
    void SetGround(const port::collision::Resource& ground) {
        if (ground.polygons.empty() || ground.polygons.size() > 65535)
            throw std::runtime_error("Ground polygon count exceeds the renderer limits");
        std::vector<Vertex> vertices;
        vertices.reserve(3 * ground.polygons.size());
        for (const auto& polygon : ground.polygons) {
            // Shade the collision faces by orientation and group to reveal slope and edges.
            const float light = .45f + .4f * std::clamp(polygon.normal[1], 0.f, 1.f);
            const float groupTint = static_cast<float>(polygon.group % 5) * .025f;
            for (const auto index : polygon.indices) {
                const auto& p = ground.positions.at(index);
                vertices.push_back({{p[0],p[1],p[2]}, {light*.45f,light*(.62f+groupTint),light*.46f}});
            }
        }
        groundVertexCount_ = static_cast<UINT>(vertices.size());
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = groundVertexCount_ * static_cast<UINT>(sizeof(Vertex));
        desc.Usage = D3D11_USAGE_IMMUTABLE; desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA data{}; data.pSysMem = vertices.data();
        Check(device_->CreateBuffer(&desc, &data, &groundVertices_), "Upload stage collision mesh");
        desc.ByteWidth = sizeof(GroundView); desc.Usage = D3D11_USAGE_DEFAULT; desc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        Check(device_->CreateBuffer(&desc, nullptr, &groundView_), "Create stage ground view constants");
        const char shader[] = R"(
            cbuffer View : register(b0) {
                float4 originAndScale, right, up, at, camera, projection;
            };
            struct V { float3 position : POSITION; float3 color : COLOR; };
            struct P { float4 position : SV_POSITION; float4 color : COLOR; };
            P Project(float3 position, float3 color) {
                float3 local = (position - originAndScale.xyz) * originAndScale.w;
                float3 p = local.x * right.xyz + local.y * up.xyz + local.z * at.xyz + camera.xyz;
                P o;
                o.position = float4(p.x * projection.x, p.y * projection.y,
                                    p.z * projection.z + projection.w, p.z);
                o.color = float4(color,1);
                return o;
            }
            P Ground(V v) { return Project(v.position, v.color); }
            struct InstanceVertex {
                float3 position : POSITION;
                float3 color : COLOR;
                float3 mesh : TEXCOORD0;
                float3 origin : TEXCOORD1;
                float3 side : TEXCOORD2;
                float3 vertical : TEXCOORD3;
                float3 forward : TEXCOORD4;
                float2 parameters : TEXCOORD5;
                float3 tint : TEXCOORD6;
            };
            P Instances(InstanceVertex v) {
                // Preserve the CPU mesh's operation order before projecting.
                precise float3 world;
                if (v.mesh.z == 0) {
                    float sine = v.parameters.x, cosine = v.parameters.y;
                    world = float3(v.origin.x + v.position.x*cosine + v.position.z*sine,
                                   v.origin.y + v.position.y,
                                   v.origin.z + v.position.z*cosine - v.position.x*sine);
                } else {
                    precise float3 local = v.position;
                    if (v.mesh.z == 1) {
                        precise float radius = v.position.x * v.parameters.x;
                        local = float3(radius*v.mesh.x, v.position.y*v.parameters.y, radius*v.mesh.y);
                    } else if (v.mesh.x != 0) {
                        local.y = v.parameters.x;
                    }
                    world = v.origin + (local.x*v.side + local.y*v.vertical + local.z*v.forward);
                }
                float3 color = v.mesh.z == 2 && v.mesh.y != 0 ? v.tint*v.mesh.y : v.color;
                return Project(world, color);
            })";
        const auto compile = [&](const char* entry, ComPtr<ID3D11VertexShader>& vertexShader) {
            ComPtr<ID3DBlob> code, errors;
            const HRESULT hr = D3DCompile(shader, sizeof(shader)-1, "stage_geometry", nullptr, nullptr, entry, "vs_4_0",
                                          D3DCOMPILE_ENABLE_STRICTNESS, 0, &code, &errors);
            if (FAILED(hr) && errors)
                throw std::runtime_error(std::string("Stage geometry shader: ") +
                    std::string(static_cast<const char*>(errors->GetBufferPointer()), errors->GetBufferSize()));
            Check(hr, "Compile stage geometry shader");
            Check(device_->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &vertexShader),
                  "Create stage geometry shader");
            return code;
        };
        compile("Ground", groundShader_);
        const auto code = compile("Instances", stageInstanceShader_);
        constexpr auto vertex = D3D11_INPUT_PER_VERTEX_DATA;
        constexpr auto instance = D3D11_INPUT_PER_INSTANCE_DATA;
        constexpr auto float3 = DXGI_FORMAT_R32G32B32_FLOAT;
        constexpr auto next = D3D11_APPEND_ALIGNED_ELEMENT;
        const D3D11_INPUT_ELEMENT_DESC layout[] = {
            {"POSITION", 0, float3, 0, 0, vertex, 0},
            {"COLOR", 0, float3, 0, next, vertex, 0},
            {"TEXCOORD", 0, float3, 0, next, vertex, 0},
            {"TEXCOORD", 1, float3, 1, 0, instance, 1},
            {"TEXCOORD", 2, float3, 1, next, instance, 1},
            {"TEXCOORD", 3, float3, 1, next, instance, 1},
            {"TEXCOORD", 4, float3, 1, next, instance, 1},
            {"TEXCOORD", 5, DXGI_FORMAT_R32G32_FLOAT, 1, next, instance, 1},
            {"TEXCOORD", 6, float3, 1, next, instance, 1},
        };
        Check(device_->CreateInputLayout(layout, static_cast<UINT>(std::size(layout)), code->GetBufferPointer(),
                                         code->GetBufferSize(), &stageInstanceLayout_), "Create stage instance layout");
    }
    void SetStageOrigin(port::set_runtime::Vec3 origin) { stageOrigin_ = origin; }
    void SetRings(const port::set_runtime::RingFrame& rings, std::uint64_t tick) {
        if (rings.live.size() > 4096) throw std::runtime_error("Ring diagnostic geometry exceeds 4096 live rings");
        ringCount_ = rings.counter.rings;
        stageInstances_.clear();
        stageInstances_.reserve(rings.live.size());
        const double spin = (tick % 180) * (6.2831853071795864769 / 180);
        for (const auto& ring : rings.live) {
            const double yaw = spin + (static_cast<std::uint32_t>(ring.yaw)&0xffffu) * (6.2831853071795864769/65536);
            StageInstance instance{};
            instance.position = ring.position;
            instance.parameters = {static_cast<float>(std::sin(yaw)), static_cast<float>(std::cos(yaw))};
            stageInstances_.push_back(instance);
        }
        UploadStageInstances(ringMesh_, MakeRingMesh);
    }
    void SetSwitches(const port::set_runtime::SwitchFrame& frame) {
        if (frame.live.size() > port::set_runtime::kSlotCount)
            throw std::runtime_error("Switch geometry exceeds SET capacity");
        stageInstances_.clear();
        stageInstances_.reserve(frame.live.size());
        for (const auto& entry : frame.live) {
            const auto& s = entry.state;
            if (!s.visible) continue;
            auto instance = OrientedInstance(s.position, s.basis);
            instance.parameters[0] = s.logic.state ? 1.f : 2.5f;
            instance.color = s.logic.state == 2 ? std::array<float,3>{.1f,.95f,.25f} :
                             s.logic.state == 1 ? std::array<float,3>{1.f,.75f,.1f} :
                                                  std::array<float,3>{.9f,.12f,.15f};
            stageInstances_.push_back(instance);
        }
        UploadStageInstances(switchMesh_, MakeSwitchMesh);
    }

    void SetBreakableTarget(const port::stage_team::BreakableTarget& target) {
        if (target.broken) {
            targetVertices_.Reset();
            return;
        }
        if (targetVertices_) return; // One stationary target for this stage session.
        constexpr unsigned faces[][4] = {{0,2,3,1}, {4,5,7,6}, {0,4,6,2},
                                          {1,3,7,5}, {0,1,5,4}, {2,6,7,3}};
        constexpr float shade[] = {.76f,.88f,.64f,.70f,.55f,1.f};
        std::array<Vertex,36> vertices{};
        unsigned next = 0;
        for (unsigned face = 0; face < 6; ++face) {
            for (const unsigned index : {0u,1u,2u,0u,2u,3u}) {
                const unsigned corner = faces[face][index];
                Vertex& vertex = vertices[next++];
                for (unsigned axis = 0; axis < 3; ++axis) {
                    const float sign = (corner & (1u << axis)) ? 1.f : -1.f;
                    vertex.position[axis] = target.position[axis] + sign * port::stage_team::kTargetHalfExtent;
                }
                vertex.color[0] = shade[face];
                vertex.color[1] = .55f * shade[face];
                vertex.color[2] = .10f * shade[face];
            }
        }
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth = static_cast<UINT>(sizeof(vertices));
        desc.Usage = D3D11_USAGE_IMMUTABLE;
        desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        D3D11_SUBRESOURCE_DATA data{};
        data.pSysMem = vertices.data();
        Check(device_->CreateBuffer(&desc, &data, &targetVertices_), "Upload breakable stage target");
    }
    void SetSolids(const port::stage_solids::World& world) {
        std::vector<Vertex> vertices;
        constexpr unsigned faces[][4]={{0,2,3,1},{4,5,7,6},{0,4,6,2},{1,3,7,5},{0,1,5,4},{2,6,7,3}};
        for (const auto& slot : world.Bodies()) if (slot) {
            const auto& body=*slot;
            for (unsigned face=0;face<6;++face) {
                const float shade=.5f+.1f*face;
                for (unsigned index : {0u,1u,2u,0u,2u,3u}) {
                    Vertex vertex{};
                    for (unsigned axis=0;axis<3;++axis)
                        vertex.position[axis]=body.current[axis]+((faces[face][index]&(1u<<axis)) ? 1.f : -1.f)*body.half_extent[axis];
                    vertex.color[0]=.12f*shade; vertex.color[1]=.65f*shade; vertex.color[2]=shade;
                    vertices.push_back(vertex);
                }
            }
        }
        UploadDiagnostic(vertices,solidVertices_,solidVertexCount_,solidCapacity_);
    }
    void SetSprings(const std::vector<port::set_runtime::SpringSnapshot>& springs, bool rest = false) {
        if (springs.size() > port::set_runtime::kSlotCount)
            throw std::runtime_error("Spring render count exceeds SET capacity");
        stageInstances_.clear();
        stageInstances_.reserve(springs.size());
        for (const auto& entry : springs) {
            const auto& s = entry.state;
            auto instance = OrientedInstance(s.position, s.basis);
            instance.parameters = {rest ? 1.f : s.scale_xz, rest ? 1.f : s.scale_y};
            stageInstances_.push_back(instance);
        }
        UploadStageInstances(springMesh_, MakeSpringMesh);
    }

    void SetFollowCamera(const port::stage_camera::View& camera) { followCamera_ = camera; }
    void SetPreviewCamera(float pitch, float panX, float panY, float distance) {
        if (!std::isfinite(pitch) || !std::isfinite(panX) || !std::isfinite(panY) || !std::isfinite(distance))
            throw std::runtime_error("Invalid preview camera");
        cameraPitch_ = (std::clamp)(pitch, -15000.0f, 15000.0f);
        cameraPanX_ = (std::clamp)(panX, -5.0f, 5.0f); cameraPanY_ = (std::clamp)(panY, -5.0f, 5.0f);
        cameraDistance_ = (std::clamp)(distance, 1.35f, 12.0f);
    }
    enum class OmitStage { Nothing, Ground, Springs, Rings, RingHud, Target, Switches, Solids };
    void DrawModel(std::int32_t angle, bool forceWhite = false,
                   std::size_t omittedObject = (std::numeric_limits<std::size_t>::max)(),
                   OmitStage omit = OmitStage::Nothing) {
        if (modelGeometry_.vertices.empty() || !modelVertexBuffer_) throw std::runtime_error("No static model is loaded");
        const auto view = ModelView(angle);
        auto& transformed = transformedModel_;
        CalcPoints(&view.transform, modelPositions_.data(), transformed.data(), static_cast<u32>(transformed.size()));
        auto& vertices = projectedModel_;
        for (std::size_t index = 0; index < transformed.size(); ++index) {
            const auto& p = transformed[index];
            auto& vertex = vertices[index];
            vertex.clip[0] = p.x * view.projection[0]; vertex.clip[1] = p.y * view.projection[1];
            vertex.clip[2] = p.z * view.projection[2] + view.projection[3];
            vertex.clip[3] = p.z;
            // The GPU clips animated triangles that cross the camera's near plane.
            for (const float component : vertex.clip)
                if (!std::isfinite(component)) throw std::runtime_error("Model camera produced invalid clip coordinates");
            std::copy(modelGeometry_.vertices[index].uv.begin(), modelGeometry_.vertices[index].uv.end(), vertex.uv);
            std::copy(modelGeometry_.vertices[index].color.begin(), modelGeometry_.vertices[index].color.end(), vertex.color);
        }
        D3D11_MAPPED_SUBRESOURCE mapped = {};
        Check(context_->Map(modelVertexBuffer_.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped), "Map model vertices");
        std::memcpy(mapped.pData, vertices.data(), vertices.size() * sizeof(ModelVertex));
        context_->Unmap(modelVertexBuffer_.Get(), 0);
        const auto target = colorTarget_.Get();
        context_->OMSetRenderTargets(1, &target, depthTarget_.Get());
        context_->ClearRenderTargetView(target, kBackground);
        context_->ClearDepthStencilView(depthTarget_.Get(), D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1, 0);
        D3D11_VIEWPORT viewport = {0,0,static_cast<float>(width_),static_cast<float>(height_),0,1};
        context_->RSSetViewports(1, &viewport); context_->RSSetState(rasterState_.Get());
        context_->OMSetDepthStencilState(depthState_.Get(), 0);
        context_->OMSetBlendState(modelBlendState_.Get(), nullptr, 0xffffffffu);
        if (groundVertices_ && omit != OmitStage::Ground) DrawStageGeometry(view, groundVertices_.Get(), groundVertexCount_);
        if (omit != OmitStage::Springs) DrawStageInstances(view, springMesh_);
        if (omit != OmitStage::Rings) DrawStageInstances(view, ringMesh_);
        if (omit != OmitStage::Switches) DrawStageInstances(view, switchMesh_);
        if (targetVertices_ && omit != OmitStage::Target) DrawStageGeometry(view, targetVertices_.Get(), 36);
        if (solidVertexCount_ && omit != OmitStage::Solids) DrawStageGeometry(view,solidVertices_.Get(),solidVertexCount_);
        context_->IASetInputLayout(modelInputLayout_.Get());
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        const UINT stride = sizeof(ModelVertex), offset = 0;
        const auto buffer = modelVertexBuffer_.Get();
        context_->IASetVertexBuffers(0,1,&buffer,&stride,&offset);
        context_->IASetIndexBuffer(modelIndexBuffer_.Get(), DXGI_FORMAT_R32_UINT, 0);
        context_->VSSetShader(modelVertexShader_.Get(),nullptr,0);
        context_->PSSetShader(modelPixelShader_.Get(),nullptr,0);
        const auto constants = modelTintBuffer_.Get(); context_->PSSetConstantBuffers(0,1,&constants);
        for (std::size_t meshIndex = 0; meshIndex < modelGeometry_.meshes.size(); ++meshIndex) {
            if (omittedObject < modelObjectRanges_.size()) {
                const auto& range = modelObjectRanges_[omittedObject];
                if (meshIndex >= range.first_mesh && meshIndex - range.first_mesh < range.mesh_count) continue;
            }
            const auto& mesh = modelGeometry_.meshes[meshIndex];
            const auto& source = modelGeometry_.materials[mesh.material_index];
            const auto& material = modelMaterials_[mesh.material_index];
            float tint[4];
            for (std::size_t channel = 0; channel < 4; ++channel) tint[channel] = source.color[channel] / 255.0f;
            context_->UpdateSubresource(modelTintBuffer_.Get(), 0, nullptr, tint, 0, 0);
            const auto textureView = forceWhite ? modelWhiteView_.Get() : material.view.Get();
            const auto sampler = material.sampler.Get();
            context_->PSSetShaderResources(0,1,&textureView); context_->PSSetSamplers(0,1,&sampler);
            context_->DrawIndexed(mesh.index_count, mesh.first_index, 0);
        }
        if (ringCount_ && omit != OmitStage::RingHud) DrawRingHud();
    }
    void DrawTexture() {
        if (!assetView_) throw std::runtime_error("No decoded texture is loaded");
        const auto color = colorTarget_.Get();
        context_->OMSetRenderTargets(1, &color, nullptr);
        context_->ClearRenderTargetView(color, kBackground);
        // Integer viewport boundaries preserve aspect and give exact texel centers
        // when the output is the asset's native dimensions.
        unsigned int drawWidth = width_;
        unsigned int drawHeight = static_cast<unsigned int>(static_cast<std::uint64_t>(width_) * textureHeight_ / textureWidth_);
        if (drawHeight > height_) {
            drawHeight = height_;
            drawWidth = static_cast<unsigned int>(static_cast<std::uint64_t>(height_) * textureWidth_ / textureHeight_);
        }
        drawWidth = (std::max)(1u, drawWidth); drawHeight = (std::max)(1u, drawHeight);
        D3D11_VIEWPORT viewport = {
            static_cast<float>((width_ - drawWidth) / 2), static_cast<float>((height_ - drawHeight) / 2),
            static_cast<float>(drawWidth), static_cast<float>(drawHeight), 0, 1};
        context_->RSSetViewports(1, &viewport);
        context_->RSSetState(rasterState_.Get());
        context_->OMSetDepthStencilState(textureDepthState_.Get(), 0);
        context_->OMSetBlendState(nullptr, nullptr, 0xffffffffu);
        context_->IASetInputLayout(nullptr);
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->VSSetShader(textureVertexShader_.Get(), nullptr, 0);
        context_->PSSetShader(texturePixelShader_.Get(), nullptr, 0);
        const auto view = assetView_.Get();
        const auto sampler = textureSampler_.Get();
        context_->PSSetShaderResources(0, 1, &view);
        context_->PSSetSamplers(0, 1, &sampler);
        context_->Draw(6, 0);
    }
    Pixels ReadUploadedTexture() {
        if (!assetTexture_) throw std::runtime_error("No uploaded game texture");
        return ReadTexture(assetTexture_.Get(), textureWidth_, textureHeight_);
    }
    Pixels Readback() {
        return ReadTexture(colorTexture_.Get(), width_, height_);
    }
    Pixels ReadTexture(ID3D11Texture2D* texture, unsigned int width, unsigned int height) {
        D3D11_TEXTURE2D_DESC desc = {};
        texture->GetDesc(&desc);
        desc.Usage = D3D11_USAGE_STAGING; desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ; desc.MiscFlags = 0;
        ComPtr<ID3D11Texture2D> staging;
        Check(device_->CreateTexture2D(&desc, nullptr, &staging), "Create readback image");
        Pixels result;
        result.width = width; result.height = height;
        result.rgba.resize(static_cast<std::size_t>(width) * height * 4);
        context_->CopyResource(staging.Get(), texture);
        D3D11_MAPPED_SUBRESOURCE mapped = {};
        Check(context_->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Read GPU image");
        for (unsigned int y = 0; y < height; ++y)
            std::memcpy(result.rgba.data() + static_cast<std::size_t>(y)*width*4,
                static_cast<const std::uint8_t*>(mapped.pData) + static_cast<std::size_t>(y)*mapped.RowPitch,
                static_cast<std::size_t>(width)*4);
        context_->Unmap(staging.Get(), 0);
        return result;
    }
    void Present() {
        if (!swapChain_) return;
        const HRESULT result = swapChain_->Present(1, 0);
        if (result == DXGI_STATUS_OCCLUDED) Sleep(30);
        else Check(result, "Present");
    }
    Report Information() const {
        Report report;
        report.software = software_; report.adapter = adapter_;
        report.featureLevel = static_cast<unsigned int>(featureLevel_);
        report.width = width_; report.height = height_;
        report.cameraPitch = cameraPitch_; report.cameraPanX = cameraPanX_; report.cameraPanY = cameraPanY_;
        report.cameraDistance = cameraDistance_;
        return report;
    }
private:
    struct View {
        RwMatrixTag transform{};
        RwV3d origin{};
        float scale = 1;
        std::array<float,4> projection{};
    };
    View ModelView(std::int32_t angle) const {
        View view;
        auto& m = view.transform;
        UnitMatrix(&m);
        float nearPlane = .1f, farPlane = 10.f, focal = 2.15f;
        if (followCamera_) {
            // Characters are already relative to the leader. Subtract that same
            // world origin from terrain before applying the left-handed view.
            view.origin = {stageOrigin_.x, stageOrigin_.y, stageOrigin_.z};
            const auto& eye = followCamera_->eye;
            const auto& look = followCamera_->look;
            const RwV3d d{look.x - eye.x, look.y - eye.y, look.z - eye.z};
            const float length = std::hypot(d.x, d.y, d.z), horizontal = std::hypot(d.x, d.z);
            if (!(horizontal > .0001f) || !std::isfinite(length))
                throw std::runtime_error("Stage camera requires a finite forward direction and horizontal heading");
            const RwV3d forward{d.x/length, d.y/length, d.z/length};
            const RwV3d right{d.z/horizontal, 0, -d.x/horizontal};
            const RwV3d up{forward.y*right.z, forward.z*right.x-forward.x*right.z, -forward.y*right.x};
            m.right = {right.x,up.x,forward.x}; m.up = {right.y,up.y,forward.y}; m.at = {right.z,up.z,forward.z};
            const RwV3d offset{view.origin.x-eye.x, view.origin.y-eye.y, view.origin.z-eye.z};
            const auto dot = [&](RwV3d axis) { return axis.x*offset.x + axis.y*offset.y + axis.z*offset.z; };
            m.pos = {dot(right), dot(up), dot(forward)};
            nearPlane = .5f; farPlane = 4096.f; focal = 2.14450692f; // cot(50 degrees / 2)
        } else {
            RotateY(&m, angle); RotateX(&m, static_cast<std::int32_t>(cameraPitch_));
            m.pos = {cameraPanX_,cameraPanY_,cameraDistance_};
            view.origin = {static_cast<float>(stageOrigin_.x + modelCenter_[0]),
                           static_cast<float>(stageOrigin_.y + modelCenter_[1]),
                           static_cast<float>(stageOrigin_.z + modelCenter_[2])};
            view.scale = static_cast<float>(1.0 / modelRadius_);
        }
        const float aspect = static_cast<float>(width_) / static_cast<float>(height_);
        const float depth = farPlane / (farPlane - nearPlane);
        view.projection = {focal/aspect, focal, depth, -nearPlane * depth};
        return view;
    }
    struct GroundView {
        float originAndScale[4], right[4], up[4], at[4], camera[4], projection[4];
    };
    void BindStageView(const View& camera) {
        const auto& t = camera.transform;
        const auto& p = camera.projection;
        GroundView view{
            {camera.origin.x,camera.origin.y,camera.origin.z,camera.scale},
            {t.right.x,t.right.y,t.right.z,0}, {t.up.x,t.up.y,t.up.z,0}, {t.at.x,t.at.y,t.at.z,0},
            {t.pos.x,t.pos.y,t.pos.z,0}, {p[0],p[1],p[2],p[3]}
        };
        context_->UpdateSubresource(groundView_.Get(), 0, nullptr, &view, 0, 0);
        const auto constants = groundView_.Get(); context_->VSSetConstantBuffers(0, 1, &constants);
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->PSSetShader(pixelShader_.Get(), nullptr, 0);
    }
    void DrawStageGeometry(const View& camera, ID3D11Buffer* buffer, UINT count) {
        BindStageView(camera);
        context_->IASetInputLayout(inputLayout_.Get());
        const UINT stride = sizeof(Vertex), offset = 0;
        context_->IASetVertexBuffers(0, 1, &buffer, &stride, &offset);
        context_->VSSetShader(groundShader_.Get(), nullptr, 0);
        context_->Draw(count, 0);
    }
    void DrawStageInstances(const View& camera, const StageMesh& mesh) {
        if (!mesh.instanceCount) return;
        BindStageView(camera);
        context_->IASetInputLayout(stageInstanceLayout_.Get());
        ID3D11Buffer* const buffers[] = {mesh.vertices.Get(), mesh.instances.Get()};
        const UINT strides[] = {sizeof(StageMeshVertex), sizeof(StageInstance)}, offsets[] = {0,0};
        context_->IASetVertexBuffers(0, 2, buffers, strides, offsets);
        context_->VSSetShader(stageInstanceShader_.Get(), nullptr, 0);
        context_->DrawInstanced(mesh.vertexCount, mesh.instanceCount, 0, 0);
    }
    static std::vector<StageMeshVertex> MakeRingMesh() {
        std::vector<StageMeshVertex> vertices;
        vertices.reserve(384);
        const auto point = [](unsigned segment, unsigned edge) {
            const float angle = segment*(6.28318530718f/16);
            const float radius = edge < 2 ? 4.f : 2.7f, depth = edge == 0 || edge == 3 ? -.6f : .6f;
            const float x = radius*std::cos(angle), y = radius*std::sin(angle);
            const float shade = edge < 2 ? 1.f : .72f;
            return StageMeshVertex{{x,y,depth}, {shade,.75f*shade,.08f*shade}, {0,0,0}};
        };
        for (unsigned i = 0; i < 16; ++i) {
            for (unsigned edge = 0; edge < 4; ++edge) {
                const auto a=point(i,edge), b=point(i+1,edge), c=point(i,(edge+1)%4), d=point(i+1,(edge+1)%4);
                vertices.insert(vertices.end(),{a,b,c,c,b,d});
            }
        }
        return vertices;
    }
    static std::vector<StageMeshVertex> MakeSwitchMesh() {
        std::vector<StageMeshVertex> vertices;
        vertices.reserve(72);
        constexpr unsigned faces[][4]={{0,2,3,1},{4,5,7,6},{0,4,6,2},{1,3,7,5},{0,1,5,4},{2,6,7,3}};
        for (unsigned plate = 0; plate < 2; ++plate) {
            const float radius = plate ? 6.f : 8.f;
            for (unsigned face = 0; face < 6; ++face) {
                const float shade = .65f + .35f*static_cast<float>(face)/5;
                for (unsigned index : {0u,1u,2u,0u,2u,3u}) {
                    const unsigned c = faces[face][index];
                    const bool movingCorner = plate && (c & 2);
                    vertices.push_back({{(c & 1) ? radius : -radius, (plate || (c & 2)) ? .4f : 0.f,
                                         (c & 4) ? radius : -radius},
                                        {.25f*shade,.28f*shade,.33f*shade},
                                        {movingCorner ? 1.f : 0.f, plate ? shade : 0.f, 2}});
                }
            }
        }
        return vertices;
    }
    static std::vector<StageMeshVertex> MakeSpringMesh() {
        // Authored red cap, gold base and three-turn coil. Original models and
        // collision shapes are not inferred from these diagnostic dimensions.
        std::vector<StageMeshVertex> vertices;
        vertices.reserve(432);
        constexpr float tau = 6.28318530718f;
        const auto point = [](float radius, float angle, float y, std::array<float,3> color) {
            return StageMeshVertex{{radius,y,0}, color, {std::cos(angle),std::sin(angle),1}};
        };
        for (int cap = 0; cap < 2; ++cap) {
            const float y = cap ? 5.f : .3f;
            const std::array<float,3> color = cap ? std::array<float,3>{.95f,.12f,.08f} :
                                                    std::array<float,3>{1.f,.68f,.12f};
            for (int i = 0; i < 24; ++i) {
                vertices.push_back(point(0,0,y,color));
                vertices.push_back(point(6,tau*i/24,y,color));
                vertices.push_back(point(6,tau*(i+1)/24,y,color));
            }
        }
        for (int i = 0; i < 48; ++i) {
            const float a = 3*tau*i/48, b = 3*tau*(i+1)/48;
            const float y = .7f + 4.f*i/48, z = .7f + 4.f*(i+1)/48;
            const std::array<float,3> color{.95f,.8f,.35f};
            const auto p = point(4,a,y-.3f,color), q = point(4,a,y+.3f,color);
            const auto r = point(4,b,z-.3f,color), t = point(4,b,z+.3f,color);
            vertices.insert(vertices.end(), {p,q,r,r,q,t});
        }
        return vertices;
    }
    static StageInstance OrientedInstance(const port::stage_spring::Point& position,
                                          const port::stage_spring::Basis& basis) {
        const auto narrow = [](const std::array<double,3>& axis) -> std::array<float,3> {
            return {static_cast<float>(axis[0]), static_cast<float>(axis[1]), static_cast<float>(axis[2])};
        };
        return {position, narrow(basis[0]), narrow(basis[1]), narrow(basis[2]), {}, {}};
    }
    void UploadStageInstances(StageMesh& mesh, std::vector<StageMeshVertex> (*makeMesh)()) {
        if (!stageInstances_.empty() && !mesh.vertices) {
            const auto vertices = makeMesh();
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = static_cast<UINT>(vertices.size() * sizeof(StageMeshVertex));
            desc.Usage = D3D11_USAGE_IMMUTABLE;
            desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            D3D11_SUBRESOURCE_DATA data{};
            data.pSysMem = vertices.data();
            Check(device_->CreateBuffer(&desc, &data, &mesh.vertices), "Create immutable stage mesh");
            mesh.vertexCount = static_cast<UINT>(vertices.size());
        }
        UploadDiagnostic(stageInstances_, mesh.instances, mesh.instanceCount, mesh.instanceCapacity);
    }
    template<class Element>
    void UploadDiagnostic(const std::vector<Element>& vertices, ComPtr<ID3D11Buffer>& buffer, UINT& count, UINT& capacity) {
        count = static_cast<UINT>(vertices.size());
        if (!count) return;
        if (count > capacity) {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth = count*static_cast<UINT>(sizeof(Element)); desc.Usage = D3D11_USAGE_DYNAMIC;
            desc.BindFlags = D3D11_BIND_VERTEX_BUFFER; desc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
            Check(device_->CreateBuffer(&desc,nullptr,buffer.ReleaseAndGetAddressOf()),"Create dynamic diagnostic buffer");
            capacity = count;
        }
        D3D11_MAPPED_SUBRESOURCE mapped{};
        Check(context_->Map(buffer.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped),"Map dynamic diagnostic buffer");
        std::memcpy(mapped.pData,vertices.data(),vertices.size()*sizeof(Element)); context_->Unmap(buffer.Get(),0);
    }
    void DrawRingHud() {
        if (!ringHudShader_) {
            const char shader[] = "struct V { float3 p:POSITION; float3 c:COLOR; };"
                "struct P { float4 p:SV_POSITION; float4 c:COLOR; };"
                "P main(V v) { P o; o.p=float4(v.p,1); o.c=float4(v.c,1); return o; }";
            ComPtr<ID3DBlob> code;
            Check(D3DCompile(shader,sizeof(shader)-1,"ring_count",nullptr,nullptr,"main","vs_4_0",
                             D3DCOMPILE_ENABLE_STRICTNESS,0,&code,nullptr),"Compile ring count shader");
            Check(device_->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&ringHudShader_),
                  "Create ring count shader");
            D3D11_DEPTH_STENCIL_DESC depth{};
            depth.DepthEnable = FALSE; depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
            depth.DepthFunc = D3D11_COMPARISON_ALWAYS;
            Check(device_->CreateDepthStencilState(&depth,&ringHudDepth_),"Create overlay depth state");
        }
        // Host-authored 5x7 label and digits, rendered into the capture too.
        constexpr unsigned glyphs[][7] = {
            {30,17,17,30,20,18,17}, {31,4,4,4,4,4,31}, {17,25,25,21,19,19,17},
            {14,17,16,23,17,17,14}, {15,16,16,14,1,1,30}, {0,0,0,0,0,0,0},
            {14,17,19,21,25,17,14}, {4,12,4,4,4,4,14}, {14,17,1,2,4,8,31},
            {30,1,1,14,1,1,30}, {2,6,10,18,31,2,2}, {31,16,16,30,1,1,30},
            {14,16,16,30,17,17,14}, {31,1,2,4,8,8,8}, {14,17,17,14,17,17,14}, {14,17,17,15,1,1,14}
        };
        std::vector<Vertex> vertices;
        const auto rectangle = [&](float x,float y,float w,float h,bool ink) {
            const auto point=[&](float px,float py) {
                return Vertex{{2*px/width_-1,1-2*py/height_,0},
                              {ink?1.f:.025f,ink?.8f:.035f,ink?.15f:.055f}};
            };
            const auto a=point(x,y),b=point(x+w,y),c=point(x,y+h),d=point(x+w,y+h);
            vertices.insert(vertices.end(),{a,b,c,c,b,d});
        };
        rectangle(8,8,178,37,false);
        const unsigned count=ringCount_.value();
        const unsigned text[]={0,1,2,3,4,5,6+count/100,6+(count/10)%10,6+count%10};
        for (unsigned letter=0;letter<9;++letter) for (unsigned row=0;row<7;++row) for (unsigned column=0;column<5;++column)
            if (glyphs[text[letter]][row] & (1u<<(4-column))) rectangle(16+letter*18.f+column*3.f,16+row*3.f,3,3,true);
        UploadDiagnostic(vertices,ringHudVertices_,ringHudVertexCount_,ringHudCapacity_);
        const UINT stride=sizeof(Vertex),offset=0; const auto buffer=ringHudVertices_.Get();
        context_->OMSetDepthStencilState(ringHudDepth_.Get(),0);
        context_->OMSetBlendState(nullptr,nullptr,0xffffffffu);
        context_->IASetInputLayout(inputLayout_.Get());
        context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context_->IASetVertexBuffers(0,1,&buffer,&stride,&offset);
        context_->VSSetShader(ringHudShader_.Get(),nullptr,0);
        context_->PSSetShader(pixelShader_.Get(),nullptr,0);
        context_->Draw(ringHudVertexCount_,0);
    }
    struct ModelMaterialResource {
        ComPtr<ID3D11Texture2D> texture;
        ComPtr<ID3D11ShaderResourceView> view;
        ComPtr<ID3D11SamplerState> sampler;
    };
    void UploadModelImage(const port::texture::Image& image, ComPtr<ID3D11Texture2D>& texture,
                          ComPtr<ID3D11ShaderResourceView>& view) {
        if (!image.width || !image.height || image.width > 1024 || image.height > 1024 ||
            static_cast<std::uint64_t>(image.width) * image.height * 4 != image.rgba.size())
            throw std::runtime_error("Invalid decoded model texture");
        D3D11_TEXTURE2D_DESC desc = {};
        desc.Width = image.width; desc.Height = image.height; desc.MipLevels = desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_IMMUTABLE; desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA data = {}; data.pSysMem = image.rgba.data(); data.SysMemPitch = image.width * 4;
        Check(device_->CreateTexture2D(&desc, &data, texture.ReleaseAndGetAddressOf()), "Upload model material texture");
        Check(device_->CreateShaderResourceView(texture.Get(), nullptr, view.ReleaseAndGetAddressOf()), "Create model material view");
    }
    void CreateModelPipeline() {
        const char shader[] =
            "struct V { float4 position:POSITION; float2 uv:TEXCOORD; float4 color:COLOR; };"
            "struct P { float4 position:SV_POSITION; float2 uv:TEXCOORD; float4 color:COLOR; };"
            "P VSMain(V v) { P p; p.position=v.position; p.uv=v.uv; p.color=v.color; return p; }"
            "Texture2D image:register(t0); SamplerState imageSampler:register(s0);"
            "cbuffer Material:register(b0) { float4 tint; };"
            "float4 PSMain(P p):SV_TARGET { float4 c=image.Sample(imageSampler,p.uv)*p.color*tint;"
            " clip(c.a-(1.0/255.0)); return c; }";
        const auto compile = [&](const char* entry, const char* target) {
            ComPtr<ID3DBlob> code, errors;
            const HRESULT result = D3DCompile(shader, sizeof(shader)-1, "port_static_model", nullptr, nullptr,
                entry, target, D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
            if (FAILED(result)) {
                const std::string detail = errors ? std::string(static_cast<const char*>(errors->GetBufferPointer()), errors->GetBufferSize()) : "";
                throw std::runtime_error(std::string("Compile model shader: ") + detail + HResultText(result));
            }
            return code;
        };
        const auto vertex = compile("VSMain", "vs_4_0"), pixel = compile("PSMain", "ps_4_0");
        Check(device_->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr, modelVertexShader_.ReleaseAndGetAddressOf()), "Create model vertex shader");
        Check(device_->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(), nullptr, modelPixelShader_.ReleaseAndGetAddressOf()), "Create model pixel shader");
        const D3D11_INPUT_ELEMENT_DESC elements[] = {
            {"POSITION",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,16,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R32G32B32A32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0}
        };
        Check(device_->CreateInputLayout(elements, static_cast<UINT>(std::size(elements)), vertex->GetBufferPointer(),
            vertex->GetBufferSize(), modelInputLayout_.ReleaseAndGetAddressOf()), "Create model vertex layout");
        D3D11_BUFFER_DESC constants = {}; constants.ByteWidth = 16; constants.Usage = D3D11_USAGE_DEFAULT;
        constants.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        Check(device_->CreateBuffer(&constants, nullptr, modelTintBuffer_.ReleaseAndGetAddressOf()), "Create model tint buffer");
        D3D11_BLEND_DESC blend = {};
        auto& target = blend.RenderTarget[0];
        target.BlendEnable = TRUE; target.SrcBlend = D3D11_BLEND_SRC_ALPHA; target.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
        target.BlendOp = D3D11_BLEND_OP_ADD; target.SrcBlendAlpha = D3D11_BLEND_ONE;
        target.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA; target.BlendOpAlpha = D3D11_BLEND_OP_ADD;
        target.RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
        Check(device_->CreateBlendState(&blend, modelBlendState_.ReleaseAndGetAddressOf()), "Create model alpha blend state");
    }
    void CreateTexturePipeline() {
        const char shader[] =
            "struct P { float4 position:SV_POSITION; float2 uv:TEXCOORD; };"
            "P VSMain(uint id:SV_VertexID) {"
            " float2 pos[6] = {float2(-1,1),float2(1,1),float2(-1,-1),float2(-1,-1),float2(1,1),float2(1,-1)};"
            " float2 uv[6] = {float2(0,0),float2(1,0),float2(0,1),float2(0,1),float2(1,0),float2(1,1)};"
            " P p; p.position=float4(pos[id],0,1); p.uv=uv[id]; return p; }"
            "Texture2D image:register(t0); SamplerState pointSampler:register(s0);"
            "float4 PSMain(P p):SV_TARGET {"
            " uint2 cell=(uint2)p.position.xy/8;"
            " float bg=((cell.x+cell.y)&1) ? (192.0/255.0) : (64.0/255.0);"
            " float4 s=image.Sample(pointSampler,p.uv);"
            " return float4(s.rgb*s.a+bg*(1-s.a),1); }";
        const auto compile = [&](const char* entry, const char* target) {
            ComPtr<ID3DBlob> code, errors;
            const HRESULT result = D3DCompile(shader, sizeof(shader)-1, "port_texture", nullptr, nullptr,
                entry, target, D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
            if (FAILED(result)) {
                const std::string detail = errors ? std::string(static_cast<const char*>(errors->GetBufferPointer()), errors->GetBufferSize()) : "";
                throw std::runtime_error(std::string("Compile texture shader: ") + detail + HResultText(result));
            }
            return code;
        };
        const auto vertex = compile("VSMain", "vs_4_0");
        const auto pixel = compile("PSMain", "ps_4_0");
        Check(device_->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr, &textureVertexShader_), "Create texture vertex shader");
        Check(device_->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(), nullptr, &texturePixelShader_), "Create texture pixel shader");
        D3D11_SAMPLER_DESC sampler = {};
        sampler.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
        sampler.ComparisonFunc = D3D11_COMPARISON_NEVER; sampler.MaxLOD = 0;
        Check(device_->CreateSamplerState(&sampler, &textureSampler_), "Create point sampler");
        D3D11_DEPTH_STENCIL_DESC depth = {};
        depth.DepthEnable = FALSE; depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
        depth.DepthFunc = D3D11_COMPARISON_ALWAYS;
        Check(device_->CreateDepthStencilState(&depth, &textureDepthState_), "Create texture depth state");
    }
    void CreatePipeline() {
        const char shader[] =
            "struct V { float3 position:POSITION; float3 color:COLOR; };"
            "struct P { float4 position:SV_POSITION; float4 color:COLOR; };"
            "P VSMain(V v) { P p; p.position=float4(v.position,1); p.color=float4(v.color,1); return p; }"
            "float4 PSMain(P p):SV_TARGET { return p.color; }";
        const auto compile = [&](const char* entry, const char* target) {
            ComPtr<ID3DBlob> code, errors;
            const HRESULT result = D3DCompile(shader, sizeof(shader)-1, "port_diagnostic", nullptr, nullptr,
                entry, target, D3DCOMPILE_ENABLE_STRICTNESS | D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, &code, &errors);
            if (FAILED(result)) {
                const std::string detail = errors ? std::string(static_cast<const char*>(errors->GetBufferPointer()), errors->GetBufferSize()) : "";
                throw std::runtime_error(std::string("Compile diagnostic shader: ") + detail + HResultText(result));
            }
            return code;
        };
        const auto vertex = compile("VSMain", "vs_4_0");
        const auto pixel = compile("PSMain", "ps_4_0");
        Check(device_->CreateVertexShader(vertex->GetBufferPointer(), vertex->GetBufferSize(), nullptr, &vertexShader_), "Create vertex shader");
        Check(device_->CreatePixelShader(pixel->GetBufferPointer(), pixel->GetBufferSize(), nullptr, &pixelShader_), "Create pixel shader");
        const D3D11_INPUT_ELEMENT_DESC elements[] = {
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0}
        };
        Check(device_->CreateInputLayout(elements, static_cast<UINT>(std::size(elements)),
            vertex->GetBufferPointer(), vertex->GetBufferSize(), &inputLayout_), "Create vertex layout");
        D3D11_BUFFER_DESC vertices = {};
        vertices.ByteWidth = sizeof(Vertex)*static_cast<UINT>(kCube.size()); vertices.Usage = D3D11_USAGE_DYNAMIC;
        vertices.BindFlags = D3D11_BIND_VERTEX_BUFFER; vertices.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
        Check(device_->CreateBuffer(&vertices, nullptr, &vertexBuffer_), "Create vertex buffer");
        D3D11_BUFFER_DESC indices = {};
        indices.ByteWidth = sizeof(kIndices); indices.Usage = D3D11_USAGE_IMMUTABLE; indices.BindFlags = D3D11_BIND_INDEX_BUFFER;
        D3D11_SUBRESOURCE_DATA initial = {}; initial.pSysMem = kIndices.data();
        Check(device_->CreateBuffer(&indices, &initial, &indexBuffer_), "Create index buffer");
        D3D11_RASTERIZER_DESC raster = {};
        raster.FillMode = D3D11_FILL_SOLID; raster.CullMode = D3D11_CULL_NONE; raster.DepthClipEnable = TRUE;
        Check(device_->CreateRasterizerState(&raster, &rasterState_), "Create raster state");
        D3D11_DEPTH_STENCIL_DESC depth = {};
        depth.DepthEnable = TRUE; depth.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; depth.DepthFunc = D3D11_COMPARISON_LESS;
        Check(device_->CreateDepthStencilState(&depth, &depthState_), "Create depth state");
    }
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext> context_;
    ComPtr<IDXGISwapChain> swapChain_;
    ComPtr<ID3D11Texture2D> colorTexture_, depthTexture_;
    ComPtr<ID3D11Texture2D> assetTexture_;
    ComPtr<ID3D11ShaderResourceView> assetView_;
    ComPtr<ID3D11RenderTargetView> colorTarget_;
    ComPtr<ID3D11DepthStencilView> depthTarget_;
    ComPtr<ID3D11VertexShader> vertexShader_;
    ComPtr<ID3D11PixelShader> pixelShader_;
    ComPtr<ID3D11VertexShader> textureVertexShader_;
    ComPtr<ID3D11PixelShader> texturePixelShader_;
    ComPtr<ID3D11SamplerState> textureSampler_;
    ComPtr<ID3D11InputLayout> inputLayout_;
    ComPtr<ID3D11Buffer> vertexBuffer_, indexBuffer_;
    ComPtr<ID3D11Buffer> groundVertices_, groundView_;
    ComPtr<ID3D11VertexShader> groundShader_, stageInstanceShader_;
    ComPtr<ID3D11InputLayout> stageInstanceLayout_;
    UINT groundVertexCount_ = 0;
    StageMesh springMesh_, ringMesh_, switchMesh_;
    std::vector<StageInstance> stageInstances_;
    ComPtr<ID3D11Buffer> targetVertices_;
    ComPtr<ID3D11Buffer> solidVertices_;
    UINT solidVertexCount_=0, solidCapacity_=0;
    ComPtr<ID3D11Buffer> ringHudVertices_;
    ComPtr<ID3D11VertexShader> ringHudShader_;
    ComPtr<ID3D11DepthStencilState> ringHudDepth_;
    UINT ringHudVertexCount_ = 0, ringHudCapacity_ = 0;
    std::optional<unsigned> ringCount_;
    port::set_runtime::Vec3 stageOrigin_{};
    std::optional<port::stage_camera::View> followCamera_;
    ComPtr<ID3D11RasterizerState> rasterState_;
    ComPtr<ID3D11DepthStencilState> depthState_;
    ComPtr<ID3D11DepthStencilState> textureDepthState_;
    ComPtr<ID3D11VertexShader> modelVertexShader_;
    ComPtr<ID3D11PixelShader> modelPixelShader_;
    ComPtr<ID3D11InputLayout> modelInputLayout_;
    ComPtr<ID3D11Buffer> modelVertexBuffer_, modelIndexBuffer_, modelTintBuffer_;
    ComPtr<ID3D11BlendState> modelBlendState_;
    ComPtr<ID3D11Texture2D> modelWhiteTexture_;
    ComPtr<ID3D11ShaderResourceView> modelWhiteView_;
    port::model::Model modelGeometry_;
    std::array<double, 3> modelCenter_{};
    double modelRadius_ = 1;
    RwV3d NormalizePosition(const port::model::Position& p) const {
        return {static_cast<float>((p[0] - modelCenter_[0]) / modelRadius_),
                static_cast<float>((p[1] - modelCenter_[1]) / modelRadius_),
                static_cast<float>((p[2] - modelCenter_[2]) / modelRadius_)};
    }
    std::vector<RwV3d> modelPositions_;
    std::vector<RwV3d> transformedModel_;
    std::vector<ModelVertex> projectedModel_;
    std::vector<ModelMaterialResource> modelMaterials_;
    std::vector<LoadedModel::ObjectRange> modelObjectRanges_;
    std::size_t modelVerifiedTextureBytes_ = 0;
    std::size_t modelUniqueTextureUploads_ = 0;
    float cameraPitch_ = -4500, cameraPanX_ = 0, cameraPanY_ = 0, cameraDistance_ = 3.2f;
    D3D_FEATURE_LEVEL featureLevel_ = D3D_FEATURE_LEVEL_10_0;
    unsigned int width_ = 0, height_ = 0;
    unsigned int textureWidth_ = 0, textureHeight_ = 0;
    bool software_ = false;
    std::string adapter_;
};

struct Options {
    bool selfTest = false, textureSelfTest = false, modelSelfTest = false, sceneSelfTest = false, worldSelfTest = false;
    bool collisionSelfTest = false, controllerCameraSelfTest = false, warp = false;
    bool nativeWorld = false, teamDemo = false, teamActionDemo = false, teamSpringDemo = false, teamFollowCamera = false;
    bool teamRingDemo = false, teamFollowDemo = false, teamSolidDemo = false;
    bool teamConcurrentSolidDemo = false;
    bool teamTarget = false;
    bool noCclEngine = false; // ADR-0001 phase 3 opt-out: keep the stage session off the default pair engine.
    int controllerSlot = -1;
    unsigned int frameLimit = 0;
    std::size_t textureIndex = 0;
    std::filesystem::path stagePrefix, teamAssets, teamGround, teamDeath;
    std::optional<std::uint8_t> stageTeam;
    std::filesystem::path report, capture, texture, model, modelTextures, animation, scene, world, worldTextures, collision;
};
Options ParseOptions() {
    int count = 0;
    wchar_t** raw = CommandLineToArgvW(GetCommandLineW(), &count);
    if (!raw) throw std::runtime_error("Reading command line failed");
    std::vector<std::wstring> args;
    try { for (int i = 1; i < count; ++i) args.emplace_back(raw[i]); }
    catch (...) { LocalFree(raw); throw; }
    LocalFree(raw);
    Options options;
    bool textureIndexSpecified = false;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const auto& arg = args[i];
        if (arg == L"--self-test") options.selfTest = true;
        else if (arg == L"--texture-self-test") options.textureSelfTest = true;
        else if (arg == L"--model-self-test") options.modelSelfTest = true;
        else if (arg == L"--scene-self-test") options.sceneSelfTest = true;
        else if (arg == L"--world-self-test") options.worldSelfTest = true;
        else if (arg == L"--collision-self-test") options.collisionSelfTest = true;
        else if (arg == L"--controller-camera-self-test") options.controllerCameraSelfTest = true;
        else if (arg == L"--native") options.nativeWorld = true;
        else if (arg == L"--warp") options.warp = true;
        else if (arg == L"--team-demo" || arg == L"--team-action-demo" || arg == L"--team-spring-demo" ||
                 arg == L"--team-ring-demo" || arg == L"--team-follow-demo" || arg == L"--team-solid-demo" ||
                 arg == L"--team-concurrent-solid-demo") {
            if (options.teamDemo) throw std::runtime_error("Duplicate team demo");
            options.teamDemo = true;
            options.teamActionDemo = arg == L"--team-action-demo";
            options.teamSpringDemo = arg == L"--team-spring-demo";
            options.teamRingDemo = arg == L"--team-ring-demo";
            options.teamFollowDemo = arg == L"--team-follow-demo";
            options.teamSolidDemo = arg == L"--team-solid-demo";
            options.teamConcurrentSolidDemo = arg == L"--team-concurrent-solid-demo";
        }
        else if (arg == L"--team-target") {
            if (options.teamTarget) throw std::runtime_error("Choose --team-target once");
            options.teamTarget = true;
        }
        else if (arg == L"--no-ccl-engine") {
            if (options.noCclEngine) throw std::runtime_error("Choose --no-ccl-engine once");
            options.noCclEngine = true;
        }
        else if (arg == L"--team-camera") {
            if (++i == args.size() || args[i] != L"follow" || options.teamFollowCamera)
                throw std::runtime_error("Choose --team-camera follow once");
            options.teamFollowCamera = true;
        }
        else if (arg == L"--team-assets") {
            if (++i == args.size() || args[i].empty() || !options.teamAssets.empty())
                throw std::runtime_error("Choose one playmodel directory");
            options.teamAssets = args[i];
        }
        else if (arg == L"--team-ground") {
            if (++i == args.size() || args[i].empty() || !options.teamGround.empty())
                throw std::runtime_error("Choose one stage ground collision resource");
            options.teamGround = args[i];
        }
        else if (arg == L"--team-death") {
            if (++i == args.size() || args[i].empty() || !options.teamDeath.empty())
                throw std::runtime_error("Choose one stage death collision resource");
            options.teamDeath = args[i];
        }
        else if (arg == L"--stage-prefix" || arg == L"--stage-team") {
            if (++i == args.size() || args[i].empty()) throw std::runtime_error("A stage option value is missing");
            if (arg == L"--stage-prefix") {
                if (!options.stagePrefix.empty()) throw std::runtime_error("Choose one stage prefix");
                options.stagePrefix = args[i];
            } else {
                if (options.stageTeam || args[i].size() != 1 || args[i][0] < L'0' || args[i][0] > L'3')
                    throw std::runtime_error("Choose one stage team from 0 through 3");
                options.stageTeam = static_cast<std::uint8_t>(args[i][0] - L'0');
            }
        }
        else if (arg == L"--report" || arg == L"--capture" || arg == L"--frames" ||
                 arg == L"--texture" || arg == L"--texture-index" || arg == L"--model" || arg == L"--model-textures" || arg == L"--animation" ||
                 arg == L"--scene" || arg == L"--world" || arg == L"--world-textures" || arg == L"--collision" || arg == L"--controller") {
            if (++i == args.size()) throw std::runtime_error("An option value is missing");
            if (arg == L"--report") options.report = args[i];
            else if (arg == L"--capture") options.capture = args[i];
            else if (arg == L"--texture") options.texture = args[i];
            else if (arg == L"--model") options.model = args[i];
            else if (arg == L"--model-textures") options.modelTextures = args[i];
            else if (arg == L"--animation") {
                if (!options.animation.empty() || args[i].empty()) throw std::runtime_error("Choose one nonempty animation path");
                options.animation = args[i];
            }
            else if (arg == L"--scene") options.scene = args[i];
            else if (arg == L"--world") options.world = args[i];
            else if (arg == L"--world-textures") options.worldTextures = args[i];
            else if (arg == L"--controller") {
                if (options.controllerSlot >= 0 || args[i].size() != 1 || args[i][0] < L'0' || args[i][0] > L'3')
                    throw std::runtime_error("Choose one controller from 0 through 3");
                options.controllerSlot = args[i][0] - L'0';
            }
            else if (arg == L"--collision") {
                if (args[i].empty()) throw std::runtime_error("Collision mode requires a nonempty --collision <CL> path");
                options.collision = args[i];
            }
            else {
                std::size_t used = 0;
                const unsigned long value = std::stoul(args[i], &used);
                if (used != args[i].size()) throw std::runtime_error("Invalid numeric option");
                if (arg == L"--texture-index") {
                    textureIndexSpecified = true;
                    if (value > 4095) throw std::runtime_error("Invalid texture index");
                    options.textureIndex = static_cast<std::size_t>(value);
                } else {
                    if (value < 1 || value > 1000000) throw std::runtime_error("Invalid frame count");
                    options.frameLimit = static_cast<unsigned int>(value);
                }
            }
        } else throw std::runtime_error("Unknown option");
    }
    const unsigned int explicitModes = static_cast<unsigned int>(!options.texture.empty()) +
        static_cast<unsigned int>(!options.model.empty()) + static_cast<unsigned int>(!options.scene.empty()) +
        static_cast<unsigned int>(!options.world.empty()) + static_cast<unsigned int>(!options.collision.empty());
    const unsigned int selfTestModes = static_cast<unsigned int>(options.selfTest) + static_cast<unsigned int>(options.textureSelfTest) +
        static_cast<unsigned int>(options.modelSelfTest) + static_cast<unsigned int>(options.sceneSelfTest) +
        static_cast<unsigned int>(options.worldSelfTest) + static_cast<unsigned int>(options.collisionSelfTest) +
        static_cast<unsigned int>(options.controllerCameraSelfTest);
    if (options.stageTeam.has_value() != !options.stagePrefix.empty())
        throw std::runtime_error("Stage mode requires both --stage-prefix and --stage-team");
    if (!options.teamGround.empty() && options.teamAssets.empty())
        throw std::runtime_error("--team-ground requires --team-assets");
    if (!options.teamDeath.empty() && options.teamGround.empty())
        throw std::runtime_error("--team-death requires --team-ground");
    if (options.teamTarget && options.teamGround.empty())
        throw std::runtime_error("--team-target requires --team-ground and --team-assets");
    if (options.teamFollowCamera && options.teamAssets.empty())
        throw std::runtime_error("--team-camera follow requires --team-assets");
    if (!options.teamAssets.empty() && (!options.stageTeam || explicitModes || selfTestModes))
        throw std::runtime_error("Team assets require a stage team and a dedicated team view");
    if (options.teamDemo && (options.teamAssets.empty() || !options.frameLimit || options.controllerSlot >= 0))
        throw std::runtime_error("Team demo requires team assets and a bounded frame count");
    if ((options.teamActionDemo || options.teamSpringDemo || options.teamRingDemo || options.teamFollowDemo ||
         options.teamSolidDemo || options.teamConcurrentSolidDemo) && options.teamGround.empty())
        throw std::runtime_error("Team action demo requires --team-ground");
    if (options.teamConcurrentSolidDemo && options.frameLimit > 4096)
        throw std::runtime_error("Concurrent solid demo is limited to 4096 tracked frames");
    if (!options.animation.empty() && (options.model.empty() || selfTestModes))
        throw std::runtime_error("Animation requires --model and the interactive host");
    if (options.stageTeam && (selfTestModes || !options.texture.empty() ||
        (!options.model.empty() && options.animation.empty()) || !options.collision.empty()))
        throw std::runtime_error("Stage mode supports an optional world, scene or animated character");
    if (explicitModes > 1 || selfTestModes > 1 || (options.selfTest && explicitModes != 0) ||
        (options.textureSelfTest && (!options.model.empty() || !options.scene.empty() || !options.world.empty() || !options.collision.empty())) ||
        (options.modelSelfTest && (!options.texture.empty() || !options.scene.empty() || !options.world.empty() || !options.collision.empty())) ||
        (options.sceneSelfTest && (!options.texture.empty() || !options.model.empty() || !options.world.empty() || !options.collision.empty())) ||
        (options.worldSelfTest && (!options.texture.empty() || !options.model.empty() || !options.scene.empty() || !options.collision.empty())) ||
        (options.collisionSelfTest && (!options.texture.empty() || !options.model.empty() || !options.scene.empty() || !options.world.empty())) ||
        (options.controllerCameraSelfTest && (!options.texture.empty() || !options.model.empty() || !options.scene.empty() || !options.world.empty())))
        throw std::runtime_error("Choose one cube, texture, model, scene, world or collision mode");
    if (options.textureSelfTest && options.texture.empty())
        throw std::runtime_error("Texture self-test requires --texture <TXD>");
    if (textureIndexSpecified && options.texture.empty())
        throw std::runtime_error("Texture index requires --texture <TXD>");
    if (options.modelSelfTest && options.model.empty()) throw std::runtime_error("Model self-test requires --model <DFF>");
    if (!options.modelTextures.empty() && options.model.empty()) throw std::runtime_error("Model textures require --model <DFF>");
    if (options.sceneSelfTest && options.scene.empty()) throw std::runtime_error("Scene self-test requires --scene <manifest>");
    if (options.worldSelfTest && options.world.empty()) throw std::runtime_error("World self-test requires --world <BSP>");
    if (options.collisionSelfTest && options.collision.empty()) throw std::runtime_error("Collision self-test requires --collision <CL>");
    if (options.controllerCameraSelfTest && options.collision.empty()) throw std::runtime_error("Controller camera self-test requires --collision <CL>");
    if (!options.worldTextures.empty() && options.world.empty()) throw std::runtime_error("World textures require --world <BSP>");
    if (options.nativeWorld && options.world.empty()) throw std::runtime_error("Native world decoding requires --world <RG1/BSP>");
    if (options.controllerSlot >= 0 && (selfTestModes != 0 ||
        (options.model.empty() && options.scene.empty() && options.world.empty() && options.collision.empty() && options.teamAssets.empty())))
        throw std::runtime_error("Controller navigation requires an interactive model, scene, world or collision preview");
    if (!options.report.empty() && options.report.extension() != L".json")
        throw std::runtime_error("Report must use a .json extension");
    if (!options.capture.empty() && options.capture.extension() != L".bmp")
        throw std::runtime_error("Capture must use a .bmp extension");
    std::vector<std::filesystem::path> inputs = {options.texture, options.model, options.modelTextures, options.animation,
        options.scene, options.world, options.worldTextures, options.collision, options.teamGround};
    if (!options.teamAssets.empty()) {
        const auto teamPaths = port::team_assets::InputPaths(options.teamAssets, *options.stageTeam);
        inputs.insert(inputs.end(), teamPaths.begin(), teamPaths.end());
    }
    if (options.stageTeam) {
        const auto paths = port::set_runtime::StageLayoutPaths(options.stagePrefix, options.stageTeam, 0);
        if (!paths) throw std::runtime_error("Invalid stage layout prefix");
        inputs.insert(inputs.end(), paths.value.begin(), paths.value.end());
    }
    for (const auto& input : inputs) {
        if (input.empty()) continue;
        for (const auto& output : {options.report, options.capture}) {
            if (output.empty()) continue;
            if (std::filesystem::weakly_canonical(input) == std::filesystem::weakly_canonical(output) ||
                (std::filesystem::exists(output) && std::filesystem::exists(input) &&
                 std::filesystem::equivalent(input, output)))
                throw std::runtime_error("Output must not overwrite a supplied resource");
        }
    }
    return options;
}

struct LoadedTexture {
    Pixels pixels;
    std::string name;
    unsigned int format = 0;
};
LoadedTexture LoadTexture(const Options& options) {
    auto result = port::texture::DecodeTxdFile(options.texture, options.textureIndex);
    if (!result.ok) throw std::runtime_error("Decode game texture: " + result.error);
    return {{result.image.width, result.image.height, std::move(result.image.rgba)},
            std::move(result.image.name), result.image.gx_format};
}
void DescribeTexture(Report& report, const LoadedTexture& texture) {
    report.hasTexture = true; report.textureName = texture.name;
    report.textureFormat = texture.format;
    report.textureWidth = texture.pixels.width; report.textureHeight = texture.pixels.height;
}

LoadedModel BindModelTextures(port::model::Model geometry, const std::filesystem::path& texturePath,
                              port::preview::ImagePool* sharedPool = nullptr) {
    if (geometry.materials.size() > 4096) throw std::runtime_error("Geometry exceeds preview material budget");
    LoadedModel result;
    port::preview::ImagePool localPool;
    auto& pool = sharedPool ? *sharedPool : localPool;
    result.geometry = std::move(geometry);
    std::vector<port::texture::Image> images;
    const bool needsTextures = std::any_of(result.geometry.materials.begin(), result.geometry.materials.end(),
        [](const port::model::Material& material) { return !material.texture_name.empty(); });
    if (needsTextures) {
        if (texturePath.empty()) throw std::runtime_error("Named geometry materials require an explicit texture dictionary");
        std::error_code error;
        const auto fileSize = std::filesystem::file_size(texturePath, error);
        if (error || fileSize < 28 || fileSize > 256u * 1024u * 1024u)
            throw std::runtime_error("Model texture dictionary is absent or outside the byte budget");
        std::ifstream file(texturePath, std::ios::binary);
        std::vector<std::uint8_t> bytes(static_cast<std::size_t>(fileSize));
        if (!file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())) ||
            file.peek() != std::char_traits<char>::eof()) throw std::runtime_error("Model texture dictionary changed or could not be read");
        const auto top = port::resource::InspectMemory(bytes.data(), bytes.size());
        if (!top.ok || top.chunks.size() != 1 || top.chunks[0].type != 22)
            throw std::runtime_error("Expected one model texture dictionary");
        const auto contents = port::resource::InspectMemory(bytes.data() + 12, bytes.size() - 12);
        if (!contents.ok || contents.chunks.empty() || contents.chunks[0].type != 1 || contents.chunks[0].payload_size != 4)
            throw std::runtime_error("Model texture dictionary has an unsupported count header");
        const std::size_t count = bytes[24] | (static_cast<std::size_t>(bytes[25]) << 8);
        if (count == 0 || count > 4096) throw std::runtime_error("Model texture dictionary exceeds count budget");
        std::size_t cachedBytes = 0;
        for (std::size_t index = 0; index < count; ++index) {
            auto texture = port::texture::DecodeTxdMemory(bytes.data(), bytes.size(), index);
            if (!texture.ok) continue;
            const bool needed = std::any_of(result.geometry.materials.begin(), result.geometry.materials.end(),
                [&texture](const port::model::Material& material) { return material.texture_name == texture.image.name; });
            if (!needed) continue;
            const bool duplicate = std::any_of(images.begin(), images.end(),
                [&texture](const port::texture::Image& image) { return image.name == texture.image.name; });
            if (duplicate) throw std::runtime_error("Model texture dictionary has an ambiguous referenced name");
            if (texture.image.rgba.size() > 128u * 1024u * 1024u - cachedBytes)
                throw std::runtime_error("Referenced model textures exceed preview memory budget");
            cachedBytes += texture.image.rgba.size(); images.push_back(std::move(texture.image));
        }
    }
    for (const auto& material : result.geometry.materials) {
        port::texture::Image image;
        if (material.texture_name.empty()) {
            image.width = image.height = 1; image.rgba = {255,255,255,255};
        } else {
            const auto found = std::find_if(images.begin(), images.end(), [&material](const port::texture::Image& candidate) {
                return candidate.name == material.texture_name;
            });
            if (found == images.end()) throw std::runtime_error("Required model texture is missing or unsupported: " + material.texture_name);
            image = *found; ++result.texturedMaterials;
            if (std::find(result.resolvedNames.begin(), result.resolvedNames.end(), material.texture_name) == result.resolvedNames.end())
                result.resolvedNames.push_back(material.texture_name);
        }
        result.materialImages.push_back(pool.Intern(std::move(image)));
    }
    return result;
}
LoadedModel LoadModel(const Options& options, port::preview::ImagePool* sharedPool = nullptr) {
    auto decoded = port::model::DecodeDffFile(options.model);
    if (!decoded.ok) throw std::runtime_error("Decode static model: " + decoded.error);
    return BindModelTextures(std::move(decoded.model), options.modelTextures, sharedPool);
}
LoadedModel LoadWorld(const Options& options, port::preview::ImagePool* sharedPool = nullptr) {
    if (options.nativeWorld) {
        auto decoded = port::native_world::DecodeFile(options.world);
        if (!decoded.ok) throw std::runtime_error("Decode native GameCube world chunk: " + decoded.error);
        auto result = BindModelTextures(std::move(decoded.model), options.worldTextures, sharedPool);
        result.isWorld = true; result.nativeWorld = true;
        result.worldSectors = decoded.sector_count; result.worldPlanes = decoded.plane_count;
        result.worldFlags = decoded.flags; result.worldInverseOrigin = decoded.inverse_world_origin;
        return result;
    }
    auto decoded = port::world::DecodeWorldFile(options.world);
    if (!decoded.ok) throw std::runtime_error("Decode static BSP world chunk: " + decoded.error);
    auto result = BindModelTextures(std::move(decoded.model), options.worldTextures, sharedPool);
    result.isWorld = true; result.worldSectors = decoded.sectors.size(); result.worldPlanes = decoded.plane_count;
    result.worldFlags = decoded.flags; result.worldInverseOrigin = decoded.inverse_world_origin;
    return result;
}
LoadedModel LoadCollision(const Options& options) {
    const auto decoded = port::collision::ReadFile(options.collision);
    if (!decoded.ok) throw std::runtime_error("Read static collision resource: " + decoded.error);
    auto result = BindModelTextures(port::collision::MakePreviewModel(decoded.resource), {});
    result.isCollision = true;
    result.collisionPositions = decoded.resource.positions.size();
    result.collisionPolygons = decoded.resource.polygons.size();
    result.collisionNodes = decoded.resource.nodes.size();
    result.collisionReferenceOccurrences = decoded.resource.reference_occurrences;
    result.collisionReferencedPolygons = decoded.resource.referenced_polygon_count;
    result.collisionHeaderMaxDepth = decoded.resource.header.max_depth;
    result.collisionDeepestNode = decoded.resource.deepest_node;
    result.collisionBoundsMin = decoded.resource.bounds_min;
    result.collisionBoundsMax = decoded.resource.bounds_max;
    return result;
}
void AppendSceneObject(LoadedModel& merged, LoadedModel source, const port::scene::Object& object) {
    constexpr std::size_t maxVertices = 1024u * 1024u, maxIndices = 3u * 1024u * 1024u;
    if (source.geometry.vertices.size() > maxVertices - merged.geometry.vertices.size() ||
        source.geometry.indices.size() > maxIndices - merged.geometry.indices.size() ||
        source.geometry.materials.size() > 4096u - merged.geometry.materials.size() ||
        source.geometry.meshes.size() > 65536u - merged.geometry.meshes.size())
        throw std::runtime_error("Combined scene geometry exceeds preview budgets");
    const auto vertexOffset = static_cast<std::uint32_t>(merged.geometry.vertices.size());
    const auto indexOffset = static_cast<std::uint32_t>(merged.geometry.indices.size());
    const auto materialOffset = static_cast<std::uint32_t>(merged.geometry.materials.size());
    merged.objectRanges.push_back({merged.geometry.meshes.size(), source.geometry.meshes.size()});
    merged.objectNames.push_back(object.name);
    for (auto vertex : source.geometry.vertices) {
        std::array<float, 3> transformed;
        if (!port::scene::TransformPosition(object, vertex.position, transformed))
            throw std::runtime_error("Authored scene transform produced invalid coordinates");
        vertex.position = transformed;
        for (std::size_t axis = 0; axis < 3; ++axis) {
            merged.geometry.bounds_min[axis] = (std::min)(merged.geometry.bounds_min[axis], transformed[axis]);
            merged.geometry.bounds_max[axis] = (std::max)(merged.geometry.bounds_max[axis], transformed[axis]);
        }
        merged.geometry.vertices.push_back(vertex);
    }
    for (auto index : source.geometry.indices) merged.geometry.indices.push_back(index + vertexOffset);
    for (auto mesh : source.geometry.meshes) {
        mesh.first_index += indexOffset; mesh.material_index += materialOffset;
        merged.geometry.meshes.push_back(mesh);
    }
    for (auto& material : source.geometry.materials) merged.geometry.materials.push_back(std::move(material));
    for (auto& image : source.materialImages) {
        merged.materialImages.push_back(std::move(image));
    }
    for (auto& name : source.resolvedNames)
        if (std::find(merged.resolvedNames.begin(), merged.resolvedNames.end(), name) == merged.resolvedNames.end())
            merged.resolvedNames.push_back(std::move(name));
    merged.texturedMaterials += source.texturedMaterials;
    const auto addCount = [](unsigned int& target, unsigned int count) {
        if (count > (std::numeric_limits<unsigned int>::max)() - target) throw std::runtime_error("Scene source count overflow");
        target += count;
    };
    addCount(merged.geometry.frame_count, source.geometry.frame_count);
    addCount(merged.geometry.geometry_count, source.geometry.geometry_count);
    addCount(merged.geometry.atomic_count, source.geometry.atomic_count);
}
LoadedModel LoadScene(const Options& options) {
    const auto loaded = port::scene::LoadFile(options.scene);
    if (!loaded.ok) throw std::runtime_error("Load authored scene: " + loaded.error);
    LoadedModel merged;
    merged.geometry.bounds_min.fill((std::numeric_limits<float>::max)());
    merged.geometry.bounds_max.fill(-(std::numeric_limits<float>::max)());
    port::preview::ImagePool images;
    for (const auto& object : loaded.scene.objects) {
        for (const auto& input : {object.model_path, object.texture_path}) {
            if (input.empty()) continue;
            for (const auto& output : {options.report, options.capture}) {
                if (!output.empty() && (std::filesystem::weakly_canonical(input) == std::filesystem::weakly_canonical(output) ||
                    (std::filesystem::exists(output) && std::filesystem::exists(input) && std::filesystem::equivalent(input, output))))
                    throw std::runtime_error("Scene output must not overwrite a referenced resource");
            }
        }
        Options sourceOptions = options;
        LoadedModel source;
        if (object.source_kind == port::scene::SourceKind::Model) {
            sourceOptions.model = object.model_path; sourceOptions.modelTextures = object.texture_path;
            source = LoadModel(sourceOptions, &images); ++merged.sceneModels;
        } else {
            sourceOptions.world = object.model_path; sourceOptions.worldTextures = object.texture_path;
            sourceOptions.nativeWorld = object.source_kind == port::scene::SourceKind::NativeWorld;
            source = LoadWorld(sourceOptions, &images);
            if (sourceOptions.nativeWorld) { ++merged.sceneNativeWorlds; } else { ++merged.sceneWorlds; }
        }
        AppendSceneObject(merged, std::move(source), object);
    }
    if (merged.geometry.vertices.empty() || merged.objectRanges.empty()) throw std::runtime_error("Authored scene is empty");
    return merged;
}
void DescribeModel(Report& report, const LoadedModel& model, const Renderer& renderer) {
    report.hasModel = true;
    report.modelVertices = model.geometry.vertices.size(); report.modelTriangles = model.geometry.indices.size() / 3;
    report.modelMeshes = model.geometry.meshes.size(); report.modelFrames = model.geometry.frame_count;
    report.modelGeometries = model.geometry.geometry_count; report.modelAtomics = model.geometry.atomic_count;
    report.texturedMaterials = model.texturedMaterials; report.modelTextureNames = model.resolvedNames;
    report.verifiedTextureBytes = renderer.VerifiedModelTextureBytes();
    report.uniqueTextureUploads = renderer.UniqueModelTextureUploads(); report.textureBindings = model.materialImages.size();
    if (!model.objectRanges.empty()) {
        report.hasScene = true; report.sceneObjects = model.objectRanges.size(); report.sceneObjectNames = model.objectNames;
        report.sceneModels = model.sceneModels; report.sceneWorlds = model.sceneWorlds; report.sceneNativeWorlds = model.sceneNativeWorlds;
    }
    if (model.isWorld) {
        report.hasWorld = true; report.worldSectors = model.worldSectors; report.worldPlanes = model.worldPlanes;
        report.worldMaterials = model.geometry.materials.size(); report.worldFlags = model.worldFlags;
        report.worldInverseOrigin = model.worldInverseOrigin;
        report.nativeWorld = model.nativeWorld;
    }
    if (model.isCollision) {
        report.hasCollision = true;
        report.collisionPositions = model.collisionPositions;
        report.collisionPolygons = model.collisionPolygons;
        report.collisionNodes = model.collisionNodes;
        report.collisionReferenceOccurrences = model.collisionReferenceOccurrences;
        report.collisionReferencedPolygons = model.collisionReferencedPolygons;
        report.collisionHeaderMaxDepth = model.collisionHeaderMaxDepth;
        report.collisionDeepestNode = model.collisionDeepestNode;
        report.collisionBoundsMin = model.collisionBoundsMin;
        report.collisionBoundsMax = model.collisionBoundsMax;
    }
}

std::size_t DifferentPixels(const Pixels& a, const Pixels& b) {
    if (a.width != b.width || a.height != b.height || a.rgba.size() != b.rgba.size())
        throw std::runtime_error("Render comparison dimensions changed");
    std::size_t differences = 0;
    for (std::size_t offset = 0; offset < a.rgba.size(); offset += 4) {
        bool different = false;
        for (std::size_t channel = 0; channel < 3; ++channel)
            different |= std::abs(static_cast<int>(a.rgba[offset + channel]) - static_cast<int>(b.rgba[offset + channel])) > 3;
        differences += different ? 1u : 0u;
    }
    return differences;
}
int ModelSelfTest(const Options& options, Report& report) {
    const bool collisionMode = !options.collision.empty();
    const LoadedModel model = collisionMode ? LoadCollision(options) : !options.world.empty() ? LoadWorld(options) :
        options.scene.empty() ? LoadModel(options) : LoadScene(options);
    if (options.sceneSelfTest && model.objectRanges.size() < 2)
        throw std::runtime_error("Multiobject scene test requires at least two declared objects");
    if (!collisionMode && model.texturedMaterials == 0)
        throw std::runtime_error("Textured model test needs at least one named texture");
    Renderer renderer; renderer.Initialize(nullptr, 320, 320, true);
    renderer.SetModel(model); port::math::Initialize();
    report = renderer.Information(); DescribeModel(report, model, renderer);
    if (collisionMode && (report.verifiedTextureBytes != 4 || report.uniqueTextureUploads != 1 || report.textureBindings != 1))
        throw std::runtime_error("Collision diagnostic requires one byte-verified 1x1 white fallback image");
    renderer.DrawModel(3500); const Pixels first = renderer.Readback();
    renderer.DrawModel(13500); const Pixels second = renderer.Readback();
    renderer.DrawModel(3500, true); const Pixels white = renderer.Readback();
    report.frames = 3;
    for (std::size_t offset = 0; offset < first.rgba.size(); offset += 4) {
        bool colored = false, changed = false, textureEffect = false;
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const int background = static_cast<int>(kBackground[channel] * 255.0f + .5f);
            colored |= std::abs(static_cast<int>(first.rgba[offset + channel]) - background) > 3;
            changed |= std::abs(static_cast<int>(first.rgba[offset + channel]) - static_cast<int>(second.rgba[offset + channel])) > 3;
            textureEffect |= std::abs(static_cast<int>(first.rgba[offset + channel]) - static_cast<int>(white.rgba[offset + channel])) > 3;
        }
        report.coloredPixels += colored ? 1u : 0u; report.changedPixels += changed ? 1u : 0u;
        report.textureEffectPixels += textureEffect ? 1u : 0u;
    }
    if (report.coloredPixels < 64 || report.changedPixels < 16 || (!collisionMode && report.textureEffectPixels < 16))
        throw std::runtime_error(collisionMode ?
            "Collision readback did not establish visible geometry and a changed rotated view" :
            "Model readback did not establish visible rotated and texture-dependent geometry");
    if (options.sceneSelfTest) {
        std::size_t contributingObjects = 0;
        for (std::size_t object = 0; object < model.objectRanges.size(); ++object) {
            renderer.DrawModel(3500, false, object); const Pixels omittedFirst = renderer.Readback();
            renderer.DrawModel(13500, false, object); const Pixels omittedSecond = renderer.Readback();
            const auto contribution = (std::max)(DifferentPixels(first, omittedFirst), DifferentPixels(second, omittedSecond));
            report.objectContributionPixels.push_back(contribution);
            if (contribution >= 4) ++contributingObjects;
            report.frames += 2;
        }
        if (contributingObjects < 2) throw std::runtime_error("Readback did not establish at least two visible scene object contributions");
        report.checks.push_back("Compared object-omission renders at two views; recorded each object's largest visible contribution");
        report.checks.push_back("Combined original coordinates and authored transforms before one scene-wide fit; depth handles occlusion");
    }
    if (collisionMode) {
        report.checks.push_back("Expanded every stored collision polygon into diagnostic triangle vertices with original positions; model_vertices is the expanded count");
        report.checks.push_back("Read back all four uploaded white fallback RGBA bytes and matched 255,255,255,255; no named textures required");
        report.checks.push_back("Rendered depth-tested static collision triangles at two orientations and observed visible geometry and changed pixels");
        report.checks.push_back("Vertex colors are a host diagnostic; raw attributes/groups and tree metadata do not select original surface responses");
        report.checks.push_back("Static collision resource preview only; no original collision traversal, physics, surface behavior or gameplay is executed");
    } else {
        report.checks.push_back("Converted static geometry, triangle ranges and named material bindings; DFF sources also apply baked frame transforms");
        report.checks.push_back("Read back every uploaded model texture RGBA byte and matched decoded source");
        report.checks.push_back("Rendered depth-tested perspective model at two orientations and observed changed pixels");
        report.checks.push_back("Compared the same geometry with real textures versus white bindings to prove texture contribution");
        report.checks.push_back("Host preview camera/materials only; game lighting, animation, sorting and framebuffer parity are not established");
    }
    if (options.worldSelfTest)
        report.checks.push_back(model.nativeWorld ?
            "Expanded indexed GameCube GX world primitives with raw positions preserved; no original visibility, effects, collision or level boot" :
            "Flattened standard BSP leaf geometry with raw positions preserved; this does not boot a level or simulate sector visibility/collision");
    WriteBmp(options.capture, first); report.passed = true; return 0;
}

int TextureSelfTest(const Options& options, Report& report) {
    const LoadedTexture texture = LoadTexture(options);
    Renderer renderer;
    renderer.Initialize(nullptr, texture.pixels.width, texture.pixels.height, true);
    report = renderer.Information(); DescribeTexture(report, texture);
    renderer.SetTexture(texture.pixels);
    const Pixels uploaded = renderer.ReadUploadedTexture();
    if (uploaded.rgba != texture.pixels.rgba)
        throw std::runtime_error("Uploaded texture RGBA differs from decoded source");
    report.checks.push_back("Read back uploaded texture and verified every decoded RGBA byte, including source alpha");
    renderer.DrawTexture();
    const Pixels composite = renderer.Readback();
    report.frames = 1;
    std::size_t nontransparent = 0;
    for (unsigned int y = 0; y < texture.pixels.height; ++y) {
        for (unsigned int x = 0; x < texture.pixels.width; ++x) {
            const std::size_t offset = (static_cast<std::size_t>(y) * texture.pixels.width + x) * 4;
            const unsigned int alpha = texture.pixels.rgba[offset + 3];
            const unsigned int background = ((x / 8 + y / 8) & 1u) ? 192u : 64u;
            bool mismatch = composite.rgba[offset + 3] != 255;
            for (unsigned int channel = 0; channel < 3; ++channel) {
                const unsigned int expected = (texture.pixels.rgba[offset + channel] * alpha +
                    background * (255u - alpha) + 127u) / 255u;
                if (std::abs(static_cast<int>(composite.rgba[offset + channel]) - static_cast<int>(expected)) > 1)
                    mismatch = true;
            }
            ++report.comparedPixels;
            if (mismatch) ++report.mismatchedPixels;
            if (alpha < 255) ++report.transparentPixels;
            if (alpha != 0) ++nontransparent;
        }
    }
    if (report.mismatchedPixels != 0)
        throw std::runtime_error("GPU texture composition differs from expected point-sampled RGBA output");
    if (nontransparent == 0) throw std::runtime_error("Texture self-test requires at least one nontransparent texel");
    report.checks.push_back("Drew a point-sampled texture quad at native dimensions through D3D11 WARP");
    report.checks.push_back("Compared every composite pixel against CPU color/alpha arithmetic within one UNORM step");
    report.checks.push_back("This checks decoded pixels and the Windows display path; console appearance parity is not established");
    WriteBmp(options.capture, composite);
    report.passed = true;
    return 0;
}

int SelfTest(const Options& options, Report& report) {
    Renderer renderer;
    renderer.Initialize(nullptr, 128, 128, true);
    report = renderer.Information();
    report.checks.push_back("Created headless D3D11 WARP device and color/depth targets");
    port::math::Initialize();
    renderer.Draw(0);
    const Pixels first = renderer.Readback();
    renderer.Draw(12000);
    const Pixels second = renderer.Readback();
    report.frames = 2;
    for (std::size_t i = 0; i < second.rgba.size(); i += 4) {
        bool colored = false, changed = false;
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const int expected = static_cast<int>(kBackground[channel]*255.0f+.5f);
            if (std::abs(static_cast<int>(second.rgba[i+channel])-expected) > 2) colored = true;
            if (std::abs(static_cast<int>(second.rgba[i+channel])-static_cast<int>(first.rgba[i+channel])) > 2) changed = true;
        }
        report.coloredPixels += colored ? 1u : 0u;
        report.changedPixels += changed ? 1u : 0u;
    }
    if (report.coloredPixels < 200 || report.changedPixels < 100)
        throw std::runtime_error("GPU readback did not show transformed geometry");
    if (report.coloredPixels > second.width*second.height*3u/4u)
        throw std::runtime_error("Diagnostic geometry unexpectedly covers the image");
    report.checks.push_back("Drew cube vertices transformed by reconstructed matrix.cpp and host math adapters");
    report.checks.push_back("Read back non-background pixels and changed geometry at a second rotation");
    WriteBmp(options.capture, second);
    if (!options.capture.empty()) report.checks.push_back("Saved actual GPU readback as a BMP");
    report.passed = true;
    return 0;
}

struct Application {
    Renderer renderer;
    bool minimized = false;
    bool navigable = false, autoRotate = true;
    float yaw = 3500, pitch = -4500, panX = 0, panY = 0, distance = 3.2f;
    port::preview_input::ControllerState controllerState;
    std::string failure;
};
port::preview_input::Camera PreviewCamera(const Application& application) noexcept {
    return {application.yaw, application.pitch, application.panX, application.panY, application.distance, application.autoRotate};
}
void ApplyNormalizedController(Application& application, const port::input::PadStatus& normalized,
                               double elapsed, bool active) noexcept {
    auto camera = PreviewCamera(application);
    port::preview_input::Update(camera, application.controllerState, normalized, elapsed, active);
    application.yaw = camera.yaw; application.pitch = camera.pitch;
    application.panX = camera.pan_x; application.panY = camera.pan_y;
    application.distance = camera.distance; application.autoRotate = camera.auto_rotate;
}
void DrawPreviewCamera(Application& application) {
    application.renderer.SetPreviewCamera(application.pitch, application.panX, application.panY, application.distance);
    application.renderer.DrawModel(static_cast<std::int32_t>(application.yaw));
}

struct CharacterPlayback {
    port::model::CharacterModel rig;
    port::character::Animation animation;
    std::vector<port::model::Position> firstPositions, positions;
    unsigned int sampledFrames = 0;
    float seconds = 0;
    std::size_t changedPixels = 0, comparedPixels = 0, coloredPixels = 0;

    explicit CharacterPlayback(const Options& options) :
        rig(port::model::CharacterModel::Load(options.model)),
        animation(port::character::LoadAnimation(options.animation)) {
        if (rig.BoneCount() != animation.tracks.size())
            throw std::runtime_error("Animation track count differs from character bone count");
    }

    void Sample(unsigned int frame, double playbackSeconds) {
        seconds = static_cast<float>(std::fmod(playbackSeconds, static_cast<double>(animation.duration)));
        positions = rig.Deform(port::character::SamplePose(animation, seconds));
        if (frame == 0) firstPositions = positions;
        ++sampledFrames;
    }

    void CompareFinalPixels(const Pixels& first, const Pixels& last) {
        if (first.width != last.width || first.height != last.height || first.rgba.size() != last.rgba.size())
            throw std::runtime_error("Animation render comparison dimensions changed");
        comparedPixels = last.rgba.size() / 4;
        for (std::size_t i = 0; i < last.rgba.size(); i += 4) {
            bool changed = false, colored = false;
            for (std::size_t c = 0; c < 3; ++c) {
                const int color = last.rgba[i + c];
                changed |= std::abs(color - first.rgba[i + c]) > 3;
                colored |= std::abs(color - static_cast<int>(kBackground[c] * 255.0f + .5f)) > 3;
            }
            if (changed) ++changedPixels;
            if (colored) ++coloredPixels;
        }
    }

    void Describe(Report& report) const {
        report.animationBones = rig.BoneCount();
        report.animationTracks = animation.tracks.size();
        report.animationSampledFrames = sampledFrames;
        report.animationDuration = animation.duration;
        report.animationFinalSeconds = seconds;
        for (std::size_t i = 0; i < positions.size(); ++i)
            if (positions[i] != firstPositions[i]) ++report.animationMovedVertices;
        report.animationChangedPixels = changedPixels;
        report.animationPixelsCompared = comparedPixels;
        report.changedPixels = changedPixels;
        report.coloredPixels = coloredPixels;
    }
};
class TeamPlayback {
public:
    TeamPlayback(const std::filesystem::path& dir, std::uint8_t team) : members_(port::team_assets::Load(dir, team)) {}

    LoadedModel Bind(const port::stage_session::SummaryData& stage) {
        const auto& initial = stage.formation;
        initialCamera_ = stage.camera;
        LoadedModel model;
        model.geometry.bounds_min.fill((std::numeric_limits<float>::max)());
        model.geometry.bounds_max.fill(-(std::numeric_limits<float>::max)());
        port::preview::ImagePool images;
        previous_ = initial.positions;
        for (std::size_t i = 0; i < members_.size(); ++i) {
            const auto& member = members_[i];
            port::scene::Object object;
            object.name = member.name;
            object.translation = RelativePosition(initial, i);
            object.rotation_degrees[1] = initial.yaw * (360.0f / 65536.0f);
            AppendSceneObject(model, BindModelTextures(member.model.bind_model, member.textures, &images), object);
            ++model.sceneModels;
        }
        posed_.reserve(model.geometry.vertices.size());
        return model;
    }

    void Tick(const port::stage_team::State& state) {
        for (std::size_t i = 0; i < members_.size(); ++i) {
            const auto& p = state.positions[i];
            const auto& old = previous_[i];
            const float dx = p.x-old.x, dy = p.y-old.y, dz = p.z-old.z;
            // Sub-millimetric convergence in the formation is visually stationary.
            const bool moved = dx*dx + dy*dy + dz*dz > .000001f;
            ++(moved ? moveTicks_[i] : idleTicks_[i]);
            TeamClip next = moved ? TeamClip::Move : TeamClip::Idle;
            if (state.terrain_enabled && !state.grounded[i] && members_[i].forward_jump) {
                next = TeamClip::ForwardJump;
            }
            using Action = port::stage_team::Action;
            if (i == state.leader && state.action != Action::None && members_[i].role_action) {
                next = state.action == Action::SpeedDash ? TeamClip::SpeedDash :
                       state.action == Action::PowerStrike ? TeamClip::PowerStrike : TeamClip::Flight;
                ++actionClipTicks_[i];
            } else if (i != state.leader && state.action == Action::Flight && members_[i].flight) {
                next = TeamClip::CarriedFlight;
                ++carryClipTicks_[i];
            }
            if (next == TeamClip::ForwardJump) ++jumpClipTicks_[i];
            clipTick_[i] = next != clips_[i] ? 0 : clipTick_[i] + 1;
            if (next == TeamClip::SpeedDash || next == TeamClip::PowerStrike || next == TeamClip::Flight)
                clipTick_[i] = state.action_tick;
            clips_[i] = next;
        }
        previous_ = state.positions;
    }

    void Draw(Application& app, const port::stage_session::SummaryData& stage, const port::stage_solids::World& solids, bool verify) {
        const auto& state = stage.formation;
        constexpr double radians = 6.2831853071795864769 / 65536.0;
        const float sine = static_cast<float>(std::sin(state.yaw * radians));
        const float cosine = static_cast<float>(std::cos(state.yaw * radians));
        posed_.clear();
        for (std::size_t i = 0; i < members_.size(); ++i) {
            const auto& member = members_[i];
            const bool jumping = clips_[i] == TeamClip::ForwardJump;
            const auto& locomotion = clips_[i] == TeamClip::Move ? member.move : member.idle;
            const bool dash = clips_[i] == TeamClip::SpeedDash, strike = clips_[i] == TeamClip::PowerStrike;
            const bool action = dash || strike || clips_[i] == TeamClip::Flight;
            const auto& clip = action ? *member.role_action : clips_[i] == TeamClip::CarriedFlight ? *member.flight :
                               jumping ? *member.forward_jump : locomotion;
            const double elapsed = static_cast<double>(clipTick_[i]) / 60;
            // Fit one attack cycle to its authored action duration. Flight loops;
            // jumps retain the existing endpoint hold through landing.
            clipSeconds_[i] = dash || strike ? clip.duration * static_cast<float>(clipTick_[i]) /
                static_cast<float>((dash ? port::stage_team::kDashTicks : port::stage_team::kStrikeTicks) - 1) :
                static_cast<float>(jumping ? (std::min)(elapsed, static_cast<double>(clip.duration))
                                           : std::fmod(elapsed, clip.duration));
            const auto local = member.model.Deform(port::character::SamplePose(clip, clipSeconds_[i]));
            const auto translation = RelativePosition(state, i);
            for (const auto& p : local) {
                posed_.push_back({cosine*p[0] + sine*p[2] + translation[0], p[1] + translation[1],
                                  cosine*p[2] - sine*p[0] + translation[2]});
            }
            ++samples_[i];
        }
        app.renderer.SetStageOrigin(state.positions[state.leader]);
        app.renderer.SetSprings(stage.springs.live);
        app.renderer.SetSwitches(stage.switches);
        app.renderer.SetSolids(solids);
        solids_.clear();
        for (const auto& body : solids.Bodies()) if (body) solids_.push_back(*body);
        if (state.terrain_enabled) app.renderer.SetRings(stage.rings,stage.frames);
        if (stage.target) app.renderer.SetBreakableTarget(*stage.target);
        if (stage.camera) app.renderer.SetFollowCamera(*stage.camera);
        else app.renderer.SetPreviewCamera(app.pitch, app.panX, app.panY, app.distance);
        app.renderer.SetPose(posed_);
        const auto yaw = static_cast<std::int32_t>(app.yaw);
        app.renderer.DrawModel(yaw);
        if (!verify) return;
        const auto all = app.renderer.Readback();
        for (std::size_t i = 0; i < members_.size(); ++i) {
            app.renderer.DrawModel(yaw, false, i);
            const auto omitted = app.renderer.Readback();
            contributions_.push_back(DifferentPixels(all, omitted));
        }
        if (state.terrain_enabled) {
            constexpr auto allObjects = (std::numeric_limits<std::size_t>::max)();
            app.renderer.DrawModel(yaw, false, allObjects, Renderer::OmitStage::Ground);
            groundPixels_ = DifferentPixels(all, app.renderer.Readback());
            app.renderer.DrawModel(yaw, false, allObjects, Renderer::OmitStage::Solids);
            solidPixels_ = DifferentPixels(all, app.renderer.Readback());
            app.renderer.DrawModel(yaw, false, allObjects, Renderer::OmitStage::Springs);
            springPixels_ = DifferentPixels(all, app.renderer.Readback());
            app.renderer.DrawModel(yaw, false, allObjects, Renderer::OmitStage::Switches);
            switchPixels_ = DifferentPixels(all, app.renderer.Readback());
            app.renderer.DrawModel(yaw, false, allObjects, Renderer::OmitStage::Rings);
            ringPixels_ = DifferentPixels(all, app.renderer.Readback());
            app.renderer.DrawModel(yaw, false, allObjects, Renderer::OmitStage::RingHud);
            ringHudPixels_ = DifferentPixels(all, app.renderer.Readback());
            if (stage.target) {
                app.renderer.DrawModel(yaw, false, allObjects, Renderer::OmitStage::Target);
                targetPixels_ = DifferentPixels(all, app.renderer.Readback());
            }
            app.renderer.SetSprings(stage.springs.live, true);
            app.renderer.DrawModel(yaw);
            springDeformedPixels_ = DifferentPixels(all, app.renderer.Readback());
            app.renderer.SetSprings(stage.springs.live);
        }
        if (stage.camera) {
            // Redraw the current positions and terrain through the initial world
            // camera so animation and movement cannot account for this difference.
            app.renderer.SetFollowCamera(initialCamera_.value());
            app.renderer.DrawModel(0);
            cameraChangedPixels_ = DifferentPixels(all, app.renderer.Readback());
            app.renderer.SetFollowCamera(*stage.camera);
        }
        app.renderer.DrawModel(yaw);
    }

    void Describe(Report& report, const Options& options) const {
        report.teamInput = options.teamConcurrentSolidDemo ? "concurrent_solid_demo" : options.teamSolidDemo ? "solid_demo" :
                           options.teamFollowDemo ? "follow_demo" : options.teamRingDemo ? "ring_demo" :
                           options.teamSpringDemo ? "spring_demo" : options.teamActionDemo ? "action_demo" : options.teamDemo ? "demo" :
                           options.controllerSlot >= 0 ? "xinput" : "keyboard";
        report.teamMoveTicks = moveTicks_; report.teamIdleTicks = idleTicks_;
        report.teamJumpClipTicks = jumpClipTicks_; report.teamSamples = samples_;
        report.teamActionClipTicks = actionClipTicks_; report.teamCarryClipTicks = carryClipTicks_;
        report.teamClips = clips_; report.teamClipSeconds = clipSeconds_;
        report.objectContributionPixels = contributions_;
        report.groundPixels = groundPixels_;
        report.solidPixels = solidPixels_;
        report.solids = solids_;
        report.cameraChangedPixels = cameraChangedPixels_;
        report.springPixels = springPixels_;
        report.switchPixels = switchPixels_;
        report.springDeformedPixels = springDeformedPixels_;
        report.ringPixels = ringPixels_; report.ringHudPixels = ringHudPixels_;
        report.targetPixels = targetPixels_;
    }
private:
    static port::model::Position RelativePosition(const port::stage_team::State& state, std::size_t member) {
        const auto& p = state.positions[member];
        const auto& origin = state.positions[state.leader]; // Translation-only tracking camera.
        return {p.x-origin.x, p.y-origin.y, p.z-origin.z};
    }
    std::array<port::team_assets::Member,3> members_;
    std::array<port::set_runtime::Vec3,3> previous_{};
    std::array<TeamClip,3> clips_{};
    std::array<float,3> clipSeconds_{};
    std::array<std::uint64_t,3> clipTick_{}, moveTicks_{}, idleTicks_{}, jumpClipTicks_{}, samples_{};
    std::array<std::uint64_t,3> actionClipTicks_{}, carryClipTicks_{};
    std::vector<port::model::Position> posed_;
    std::vector<std::size_t> contributions_;
    std::optional<std::size_t> groundPixels_;
    std::optional<std::size_t> solidPixels_;
    std::vector<port::stage_solids::Body> solids_;
    std::optional<std::size_t> springPixels_, springDeformedPixels_;
    std::optional<std::size_t> switchPixels_;
    std::optional<std::size_t> ringPixels_, ringHudPixels_;
    std::optional<std::size_t> targetPixels_;
    std::optional<port::stage_camera::View> initialCamera_;
    std::optional<std::size_t> cameraChangedPixels_;
};

port::input::PadStatus TeamInput(HWND window, const Options& options, std::uint64_t tick) {
    port::input::Pads raw{};
    auto& pad = raw.front();
    if (options.teamConcurrentSolidDemo) {
        if (tick >= 51 && tick < 80) pad.stick_x = 72;
    } else if (options.teamSolidDemo) {
        if (tick==120) pad.buttons=port::input::kButtonA;
    } else if (options.teamFollowDemo) {
        // Two jumps across the authored traversal course, then a right turn.
        // Waiting first also permits the original elevated Chaotix start.
        if (tick >= 50 && tick < 142) pad.stick_y = 127;
        if (tick >= 142 && tick < 163) pad.stick_x = 127;
        if (tick == 56 || tick == 98) pad.buttons = port::input::kButtonA;
    } else if (options.teamRingDemo) {
        if (tick == 50) pad.buttons = port::input::kButtonB;
    } else if (options.teamSpringDemo) {
        // Same normalized path as interactive controls. Dash into a nearby
        // authored spring, then steer away after its control lock and land.
        if (tick == 50) pad.buttons = port::input::kButtonB;
        if (tick >= 64 && tick < 100) pad.stick_y = 127;
    } else if (options.teamActionDemo) {
        // Give elevated starts time to land, then exercise all three roles.
        if (tick == 76 || tick == 120) pad.buttons |= port::input::kButtonY;
        if (tick == 50 || tick == 80 || (tick >= 124 && tick < 214)) pad.buttons |= port::input::kButtonB;
    } else if (options.teamDemo) {
        if (tick < 24 || (tick >= 48 && tick < 64)) pad.stick_y = 127;
        if (tick >= 24 && tick < 48) pad.stick_x = 127;
        if (tick == 24 || tick == 48) pad.buttons = port::input::kButtonX;
        if (!options.teamGround.empty() && (tick == 6 || tick == 90)) pad.buttons |= port::input::kButtonA;
    } else if (GetForegroundWindow() != window) {
        pad.error = -1;
    } else if (options.controllerSlot >= 0) {
        pad = port::xinput::Map(port::xinput::PollSlot(static_cast<std::size_t>(options.controllerSlot)));
    } else {
        const auto down = [](int key) { return GetAsyncKeyState(key) < 0; };
        pad.stick_x = static_cast<std::int8_t>(127 * (down(VK_RIGHT) - down(VK_LEFT)));
        pad.stick_y = static_cast<std::int8_t>(127 * (down(VK_UP) - down(VK_DOWN)));
        if (down('X')) pad.buttons |= port::input::kButtonX;
        if (down('Y')) pad.buttons |= port::input::kButtonY;
        if (down('B')) pad.buttons |= port::input::kButtonB;
        if (!options.teamGround.empty() && down(VK_SPACE)) pad.buttons |= port::input::kButtonA;
    }
    return port::input::Normalize(raw)[0];
}

LRESULT CALLBACK WindowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    Application* application = reinterpret_cast<Application*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        application = static_cast<Application*>(reinterpret_cast<CREATESTRUCTW*>(lParam)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(application));
    }
    try {
        switch (message) {
        case WM_SIZE:
            if (application) {
                application->minimized = wParam == SIZE_MINIMIZED;
                if (application->minimized) application->controllerState = {};
                const auto width = static_cast<unsigned int>(LOWORD(lParam));
                const auto height = static_cast<unsigned int>(HIWORD(lParam));
                if (!application->minimized && width && height && application->renderer.Ready())
                    application->renderer.Resize(width, height);
            }
            return 0;
        case WM_KILLFOCUS:
            if (application) application->controllerState = {};
            return 0;
        case WM_ACTIVATEAPP:
            if (application && !wParam) application->controllerState = {};
            return 0;
        case WM_KEYDOWN:
            if (wParam == VK_ESCAPE) DestroyWindow(window);
            else if (application && application->navigable) {
                bool cameraChanged = true;
                switch (wParam) {
                case VK_LEFT: application->yaw -= 700; break;
                case VK_RIGHT: application->yaw += 700; break;
                case VK_UP: application->pitch = (std::max)(-15000.0f, application->pitch - 500); break;
                case VK_DOWN: application->pitch = (std::min)(15000.0f, application->pitch + 500); break;
                case 'W': application->panY = (std::min)(5.0f, application->panY + .05f); break;
                case 'S': application->panY = (std::max)(-5.0f, application->panY - .05f); break;
                case 'A': application->panX = (std::max)(-5.0f, application->panX - .05f); break;
                case 'D': application->panX = (std::min)(5.0f, application->panX + .05f); break;
                case 'Q': application->distance = (std::max)(1.35f, application->distance - .15f); break;
                case 'E': application->distance = (std::min)(12.0f, application->distance + .15f); break;
                case 'R':
                    application->yaw = 3500; application->pitch = -4500;
                    application->panX = application->panY = 0; application->distance = 3.2f; break;
                case VK_SPACE:
                    if ((static_cast<std::uintptr_t>(lParam) & (1u << 30)) == 0) application->autoRotate = !application->autoRotate;
                    cameraChanged = false; break;
                default: cameraChanged = false; break;
                }
                if (cameraChanged) application->autoRotate = false;
            }
            return 0;
        case WM_CLOSE: DestroyWindow(window); return 0;
        case WM_DESTROY: PostQuitMessage(0); return 0;
        case WM_PAINT: ValidateRect(window, nullptr); return 0;
        }
    } catch (const std::exception& error) {
        if (application) application->failure = error.what();
        PostQuitMessage(1);
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

int ControllerCameraSelfTest(const Options& options, Report& report) {
    const LoadedModel model = LoadCollision(options);
    Application application;
    application.navigable = true; application.autoRotate = false;
    application.renderer.Initialize(nullptr, 320, 320, true);
    application.renderer.SetModel(model); port::math::Initialize();
    DrawPreviewCamera(application); const Pixels baseline = application.renderer.Readback();
    // Authored raw Windows value snapshots. No device poll, SDK injection or
    // recorded controller data is involved in this headless join test.
    const auto applyRaw = [&](const port::xinput::Snapshot& rawSnapshot, bool active = true) {
        port::input::Pads raw{}; raw[0] = port::xinput::Map(rawSnapshot);
        const auto normalized = port::input::Normalize(raw);
        ApplyNormalizedController(application, normalized[0], .1, active);
    };
    port::xinput::Snapshot horizontal; horizontal.status = port::xinput::kSuccess;
    horizontal.left_x = horizontal.right_x = 32767; horizontal.trigger_right = 255;
    applyRaw(horizontal);
    port::xinput::Snapshot vertical; vertical.status = port::xinput::kSuccess;
    vertical.left_y = vertical.right_y = 32767; vertical.trigger_right = 255;
    applyRaw(vertical);
    if (application.yaw != 5300 || application.pitch != -5700 || std::fabs(application.panX - .15f) > .0001f ||
        std::fabs(application.panY - .15f) > .0001f || std::fabs(application.distance - 2.7f) > .0001f || application.autoRotate)
        throw std::runtime_error("Authored controller pipeline did not produce the expected preview camera");
    DrawPreviewCamera(application); const Pixels changed = application.renderer.Readback();
    const auto moved = PreviewCamera(application);
    port::xinput::Snapshot disconnected;
    applyRaw(disconnected); applyRaw(horizontal, false);
    const auto neutral = PreviewCamera(application);
    if (neutral.yaw != moved.yaw || neutral.pitch != moved.pitch || neutral.pan_x != moved.pan_x ||
        neutral.pan_y != moved.pan_y || neutral.distance != moved.distance || neutral.auto_rotate != moved.auto_rotate ||
        application.controllerState.armed)
        throw std::runtime_error("Disconnected or inactive controller changed the preview camera");
    port::xinput::Snapshot released; released.status = port::xinput::kSuccess; applyRaw(released);
    port::xinput::Snapshot reset = released; reset.buttons = port::xinput::kB; applyRaw(reset);
    if (application.yaw != 3500 || application.pitch != -4500 || application.panX != 0 || application.panY != 0 ||
        application.distance != 3.2f || application.autoRotate)
        throw std::runtime_error("Authored controller reset did not restore the stationary preview camera");
    DrawPreviewCamera(application); const Pixels restored = application.renderer.Readback();
    if (restored.rgba != baseline.rgba) throw std::runtime_error("Controller reset readback differs from the baseline view");
    report = application.renderer.Information(); DescribeModel(report, model, application.renderer); report.frames = 3;
    for (std::size_t offset = 0; offset < baseline.rgba.size(); offset += 4) {
        bool colored = false, different = false;
        for (std::size_t channel = 0; channel < 3; ++channel) {
            const int background = static_cast<int>(kBackground[channel] * 255.0f + .5f);
            colored |= std::abs(static_cast<int>(baseline.rgba[offset + channel]) - background) > 3;
            different |= std::abs(static_cast<int>(baseline.rgba[offset + channel]) - static_cast<int>(changed.rgba[offset + channel])) > 3;
        }
        report.coloredPixels += colored ? 1u : 0u; report.changedPixels += different ? 1u : 0u;
    }
    if (report.coloredPixels < 64 || report.changedPixels < 16)
        throw std::runtime_error("Authored controller preview did not establish visible and changed geometry");
    report.checks.push_back("Authored raw Windows snapshots passed through mapping, original normalization and the same application camera adapter used by interactive previews");
    report.checks.push_back("Rendered baseline, controller-changed and reset views in headless WARP; reset readback matches baseline byte for byte");
    report.checks.push_back("Disconnected/inactive authored inputs left the camera unchanged and cleared button history");
    report.checks.push_back("This is an authored host preview integration test; no physical controller poll, original gameplay control or retail camera parity is claimed");
    WriteBmp(options.capture, changed); report.passed = true; return 0;
}

int Interactive(HINSTANCE instance, int show, const Options& options, Report& report) {
    LoadedTexture texture;
    LoadedModel model;
    std::optional<CharacterPlayback> playback;
    std::optional<TeamPlayback> team;
    const bool textureMode = !options.texture.empty();
    const bool sceneMode = !options.scene.empty();
    const bool worldMode = !options.world.empty();
    const bool collisionMode = !options.collision.empty();
    const bool modelMode = !options.teamAssets.empty() || !options.model.empty() || sceneMode || worldMode || collisionMode;
    if (textureMode) texture = LoadTexture(options);
    if (!options.teamAssets.empty()) team.emplace(options.teamAssets, *options.stageTeam);
    else if (!options.animation.empty()) {
        playback.emplace(options);
        model = BindModelTextures(playback->rig.bind_model, options.modelTextures);
    } else if (modelMode) {
        model = collisionMode ? LoadCollision(options) : worldMode ? LoadWorld(options) : sceneMode ? LoadScene(options) : LoadModel(options);
    }
    const wchar_t* className = L"HeroesPCPortBootstrap";
    WNDCLASSEXW windowClass = {};
    windowClass.cbSize = sizeof(windowClass); windowClass.hInstance = instance;
    windowClass.lpfnWndProc = WindowProcedure; windowClass.lpszClassName = className;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    if (!windowClass.hCursor) throw std::runtime_error("Loading window cursor failed");
    if (!RegisterClassExW(&windowClass) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        throw std::runtime_error("Registering host window failed");
    Application application;
    application.navigable = modelMode && !team;
    application.autoRotate = !sceneMode && !worldMode && !collisionMode && !playback && !team;
    if (team) { application.yaw = 0; application.pitch = -8000; }
    RECT bounds = {0,0,960,640};
    if (!AdjustWindowRectEx(&bounds, WS_OVERLAPPEDWINDOW, FALSE, 0)) throw std::runtime_error("Sizing host window failed");
    HWND window = CreateWindowExW(0, className, options.stageTeam ? L"Heroes PC Port - stage task loop" :
        collisionMode ? L"Heroes PC Port - collision diagnostic (arrows orbit, WASD pan, Q/E zoom)" :
        worldMode ? L"Heroes PC Port - world chunk preview (arrows orbit, WASD pan, Q/E zoom)" :
        sceneMode ? L"Heroes PC Port - scene preview (arrows orbit, WASD pan, Q/E zoom)" :
        playback ? L"Heroes PC Port - animated character" :
        modelMode ? L"Heroes PC Port - static model preview" : textureMode ?
        L"Heroes PC Port - texture preview" : L"Heroes PC Port - early Windows graphics test",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, bounds.right-bounds.left, bounds.bottom-bounds.top,
        nullptr, nullptr, instance, &application);
    if (!window) throw std::runtime_error("Creating host window failed");
    std::unique_ptr<port::stage_session::Session> stage;
    port::stage_solids::Id demoSolid=0, demoWall=0;
    port::stage_solids::Vector demoSolidOrigin{};
    bool stageCloseAttempted = false;
    std::uint64_t stageTickMicroseconds = 0;
    try {
        if (options.stageTeam)
            stage = port::stage_session::Session::Open(options.stagePrefix, *options.stageTeam, team.has_value(),
                                                       options.teamGround, options.teamFollowCamera, options.teamTarget);
        if (stage && options.noCclEngine) stage->DisableCclEngine();
        if (stage && !options.teamDeath.empty()) stage->EnableDeathSurfaces(options.teamDeath);
        if (team) model = team->Bind(stage->Summary());
        if (options.teamSolidDemo || options.teamConcurrentSolidDemo) {
            const auto& p=stage->Summary().formation.positions[0];
            const auto floor=stage->Ground()->Probe(p.x,p.y,p.z,4,256);
            if (!floor) throw std::runtime_error("Solid demo requires support below its locator");
            demoSolidOrigin={p.x,floor->y-2,p.z};
            demoSolid=stage->AddSolid(demoSolidOrigin,{32,2,32});
            if (options.teamSolidDemo) {
                demoWall=stage->AddSolid({demoSolidOrigin[0]+45.5f,demoSolidOrigin[1]+12,demoSolidOrigin[2]},
                                         {4,10,5});
                std::vector<port::stage_solids::Vector> deckPath, wallPath;
                deckPath.reserve(101); wallPath.reserve(101);
                for (std::uint64_t tick=0;tick<=100;++tick) {
                    auto deck=demoSolidOrigin;
                    const float lift=static_cast<float>(std::clamp<std::uint64_t>(tick,60,68)-60)*.5f;
                    const float travel=static_cast<float>(std::clamp<std::uint64_t>(tick,68,100)-68)*.625f;
                    deck[0]+=travel; deck[1]+=lift;
                    deckPath.push_back(deck);
                    auto wall=demoSolidOrigin;
                    wall[0]+=45.5f-travel; wall[1]+=12;
                    wallPath.push_back(wall);
                }
                stage->TrackSolid(demoSolid,std::move(deckPath));
                stage->TrackSolid(demoWall,std::move(wallPath));
            } else {
                auto secondOrigin=demoSolidOrigin;
                secondOrigin[0]-=30;
                demoWall=stage->AddSolid(secondOrigin,{32,2,32});
                std::vector<port::stage_solids::Vector> firstPath, secondPath;
                firstPath.reserve(options.frameLimit); secondPath.reserve(options.frameLimit);
                for (std::uint64_t tick=0;tick<options.frameLimit;++tick) {
                    const std::uint64_t active=tick>50?tick-50:0;
                    const float shared=static_cast<float>((std::min<std::uint64_t>)(active,20))*.25f;
                    const float after=static_cast<float>(active>20?active-20:0);
                    auto first=demoSolidOrigin;
                    auto second=secondOrigin;
                    first[0]-=shared+after*.2f;
                    second[0]-=shared+after*.5f;
                    if (tick>=50) { first[1]+=.1f; second[1]+=.1f; }
                    firstPath.push_back(first);
                    secondPath.push_back(second);
                }
                stage->TrackSolid(demoSolid,std::move(firstPath));
                stage->TrackSolid(demoWall,std::move(secondPath));
            }
        }
        RECT client = {};
        if (!GetClientRect(window, &client)) throw std::runtime_error("Reading host window size failed");
        application.renderer.Initialize(window, static_cast<unsigned int>(client.right), static_cast<unsigned int>(client.bottom), options.warp);
        if (textureMode) application.renderer.SetTexture(texture.pixels);
        if (modelMode) application.renderer.SetModel(model);
        if (stage && stage->Ground()) application.renderer.SetGround(stage->Ground()->Resource());
        port::math::Initialize();
        ShowWindow(window, show);
        const auto start = std::chrono::steady_clock::now();
        auto previousFrameTime = start;
        auto teamClock = start;
        constexpr double tickSeconds = 1.0/60.0;
        double teamRemainder = 0.0;
        unsigned int frames = 0;
        MSG message = {};
        bool running = true;
        while (running) {
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
                if (message.message == WM_QUIT) { running = false; break; }
                TranslateMessage(&message); DispatchMessageW(&message);
            }
            if (!running) break;
            if (application.minimized) {
                WaitMessage();
                teamClock = std::chrono::steady_clock::now();
                continue;
            }
            if (stage) {
                const auto tickStart = std::chrono::steady_clock::now();
                if (team) {
                    teamRemainder += options.teamDemo ? tickSeconds :
                        (std::min)(0.1, std::chrono::duration<double>(tickStart-teamClock).count());
                    teamClock = tickStart;
                    while (teamRemainder >= tickSeconds) {
                        if (demoSolid || demoWall) {
                            const auto tick=stage->Summary().frames;
                            if (tick==180) {
                                if (demoSolid) { stage->RemoveSolid(demoSolid); demoSolid=0; }
                                if (demoWall) { stage->RemoveSolid(demoWall); demoWall=0; }
                            }
                        }
                        stage->Tick(TeamInput(window, options, stage->Summary().frames));
                        team->Tick(stage->Summary().formation);
                        teamRemainder -= tickSeconds;
                    }
                } else stage->Tick();
                stageTickMicroseconds += static_cast<std::uint64_t>(
                    std::chrono::duration_cast<std::chrono::microseconds>(
                        std::chrono::steady_clock::now() - tickStart).count());
            }
            const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
            const auto angle = static_cast<std::int32_t>(std::fmod(seconds*9000.0,65536.0));
            if (team) {
                team->Draw(application, stage->Summary(), stage->Solids(),
                           options.frameLimit && frames + 1 == options.frameLimit);
            } else if (modelMode) {
                const auto now = std::chrono::steady_clock::now();
                const double elapsed = (std::min)(.1, std::chrono::duration<double>(now - previousFrameTime).count());
                previousFrameTime = now;
                if (options.controllerSlot >= 0) {
                    const bool active = GetForegroundWindow() == window && !application.minimized && application.navigable;
                    port::input::PadStatus normalized;
                    if (active) {
                        port::input::Pads raw{};
                        raw[0] = port::xinput::Map(port::xinput::PollSlot(static_cast<std::size_t>(options.controllerSlot)));
                        normalized = port::input::Normalize(raw)[0];
                    }
                    ApplyNormalizedController(application, normalized, elapsed, active);
                }
                if (application.autoRotate) application.yaw += static_cast<float>(elapsed * 9000.0);
                application.yaw = std::fmod(application.yaw, 65536.0f);
                if (playback) {
                    const double playbackSeconds = options.frameLimit ? static_cast<double>(frames) / 60.0 : seconds;
                    playback->Sample(frames, playbackSeconds);
                    const bool compare = options.frameLimit && frames + 1 == options.frameLimit;
                    Pixels first;
                    if (compare) {
                        // Redraw time zero at the final view so navigation or a resize
                        // cannot be mistaken for animation in the readback.
                        application.renderer.SetPose(playback->firstPositions);
                        DrawPreviewCamera(application);
                        first = application.renderer.Readback();
                    }
                    application.renderer.SetPose(playback->positions);
                    DrawPreviewCamera(application);
                    if (compare) playback->CompareFinalPixels(first, application.renderer.Readback());
                } else {
                    DrawPreviewCamera(application);
                }
            }
            else if (textureMode) application.renderer.DrawTexture();
            else application.renderer.Draw(angle);
            ++frames;
            // Capture before Present because discard-swap-chain contents after
            // presentation are not guaranteed. Bounded runs capture the final
            // reported frame; unbounded interactive previews capture frame one.
            if (frames == (options.frameLimit ? options.frameLimit : 1) && !options.capture.empty())
                WriteBmp(options.capture, application.renderer.Readback());
            application.renderer.Present();
            if (options.frameLimit && frames >= options.frameLimit) running = false;
        }
        if (!application.failure.empty()) throw std::runtime_error(application.failure);
        report = application.renderer.Information(); report.frames = frames;
        report.stageTickMicroseconds = stageTickMicroseconds;
        if (stage) {
            stageCloseAttempted = true;
            stage->Close();
            report.stage = stage->Summary();
            if (!report.stage->shutdown_clean || ((!team || options.teamDemo) && report.stage->frames != frames))
                throw std::runtime_error("Stage cleanup or presented frame count failed");
        }
        if (textureMode) DescribeTexture(report, texture);
        if (modelMode) DescribeModel(report, model, application.renderer);
        if (playback) playback->Describe(report);
        if (team) team->Describe(report, options);
        if (stage && stage->Ground()) report.groundTriangles = stage->Ground()->Resource().polygons.size();
        report.passed = frames != 0;
        if (!report.passed) throw std::runtime_error("Host closed before any frame was rendered");
        report.checks.push_back(modelMode ?
            (team ? "Drew the three animated team members with stage-space formation offsets and a shared depth buffer" :
            collisionMode ? "Displayed all stored collision polygons with diagnostic colors, white fallback, depth and keyboard orbit/pan/zoom; no original collision behavior or gameplay" :
            worldMode ? "Displayed decoded world chunk with named textures, shared depth and host preview camera" :
            sceneMode ? "Displayed authored multiobject scene with source-relative placement, depth and keyboard orbit/pan/zoom" :
            playback ? "Sampled the character animation and drew the posed mesh through D3D11" :
            "Displayed decoded static model with named material textures, depth and host preview camera") : textureMode ?
            "Displayed decoded game texture on a point-sampled quad over a checkerboard; aspect ratio preserved" :
            "Rendered reconstructed matrix transforms through the native Windows D3D11 host");
        if (collisionMode) {
            report.checks.push_back("model_vertices counts expanded triangle corners; collision_positions counts the serialized position table");
            report.checks.push_back("Raw attribute/group colors are host diagnostics; this preview performs no collision queries or physics");
        }
        if (options.controllerSlot >= 0 && !team)
            report.checks.push_back("Optional controller navigation uses focused-window host preview controls; no original gameplay controls");
        if (IsWindow(window)) DestroyWindow(window);
        return 0;
    } catch (...) {
        const auto failure = std::current_exception();
        if (IsWindow(window)) DestroyWindow(window);
        if (stage && !stageCloseAttempted) {
            stageCloseAttempted = true;
            try {
                stage->Close();
                report.stage = stage->Summary();
            } catch (...) {}
        }
        std::rethrow_exception(failure);
    }
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show) {
    Options options;
    Report report;
    const std::wstring commandLine = GetCommandLineW();
    const bool headlessRequested = commandLine.find(L"--self-test") != std::wstring::npos ||
        commandLine.find(L"--texture-self-test") != std::wstring::npos || commandLine.find(L"--model-self-test") != std::wstring::npos ||
        commandLine.find(L"--scene-self-test") != std::wstring::npos || commandLine.find(L"--world-self-test") != std::wstring::npos ||
        commandLine.find(L"--collision-self-test") != std::wstring::npos ||
        commandLine.find(L"--controller-camera-self-test") != std::wstring::npos ||
        ((commandLine.find(L"--stage-") != std::wstring::npos || commandLine.find(L"--animation") != std::wstring::npos)
          && commandLine.find(L"--frames") != std::wstring::npos);
    try {
        options = ParseOptions();
        report.hasCollision = !options.collision.empty();
        const int code = options.selfTest ? SelfTest(options, report) :
            options.textureSelfTest ? TextureSelfTest(options, report) :
            options.controllerCameraSelfTest ? ControllerCameraSelfTest(options, report) :
            (options.modelSelfTest || options.sceneSelfTest || options.worldSelfTest || options.collisionSelfTest) ? ModelSelfTest(options, report) : Interactive(instance, show, options, report);
        WriteReport(options.report, report);
        return code;
    } catch (const std::exception& error) {
        report.passed = false; report.error = error.what();
        try { WriteReport(options.report, report); } catch (...) {}
        OutputDebugStringA((std::string("Heroes PC port bootstrap: ")+error.what()+"\n").c_str());
        if (!headlessRequested) MessageBoxA(nullptr, error.what(), "PC port graphics test", MB_OK | MB_ICONERROR);
        return 1;
    }
}
