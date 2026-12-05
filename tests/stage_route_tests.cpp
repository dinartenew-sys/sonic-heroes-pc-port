#include "port/stage_route.hpp"

#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>

// Synthetic checks for the host route diagnostics (port::stage_route): waypoint order from a written layout and
// the steering inverse of the team's control rotation. Host tooling, not game behaviour or retail parity.
namespace {
namespace route = port::stage_route;
int checks = 0;
void Check(bool b, const char* why) { ++checks; if (!b) throw std::runtime_error(why); }

struct Placement { std::uint16_t id; float x, y, z; std::int32_t yaw; std::uint16_t number; std::int32_t pitch = 0, roll = 0; };
std::filesystem::path WriteLayout(const std::vector<Placement>& objects) {
    std::vector<std::uint8_t> b(0x18000 + (objects.size() + 1) * 0x24);
    const auto word = [&](std::size_t o, std::uint32_t v) {
        for (unsigned i = 0; i < 4; ++i) b.at(o + i) = static_cast<std::uint8_t>(v >> (24 - 8 * i));
    };
    for (std::size_t i = 0; i < objects.size(); ++i) {
        const auto& o = objects[i];
        const std::size_t s = i * 0x30;
        const float at[3]{o.x, o.y, o.z};
        for (unsigned axis = 0; axis < 3; ++axis) {
            std::uint32_t bits; std::memcpy(&bits, &at[axis], 4); word(s + axis * 4, bits);
        }
        word(s + 12, static_cast<std::uint32_t>(o.pitch));
        word(s + 16, static_cast<std::uint32_t>(o.yaw));
        word(s + 20, static_cast<std::uint32_t>(o.roll));
        word(s + 24, 1); word(s + 32, 1);
        b[s + 40] = static_cast<std::uint8_t>(o.id >> 8); b[s + 41] = static_cast<std::uint8_t>(o.id); b[s + 43] = 20;
        word(s + 0x2C, static_cast<std::uint32_t>(i + 1));
        b.at(0x18000 + (i + 1) * 0x24 + 4) = static_cast<std::uint8_t>(o.number >> 8);
        b.at(0x18000 + (i + 1) * 0x24 + 5) = static_cast<std::uint8_t>(o.number);
    }
    const auto path = std::filesystem::temp_directory_path() /
        ("heroes-route-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".bin");
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
    return path;
}

void Waypoints() {
    // Goal first in the file, posts 2, 0 and 1 out of order, and an unrelated object.
    const auto path = WriteLayout({{0x1B, 9, 9, 9, 0, 0}, {0x0E, 2, 0, 0, 0x4000, 2}, {0x03, 5, 5, 5, 0, 0},
                                   {0x0E, 0, 0, 0, 0, 0}, {0x0E, 1, 0, 0, 0, 0x0100}});
    const auto w = route::Waypoints({path});
    std::filesystem::remove(path);
    Check(w.size() == 4, "Three posts and a goal");
    Check(w[0].number == 0 && w[1].number == 2 && w[2].number == 256 && w[0].x == 0 && w[1].x == 2 && w[2].x == 1,
          "Posts are sorted by their big-endian editor number (0x0100 is 256), not file order");
    Check(w[1].yaw == 0x4000 && w[0].yaw == 0, "Post placement yaw is kept");
    Check(w[3].goal && w[3].number == -1 && w[3].x == 9, "Goal rings follow the posts");
    try { route::Waypoints({std::filesystem::temp_directory_path() / "heroes-route-missing.bin"}); Check(false, "Missing file accepted"); }
    catch (const std::runtime_error&) { ++checks; }
}

// The team's control rotation: world = (x cos + y sin, y cos - x sin) for stick (x, y).
void Steering() {
    for (const std::int32_t yaw : {0, 0x4000, 0x8000, 0x2345, -0x1000}) {
        const port::set_runtime::Vec3 from{10, 0, -5}, to{-30, 7, 40};
        const auto pad = route::Steer(yaw, from, to);
        const double a = yaw * (6.283185307179586 / 65536.0), x = pad.stick_x, y = pad.stick_y;
        const double wx = x * std::cos(a) + y * std::sin(a), wz = y * std::cos(a) - x * std::sin(a);
        const double dx = to.x - from.x, dz = to.z - from.z;
        const double cross = wx * dz - wz * dx, dot = wx * dx + wz * dz;
        Check(dot > 0 && std::abs(cross) / (std::hypot(wx, wz) * std::hypot(dx, dz)) < 0.02,
              "Steering points the rotated stick at the target");
        Check(std::abs(std::hypot(x, y) - 72) < 1.5, "Stick magnitude 72");
    }
    const auto still = route::Steer(0, {0, 0, 0}, {0.5f, 0, 0.5f}, 1);
    Check(still.stick_x == 0 && still.stick_y == 0, "Neutral within the arrival radius");
}

void ObjectsAndChain() {
    // A spring with all three angles, a tri-spring, a ring group, a balloon and a post.
    const auto path = WriteLayout({{0x01, 1, 2, 3, 0x4000, 0, -0x800, 0x3500}, {0x02, 4, 5, 6, 0, 0},
                                   {0x03, 7, 8, 9, 0, 0}, {0x19, 1, 1, 1, 0, 0}, {0x0E, 0, 0, 0, 0, 0}});
    const auto springs = route::Objects({path}, {0x01, 0x02});
    Check(springs.size() == 2 && springs[0].number == 0x01 && springs[1].number == 0x02 && springs[1].x == 4,
          "Objects keeps the requested ids in file order with the id as number");
    Check(springs[0].pitch == -0x800 && springs[0].yaw == 0x4000 && springs[0].roll == 0x3500,
          "Objects keeps placement pitch, yaw and roll");
    const auto route_objects = route::RouteObjects({path});
    Check(route_objects.size() == 4 && route_objects[2].number == 0x03 && route_objects[3].number == 0x19,
          "Route objects include springs, ring groups and balloons but not posts");
    std::filesystem::remove(path);

    route::Waypoint from, to, a, b, c, off;
    to.x = 100; a.x = 50; b.x = 25; c.x = 75; off.x = 50; off.z = 500;
    const auto chain = route::Chain({a, off, c, b}, from, to, 30);
    Check(chain.size() == 3 && chain[0].x == 25 && chain[1].x == 50 && chain[2].x == 75,
          "Chain orders the short hops from start to target and skips the detour");
    Check(route::Chain({a, off, c, b}, from, to, 20).empty(), "Hops beyond the limit leave only the direct hop");
    Check(route::Chain({}, from, to, 30).empty(), "No breadcrumbs, no chain");
    const auto around = route::Chain({a, off, c, b}, from, to, 60, [](std::size_t p, std::size_t q) { return p == 2 || q == 2; });
    Check(around.size() == 2 && around[0].x == 25 && around[1].x == 75, "Blocked hops leave out their breadcrumb");
}
} // namespace

int main() {
    try {
        Waypoints();
        Steering();
        ObjectsAndChain();
        std::cout << "stage_route_tests: " << checks << " checks passed (synthetic)\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "stage_route_tests failed after " << checks << " checks: " << e.what() << '\n';
        return 1;
    }
}
