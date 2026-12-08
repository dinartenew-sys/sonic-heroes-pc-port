// Headless route probe (host diagnostic, not game behaviour): runs a terrain stage session without rendering and
// steers the leader in a straight line from waypoint to waypoint (checkpoint posts by number, then the goal ring;
// port::stage_route). When stalled it alternates a jump with a climb (switch to the flying member, jump, fly from
// the apex towards the nearest spring overhead if any, fly again from the spring's apex, and hand the lead back
// once the team stands together) and, with --dash, speed-dashes on open ground. Reports per segment
// whether the target was reached, the closest approach, frames, deaths, hurts and where the leader stalled. The
// straight line is not the authored route, so a failed segment shows where steering alone stops, not a game bug
// by itself. Output names stage positions only; keep reports under build/local-reports/.
#include "port/stage_ground.hpp"
#include "port/stage_route.hpp"
#include "port/stage_session.hpp"
#include "port/stage_spring.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <optional>
#include <set>
#include <sstream>
#include <string>

namespace {
namespace ss = port::stage_session;
namespace route = port::stage_route;
using port::set_runtime::Vec3;

struct Options {
    std::string prefix, ground, death, report;
    unsigned from = 0, to = ~0u, segment_frames = 3600, team = 0;
    unsigned trace = 0; // print the leader every N frames to stderr (0: off)
    bool dash = false, chain = true, crumbs = false;
};
[[noreturn]] void Usage() {
    std::cerr << "usage: HeroesRouteProbe --prefix STAGE_PREFIX --ground STAGE.cl [--death STAGE_xx.cl] [--team N]\n"
                 "       [--from WAYPOINT] [--to WAYPOINT] [--segment-frames N] [--dash] [--crumbs] [--no-chain] [--trace N]" "\n"
                 "       [--report OUT.json]\n";
    std::exit(2);
}
unsigned Number(const char* s) {
    char* end = nullptr;
    const auto v = std::strtoul(s, &end, 10);
    if (!end || *end || v > 1000000) Usage();
    return static_cast<unsigned>(v);
}
float Planar(const Vec3& a, float x, float z) { return std::hypot(a.x - x, a.z - z); }
// Springs, tri-springs and dash rings: breadcrumbs passed by being launched, not by proximity.
bool IsLauncher(const port::stage_route::Waypoint& w) {
    return w.number == 0x01 || w.number == 0x02 || w.number == 0x0C;
}
// Spring and dash ring launches per member; compared per role, so a leader switch does not look like a
// launch and followers bouncing on a launcher do not count.
std::array<std::uint64_t, 3> Launches(const port::stage_team::State& f) {
    return {f.spring_launches[0] + f.ring_launches[0], f.spring_launches[1] + f.ring_launches[1],
            f.spring_launches[2] + f.ring_launches[2]};
}
// Objects that throw the team across a gap: launchers, dash panels, jump panels and cannons.
bool Throws(const port::stage_route::Waypoint& w) {
    return IsLauncher(w) || w.number == 0x0B || w.number == 0x0F || w.number == 0x10;
}
// True when the straight hop from a to b passes over more than 150 planar units without walkable floor within
// 200 below it (sampled every 10 units).
bool Gap(const port::stage_ground::Ground& ground, const port::stage_route::Waypoint& a,
         const port::stage_route::Waypoint& b) {
    const float length = std::hypot(b.x - a.x, b.z - a.z);
    if (length <= 150) return false;
    const int samples = static_cast<int>(length / 10);
    float open = 0;
    for (int i = 1; i < samples; ++i) {
        const float t = static_cast<float>(i) / samples;
        if (ground.Probe(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, 60, 200)) open = 0;
        else if ((open += length / samples) > 150) return true;
    }
    return false;
}
// The centre of a launcher's trigger box: 4 units along its placement's up axis.
Vec3 Aim(const port::stage_route::Waypoint& w) {
    const auto up = port::stage_spring::TransformVector(port::stage_spring::Orientation({w.pitch, w.yaw, w.roll}),
                                                        {0, 4, 0});
    return {w.x + up[0], w.y + up[1], w.z + up[2]};
}
// A regular spring whose launch axis is mostly horizontal. Its launch line depends on the contact height,
// so a climb hovers 4 units under its centre and drifts in: Seaside Hill's wall springs at (623, 513, -16179)
// then feed the spring at (351, 595, -16217) inside its 8-unit trigger, while contact from a rising flight
// near the centre passes over it.
bool Sideways(const port::stage_route::Waypoint& w) {
    const auto aim = Aim(w);
    return w.number == 0x01 && std::hypot(aim.x - w.x, aim.z - w.z) > 2;
}
// Every member grounded within 40 units of the leader: safe to hand the lead back after a climb.
bool Together(const port::stage_team::State& f) {
    for (unsigned r = 0; r < 3; ++r) {
        const auto& p = f.positions[r];
        const auto& l = f.positions[f.leader];
        if (!f.grounded[r] || std::hypot(p.x - l.x, p.y - l.y, p.z - l.z) > 40) return false;
    }
    return true;
}

struct Segment {
    unsigned index = 0;
    route::Waypoint target;
    bool reached = false;
    std::uint64_t frames = 0, deaths = 0, hurts = 0, jumps = 0, stalls = 0, climbs = 0, regroups = 0, crumbs = 0, replans = 0,
                  crumbs_passed = 0, attacks = 0;
    float start_distance = 0, closest = 0;
    Vec3 closest_at{}, end_at{};
};
} // namespace

int main(int argc, char** argv) {
    Options o;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const auto next = [&]() -> const char* { if (i + 1 >= argc) Usage(); return argv[++i]; };
        if (a == "--prefix") o.prefix = next();
        else if (a == "--ground") o.ground = next();
        else if (a == "--death") o.death = next();
        else if (a == "--report") o.report = next();
        else if (a == "--team") o.team = Number(next());
        else if (a == "--from") o.from = Number(next());
        else if (a == "--to") o.to = Number(next());
        else if (a == "--segment-frames") o.segment_frames = Number(next());
        else if (a == "--trace") o.trace = Number(next());
        else if (a == "--dash") o.dash = true;
        else if (a == "--crumbs") o.crumbs = true;
        else if (a == "--no-chain") o.chain = false;
        else Usage();
    }
    if (o.prefix.empty() || o.ground.empty() || o.team > 3 || !o.segment_frames) Usage();
    try {
        const auto paths = port::set_runtime::StageLayoutPaths(o.prefix, static_cast<std::uint8_t>(o.team), 0);
        if (!paths.status) throw std::runtime_error("Selecting stage layouts");
        const auto waypoints = route::Waypoints(paths.value);
        if (waypoints.empty()) throw std::runtime_error("No checkpoint post or goal ring in the layouts");
        const auto springs = route::Springs(paths.value);
        auto objects = route::RouteObjects(paths.value);
        // Waypoint 0 is the stage start; waypoint k > 0 is the (k-1)th post or goal.
        const unsigned count = static_cast<unsigned>(waypoints.size()) + 1;
        const unsigned last = (std::min)(o.to, count - 1);
        if (o.from >= last) throw std::runtime_error("--from must be before --to and the last waypoint");

        auto session = ss::Session::Open(o.prefix, static_cast<std::uint8_t>(o.team), true, o.ground);
        if (!o.death.empty()) session->EnableDeathSurfaces(o.death);
        // Item balloons mostly float out of reach above the path: only one within 40 of walkable floor below it
        // is a breadcrumb (Seaside Hill's at (-4171, 120, -16698) marks the shore loop).
        objects.erase(std::remove_if(objects.begin(), objects.end(), [&](const auto& w) {
                          return w.number == 0x19 && !session->Ground()->Probe(w.x, w.y, w.z, 0, 40); }),
                      objects.end());
        for (int t = 0; t < 60; ++t) session->Tick(); // settle at the start
        const auto place = [&](unsigned k) {
            const auto& w = waypoints[k - 1];
            session->Teleport(w.x, w.y + 10, w.z, w.yaw);
            for (int t = 0; t < 30; ++t) session->Tick();
        };
        if (o.from) place(o.from);

        std::vector<Segment> segments;
        for (unsigned k = o.from + 1; k <= last; ++k) {
            if (!o.chain && k != o.from + 1) place(k - 1);
            Segment seg;
            seg.index = k;
            seg.target = waypoints[k - 1];
            const auto leader = [&] { const auto& f = session->Summary().formation; return f.positions[f.leader]; };
            seg.start_distance = seg.closest = Planar(leader(), seg.target.x, seg.target.z);
            seg.closest_at = leader();
            const auto deaths0 = session->Summary().deaths, hurts0 = session->Summary().hurts;
            const auto passes0 = session->Summary().checkpoints.passes;
            const auto regroups0 = session->Summary().formation.regroups;
            std::vector<Vec3> trail;
            // Breadcrumbs (--crumbs): route objects on the cheapest chain from here to the target.
            // Breadcrumbs are planned from the segment start and again from wherever the team lands below an
            // unreachable breadcrumb.
            // A replan (`reach`) also removes hops that climb more than 170 to anything but a fed spring from a point
            // that does not launch the team: a flight climbs about 160.
            // The nearest (to `prev`) lower spring within 400 of spring `w` whose launch axis points at it.
            const auto feed = [&](const route::Waypoint& w, const route::Waypoint& prev) {
                std::optional<route::Waypoint> feeder;
                for (const auto& s : objects) {
                    if (s.number != 0x01 || s.y >= w.y || (s.x == w.x && s.y == w.y && s.z == w.z)) continue;
                    const auto aim = Aim(s);
                    const float dx = w.x - s.x, dy = w.y - s.y, dz = w.z - s.z, dn = std::sqrt(dx * dx + dy * dy + dz * dz);
                    if (dn > 400 || ((aim.x - s.x) * dx + (aim.y - s.y) * dy + (aim.z - s.z) * dz) / (4 * dn) < 0.9f)
                        continue;
                    if (!feeder || Planar({prev.x, prev.y, prev.z}, s.x, s.z) < Planar({prev.x, prev.y, prev.z}, feeder->x, feeder->z))
                        feeder = s;
                }
                return feeder;
            };
            const auto plan = [&](const Vec3& start, bool reach) {
                std::vector<route::Waypoint> crumbs;
                route::Waypoint from;
                from.x = start.x; from.y = start.y; from.z = start.z;
                // A hop between two breadcrumbs that do not launch the team must not cross open water: a run of
                // over 150 planar units without walkable floor within 200 below the hop removes it, and the chain
                // is drawn again (Seaside Hill's shore loop at z -16700 past the bay at x -3850..-3400).
                std::set<std::pair<std::size_t, std::size_t>> blocked;
                const auto node = [&](std::size_t i) -> const route::Waypoint& {
                    return i == 0 ? from : i == 1 ? seg.target : objects[i - 2]; };
                for (int pass = 0; pass < 20; ++pass) {
                    crumbs = route::Chain(objects, from, seg.target, 3000,
                                          [&](std::size_t a, std::size_t b) { return blocked.count({a, b}) != 0; });
                    std::vector<std::size_t> path{0};
                    for (const auto& c : crumbs)
                        for (std::size_t i = 0; i < objects.size(); ++i)
                            if (objects[i].number == c.number && objects[i].x == c.x && objects[i].y == c.y &&
                                objects[i].z == c.z) { path.push_back(i + 2); break; }
                    path.push_back(1);
                    bool changed = false;
                    for (std::size_t h = reach ? 0 : 1; h + 1 < path.size() && path.size() == crumbs.size() + 2; ++h) {
                        const auto& a = node(path[h]);
                        const auto& b = node(path[h + 1]);
                        if (reach && !Throws(a) && path[h + 1] != 1 && b.y > a.y + 170 && (b.number != 0x01 || !feed(b, a))) {
                            blocked.insert({path[h], path[h + 1]});
                            changed = true;
                            continue;
                        }
                        if (h == 0 || Throws(a) || (path[h + 1] != 1 && Throws(b)) || !Gap(*session->Ground(), a, b)) continue;
                        blocked.insert({path[h], path[h + 1]});
                        changed = true;
                    }
                    if (!changed) break;
                }
                // Drop upward springs whose next breadcrumb is no more than 40 above them and is reached on foot (no
                // open gap): their launch is not the way on. Seaside Hill's triple spring at (1165, 60, -17491)
                // sits inside a breakable box on the floor path to the cannon at (1101, 29, -17967).
                for (std::size_t j = 0; j < crumbs.size();) {
                    const auto& w = crumbs[j];
                    const auto& next = j + 1 < crumbs.size() ? crumbs[j + 1] : seg.target;
                    if ((w.number == 0x01 || w.number == 0x02) && Aim(w).y - w.y > 3.6f && next.y < w.y + 40 &&
                        !Gap(*session->Ground(), w, next))
                        crumbs.erase(crumbs.begin() + static_cast<std::ptrdiff_t>(j));
                    else ++j;
                }
                // Drop side-facing springs that fire away from the breadcrumb after them (a spring on the far
                // ledge's face aimed back across the gap): they cannot carry the team onwards.
                for (std::size_t j = 0; j < crumbs.size();) {
                    const auto& w = crumbs[j];
                    const auto next = j + 1 < crumbs.size() ? crumbs[j + 1] : seg.target;
                    const auto aim = Aim(w);
                    const float ux = (aim.x - w.x) / 4, uz = (aim.z - w.z) / 4;
                    if (w.number == 0x01 && std::hypot(ux, uz) > 0.5f && ux * (next.x - w.x) + uz * (next.z - w.z) < 0)
                        crumbs.erase(crumbs.begin() + static_cast<std::ptrdiff_t>(j));
                    else ++j;
                }
                // A dash ring hanging 40..150 above a breadcrumb (within 150 planar) whose launch points towards
                // the breadcrumb after it is the way on: steer to the ring first and drop the breadcrumbs below
                // it that its flight passes over (within 300 planar along the launch). Seaside Hill's ring at
                // (-4511, 285, -13290) carries the team over the quarter pipe that the dash panels below it feed.
                for (std::size_t j = 0; j < crumbs.size(); ++j) {
                    const auto& w = crumbs[j];
                    const auto next = j + 1 < crumbs.size() ? crumbs[j + 1] : seg.target;
                    for (const auto& r : objects) {
                        if (r.number != 0x0C || Planar({w.x, w.y, w.z}, r.x, r.z) > 150 || r.y < w.y + 40 ||
                            r.y > w.y + 150 || std::any_of(crumbs.begin(), crumbs.end(), [&](const auto& c) {
                                return c.number == 0x0C && c.x == r.x && c.y == r.y && c.z == r.z; }))
                            continue;
                        const auto pitch = static_cast<std::uint32_t>(r.pitch) & 0xffffu;
                        const double angle = pitch * (6.2831853071795864769 / 65536);
                        const auto v = port::stage_spring::TransformVector(
                            port::stage_spring::Orientation({0, static_cast<std::int32_t>((r.yaw - 0x4000) & 0xffff), 0}),
                            {static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle)), 0});
                        const double planar = std::hypot(double(v[0]), double(v[2]));
                        const double dx = double(next.x) - r.x, dz = double(next.z) - r.z, dn = std::hypot(dx, dz);
                        if (planar < 0.1 || dn < 1 || (v[0] * dx + v[2] * dz) / (planar * dn) < 0.7) continue;
                        const auto ring = r;
                        crumbs.insert(crumbs.begin() + static_cast<std::ptrdiff_t>(j), ring);
                        for (std::size_t m = j + 1; m < crumbs.size();) {
                            const double along = ((crumbs[m].x - ring.x) * v[0] + (crumbs[m].z - ring.z) * v[2]) / planar;
                            if (crumbs[m].y < ring.y && along > -50 && along < 300)
                                crumbs.erase(crumbs.begin() + static_cast<std::ptrdiff_t>(m));
                            else ++m;
                        }
                        break;
                    }
                }
                // A spring breadcrumb more than 150 above the point before it is fed by another spring: the
                // nearest lower spring within 400 whose launch axis points at it (within about 25 degrees) goes
                // first. Seaside Hill's wall springs at (623, 513, -16155..-16202) throw the team west up to the
                // spring at (351, 595, -16217) that feeds the dash rings onto the ledge at y 535.
                for (std::size_t j = 0; j < crumbs.size(); ++j) {
                    const auto& w = crumbs[j];
                    const auto& prev = j ? crumbs[j - 1] : from;
                    if (w.number != 0x01 || w.y < prev.y + 150) continue;
                    const auto feeder = feed(w, prev);
                    if (feeder) { crumbs.insert(crumbs.begin() + static_cast<std::ptrdiff_t>(j), *feeder); ++j; }
                }
                return crumbs;
            };
            std::vector<route::Waypoint> crumbs;
            if (o.crumbs) crumbs = plan(leader(), false);
            const auto first_plan = crumbs; // restored after a death (the restart point is behind any replan)
            std::size_t crumb = 0;
            auto crumb_launches = Launches(session->Summary().formation);
            bool air_climb = false; // a spring breadcrumb launched the team towards a higher one
            bool thrown = false;    // the leader is in a cannon flight
            seg.crumbs = crumbs.size();
            if (o.trace)
                for (std::size_t j = 0; j < crumbs.size(); ++j)
                    std::fprintf(stderr, "seg %u crumb %zu id %04x at %.0f %.0f %.0f\n", k, j, crumbs[j].number, crumbs[j].x,
                                 crumbs[j].y, crumbs[j].z);
            // Climb script: frame offsets from its start (switch, jump, hold B, then wait to land and switch back).
            std::int64_t climb = -1;
            std::optional<route::Waypoint> lift; // launcher overhead the climb flies to
            std::optional<Vec3> hop;             // a shore flight's landing: a standing ruin top or the breadcrumb
            std::array<std::uint64_t, 3> lift_launches{}; // launches when the climb began
            bool lifted = false;                  // the climb's launcher has launched the team
            unsigned wall_tries = 0;              // attacks during the current stall
            std::uint64_t replan_at = 0;          // earliest frame of the next replan
            for (std::uint64_t f = 0; f < o.segment_frames; ++f) {
                const auto& s = session->Summary();
                const Vec3 at = leader();
                trail.push_back(at);
                // Advance past every breadcrumb the leader has come within 40 units of (planar, 80 vertical); a
                // launcher counts only once it has launched a member (or a later breadcrumb is reached).
                const auto launches = Launches(s.formation);
                const auto lead = s.formation.leader;
                if (crumb < crumbs.size() && IsLauncher(crumbs[crumb]) && launches[lead] > crumb_launches[lead]) {
                    ++crumb;
                    // Launched towards a breadcrumb still well above: fly on from the apex (below).
                    air_climb = climb < 0 && crumb < crumbs.size() && crumbs[crumb].y > at.y + 40;
                    // A side-facing spring throws the team across a gap: fly on to a breadcrumb not below.
                    if (climb < 0 && crumb < crumbs.size() && crumbs[crumb].y > at.y - 10) {
                        const auto aim = Aim(crumbs[crumb - 1]);
                        if (std::hypot(aim.x - crumbs[crumb - 1].x, aim.z - crumbs[crumb - 1].z) > 2) air_climb = true;
                    }
                }
                // A launch that already carried the leader above the next breadcrumb needs no flight.
                if (air_climb && crumb < crumbs.size() && s.formation.vertical_speed[lead] < 1 && crumbs[crumb].y < at.y - 10)
                    air_climb = false;
                // At the apex (the spring's control lock has passed by then): switch to flight and fly on.
                if (air_climb && !s.formation.grounded[s.formation.leader] &&
                    s.formation.vertical_speed[s.formation.leader] < 1 && s.formation.spring_no_control[lead] == 0) {
                    air_climb = false; climb = 0; ++seg.climbs; lift.reset(); lifted = true;
                }
                if (air_climb && s.formation.grounded[lead] && launches[lead] == crumb_launches[lead]) air_climb = false;
                // A cannon counts once it has caught the team (or a later breadcrumb is reached).
                if (crumb < crumbs.size() && crumbs[crumb].number == 0x10 && s.formation.cannon_flight[lead]) ++crumb;
                for (std::size_t j = crumb; j < crumbs.size(); ++j)
                    if (!IsLauncher(crumbs[j]) && crumbs[j].number != 0x10 && Planar(at, crumbs[j].x, crumbs[j].z) < 40 &&
                        std::abs(at.y - crumbs[j].y) < 80) crumb = j + 1;
                // A launch flight that has carried the leader past a breadcrumb beside its line (Seaside Hill's dash
                // ring at (1056, 746, -18837) passes 150 units off the ring line at (1112, 678, -19128)): skip a
                // breadcrumb that lies behind the flight while the next one is ahead.
                if (s.formation.spring_airborne[lead] && climb < 0) {
                    const auto& v = s.formation.spring_planar_velocity[lead];
                    const auto ahead = [&](const route::Waypoint& w) { return (w.x - at.x) * v.x + (w.z - at.z) * v.z; };
                    while (crumb + 1 < crumbs.size() && !IsLauncher(crumbs[crumb]) && crumbs[crumb].number != 0x10 &&
                           std::hypot(v.x, v.z) > 1 && ahead(crumbs[crumb]) < 0 && ahead(crumbs[crumb + 1]) > 0)
                        ++crumb;
                }
                // A cannon formation can throw the team past breadcrumbs that only another formation's aim
                // reaches (Seaside Hill's speed shot flies over the pillar rings and jump panel to the shore):
                // on landing, resume at the nearest of the next five that is not over 100 above the leader
                // (the dash ring that panel feeds hangs out of a flight's reach).
                if (s.formation.cannon_flight[lead]) thrown = true;
                else if (thrown && s.formation.grounded[lead]) {
                    thrown = false;
                    std::size_t best = crumbs.size();
                    for (std::size_t j = crumb; j < crumbs.size() && j < crumb + 5; ++j)
                        if (crumbs[j].y < at.y + 100 && (best == crumbs.size() ||
                            Planar(at, crumbs[j].x, crumbs[j].z) < Planar(at, crumbs[best].x, crumbs[best].z))) best = j;
                    if (best < crumbs.size()) crumb = best;
                }
                // Tails thrown by a cannon, falling with control back and the next breadcrumb still away: fly on
                // to it (the fly shot at z -17967 stops under an overhang 350 above the ring line).
                if (thrown && climb < 0 && lead == 2 && !s.formation.grounded[lead] && s.formation.vertical_speed[lead] < 0 &&
                    s.formation.spring_no_control[lead] == 0 && crumb < crumbs.size() &&
                    Planar(at, crumbs[crumb].x, crumbs[crumb].z) > 40) {
                    climb = 0; ++seg.climbs; lift.reset(); lifted = true;
                    hop = Vec3{crumbs[crumb].x, crumbs[crumb].y, crumbs[crumb].z}; // drop once over it
                }
                crumb_launches = launches;
                // Landed more than 170 below the next breadcrumb (unless a feeder spring serves it): replan
                // from here without hops a flight cannot climb (at most every 300 frames). Seaside Hill's ledge
                // edge at z -16668 drops the team past the sinking ruins to the floor at y 95, under the dash ring
                // at y 613; the lower path leads on through the cannon at z -17967.
                if (o.crumbs && climb < 0 && s.formation.grounded[lead] && crumb < crumbs.size() &&
                    crumbs[crumb].y > at.y + 170 && f >= replan_at && [&] {
                        route::Waypoint here; here.x = at.x; here.y = at.y; here.z = at.z;
                        return crumbs[crumb].number != 0x01 || !feed(crumbs[crumb], here);
                    }()) {
                    crumbs = plan(at, true);
                    crumb = 0; crumb_launches = launches; replan_at = f + 300; ++seg.replans;
                    if (o.trace)
                        for (std::size_t j = 0; j < crumbs.size(); ++j)
                            std::fprintf(stderr, "seg %u replan crumb %zu id %04x at %.0f %.0f %.0f\n", k, j,
                                         crumbs[j].number, crumbs[j].x, crumbs[j].y, crumbs[j].z);
                }
                seg.crumbs_passed = crumb;
                Vec3 to{seg.target.x, seg.target.y, seg.target.z};
                if (crumb < crumbs.size()) to = {crumbs[crumb].x, crumbs[crumb].y, crumbs[crumb].z};
                // A launcher's trigger box sits on its up axis: aim 4 units along it (beside a side-facing
                // spring), and drop straight onto it from above.
                if (crumb < crumbs.size() && IsLauncher(crumbs[crumb])) to = Aim(crumbs[crumb]);
                // Spring momentum outlasts the control lock: once steering returns, lead the target by the
                // drift (about 30 ticks of it) so the stick works against an overshoot.
                Vec3 steer_to = to;
                if (s.formation.spring_airborne[lead] && s.formation.spring_no_control[lead] == 0) {
                    const auto& v = s.formation.spring_planar_velocity[lead];
                    steer_to.x -= v.x * 30; steer_to.z -= v.z * 30;
                }
                auto pad = route::Steer(*session->ControlYaw(), at, steer_to, 2);
                if (crumb < crumbs.size() && IsLauncher(crumbs[crumb]) && at.y > to.y + 12 && Planar(at, to.x, to.z) < 6)
                    pad = {};
                if (lift && launches[lead] > lift_launches[lead]) {
                    // A dash ring's straight flight is the way on: end the climb instead of flying from its apex.
                    if (lift->number == 0x0C) climb = -1;
                    lift.reset(); lifted = true;
                }
                if (climb < 0) hop.reset();
                if (climb >= 0 && lift) {
                    // A side-facing spring (on a wall under a lip): rise 12 units out along its axis, then move in
                    // (the flight below hovers 4 under its centre; see Sideways).
                    Vec3 target{lift->x, lift->y, lift->z};
                    const auto aim = Aim(*lift);
                    const float ux = (aim.x - lift->x) / 4, uz = (aim.z - lift->z) / 4;
                    if (Sideways(*lift) && at.y < lift->y - 6) {
                        target.x += 12 * ux; target.z += 12 * uz;
                    }
                    pad = route::Steer(*session->ControlYaw(), at, target, 0.5f);
                }
                if (climb >= 0 && hop) pad = route::Steer(*session->ControlYaw(), at, *hop, 2);
                const auto& form = s.formation;
                const bool grounded = form.grounded[form.leader];
                // Before a cannon: lead with the formation whose barrel aim points (planar) the most towards the
                // breadcrumb after it (Seaside Hill's cannon at (1101, 29, -17967): only the fly aim heads for the
                // ring line at z -18055; the speed aim throws the team into the sea). X steps the lead back, Y on.
                if (climb < 0 && grounded && f % 10 == 0 && crumb + 1 < crumbs.size() && crumbs[crumb].number == 0x10 &&
                    Planar(at, crumbs[crumb].x, crumbs[crumb].z) < 150) {
                    const auto& c = crumbs[crumb];
                    const auto& next = crumbs[crumb + 1];
                    const port::set_runtime::CannonSnapshot* cannon = nullptr;
                    for (const auto& l : s.cannons.live)
                        if (std::hypot(l.state.position[0] - c.x, l.state.position[2] - c.z) < 2) cannon = &l;
                    const float nx = next.x - c.x, nz = next.z - c.z, nd = std::hypot(nx, nz);
                    if (cannon && nd > 1) {
                        unsigned best = form.leader;
                        float best_cos = -2;
                        for (unsigned r = 0; r < 3; ++r) {
                            const auto& aim = cannon->settings.aims[r];
                            const auto d = port::stage_cannon::Direction(aim.pitch, aim.yaw);
                            const float dl = std::hypot(d[0], d[2]);
                            const float cosine = dl > 1e-3f ? (d[0] * nx + d[2] * nz) / (dl * nd) : -1;
                            if (cosine > best_cos + 1e-3f) { best_cos = cosine; best = r; }
                        }
                        if (best != static_cast<unsigned>(form.leader))
                            pad.buttons |= (form.leader + 1u) % 3 == best ? port::input::kButtonY : port::input::kButtonX;
                    }
                }
                // Stalled: under 3 units of planar travel over the last 30 frames.
                const bool stalled = trail.size() > 30 && Planar(trail[trail.size() - 31], at.x, at.z) < 3;
                if (!stalled) wall_tries = 0;
                if (climb >= 0) {
                    const auto t = climb++;
                    if (t == 0 && form.leader != 2) pad.buttons |= port::input::kButtonX;
                    else if (t == 8 && grounded) pad.buttons |= port::input::kButtonA;
                    // Fly from the jump apex: to the spring when there is one (keeping the rest of the budget),
                    // then again from the launch apex to carry the team over the ledge.
                    else if (t >= 22 && t < 22 + (lift ? 200 : 100) && !lifted &&
                             (!lift || at.y < lift->y + (Sideways(*lift) ? -4.f : 2.f)) &&
                             (!hop || Planar(at, hop->x, hop->z) > 8))
                        pad.buttons |= port::input::kButtonB;
                    // Release B for a frame when a ceiling cancelled the flight, so the next press starts it again.
                    else if (lifted && !grounded && form.vertical_speed[form.leader] < 0.5f &&
                             (form.action == port::stage_team::Action::Flight || t % 2 == 0) &&
                             (!hop || Planar(at, hop->x, hop->z) > 8))
                        pad.buttons |= port::input::kButtonB;
                    else if (t >= 120 && grounded && Together(form)) {
                        if (form.leader != 0) pad.buttons |= port::input::kButtonY;
                        climb = -1;
                    } else if (t > 400) climb = -1;
                } else if (crumb < crumbs.size() && IsLauncher(crumbs[crumb]) && grounded &&
                           crumbs[crumb].y > at.y + 40 && Planar(at, crumbs[crumb].x, crumbs[crumb].z) < 120) {
                    // A launcher well overhead (a dash ring above a gap): fly up to it.
                    climb = 0; ++seg.climbs;
                    lift = crumbs[crumb]; lifted = false; lift_launches = launches;
                } else if (grounded && f % 15 == 0 && crumb < crumbs.size() && Throws(crumbs[crumb]) && std::fabs(to.y - at.y) < 60 &&
                           Planar(at, to.x, to.z) > 60 && Planar(at, to.x, to.z) < 400 && [&] {
                               // Open water ahead: no walkable floor within 150 below a point 40 units on.
                               const float d = Planar(at, to.x, to.z);
                               return !session->Ground()->Probe(at.x + (to.x - at.x) * 40 / d, at.y,
                                                                at.z + (to.z - at.z) * 40 / d, 20, 150);
                           }()) {
                    // At the shore of a gap before a panel or launcher (Seaside Hill's ruin pillars at x -1540
                    // between the shore at x -1715 and the jump panels at x -1372): jump and fly on towards it.
                    climb = 0; ++seg.climbs;
                    lift.reset(); lifted = false; lift_launches = launches;
                    // Land on the nearest standing ruin top ahead (within 250), else fly on to the breadcrumb;
                    // the flight stops once over the landing.
                    hop = to;
                    const float d = Planar(at, to.x, to.z);
                    float best = 250;
                    for (const auto& r : s.ruins.live) {
                        if (!r.boxes[0] || r.state.phase != port::stage_ruin::Phase::Settled) continue;
                        const auto& b = *r.boxes[0];
                        const float ahead = ((b.centre[0] - at.x) * (to.x - at.x) + (b.centre[2] - at.z) * (to.z - at.z)) / d;
                        const float dist = Planar(at, b.centre[0], b.centre[2]);
                        if (ahead > 20 && ahead < d && dist < best) { best = dist; hop = Vec3{b.centre[0], b.centre[1] + b.half[1], b.centre[2]}; }
                    }
                } else if (grounded && form.leader != 2 && form.action == port::stage_team::Action::None && f % 10 == 0 &&
                           std::any_of(s.enemies.live.begin(), s.enemies.live.end(), [&](const auto& e) {
                               return Planar(at, e.position[0], e.position[2]) < 90 && std::abs(at.y - e.position[1]) < 40;
                           })) {
                    // An enemy within 90 (Seaside Hill's Egg Pawns past the ring at (-2415, 643, -6453)): turn to the
                    // nearest and attack it (speed dash or power strike).
                    const auto e = std::min_element(s.enemies.live.begin(), s.enemies.live.end(), [&](const auto& a, const auto& b) {
                        return Planar(at, a.position[0], a.position[2]) < Planar(at, b.position[0], b.position[2]); });
                    pad = route::Steer(*session->ControlYaw(), at, {e->position[0], e->position[1], e->position[2]}, 0);
                    pad.buttons |= port::input::kButtonB;
                    ++seg.attacks;
                } else if (stalled && grounded && f % 15 == 0 && wall_tries < 4 &&
                           std::any_of(s.breakables.live.begin(), s.breakables.live.end(), [&](const auto& w) {
                               return w.phase == port::stage_breakable::Phase::Standing &&
                                      Planar(at, w.position[0], w.position[2]) < 80 && std::abs(at.y - w.position[1]) < 60;
                           })) {
                    // Against a standing breakable wall: attack it (speed dash or power strike); Tails switches
                    // first.
                    pad.buttons |= form.leader == 2 ? port::input::kButtonY : port::input::kButtonB;
                    ++seg.attacks; ++wall_tries;
                } else if (stalled && grounded && f % 15 == 0) {
                    ++seg.stalls;
                    if (seg.stalls % 2 == 0) {
                        climb = 0; ++seg.climbs;
                        // The nearest spring 20..120 units overhead within 150 units planar, if any.
                        lift.reset(); lifted = false;
                        lift_launches = launches;
                        for (const auto& sp : springs)
                            if (sp.y > at.y + 20 && sp.y < at.y + 120 && Planar(at, sp.x, sp.z) < 150 &&
                                (!lift || Planar(at, sp.x, sp.z) < Planar(at, lift->x, lift->z))) lift = sp;
                    }
                    else { pad.buttons |= port::input::kButtonA; ++seg.jumps; }
                } else if (crumb < crumbs.size() && IsLauncher(crumbs[crumb]) && grounded && f % 20 == 0 &&
                           crumbs[crumb].y > at.y + 4 && Planar(at, crumbs[crumb].x, crumbs[crumb].z) < 15) {
                    // A spring raised on a stand the host does not model as solid (object 0x188 on Seaside
                    // Hill): jump into its trigger box.
                    pad.buttons |= port::input::kButtonA; ++seg.jumps;
                } else if (o.dash && grounded && form.leader == 0 && form.action == port::stage_team::Action::None &&
                           f % 40 == 0 && Planar(at, to.x, to.z) > 120) {
                    pad.buttons |= port::input::kButtonB;
                }
                const auto deaths_before = session->Summary().deaths;
                session->Tick(pad);
                ++seg.frames;
                const auto& n = session->Summary();
                if (n.deaths != deaths_before) {
                    if (o.trace && n.last_death) {
                        std::fprintf(stderr, "seg %u death frame %llu member %u cause %d polygon %u (leader before at %.0f %.0f %.0f)\n",
                                     k, static_cast<unsigned long long>(seg.frames), n.last_death->member,
                                     int(n.last_death->cause), n.last_death->polygon, trail.back().x, trail.back().y, trail.back().z);
                    }
                    // Restarted at a post or the start: drop the climb and steer from the first breadcrumb again.
                    crumbs = first_plan; replan_at = 0;
                    crumb = 0; climb = -1; lift.reset(); lifted = false; thrown = false; trail.clear();
                }
                const Vec3 now = leader();
                if (o.trace && seg.frames % o.trace == 0) {
                    const auto& nf = n.formation;
                    const auto r = nf.leader;
                    std::fprintf(stderr,
                                 "seg %u f %llu at %.1f %.1f %.1f g %d act %s vy %.2f fly %d carry %.2f slope_launch %llu ramp %llu "
                                 "spring %llu walls %llu ceil %llu limits %llu ccl %llu flags %04x deaths %llu team %.0f,%.0f,%.0f %.0f,%.0f,%.0f "
                                 "%.0f,%.0f,%.0f\n",
                                 k, static_cast<unsigned long long>(seg.frames), now.x, now.y, now.z,
                                 int(nf.grounded[r]), port::stage_team::ActionName(nf.action), nf.vertical_speed[r],
                                 int(nf.spring_airborne[r]), std::hypot(nf.carry_velocity[r].x, nf.carry_velocity[r].z),
                                 static_cast<unsigned long long>(nf.slope_launches[r]),
                                 static_cast<unsigned long long>(nf.ramp_runs[r]),
                                 static_cast<unsigned long long>(nf.spring_launches[r]),
                                 static_cast<unsigned long long>(nf.wall_contacts[r]),
                                 static_cast<unsigned long long>(nf.ceiling_contacts[r]),
                                 static_cast<unsigned long long>(nf.body_limits),
                                 static_cast<unsigned long long>(nf.ccl_contacts[r]), nf.ccl_flags[r],
                                 static_cast<unsigned long long>(n.deaths), nf.positions[0].x, nf.positions[0].y,
                                 nf.positions[0].z, nf.positions[1].x, nf.positions[1].y, nf.positions[1].z,
                                 nf.positions[2].x, nf.positions[2].y, nf.positions[2].z);
                }
                const float d = Planar(now, to.x, to.z);
                if (d < seg.closest) { seg.closest = d; seg.closest_at = now; }
                const bool passed = !seg.target.goal && n.checkpoints.passes > passes0 && n.checkpoints.latest &&
                                    std::abs(n.checkpoints.latest->save.position[0] - seg.target.x) < 1 &&
                                    std::abs(n.checkpoints.latest->save.position[2] - seg.target.z) < 1;
                if (passed || (seg.target.goal && n.clear)) { seg.reached = true; break; }
            }
            seg.deaths = session->Summary().deaths - deaths0;
            seg.hurts = session->Summary().hurts - hurts0;
            seg.regroups = session->Summary().formation.regroups - regroups0;
            seg.end_at = leader();
            segments.push_back(seg);
            // Chain: continue from the target even when it was missed, so every segment is measured.
            if (!seg.reached && o.chain && k < last) place(k);
        }
        const auto& s = session->Summary();
        std::ostringstream out;
        out << "{\n  \"probe\": \"straight-line host steering, not the authored route\",\n  \"segments\": [\n";
        for (std::size_t i = 0; i < segments.size(); ++i) {
            const auto& g = segments[i];
            out << "    {\"to\":" << g.index << ",\"kind\":\"" << (g.target.goal ? "goal" : "post") << "\",\"number\":"
                << g.target.number << ",\"target\":[" << g.target.x << ',' << g.target.y << ',' << g.target.z
                << "],\"reached\":" << (g.reached ? "true" : "false") << ",\"frames\":" << g.frames
                << ",\"start_distance\":" << g.start_distance << ",\"closest\":" << g.closest << ",\"closest_at\":["
                << g.closest_at.x << ',' << g.closest_at.y << ',' << g.closest_at.z << "],\"end_at\":[" << g.end_at.x
                << ',' << g.end_at.y << ',' << g.end_at.z << "],\"deaths\":" << g.deaths << ",\"hurts\":" << g.hurts
                << ",\"stalls\":" << g.stalls << ",\"stall_jumps\":" << g.jumps << ",\"climbs\":" << g.climbs << ",\"attacks\":" << g.attacks << ",\"regroups\":" << g.regroups << ",\"crumbs\":" << g.crumbs << ",\"replans\":" << g.replans << ",\"crumbs_passed\":" << g.crumbs_passed << '}' << (i + 1 < segments.size() ? "," : "") << '\n';
        }
        out << "  ],\n  \"totals\": {\"frames\":" << s.frames << ",\"deaths\":" << s.deaths << ",\"hurts\":" << s.hurts
            << ",\"rings\":" << s.rings.counter.rings << ",\"enemy_defeats\":" << s.enemies.total_defeats
            << ",\"checkpoint_passes\":" << s.checkpoints.passes << ",\"cleared\":" << (s.clear ? "true" : "false")
            << ",\"spring_launches\":" << (s.formation.spring_launches[0] + s.formation.spring_launches[1] +
                                           s.formation.spring_launches[2])
            << ",\"cannon_launches\":" << (s.formation.cannon_launches[0] + s.formation.cannon_launches[1] +
                                           s.formation.cannon_launches[2])
            << ",\"panel_dashes\":" << (s.formation.panel_dashes[0] + s.formation.panel_dashes[1] +
                                        s.formation.panel_dashes[2])
            << "}\n}\n";
        session->Close();
        if (!session->Summary().shutdown_clean) throw std::runtime_error("Stage shutdown was not clean");
        if (o.report.empty()) std::cout << out.str();
        else {
            std::ofstream file(o.report, std::ios::binary);
            file << out.str();
            if (!file) throw std::runtime_error("Writing the report");
            std::cout << "route probe: " << segments.size() << " segments written to " << o.report << '\n';
        }
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "route probe failed: " << e.what() << '\n';
        return 1;
    }
}
