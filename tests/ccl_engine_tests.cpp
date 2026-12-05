// Whole-frame pair engine (port::ccl_engine) against interpreter observations
// (tests/data/pair_engine_expectations.txt, emitted by scripts/probe_pair_engine.py).
// Synthetic interpreter numbers of small fixed-seed scenes, not retail parity. Scenes whose frame
// reaches a handler the engine does not model are counted as skipped, mismatching scenes are counted
// and printed; the mismatch count is pinned (kExpectedMismatches) so a change in either direction is seen.
#include "port/ccl_engine.hpp"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
namespace co = port::ccl_owner;
namespace ce = port::ccl_engine;
namespace cp = port::ccl_pairs;

// Honest state of the comparison, see docs/COLLISION_SHAPES.md "Pair-loop engine".
constexpr int kExpectedScenes = 101;
constexpr int kExpectedMismatches = 0;  // measured: synthetic interpreter scenes where host != interpreter
constexpr int kExpectedSkipped = 3;

int checks = 0;
void Check(bool ok, const char* detail) {
    if (!ok) throw std::runtime_error(detail);
    ++checks;
}

struct RecSpec {
    int form = 0, push = 0, dmg = 0;
    unsigned w4 = 0;
    float center[3] = {}, dims[3] = {};
    int yaw = 0, ax = 0, az = 0;
};
struct OwnerSpec {
    int kind = 0, id = 0, atk = 0, hp = 0, yaw = 0, ax = 0, az = 0;
    unsigned flags = 0;
    float range = 0, pos[3] = {}, prev[3] = {};
    std::vector<RecSpec> recs;
};
struct HitSpec { int slot, other_slot, other_owner; };
struct FinalSpec {
    unsigned flags = 0;
    int hits = 0, hp = 0;
    float pos[3] = {};
    std::vector<int> dmg;
    std::vector<HitSpec> list;
};
struct Scene {
    std::string name;
    std::vector<OwnerSpec> owners;
    std::vector<FinalSpec> finals;
};

struct Built {
    co::Registry registry;
    std::vector<std::unique_ptr<co::Owner>> owners;
};

struct Golden {
    cp::SkipTable skip{};
    std::array<std::uint8_t, 12> kind_mask{};
    int team[27] = {};
    int axis_mode = 0; // global word 0x8042C1A0 the interpreter ran with (header line 'mode N', absent = 0)
    std::vector<Scene> scenes;
    std::vector<std::array<int, 3>> quirk_owners; // kind, id, targetable
    std::size_t quirk_count = 0;
    std::vector<int> quirk_entries;
};

bool g_trace = false;

ce::Config ConfigFor(const Golden& g) {
    ce::Config c;
    c.trace = g_trace;
    c.skip = g.skip;
    c.damage_kind_mask = g.kind_mask;
    c.form91_axis_select = g.axis_mode;
    c.same_team = [&g](std::uint32_t a, std::uint32_t b) {
        const int ia = static_cast<int>(a), ib = static_cast<int>(b);
        if (ia < -3 || ia > 23 || ib < -3 || ib > 23) return false;
        return g.team[ia + 3] == g.team[ib + 3];
    };
    return c;
}

Golden Parse(const char* path) {
    std::ifstream file(path);
    Check(file.good(), "engine golden readable");
    Golden g;
    std::string line;
    Scene* scene = nullptr;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream in(line);
        std::string tag, t;
        in >> tag;
        if (tag == "skip") {
            for (auto& v : g.skip) { std::string h; in >> h; v = static_cast<std::uint32_t>(std::stoul(h, nullptr, 16)); }
        } else if (tag == "kindmask") {
            for (auto& v : g.kind_mask) { int x; in >> x; v = static_cast<std::uint8_t>(x); }
        } else if (tag == "mode") {
            in >> g.axis_mode;
        } else if (tag == "team") {
            std::string kv;
            while (in >> kv) {
                const auto c = kv.find(':');
                const int n = std::stoi(kv.substr(0, c));
                if (n >= -3 && n < 24) g.team[n + 3] = std::stoi(kv.substr(c + 1));
            }
        } else if (tag == "scene") {
            g.scenes.emplace_back();
            scene = &g.scenes.back();
            in >> scene->name;
        } else if (tag == "owner") {
            OwnerSpec o;
            std::string flags;
            int idx, nrec;
            in >> idx >> t >> o.kind >> t >> flags >> t >> o.range >> t >> o.id >> t >> o.atk >> t >> o.hp >> t >>
                o.pos[0] >> o.pos[1] >> o.pos[2] >> t >> o.prev[0] >> o.prev[1] >> o.prev[2] >> t >> o.yaw >> t >> nrec;
            o.flags = static_cast<unsigned>(std::stoul(flags, nullptr, 16));
            Check(idx == static_cast<int>(scene->owners.size()), "owner index");
            scene->owners.push_back(o);
        } else if (tag == "rec") {
            int i, j;
            RecSpec r;
            std::string w4;
            in >> i >> j >> t >> r.form >> t >> r.push >> t >> r.dmg >> t >> w4 >> t >> r.center[0] >> r.center[1] >>
                r.center[2] >> t >> r.dims[0] >> r.dims[1] >> r.dims[2] >> t >> r.yaw;
            r.w4 = static_cast<unsigned>(std::stoul(w4, nullptr, 16));
            Check(j == static_cast<int>(scene->owners.at(static_cast<std::size_t>(i)).recs.size()), "rec index");
            scene->owners[static_cast<std::size_t>(i)].recs.push_back(r);
        } else if (tag == "otilt") {
            int i;
            in >> i;
            OwnerSpec& o = scene->owners.at(static_cast<std::size_t>(i));
            in >> o.ax >> o.az;
        } else if (tag == "rtilt") {
            int i, j;
            in >> i >> j;
            RecSpec& r = scene->owners.at(static_cast<std::size_t>(i)).recs.at(static_cast<std::size_t>(j));
            in >> r.ax >> r.az;
        } else if (tag == "final") {
            int i;
            FinalSpec f;
            std::string flags, dmg;
            in >> i >> t >> flags >> t >> f.hits >> t >> f.hp >> t >> f.pos[0] >> f.pos[1] >> f.pos[2] >> t >> dmg;
            f.flags = static_cast<unsigned>(std::stoul(flags, nullptr, 16));
            if (dmg != "-") { std::stringstream ss(dmg); std::string d; while (std::getline(ss, d, ',')) f.dmg.push_back(std::stoi(d)); }
            Check(i == static_cast<int>(scene->finals.size()), "final index");
            scene->finals.push_back(f);
        } else if (tag == "hit") {
            int i, k;
            HitSpec h;
            in >> i >> k >> t >> h.slot >> t >> h.other_slot >> t >> h.other_owner;
            scene->finals.at(static_cast<std::size_t>(i)).list.push_back(h);
        } else if (tag == "quirk") {
            in >> t;
            if (t == "owners") {
                std::string tok;
                while (in >> tok) {
                    const auto a = tok.find(':'), b = tok.rfind(':');
                    g.quirk_owners.push_back({std::stoi(tok.substr(0, a)), std::stoi(tok.substr(a + 1, b - a - 1)), std::stoi(tok.substr(b + 1))});
                }
            } else {
                std::string e;
                in >> t >> g.quirk_count >> t >> e;
                std::stringstream ss(e);
                std::string x;
                while (std::getline(ss, x, ',')) g.quirk_entries.push_back(std::stoi(x));
            }
        }
    }
    return g;
}

void Place(Built& b, ce::Engine& engine, const std::vector<OwnerSpec>& specs) {
    for (const OwnerSpec& spec : specs) {
        std::vector<co::Shape> shapes;
        for (const RecSpec& r : spec.recs) {
            co::Shape s{};
            s.form = static_cast<std::uint8_t>(r.form);
            s.push_byte = static_cast<std::uint8_t>(r.push);
            s.damage_byte = static_cast<std::uint8_t>(r.dmg);
            s.word4 = r.w4;
            s.center = {r.center[0], r.center[1], r.center[2]};
            s.dims = {r.dims[0], r.dims[1], r.dims[2]};
            s.angle_y = static_cast<std::uint16_t>(r.yaw);
            s.angle_x = static_cast<std::uint16_t>(r.ax);
            s.angle_z = static_cast<std::uint16_t>(r.az);
            shapes.push_back(s);
        }
        auto owner = std::make_unique<co::Owner>();
        Check(owner->Init(shapes.data(), shapes.size(), static_cast<std::uint8_t>(spec.kind)) == 0, "init");
        b.registry.Entry(*owner);
        owner->ForceFlags(static_cast<std::uint16_t>(spec.flags));
        for (std::size_t r = 0; r < spec.recs.size(); ++r) owner->SetDamageByte(r, static_cast<std::uint8_t>(spec.recs[r].dmg)); // Entry cleared bit 0x10
        owner->ForceRange(spec.range);
        owner->pose.position = {spec.pos[0], spec.pos[1], spec.pos[2]};
        owner->pose.previous = {spec.prev[0], spec.prev[1], spec.prev[2]};
        owner->pose.angle_y = static_cast<std::uint16_t>(spec.yaw);
        owner->pose.angle_x = static_cast<std::uint16_t>(spec.ax);
        owner->pose.angle_z = static_cast<std::uint16_t>(spec.az);
        ce::Body& body = engine.Bind(*owner);
        body.attack = static_cast<std::int16_t>(spec.atk);
        body.hp = static_cast<std::int16_t>(spec.hp);
        body.object_id = static_cast<std::uint32_t>(spec.id);
        b.owners.push_back(std::move(owner));
    }
}

bool Near(float a, float b) { return std::fabs(a - b) <= 2e-3f; }

struct Totals { int scenes = 0, skipped = 0, mismatches = 0; };

std::string Compare(const Scene& scene, Built& b, ce::Engine& engine) {
    std::ostringstream why;
    for (std::size_t i = 0; i < scene.finals.size(); ++i) {
        const FinalSpec& want = scene.finals[i];
        const co::Owner& o = *b.owners[i];
        ce::Body& body = *engine.Find(o);
        if (o.flags() != want.flags) why << " owner" << i << ".flags " << std::hex << o.flags() << " want " << want.flags << std::dec;
        if (o.hit_count() != want.hits) why << " owner" << i << ".hits " << o.hit_count() << " want " << want.hits;
        if (body.hp != want.hp) why << " owner" << i << ".hp " << body.hp << " want " << want.hp;
        if (!Near(o.pose.position.x, want.pos[0]) || !Near(o.pose.position.y, want.pos[1]) || !Near(o.pose.position.z, want.pos[2]))
            why << " owner" << i << ".pos " << o.pose.position.x << "," << o.pose.position.y << "," << o.pose.position.z << " want "
                << want.pos[0] << "," << want.pos[1] << "," << want.pos[2];
        for (std::size_t r = 0; r < want.dmg.size(); ++r)
            if (o.shape(r).damage_byte != want.dmg[r]) why << " owner" << i << ".dmg" << r << " " << int(o.shape(r).damage_byte) << " want " << want.dmg[r];
        std::vector<HitSpec> got;
        for (const auto& e : body.contacts.entries)
            if (e.other_slot != -1) got.push_back({e.slot, e.other_slot, static_cast<int>(e.other_owner) - 1});
        bool same = got.size() == want.list.size();
        for (std::size_t k = 0; same && k < got.size(); ++k)
            same = got[k].slot == want.list[k].slot && got[k].other_slot == want.list[k].other_slot && got[k].other_owner == want.list[k].other_owner;
        if (!same) why << " owner" << i << ".hitlist(" << got.size() << " vs " << want.list.size() << ")";
    }
    return why.str();
}

Totals RunScenes(const Golden& g, bool verbose) {
    Totals t;
    for (const Scene& scene : g.scenes) {
        ce::Engine engine(ConfigFor(g));
        Built b;
        Place(b, engine, scene.owners);
        if (g_trace) std::fprintf(stderr, "scene %s\n", scene.name.c_str());
        const ce::Stats stats = engine.RunFrame(b.registry);
        ++t.scenes;
        if (stats.unmodelled_calls) {
            ++t.skipped;
            if (verbose) {
                std::printf("  %s skipped:", scene.name.c_str());
                for (const auto& [h, n] : stats.unmodelled_by_handler) std::printf(" %08x x%zu", h, n);
                std::printf("\n");
            }
            continue;
        }
        const std::string why = Compare(scene, b, engine);
        if (!why.empty()) {
            ++t.mismatches;
            if (verbose) std::printf("  %s MISMATCH:%s\n", scene.name.c_str(), why.c_str());
        }
    }
    return t;
}

void Quirk(const Golden& g) {
    Check(!g.quirk_owners.empty(), "quirk scene present");
    ce::Engine engine(ConfigFor(g));
    Built b;
    std::vector<OwnerSpec> specs;
    for (std::size_t i = 0; i < g.quirk_owners.size(); ++i) {
        OwnerSpec s;
        s.kind = g.quirk_owners[i][0];
        s.id = g.quirk_owners[i][1];
        s.flags = g.quirk_owners[i][2] ? 0x40u : 0u;
        s.range = 1.0f;
        s.pos[0] = i == 0 ? 0.0f : i == 1 ? 10.0f : 20.0f * static_cast<float>(i - 1);
        s.atk = s.hp = 1;
        RecSpec inert; // word4 0x10: never paired
        inert.w4 = 0x10;
        inert.dims[0] = inert.dims[1] = inert.dims[2] = 1.0f;
        s.recs.push_back(inert);
        specs.push_back(s);
    }
    Place(b, engine, specs);
    engine.RunFrame(b.registry);
    const auto& near0 = engine.targets().near[0];
    Check(near0.size() == g.quirk_count, "quirk: regular near list count");
    auto index_of = [&](const co::Owner* p) {
        for (std::size_t i = 0; i < b.owners.size(); ++i) if (b.owners[i].get() == p) return static_cast<int>(i);
        return -1;
    };
    for (std::size_t i = 0; i < near0.size(); ++i) Check(index_of(near0[i].owner) == g.quirk_entries.at(i), "quirk: regular entry");
    // The interpreter's entries after the regular ones are the stale stores (then a zero terminator).
    const auto& stale = engine.targets().stale;
    std::size_t k = 0;
    for (std::size_t i = g.quirk_count; i < g.quirk_entries.size() && g.quirk_entries[i] >= 0; ++i, ++k) {
        Check(k < stale.size(), "quirk: stale store recorded");
        Check(stale[k].valid && !stale[k].id11 && stale[k].slot == 0 && stale[k].index == g.quirk_count + k, "quirk: stale store index");
        Check(index_of(stale[k].owner) == g.quirk_entries[i], "quirk: stale store owner");
    }
    Check(k > 0 && k == stale.size(), "quirk: stale store count");
}

} // namespace

int main(int argc, char** argv) {
    try {
        Check(argc >= 2, "usage: ccl_engine_tests <expectations>");
        g_trace = argc >= 3 && std::string(argv[2]) == "trace";
        const bool report_only = argc >= 3 && std::string(argv[2]) == "report"; // unpinned: print the per-scene result
        const Golden g = Parse(argv[1]);
        Check(g_trace || report_only || static_cast<int>(g.scenes.size()) == kExpectedScenes, "scene count");
        if (!g.quirk_owners.empty()) Quirk(g);
        const Totals t = RunScenes(g, true);
        std::printf("ccl_engine_tests: %d scenes, %d compared-and-mismatching, %d skipped (unmodelled handler), %d checks\n",
                    t.scenes, t.mismatches, t.skipped, checks);
        if (kExpectedMismatches >= 0 && !report_only) {
            Check(t.mismatches == kExpectedMismatches, "mismatch count changed");
            Check(t.skipped == kExpectedSkipped, "skipped count changed");
        }
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "FAIL: %s\n", e.what());
        return 1;
    }
}
