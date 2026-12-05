// Shadow adapter (ADR-0001 phase 1): engine versus legacy stage_ccl::World on authored upright
// records. Synthetic numbers, not retail parity. The shadow must never change the World or inputs.
#include "port/stage_ccl_frame.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace sf = port::stage_ccl_frame;
namespace sc = port::stage_ccl;
namespace shapes = port::ccl_shapes;
int checks = 0;
void Check(bool ok, const char* detail) {
    ++checks;
    if (!ok) throw std::runtime_error(detail);
}
sc::Record Sphere(float x, float y, float z, std::uint8_t push) {
    sc::Record r;
    r.form = 9;
    r.position = {x, y, z};
    r.dims = {4, 0, 0};
    r.side = {0, push, 0, 0};
    return r;
}

// Scene dump for scripts/replay_shadow_scenes.py: bodies, records and the engine's body results, one line per
// reacting scene, so every reaction can be replayed through the real fn_800215A8 in the interpreter.
// Body object ids for every sweep shadow: 0 for the pinned sweeps, real player ids 1..3 for the second pass.
std::array<std::uint32_t, 3> g_ids{};
// Body side and damage setup of the scene being dumped (damage sweeps only; zero elsewhere).
shapes::PushSide g_body{0, 1, 0, 0};
sf::DamageSetup g_damage;
const std::vector<std::int16_t>* g_record_hp = nullptr;
std::FILE* dump = nullptr;
void DumpScene(const char* tag, int n, const sc::World& world, std::size_t bodies, const shapes::Vec3* centre,
               const shapes::Vec3* prev, const sf::ShadowResult* out) {
    if (!dump) return;
    std::fprintf(dump, "scene tag=%s%s n=%d", g_ids[0] ? "real-" : "", tag, n);
    for (std::size_t b = 0; b < bodies; ++b)
        std::fprintf(dump, " | body c=%.9g,%.9g,%.9g p=%.9g,%.9g,%.9g id=%u push=%u dmg=%u w4=%x atk=%d hp=%d", centre[b].x,
                     centre[b].y, centre[b].z, prev[b].x, prev[b].y, prev[b].z, static_cast<unsigned>(g_ids[b]),
                     static_cast<unsigned>(g_body.push_byte), static_cast<unsigned>(g_body.damage_byte),
                     static_cast<unsigned>(g_body.word4), g_damage.body_attack, g_damage.body_hp);
    for (std::size_t i = 0; i < world.Size(); ++i) {
        const sc::Record& r = world.At(i);
        std::fprintf(dump, " | rec form=%d push=%d pos=%.9g,%.9g,%.9g dims=%.9g,%.9g,%.9g kind=%u dmg=%u w4=%x yaw=%u", r.form,
                     r.side.push_byte, r.position.x, r.position.y, r.position.z, r.dims.a, r.dims.b, r.dims.c,
                     static_cast<unsigned>(r.side.kind), static_cast<unsigned>(r.side.damage_byte),
                     static_cast<unsigned>(r.side.word4), static_cast<unsigned>(r.yaw));
        std::fprintf(dump, " atk=%d hp=%d", g_damage.record_attack, g_damage.record_hp);
        if (g_record_hp && i < g_record_hp->size()) std::fprintf(dump, " ohp=%d", (*g_record_hp)[i]);
    }
    for (std::size_t b = 0; b < bodies; ++b)
        std::fprintf(dump, " | out c=%.9g,%.9g,%.9g flags=%x t=%.9g,%.9g,%.9g", out[b].position.x, out[b].position.y,
                     out[b].position.z, out[b].flags, out[b].table_delta.x, out[b].table_delta.y, out[b].table_delta.z);
    for (std::size_t b = 0; b < bodies; ++b) std::fprintf(dump, " | ohp body=%zu hp=%d", b, out[b].hp);
    std::fprintf(dump, "\n");
}

struct Lcg {
    unsigned s;
    float operator()(float lo, float hi) {
        s = s * 1664525u + 1013904223u;
        return lo + (hi - lo) * static_cast<float>((s >> 8) & 0xFFFF) / 65535.0f;
    }
    int Pick(int n) { return static_cast<int>((*this)(0, static_cast<float>(n) - 0.001f)); }
};
bool Near(const shapes::Vec3& a, const shapes::Vec3& b) {
    return std::fabs(a.x - b.x) < 2e-3f && std::fabs(a.y - b.y) < 2e-3f && std::fabs(a.z - b.z) < 2e-3f;
}
constexpr int kForms[] = {0, 1, 2, 3, 4, 6, 7, 8, 9, 10, 11};
sc::Record RandomRecord(Lcg& rnd, float spread) {
    sc::Record r;
    r.form = kForms[rnd.Pick(11)];
    r.position = {rnd(-spread, spread), rnd(-spread, spread), rnd(-spread, spread)};
    r.dims = {rnd(2, 8), rnd(2, 8), rnd(2, 8)};
    r.side = {0, static_cast<std::uint8_t>(1 + rnd.Pick(3)), 0, 0};
    return r;
}

// Deterministic sweep: one record per scene, body on a grid around it, previous position a short step back.
struct Sweep { int scenes = 0, both_quiet = 0, agree = 0, differ = 0, engine_unmodelled = 0, legacy_unmodelled = 0; };
Sweep RunSweep(bool verbose) {
    Sweep t;
    constexpr float kRadius = 4.0f;
    unsigned rng = 12345;
    auto rnd = [&](float lo, float hi) {
        rng = rng * 1664525u + 1013904223u;
        return lo + (hi - lo) * static_cast<float>((rng >> 8) & 0xFFFF) / 65535.0f;
    };
    for (int form : kForms) for (int n = 0; n < 60; ++n) {
        sc::Record r;
        r.form = form;
        r.position = {rnd(-3, 3), rnd(-3, 3), rnd(-3, 3)};
        r.dims = {rnd(2, 8), rnd(2, 8), rnd(2, 8)};
        const std::uint8_t push = static_cast<std::uint8_t>(1 + n % 3);
        r.side = {0, push, 0, 0};
        sc::World world;
        if (!world.Add(r)) continue;
        const shapes::PushSide body{0, 1, 0, 0};
        const shapes::Vec3 feet{rnd(-8, 8), rnd(-8, 8) - kRadius, rnd(-8, 8)};
        const shapes::Vec3 prev{feet.x + rnd(-1, 1), feet.y + rnd(-1, 1), feet.z + rnd(-1, 1)};
        sf::Shadow shadow(world, body, kRadius);
        shadow.SetBodyIds(g_ids);
        const auto e = shadow.Run({feet, feet, feet}, {prev, prev, prev})[0];
        const auto l = world.Resolve({feet.x, feet.y + kRadius, feet.z}, {prev.x, prev.y + kRadius, prev.z}, kRadius, body);
        ++t.scenes;
        if (e.unmodelled_calls) { ++t.engine_unmodelled; continue; }
        if (l.unmodelled) { ++t.legacy_unmodelled; continue; }
        const shapes::Vec3 lc = l.position;
        const bool same = std::fabs(lc.x - e.position.x) < 2e-3f && std::fabs(lc.y - e.position.y) < 2e-3f &&
                          std::fabs(lc.z - e.position.z) < 2e-3f && l.flags == e.flags;
        if (!l.reacted && !l.moved && !e.moved && e.flags == 0) { ++t.both_quiet; continue; }
        {
            const shapes::Vec3 c{feet.x, feet.y + kRadius, feet.z}, pc{prev.x, prev.y + kRadius, prev.z};
            DumpScene("single", form * 100 + n, world, 1, &c, &pc, &e);
        }
        if (same) ++t.agree;
        else {
            ++t.differ;
            if (verbose)
                std::printf("  differ form %d n %d: legacy moved=%d (%g,%g,%g) f=%x | engine moved=%d (%g,%g,%g) f=%x\n", form, n,
                            l.moved, lc.x, lc.y, lc.z, l.flags, e.moved, e.position.x, e.position.y, e.position.z, e.flags);
            if (verbose)
                std::printf("  scene form=%d push=%d rpos=%.9g,%.9g,%.9g dims=%.9g,%.9g,%.9g centre=%.9g,%.9g,%.9g prev=%.9g,%.9g,%.9g\n",
                            form, push, r.position.x, r.position.y, r.position.z, r.dims.a, r.dims.b, r.dims.c, feet.x,
                            feet.y + kRadius, feet.z, prev.x, prev.y + kRadius, prev.z);
        }
    }
    return t;
}

// Several records per scene, one body: engine (one frame) against the legacy World (insertion order).
Sweep RunMultiSweep(bool verbose) {
    Sweep t;
    constexpr float kRadius = 4.0f;
    Lcg rnd{777};
    const shapes::PushSide body{0, 1, 0, 0};
    for (int n = 0; n < 400; ++n) {
        sc::World world;
        const int count = 2 + rnd.Pick(3);
        for (int i = 0; i < count; ++i) world.Add(RandomRecord(rnd, 6));
        const shapes::Vec3 feet{rnd(-8, 8), rnd(-8, 8) - kRadius, rnd(-8, 8)};
        const shapes::Vec3 prev{feet.x + rnd(-1, 1), feet.y + rnd(-1, 1), feet.z + rnd(-1, 1)};
        sf::Shadow shadow(world, body, kRadius);
        shadow.SetBodyIds(g_ids);
        const auto e = shadow.Run({feet, feet, feet}, {prev, prev, prev})[0];
        const shapes::Vec3 c{feet.x, feet.y + kRadius, feet.z}, pc{prev.x, prev.y + kRadius, prev.z};
        const auto l = world.Resolve(c, pc, kRadius, body);
        ++t.scenes;
        if (e.unmodelled_calls) { ++t.engine_unmodelled; continue; }
        if (l.unmodelled) { ++t.legacy_unmodelled; continue; }
        if (!l.reacted && !l.moved && !e.moved && e.flags == 0) { ++t.both_quiet; continue; }
        DumpScene("multi", n, world, 1, &c, &pc, &e);
        if (Near(l.position, e.position) && l.flags == e.flags) { ++t.agree; continue; }
        ++t.differ;
        if (verbose)
            std::printf("  multi differ n %d (%d records): legacy (%g,%g,%g) f=%x | engine (%g,%g,%g) f=%x\n", n, count,
                        l.position.x, l.position.y, l.position.z, l.flags, e.position.x, e.position.y, e.position.z, e.flags);
    }
    return t;
}

// Three team bodies close together plus 0..2 records: RunTeam (one frame, bodies push each other) against
// Run (bodies one at a time, the legacy semantics). Differences are the expected team-versus-team effect.
struct TeamSweep { int scenes = 0, quiet = 0, same = 0, team_changed = 0, unmodelled = 0; };
TeamSweep RunTeamSweep() {
    TeamSweep t;
    constexpr float kRadius = 4.0f;
    Lcg rnd{4242};
    const shapes::PushSide body{0, 1, 0, 0};
    for (int n = 0; n < 300; ++n) {
        sc::World world;
        const int count = rnd.Pick(3);
        for (int i = 0; i < count; ++i) world.Add(RandomRecord(rnd, 8));
        std::array<shapes::Vec3, 3> feet{}, prev{}, c{}, pc{};
        for (int b = 0; b < 3; ++b) {
            feet[b] = {rnd(-6, 6), rnd(-3, 3) - kRadius, rnd(-6, 6)};
            prev[b] = {feet[b].x + rnd(-1, 1), feet[b].y + rnd(-1, 1), feet[b].z + rnd(-1, 1)};
            c[b] = {feet[b].x, feet[b].y + kRadius, feet[b].z};
            pc[b] = {prev[b].x, prev[b].y + kRadius, prev[b].z};
        }
        sf::Shadow shadow(world, body, kRadius);
        shadow.SetBodyIds(g_ids);
        const auto team = shadow.RunTeam(feet, prev);
        const auto solo = shadow.Run(feet, prev);
        ++t.scenes;
        bool unmodelled = false, quiet = true, same = true;
        for (int b = 0; b < 3; ++b) {
            unmodelled |= team[b].unmodelled_calls != 0 || solo[b].unmodelled_calls != 0;
            quiet &= !team[b].moved && team[b].flags == 0 && !solo[b].moved && solo[b].flags == 0;
            same &= Near(team[b].position, solo[b].position) && team[b].flags == solo[b].flags;
        }
        if (unmodelled) { ++t.unmodelled; continue; }
        if (quiet) { ++t.quiet; continue; }
        DumpScene("team", n, world, 3, c.data(), pc.data(), team.data());
        if (same) ++t.same;
        else ++t.team_changed;
    }
    return t;
}

// Damage (synthetic): the kind mask the reference holds at 0x80241370 and the fn_800419BC team map of the
// interpreter's zeroed memory image (ids 7..10 map to themselves, id 0 to a team of its own, every other id to 0), so the dumped scenes replay
// like for like. Bodies and records get attack and hit points; the body side (damage byte, word4) varies per
// scene. HP results are compared with the interpreter by scripts/replay_shadow_scenes.py (ohp=). Not retail parity.
constexpr std::array<std::uint8_t, 12> kDamageKindMask{32, 32, 64, 64, 128, 128, 0, 0, 0, 32, 0, 0};
sf::DamageSetup InterpreterDamage(std::int16_t body_attack, std::int16_t body_hp, std::int16_t rec_attack, std::int16_t rec_hp) {
    sf::DamageSetup d;
    d.kind_mask = kDamageKindMask;
    d.same_team = [](std::uint32_t a, std::uint32_t b) {
        // Id 0 is a team of its own: a body with id 0 is hurt by a kind-0 record with id 1, ids 1 and 2 are not
        // (interpreter probe on damage scene 143).
        auto team = [](std::uint32_t n) { return n == 0 ? 0xFFFFFFFFu : n >= 7 && n <= 10 ? n : 0u; };
        return team(a) == team(b);
    };
    d.body_attack = body_attack; d.body_hp = body_hp; d.record_attack = rec_attack; d.record_hp = rec_hp;
    return d;
}
struct DamageSweep { int scenes = 0, quiet = 0, reacted = 0, body_hurt = 0, record_hurt = 0, unmodelled = 0; };
DamageSweep RunDamageSweep() {
    DamageSweep t;
    constexpr float kRadius = 4.0f;
    Lcg rnd{31337};
    // Kind 1 is left out: kind-1 records against the team bodies route to handlers the engine bounds as unmodelled.
    constexpr int kRecKinds[] = {0, 2, 3, 4, 5, 9};
    constexpr std::uint8_t kDmg[] = {0x00, 0x01, 0x02, 0x03, 0x06, 0x0E, 0x8E, 0xCE, 0xE4, 0x42, 0x13, 0x22};
    constexpr std::uint32_t kW4[] = {0, 0x400, 0x400, 0xC00, 0x20400, 0x8, 0x4, 0x404};
    for (int n = 0; n < 300; ++n) {
        sc::World world;
        const int count = 1; // record-record pairs of random kinds route to unmodelled handlers
        for (int i = 0; i < count; ++i) {
            sc::Record r = RandomRecord(rnd, 5);
            r.side = {static_cast<std::uint16_t>(kRecKinds[rnd.Pick(6)]), static_cast<std::uint8_t>(1 + rnd.Pick(3)),
                      kDmg[rnd.Pick(12)], kW4[rnd.Pick(8)]};
            world.Add(r);
        }
        g_body = {0, 1, kDmg[rnd.Pick(12)], kW4[rnd.Pick(8)]};
        g_damage = InterpreterDamage(static_cast<std::int16_t>(1 + rnd.Pick(3)), 10, static_cast<std::int16_t>(1 + rnd.Pick(3)), 10);
        sf::Shadow shadow(world, g_body, kRadius);
        shadow.SetBodyIds(g_ids);
        shadow.SetDamage(g_damage);
        std::array<shapes::Vec3, 3> feet{}, prev{}, c{}, pc{};
        for (int b = 0; b < 3; ++b) {
            feet[b] = {rnd(-7, 7), rnd(-3, 3) - kRadius, rnd(-7, 7)};
            prev[b] = {feet[b].x + rnd(-1, 1), feet[b].y + rnd(-1, 1), feet[b].z + rnd(-1, 1)};
            c[b] = {feet[b].x, feet[b].y + kRadius, feet[b].z};
            pc[b] = {prev[b].x, prev[b].y + kRadius, prev[b].z};
        }
        const auto team = shadow.RunTeam(feet, prev);
        ++t.scenes;
        bool unmodelled = false, quiet = true, hurt = false;
        for (int b = 0; b < 3; ++b) {
            unmodelled |= team[b].unmodelled_calls != 0;
            quiet &= !team[b].moved && team[b].flags == 0;
            hurt |= team[b].hp != g_damage.body_hp || (team[b].flags & 0x20) != 0;
        }
        bool rec_hurt = false;
        for (std::int16_t hp : shadow.RecordHp()) rec_hurt |= hp != g_damage.record_hp;
        if (unmodelled) { ++t.unmodelled; continue; }
        if (quiet && !rec_hurt) { ++t.quiet; continue; }
        ++t.reacted;
        t.body_hurt += hurt;
        t.record_hurt += rec_hurt;
        g_record_hp = &shadow.RecordHp();
        DumpScene("damage", n, world, 3, c.data(), pc.data(), team.data());
        g_record_hp = nullptr;
    }
    g_body = {0, 1, 0, 0};
    g_damage = {};
    return t;
}

// Authored records: the static CCL_INFO arrays the stage RELs pass to C_COLLI::Init, extracted locally by
// scripts/extract_authored_records.py (original game data, never committed; this mode only runs when given that file).
// Each distinct upright record (no X/Z angle) is placed at the origin with its owner kind, push, damage byte, word4,
// dimensions and yaw; the record centre is folded into the owner position. Bodies are placed around it.
struct AuthoredRec {
    int kind = 0, form = 0, push = 0, dmg = 0;
    unsigned w4 = 0, ax = 0, ay = 0, az = 0;
    shapes::Dims dims{};
};
std::vector<AuthoredRec> LoadAuthored(const char* path) {
    std::vector<AuthoredRec> out;
    std::set<std::string> seen;
    std::ifstream in(path);
    std::string line;
    while (std::getline(in, line)) {
        AuthoredRec r;
        const auto at = line.find(" kind=");
        if (line.rfind("rec ", 0) != 0 || at == std::string::npos || line.find(" az=") == std::string::npos) continue;
        auto field = [&](const char* key) { return line.c_str() + line.find(key) + std::strlen(key); };
        r.kind = static_cast<int>(std::strtol(field(" kind="), nullptr, 10));
        r.form = static_cast<int>(std::strtol(field(" form="), nullptr, 10));
        r.push = static_cast<int>(std::strtol(field(" push="), nullptr, 10));
        r.dmg = static_cast<int>(std::strtol(field(" dmg="), nullptr, 10));
        r.w4 = static_cast<unsigned>(std::strtoul(field(" w4="), nullptr, 16));
        char* end = nullptr;
        r.dims.a = std::strtof(field(" dims="), &end);
        r.dims.b = std::strtof(end + 1, &end);
        r.dims.c = std::strtof(end + 1, &end);
        r.ax = static_cast<unsigned>(std::strtoul(field(" ax="), nullptr, 16));
        r.ay = static_cast<unsigned>(std::strtoul(field(" ay="), nullptr, 16));
        r.az = static_cast<unsigned>(std::strtoul(field(" az="), nullptr, 16));
        // Distinct by everything but the centre (folded into the position) and the source site.
        const std::string key = line.substr(at, line.find(" center=") - at) + line.substr(line.find(" dims="));
        if (seen.insert(key).second) out.push_back(r);
    }
    return out;
}
struct AuthoredTally { int distinct = 0, tilted = 0, rejected = 0; Sweep single; TeamSweep team; };
AuthoredTally RunAuthored(const std::vector<AuthoredRec>& recs, bool verbose) {
    AuthoredTally t;
    constexpr float kRadius = 4.0f;
    const shapes::PushSide body{0, 1, 0, 0};
    Lcg rnd{9001};
    for (const AuthoredRec& a : recs) {
        ++t.distinct;
        if ((a.ax & 0xFFFF) != 0 || (a.az & 0xFFFF) != 0) { ++t.tilted; continue; }
        if (a.kind < 0 || a.kind > 9) { ++t.rejected; continue; }
        sc::Record r;
        r.form = a.form;
        r.dims = a.dims;
        r.side = {static_cast<std::uint16_t>(a.kind), static_cast<std::uint8_t>(a.push), static_cast<std::uint8_t>(a.dmg), a.w4};
        r.yaw = static_cast<std::uint16_t>(a.ay & 0xFFFF);
        sc::World world;
        if (!world.Add(r)) { ++t.rejected; continue; }
        const float reach = std::fmin(std::fmax(std::fabs(a.dims.a), std::fmax(std::fabs(a.dims.b), std::fabs(a.dims.c))), 60.0f) + kRadius;
        sf::Shadow shadow(world, body, kRadius);
        shadow.SetBodyIds(g_ids);
        for (int n = 0; n < 8; ++n) { // one body: engine against the legacy World
            const shapes::Vec3 feet{rnd(-reach, reach), rnd(-reach, reach) - kRadius, rnd(-reach, reach)};
            const shapes::Vec3 prev{feet.x + rnd(-1, 1), feet.y + rnd(-1, 1), feet.z + rnd(-1, 1)};
            const shapes::Vec3 c{feet.x, feet.y + kRadius, feet.z}, pc{prev.x, prev.y + kRadius, prev.z};
            const auto e = shadow.Run({feet, feet, feet}, {prev, prev, prev})[0];
            const auto l = world.Resolve(c, pc, kRadius, body);
            ++t.single.scenes;
            if (e.unmodelled_calls) { ++t.single.engine_unmodelled; continue; }
            if (l.unmodelled) { ++t.single.legacy_unmodelled; continue; }
            if (!l.reacted && !l.moved && !e.moved && e.flags == 0) { ++t.single.both_quiet; continue; }
            DumpScene("authored", t.single.scenes, world, 1, &c, &pc, &e);
            // With real ids a 9/0 push of a kind-0 body goes to the table object, which the legacy World cannot show.
            const shapes::Vec3 ec{e.position.x + e.redirect_delta.x, e.position.y + e.redirect_delta.y, e.position.z + e.redirect_delta.z};
            if (Near(l.position, ec) && l.flags == e.flags) { ++t.single.agree; continue; }
            ++t.single.differ;
            if (verbose)
                std::printf("  authored differ kind %d form %d push %d dmg %#x w4 %#x dims %g,%g,%g yaw %#x: legacy (%g,%g,%g) f=%x | "
                            "engine (%g,%g,%g) f=%x\n", a.kind, a.form, a.push, a.dmg, a.w4, a.dims.a, a.dims.b, a.dims.c, r.yaw,
                            l.position.x, l.position.y, l.position.z, l.flags, ec.x, ec.y, ec.z, e.flags);
        }
        for (int n = 0; n < 2; ++n) { // three bodies: one engine frame against the bodies one at a time
            std::array<shapes::Vec3, 3> feet{}, prev{}, c{}, pc{};
            const shapes::Vec3 at{rnd(-reach, reach), rnd(-reach, reach) - kRadius, rnd(-reach, reach)};
            for (int b = 0; b < 3; ++b) {
                feet[b] = {at.x + rnd(-6, 6), at.y + rnd(-2, 2), at.z + rnd(-6, 6)};
                prev[b] = {feet[b].x + rnd(-1, 1), feet[b].y + rnd(-1, 1), feet[b].z + rnd(-1, 1)};
                c[b] = {feet[b].x, feet[b].y + kRadius, feet[b].z};
                pc[b] = {prev[b].x, prev[b].y + kRadius, prev[b].z};
            }
            const auto team = shadow.RunTeam(feet, prev);
            const auto solo = shadow.Run(feet, prev);
            ++t.team.scenes;
            bool unmodelled = false, quiet = true, same = true;
            for (int b = 0; b < 3; ++b) {
                unmodelled |= team[b].unmodelled_calls != 0 || solo[b].unmodelled_calls != 0;
                quiet &= !team[b].moved && team[b].flags == 0 && !solo[b].moved && solo[b].flags == 0;
                same &= Near(team[b].position, solo[b].position) && team[b].flags == solo[b].flags;
            }
            if (unmodelled) { ++t.team.unmodelled; continue; }
            if (quiet) { ++t.team.quiet; continue; }
            DumpScene("authored-team", t.team.scenes, world, 3, c.data(), pc.data(), team.data());
            if (same) ++t.team.same;
            else ++t.team.team_changed;
        }
    }
    return t;
}

// ADR-0001 phase 2: opt-in write-back into a Team with real player ids.
namespace st = port::stage_team;
bool Same(const port::set_runtime::Vec3& a, const port::set_runtime::Vec3& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}
sc::Record Plain(float x, float y, float z) { // form-0 partner: routes 9/0 (fn_800308F0)
    sc::Record r = Sphere(x, y, z, 1);
    r.form = 0;
    return r;
}

void WriteBackCases(float radius, const shapes::PushSide& body) {
    const std::array<shapes::Vec3, 3> far_feet{{{0, 0, 0}, {50, 0, 0}, {-50, 0, 0}}};
    // 9/0 with a kind-0 body: object id 0 moves the body itself; id >= 1 sends the same push to the
    // table object (0x802AD0D0[id-1]) and leaves the owner position alone.
    {
        sc::World world;
        Check(world.Add(Plain(5, radius, 0)), "add form-0 record");
        sf::Shadow id0(world, body, radius), real(world, body, radius);
        real.SetBodyIds({1, 2, 3});
        const auto a = id0.RunTeam(far_feet, far_feet), b = real.RunTeam(far_feet, far_feet);
        Check(a[0].unmodelled_calls == 0 && b[0].unmodelled_calls == 0, "9/0 unmodelled");
        Check(a[0].moved && a[0].table_pushes == 0, "id-0 body not pushed by 9/0");
        Check(!b[0].moved && b[0].table_pushes == 1, "real-id body moved itself instead of its table object");
        const shapes::Vec3 redirected{b[0].position.x + b[0].redirect_delta.x, b[0].position.y + b[0].redirect_delta.y,
                                      b[0].position.z + b[0].redirect_delta.z};
        Check(Near(redirected, a[0].position) && a[0].flags == b[0].flags, "table delta differs from the id-0 push");
        Check(b[1].table_pushes == 0 && b[2].table_pushes == 0, "far roles pushed");
    }
    // Table mirror (interpreter replay, synthetic): 9/9 between two real-id bodies 6 apart (depth 2) moves both
    // and writes their table objects; the first side writes its own push, the second writes -(dir * 0.51 * depth)
    // (0x8003AF48..0x8003AF94) rather than its push. Nothing is redirected, so write-back adds no table delta.
    {
        sc::World world;
        const std::array<shapes::Vec3, 3> pair_feet{{{0, 0, 0}, {6, 0, 0}, {-50, 0, 0}}};
        sf::Shadow real(world, body, radius);
        real.SetBodyIds({1, 2, 3});
        const auto b = real.RunTeam(pair_feet, pair_feet);
        int own = 0, scaled = 0;
        for (int r = 0; r < 2; ++r) {
            const shapes::Vec3 d{b[r].position.x - pair_feet[r].x, b[r].position.y - (pair_feet[r].y + radius),
                                 b[r].position.z - pair_feet[r].z};
            Check(b[r].moved && b[r].table_pushes == 0 && b[r].redirect_delta.x == 0.0f, "9/9 pair redirected");
            if (Near(b[r].table_delta, d)) ++own;
            else if (std::fabs(std::fabs(b[r].table_delta.x) - 1.02f) < 1e-4f && b[r].table_delta.y == 0.0f) ++scaled;
        }
        Check(own == 1 && scaled == 1, "9/9 table writes are not one own push and one 0.51 * depth vector");
        Check(b[2].table_delta.x == 0.0f && !b[2].moved, "far role wrote its table object");
    }
    // Refused while the team has a legacy world: nothing changes.
    {
        sc::World world;
        Check(world.Add(Sphere(6, radius, 0, 1)), "add");
        st::Team team({0, 0, 0, 0, 0, 0, 0});
        team.SetCclWorld(&world, body);
        team.Step({});
        const auto before = team.Snapshot().positions;
        sf::Shadow frame(world, body, radius);
        Check(!frame.WriteBack(team), "write-back accepted beside a legacy world");
        for (int r = 0; r < 3; ++r) Check(Same(team.Snapshot().positions[r], before[r]), "refused write-back moved a body");
    }
    // Write-back equals RunTeam on the team's own feet: a 9/0 record beside the leader plus team pairs.
    {
        st::Team team({0, 0, 0, 0, 0, 0, 0});
        team.Step({});
        const std::size_t leader = team.Snapshot().leader;
        const auto lf = team.Snapshot().positions[leader];
        sc::World world;
        Check(world.Add(Plain(lf.x + 6, lf.y + radius, lf.z)), "add");
        team.Step({});
        sf::Shadow probe(world, body, radius), frame(world, body, radius);
        probe.SetBodyIds({1, 2, 3});
        frame.SetBodyIds({1, 2, 3});
        std::array<shapes::Vec3, 3> feet{}, prev{};
        for (int r = 0; r < 3; ++r) {
            const auto& p = team.Snapshot().positions[r];
            const auto& q = team.PreviousFeet()[r];
            feet[r] = {p.x, p.y, p.z};
            prev[r] = {q.x, q.y, q.z};
        }
        const auto expect = probe.RunTeam(feet, prev);
        const auto before = team.Snapshot();
        std::array<sf::ShadowResult, 3> got{};
        Check(frame.WriteBack(team, &got), "write-back refused");
        int moved = 0;
        for (int r = 0; r < 3; ++r) {
            const auto& e = expect[r];
            Check(Same({got[r].position.x, got[r].position.y, got[r].position.z}, {e.position.x, e.position.y, e.position.z}) &&
                      got[r].table_pushes == e.table_pushes && got[r].flags == e.flags,
                  "write-back result differs from RunTeam");
            const auto now = team.Snapshot().positions[r];
            if (e.moved || e.table_pushes) {
                ++moved;
                const port::set_runtime::Vec3 want{e.position.x + e.redirect_delta.x,
                                                   e.position.y + e.redirect_delta.y - radius, e.position.z + e.redirect_delta.z};
                Check(Same(now, want), "written feet differ from the engine result");
                Check(team.Snapshot().ccl_contacts[r] == before.ccl_contacts[r] + 1, "contact not counted");
            } else {
                Check(Same(now, before.positions[r]), "quiet role moved");
            }
            Check(team.Snapshot().ccl_flags[r] == e.flags, "flags not written");
        }
        Check(expect[leader].table_pushes == 1, "leader 9/0 push not redirected");
        Check(team.Snapshot().positions[leader].x < lf.x, "leader not pushed away from the record");
        std::printf("write-back: %d of 3 roles moved, leader table delta %g,%g,%g\n", moved, expect[leader].redirect_delta.x,
                    expect[leader].redirect_delta.y, expect[leader].redirect_delta.z);
    }
    // ApplyCollision: an "above" flag with no downward speed is not a landing.
    {
        st::Team team({0, 0, 0, 0, 0, 0, 0});
        st::Team::CollisionResult c;
        c.flags = shapes::kFlagOverlap | shapes::kFlagAbove;
        c.reacted = c.moved = true;
        c.feet = {1, 2, 3};
        team.ApplyCollision(0, c);
        Check(Same(team.Snapshot().positions[0], {1, 2, 3}) && team.Snapshot().ccl_contacts[0] == 1 &&
                  team.Snapshot().ccl_landings[0] == 0 && team.Snapshot().ccl_flags[0] == c.flags,
              "ApplyCollision bookkeeping");
        team.ApplyCollision(3, c); // out of range: ignored
    }
}
} // namespace

int main(int argc, char** argv) {
    try {
        const char* authored = nullptr;
        for (int i = 1; i + 1 < argc; i += 2) {
            const std::string opt = argv[i];
            if (opt == "--dump") {
#ifdef _MSC_VER
                if (fopen_s(&dump, argv[i + 1], "w") != 0) dump = nullptr;
#else
                dump = std::fopen(argv[i + 1], "w");
#endif
                Check(dump != nullptr, "cannot open dump file");
            } else if (opt == "--authored") {
                authored = argv[i + 1];
            } else {
                throw std::invalid_argument("usage: stage_ccl_frame_tests [--dump PATH] [--authored RECORDS]");
            }
        }
        if (authored) {
            // Local only: original record data. Id-0 pass against the legacy World, then real ids 1..3.
            const auto recs = LoadAuthored(authored);
            Check(!recs.empty(), "no authored records read");
            for (int pass = 0; pass < 2; ++pass) {
                g_ids = pass ? std::array<std::uint32_t, 3>{1, 2, 3} : std::array<std::uint32_t, 3>{};
                const AuthoredTally t = RunAuthored(recs, pass == 0);
                std::printf("authored %s: distinct %d tilted %d rejected %d | single scenes %d quiet %d agree %d differ %d "
                            "engine-unmodelled %d legacy-unmodelled %d | team scenes %d quiet %d same %d changed %d unmodelled %d\n",
                            pass ? "real ids" : "id 0", t.distinct, t.tilted, t.rejected, t.single.scenes, t.single.both_quiet,
                            t.single.agree, t.single.differ, t.single.engine_unmodelled, t.single.legacy_unmodelled,
                            t.team.scenes, t.team.quiet, t.team.same, t.team.team_changed, t.team.unmodelled);
            }
            g_ids = {};
            if (dump) std::fclose(dump);
            std::printf("stage_ccl_frame_tests authored run: %d checks (local data, not retail parity)\n", checks);
            return 0;
        }
        constexpr float kRadius = 4.0f;
        const shapes::PushSide body{0, 1, 0, 0};
        const std::array<shapes::Vec3, 3> far_feet{{{0, 0, 0}, {50, 0, 0}, {-50, 0, 0}}};

        // No records: nothing moves, nothing flagged.
        {
            sc::World empty;
            sf::Shadow shadow(empty, body, kRadius);
            const auto r = shadow.Run(far_feet, far_feet);
            for (const auto& x : r) Check(!x.moved && x.flags == 0, "empty world reacted");
        }
        // One overlapping sphere partner: print both paths and compare the legacy and engine deltas.
        {
            sc::World world;
            Check(world.Add(Sphere(5, kRadius, 0, 1)), "add");
            sf::Shadow shadow(world, body, kRadius);
        shadow.SetBodyIds(g_ids);
            const auto shadowed = shadow.Run(far_feet, far_feet);
            // Roles 1 and 2 are far from the record: no reaction.
            Check(!shadowed[1].moved && !shadowed[2].moved, "far roles moved");
            const auto legacy = world.Resolve({0, kRadius, 0}, {0, kRadius, 0}, kRadius, body);
            std::printf("legacy moved=%d pos=%g,%g,%g flags=%x | engine moved=%d pos=%g,%g,%g flags=%x unmodelled=%zu\n",
                        legacy.moved, legacy.position.x, legacy.position.y, legacy.position.z, legacy.flags,
                        shadowed[0].moved, shadowed[0].position.x, shadowed[0].position.y, shadowed[0].position.z,
                        shadowed[0].flags, shadowed[0].unmodelled_calls);
            Check(shadowed[0].unmodelled_calls == 0, "9/9 unmodelled in engine");
            Check(legacy.moved == shadowed[0].moved, "legacy and engine disagree on moved");
            if (legacy.moved)
                Check(std::fabs(legacy.position.x - shadowed[0].position.x) < 1e-3f &&
                          std::fabs(legacy.position.z - shadowed[0].position.z) < 1e-3f,
                      "legacy and engine disagree on position");
            Check(world.Size() == 1, "shadow changed the world");
        }
        {
            const Sweep t = RunSweep(true);
            std::printf("sweep: scenes %d quiet %d agree %d differ %d engine-unmodelled %d legacy-unmodelled %d\n", t.scenes,
                        t.both_quiet, t.agree, t.differ, t.engine_unmodelled, t.legacy_unmodelled);
            // Pinned measured state. The 18 earlier differences were traced through fn_800215A8 in the
            // interpreter (scripts/replay_shadow_scenes.py); in each, the legacy World was wrong. 17 form-1 partners
            // lacked the 0x01 overlap bit fn_8003B7C8 sets, and 1 form-11 pair reacted although the owner range
            // test (CalcRange sums) rejects it. Any new difference prints its scene line for replay.
            Check(t.scenes == 660 && t.both_quiet == 259 && t.agree == 401 && t.differ == 0, "sweep counts changed");
        }
        {
            const Sweep t = RunMultiSweep(true);
            std::printf("multi-record sweep: scenes %d quiet %d agree %d differ %d engine-unmodelled %d legacy-unmodelled %d\n",
                        t.scenes, t.both_quiet, t.agree, t.differ, t.engine_unmodelled, t.legacy_unmodelled);
            // Pinned. Unmodelled calls are counted per body: the record-versus-record pairs that the engine does not
            // model run after the body's pairs and change nothing, so they cannot affect the body.
            Check(t.scenes == 400 && t.both_quiet == 94 && t.agree == 306 && t.differ == 0 && t.engine_unmodelled == 0 &&
                      t.legacy_unmodelled == 0,
                  "multi-record sweep counts changed");
        }
        {
            const TeamSweep t = RunTeamSweep();
            std::printf("team sweep: scenes %d quiet %d same-as-solo %d team-changed %d unmodelled %d\n", t.scenes, t.quiet,
                        t.same, t.team_changed, t.unmodelled);
            // Pinned. Team-changed scenes are the expected team-versus-team pushes (the legacy path has none). The dumped
            // single, multi and team scenes (999 with --dump) were replayed through fn_800215A8 in the interpreter
            // (scripts/replay_shadow_scenes.py --dump --history-id0): 0 mismatches. Without --history-id0, 115 scenes
            // differ, all with a form 3, 4, 6 or 7 record: those handlers read the previous point through fn_8003E2E4 with
            // object id - 1, and the shadow's id-0 bodies have no history entry there. See ADR-0001.
            Check(t.scenes == 300 && t.quiet == 8 && t.same == 2 && t.team_changed == 290 && t.unmodelled == 0,
                  "team sweep counts changed");
        }
        {
            // Second pass with real player ids 1..3 (records 4..): 9/0 pushes on kind-0 bodies go to the table
            // object instead of the body (redirect_delta), other pushes are mirrored there (table_delta, dumped as
            // t= and replayed against the interpreter's table objects), and the history lookups of 9/3, 9/4, 9/6 and 9/7 find the
            // body's previous point, so the dump replays without --history-id0. Counts against the legacy World
            // (which has no ids) are printed, not pinned beyond the replay set.
            g_ids = {1, 2, 3};
            const Sweep s = RunSweep(false), m = RunMultiSweep(false);
            const TeamSweep t = RunTeamSweep();
            g_ids = {};
            std::printf("real-id sweeps: single agree %d differ %d | multi agree %d differ %d | team changed %d unmodelled %d\n",
                        s.agree, s.differ, m.agree, m.differ, t.team_changed, t.unmodelled);
            Check(s.engine_unmodelled == 0 && m.engine_unmodelled == 0 && t.unmodelled == 0, "real-id sweeps unmodelled");
        }
        {
            const DamageSweep d = RunDamageSweep();
            g_ids = {1, 2, 3};
            const DamageSweep r = RunDamageSweep();
            g_ids = {};
            std::printf("damage sweep: scenes %d quiet %d reacted %d body-hurt %d record-hurt %d unmodelled %d | real ids: "
                        "reacted %d body-hurt %d record-hurt %d unmodelled %d\n", d.scenes, d.quiet, d.reacted, d.body_hurt,
                        d.record_hurt, d.unmodelled, r.reacted, r.body_hurt, r.record_hurt, r.unmodelled);
            Check(d.body_hurt > 0 && d.record_hurt > 0 && d.unmodelled == 0 && r.unmodelled == 0, "damage sweep exercises no damage");
        }
        WriteBackCases(kRadius, body);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "stage_ccl_frame_tests failed: %s\n", e.what());
        return 1;
    }
    if (dump) std::fclose(dump);
    std::printf("stage_ccl_frame_tests passed %d synthetic shadow checks (not retail parity)\n", checks);
    return 0;
}
