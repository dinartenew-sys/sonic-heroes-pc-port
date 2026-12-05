#pragma once

#include "port/input.hpp"
#include "port/set_runtime.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <vector>

// Host route diagnostics, not original game code. Reads a stage's checkpoint posts (SET 0x0E, ordered by their
// editor number, settings bytes 0-1 big-endian) and goal rings (SET 0x1B) from its layout files, and steers a
// leader in a straight line towards a point. Used by the headless route probe to find what blocks a route; it
// is not an autopilot of the original game and does not follow the authored path between posts.
namespace port::stage_route {
struct Waypoint {
    float x = 0, y = 0, z = 0;
    std::int32_t yaw = 0;  // placement angle y
    std::int32_t pitch = 0, roll = 0; // placement angles x and z (Objects only)
    int number = 0;        // post editor number; -1 for a goal ring
    bool goal = false;
};
// Posts sorted by number (file order on ties), then goal rings in file order. Throws on unreadable layouts.
std::vector<Waypoint> Waypoints(const std::vector<std::filesystem::path>& layouts);
// Objects with the given SET ids in file order; number holds the object id. Throws on unreadable layouts.
std::vector<Waypoint> Objects(const std::vector<std::filesystem::path>& layouts,
                              std::initializer_list<std::uint16_t> ids);
// Springs (SET 0x0001) and tri-springs (0x0002) in file order; number holds the object id. The probe flies to
// a spring overhead when a climb is needed.
std::vector<Waypoint> Springs(const std::vector<std::filesystem::path>& layouts);
// Route objects in file order (rings 0x00 and ring groups 0x03, springs 0x01/0x02, dash panels 0x0B, dash
// rings 0x0C, jump panels 0x0F, cannons 0x10, item boxes 0x18, balloons 0x19, form gates 0x26); number holds
// the object id. Used as breadcrumbs between posts.
std::vector<Waypoint> RouteObjects(const std::vector<std::filesystem::path>& layouts);
// The breadcrumbs on the cheapest chain from `from` to `to` (endpoints excluded), costing each hop its squared
// 3D length so that many short hops beat one long one; hops longer than `max_hop` are not used. Empty when the
// direct hop is cheapest or no chain exists. `blocked(a, b)`, when given, removes the hop between nodes a and b
// (0 = from, 1 = to, k + 2 = crumbs[k]); the direct hop is never removed. A host guess at the authored path, not
// stage data.
std::vector<Waypoint> Chain(const std::vector<Waypoint>& crumbs, const Waypoint& from, const Waypoint& to,
                            float max_hop, const std::function<bool(std::size_t, std::size_t)>& blocked = {});
// A normalized pad sample (stick magnitude 72, PADClamp's cardinal cap) that moves a team whose control basis
// is `control_yaw` from `from` towards `to` in the horizontal plane; neutral within `arrive` of the target.
input::PadStatus Steer(std::int32_t control_yaw, const set_runtime::Vec3& from, const set_runtime::Vec3& to,
                       float arrive = 1) noexcept;
} // namespace port::stage_route
