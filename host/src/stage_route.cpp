#include "port/stage_route.hpp"
#include "port/set_layout.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace port::stage_route {
namespace {
constexpr std::uint16_t kPost = 0x0E, kGoal = 0x1B;
constexpr double kTau = 6.283185307179586;
} // namespace

std::vector<Waypoint> Waypoints(const std::vector<std::filesystem::path>& layouts) {
    std::vector<Waypoint> posts, goals;
    for (const auto& path : layouts) {
        const auto read = set_layout::ReadFile(path);
        if (!read.ok) throw std::runtime_error("Reading route layout " + path.string() + ": " + read.error);
        const auto& layout = read.layout;
        for (const auto& o : layout.objects) {
            if (o.object_id != kPost && o.object_id != kGoal) continue;
            Waypoint w;
            w.x = o.position[0]; w.y = o.position[1]; w.z = o.position[2];
            w.yaw = o.rotation[1];
            if (o.object_id == kGoal) { w.goal = true; w.number = -1; goals.push_back(w); continue; }
            if (o.misc_index && o.misc_index < layout.misc_records.size()) {
                const auto& b = layout.misc_records[o.misc_index].bytes;
                w.number = static_cast<std::int16_t>((b[0] << 8) | b[1]);
            }
            posts.push_back(w);
        }
    }
    std::stable_sort(posts.begin(), posts.end(), [](const Waypoint& a, const Waypoint& b) { return a.number < b.number; });
    posts.insert(posts.end(), goals.begin(), goals.end());
    return posts;
}

std::vector<Waypoint> Objects(const std::vector<std::filesystem::path>& layouts,
                              std::initializer_list<std::uint16_t> ids) {
    std::vector<Waypoint> out;
    for (const auto& path : layouts) {
        const auto read = set_layout::ReadFile(path);
        if (!read.ok) throw std::runtime_error("Reading route layout " + path.string() + ": " + read.error);
        for (const auto& o : read.layout.objects) {
            if (std::find(ids.begin(), ids.end(), o.object_id) == ids.end()) continue;
            Waypoint w;
            w.x = o.position[0]; w.y = o.position[1]; w.z = o.position[2];
            w.yaw = o.rotation[1];
            w.pitch = o.rotation[0];
            w.roll = o.rotation[2];
            w.number = o.object_id;
            out.push_back(w);
        }
    }
    return out;
}

std::vector<Waypoint> Springs(const std::vector<std::filesystem::path>& layouts) {
    return Objects(layouts, {0x01, 0x02});
}

std::vector<Waypoint> RouteObjects(const std::vector<std::filesystem::path>& layouts) {
    return Objects(layouts, {0x00, 0x01, 0x02, 0x03, 0x0B, 0x0C, 0x0F, 0x10, 0x18, 0x19, 0x26});
}

std::vector<Waypoint> Chain(const std::vector<Waypoint>& crumbs, const Waypoint& from, const Waypoint& to,
                            float max_hop, const std::function<bool(std::size_t, std::size_t)>& blocked) {
    // Nodes: 0 = from, 1 = to, 2.. = crumbs. Dense Dijkstra; layouts hold at most a few thousand objects.
    const std::size_t n = crumbs.size() + 2;
    const auto node = [&](std::size_t i) -> const Waypoint& { return i == 0 ? from : i == 1 ? to : crumbs[i - 2]; };
    const auto cost = [&](std::size_t a, std::size_t b) {
        const auto& p = node(a); const auto& q = node(b);
        const double d = std::hypot(double(p.x) - q.x, double(p.y) - q.y, double(p.z) - q.z);
        if (a == 0 && b == 1) return d * d;
        return d > max_hop || (blocked && blocked(a, b)) ? std::numeric_limits<double>::infinity() : d * d;
    };
    std::vector<double> best(n, std::numeric_limits<double>::infinity());
    std::vector<std::size_t> previous(n, n);
    std::vector<bool> done(n, false);
    best[0] = 0;
    for (;;) {
        std::size_t u = n;
        for (std::size_t i = 0; i < n; ++i)
            if (!done[i] && std::isfinite(best[i]) && (u == n || best[i] < best[u])) u = i;
        if (u == n || u == 1) break;
        done[u] = true;
        for (std::size_t v = 1; v < n; ++v) {
            if (done[v]) continue;
            const double c = best[u] + cost(u, v);
            if (c < best[v]) { best[v] = c; previous[v] = u; }
        }
    }
    std::vector<Waypoint> out;
    for (std::size_t i = previous[1]; i != n && i != 0; i = previous[i]) out.push_back(node(i));
    std::reverse(out.begin(), out.end());
    return out;
}

input::PadStatus Steer(std::int32_t control_yaw, const set_runtime::Vec3& from, const set_runtime::Vec3& to,
                       float arrive) noexcept {
    input::PadStatus pad;
    const double dx = double(to.x) - from.x, dz = double(to.z) - from.z;
    const double length = std::hypot(dx, dz);
    if (!std::isfinite(length) || length <= arrive) return pad;
    // Inverse of the team's control rotation: world = (x cos + y sin, y cos - x sin).
    const double angle = control_yaw * (kTau / 65536.0), c = std::cos(angle), s = std::sin(angle);
    const double x = (dx * c - dz * s) / length, y = (dx * s + dz * c) / length;
    pad.stick_x = static_cast<std::int8_t>(std::lround(72 * x));
    pad.stick_y = static_cast<std::int8_t>(std::lround(72 * y));
    return pad;
}
} // namespace port::stage_route
