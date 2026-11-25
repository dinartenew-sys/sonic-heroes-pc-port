#include "port/stage_camera.hpp"
#include "port/stage_ground.hpp"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace {
using port::camera_slot::Vec3;
using port::stage_camera::Follow;
using port::stage_team::State;
int checks = 0;

void Check(bool condition, const char* description) {
    ++checks;
    if (!condition) throw std::runtime_error(description);
}

bool Near(Vec3 value, Vec3 expected) {
    return std::abs(value.x - expected.x) < .001f && std::abs(value.y - expected.y) < .001f &&
           std::abs(value.z - expected.z) < .001f;
}

void TestTranslationAndHandoff() {
    State team;
    team.positions[0] = {10, 100, 30};
    Follow camera(team);
    Check(camera.Snapshot().updates == 0 && camera.Snapshot().leader == 0, "seed before first tick");
    Check(Near(camera.Snapshot().focus, {10,100,30}), "seed focus at the leader's feet");
    Check(Near(camera.Snapshot().eye, {10,146,-42}), "initial eye behind positive Z");
    Check(Near(camera.Snapshot().look, {10,106,32.4f}), "initial look ahead of feet");
    team.positions[2] = {-5,112,33};
    team.leader = 2;
    camera.Step(team);
    Check(camera.Snapshot().leader == 2 && camera.Snapshot().updates == 1, "first tick follows new leader");
    Check(Near(camera.Snapshot().focus, {6.25f,103,30.75f}) &&
          Near(camera.Snapshot().eye, {6.25f,149,-41.25f}),
          "handoff blends the focus and eye one quarter towards the new leader");
    for (int tick = 0; tick < 3; ++tick) camera.Step(team);
    Check(camera.Snapshot().updates == 4 && Near(camera.Snapshot().focus, {-5,112,33}) &&
          Near(camera.Snapshot().eye, {-5,158,-39}),
          "focus reaches the new leader when the blend completes");
    team.positions[2].y -= 12;
    camera.Step(team);
    Check(Near(camera.Snapshot().focus, {-5,100,33}) && Near(camera.Snapshot().eye, {-5,146,-39}),
          "settled camera follows the vertical displacement");
    for (int i = 0; i < 40; ++i) camera.Step(team);
    Check(Near(camera.Snapshot().look, {-5,106,35.4f}), "settled look ahead of the new focus");
}

void TestFocusBlend() {
    State team;
    team.positions[1] = {.5f, 0, 0};
    team.positions[2] = {0, 0, 10};
    Follow camera(team);
    team.leader = 1;
    camera.Step(team);
    Check(Near(camera.Snapshot().focus, {.5f,0,0}),
          "a handoff within one unit completes the blend immediately");
    team.leader = 2;
    camera.Step(team);
    Check(Near(camera.Snapshot().focus, {.375f,0,2.5f}),
          "a second handoff restarts from the current blended focus");
    const auto continuity = camera.Snapshot().focus;
    team.leader = 0;
    camera.Step(team);
    Check(Near(camera.Snapshot().focus, {continuity.x*.75f,0,continuity.z*.75f}),
          "repeated handoffs stay continuous instead of snapping back");
}

void TestReversal() {
    State team;
    Follow camera(team);
    team.yaw = -32768;
    for (int tick = 1; tick <= 16; ++tick) {
        camera.Step(team);
        const auto& view = camera.Snapshot();
        const double angle = tick * 3.141592653589793 / 16.0;
        Check(Near(view.eye, {-72 * static_cast<float>(std::sin(angle)), 46,
                              -72 * static_cast<float>(std::cos(angle))}), "bounded arc through reversal");
        Check(std::hypot(view.eye.x-view.look.x, view.eye.z-view.look.z) > 69, "view never crosses its target");
        if (tick == 1)
            Check(Near(view.look, {.09364f,6,2.39078f}), "slot eases new look by one fifth");
    }
    for (int i = 0; i < 50; ++i) camera.Step(team);
    Check(Near(camera.Snapshot().look, {0,6,-2.4f}), "look settles after reversal");
    Check(camera.Snapshot().updates == 66, "one update per simulation tick");

    team.yaw = -1024;
    Follow wrap(team);
    team.yaw = 1024;
    wrap.Step(team);
    Check(Near(wrap.Snapshot().eye, {-7.05723f,46,-71.6533f}), "yaw takes the short path across zero");
}

port::stage_ground::Ground Walls(std::initializer_list<float> depths) {
    port::collision::Resource resource;
    for (const float z : depths) {
        const auto index = static_cast<std::uint16_t>(resource.positions.size());
        resource.positions.push_back({-50,-50,z});
        resource.positions.push_back({50,-50,z});
        resource.positions.push_back({0,100,z});
        port::collision::Polygon face{};
        face.indices = {index, static_cast<std::uint16_t>(index + 1), static_cast<std::uint16_t>(index + 2)};
        face.neighbors.fill(0xffff);
        resource.polygons.push_back(face);
    }
    resource.header.position_count = static_cast<std::uint16_t>(resource.positions.size());
    resource.header.polygon_count = static_cast<std::uint16_t>(resource.polygons.size());
    return port::stage_ground::Ground(std::move(resource));
}

void TestObstruction() {
    const auto walls = Walls({-50, -20});
    State team;
    Follow camera(team, &walls);
    const auto& view = camera.Snapshot();
    Check(view.obstruction_polygon == std::optional<std::uint32_t>(static_cast<std::uint32_t>(1)),
          "closer wall wins at stage open");
    const auto length = [](Vec3 a, Vec3 b) { return std::hypot(a.x-b.x, a.y-b.y, a.z-b.z); };
    const float ideal = length({0,46,-72}, {0,6,2.4f});
    const float blocked = ideal * 22.4f / 74.4f - 2.0f;
    Check(std::abs(length(view.eye, view.look) - blocked) < .001f && view.eye.z > -20,
          "eye remains two stage units before the nearest wall on its sight line");
    team.positions[0].x = 200;
    camera.Step(team);
    Check(!view.obstruction_polygon && std::abs(length(view.eye, view.look) - (blocked+4)) < .001f,
          "unobstructed view recovers four stage units in one tick");
    for (int i = 0; i < 20; ++i) camera.Step(team);
    Check(Near(view.eye, {200,46,-72}) && Near(view.look, {200,6,2.4f}), "full follow rig restored after clearing wall");
    team.positions[0].x = 0;
    camera.Step(team);
    Check(view.obstruction_polygon == std::optional<std::uint32_t>{1} && std::abs(length(view.eye, view.look) - blocked) < .001f,
          "a new obstruction shortens the rig on the same tick");

    const auto tightWall = Walls({2.39f});
    Follow tight(team, &tightWall);
    const auto& near = tight.Snapshot();
    Check(near.obstruction_polygon == std::optional<std::uint32_t>{0} && Near(near.eye, {0,6,2.4f}) &&
          std::abs(length(near.eye, near.look)-2) < .001f && near.look.z > near.eye.z,
          "wall next to focus preserves a finite forward view without crossing it");
    team.positions[0].x = 200;
    tight.Step(team);
    Check(!near.obstruction_polygon && Near(near.look, {200,6,2.4f}) && std::abs(length(near.eye,near.look)-4) < .001f,
          "close-range aim adjustment leaves the slot smoothing history intact");
}

void TestRejectedState() {
    State team;
    Follow camera(team);
    const auto initial = camera.Snapshot();
    auto rejects = [&](const char* description) {
        bool rejected = false;
        try { camera.Step(team); } catch (const std::invalid_argument&) { rejected = true; }
        Check(rejected, description);
        const auto& view = camera.Snapshot();
        Check(view.updates == initial.updates && view.leader == initial.leader &&
              Near(view.eye, initial.eye) && Near(view.look, initial.look), "rejected input preserves last view");
    };
    team.leader = 3;
    rejects("out-of-range leader");
    team.leader = 0;
    team.positions[0].x = (std::numeric_limits<float>::quiet_NaN)();
    rejects("non-finite leader coordinates");
    team.positions[0] = {1e30f,0,1e30f};
    rejects("collapsed horizontal camera direction");
    team.positions[0] = {0,0,0};
    camera.Step(team);
    Check(camera.Snapshot().updates == 1 && Near(camera.Snapshot().eye, initial.eye), "valid step after rejection");
}
} // namespace

int main() {
    try {
        TestTranslationAndHandoff();
        TestFocusBlend();
        TestReversal();
        TestObstruction();
        TestRejectedState();
        std::cout << "Stage follow camera: " << checks << " checks passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
