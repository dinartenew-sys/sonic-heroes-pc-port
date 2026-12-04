// Collision pair-loop engine against interpreter observations
// (tests/data/pair_loop_expectations.txt, emitted by scripts/probe_pair_loops.py).
// Synthetic expectations of the six loops with the pair dispatcher stubbed; not retail parity.
#include "port/ccl_pairs.hpp"

#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace {
namespace co = port::ccl_owner;
namespace cp = port::ccl_pairs;
int checks = 0;
void Check(bool ok, const char* detail) {
    if (!ok) throw std::runtime_error(detail);
    ++checks;
}

struct OwnerSpec {
    int kind = 0;
    unsigned flags = 0;
    float range = 0, pos[3] = {0, 0, 0};
    unsigned id = 0;
    std::vector<unsigned> recs;
};

struct Scene {
    std::string name;
    cp::SkipTable skip{};
    std::vector<std::pair<int, int>> players; // {-1,-1} absent
    std::vector<OwnerSpec> owners;
};

struct World {
    co::Registry registry;
    std::vector<std::unique_ptr<co::Owner>> owners;
    std::unordered_map<const co::Owner*, unsigned> ids;
    std::unordered_map<const co::Owner*, int> index;
};

World Build(const Scene& scene) {
    World w;
    for (std::size_t i = 0; i < scene.owners.size(); ++i) {
        const OwnerSpec& spec = scene.owners[i];
        std::vector<co::Shape> shapes;
        for (unsigned word4 : spec.recs) {
            co::Shape s{};
            s.form = 2;
            s.word4 = word4;
            s.dims = {1, 1, 1};
            shapes.push_back(s);
        }
        if (shapes.empty()) shapes.push_back(co::Shape{2, 0, 0, 0, {}, {1, 1, 1}}); // Init refuses 0 records
        auto owner = std::make_unique<co::Owner>();
        Check(owner->Init(shapes.data(), shapes.size(), static_cast<std::uint8_t>(spec.kind)) == 0, "init");
        w.registry.Entry(*owner);
        owner->ForceFlags(static_cast<std::uint16_t>(spec.flags)); // after Entry, which clears bits
        owner->ForceRange(spec.range);
        owner->pose.position = {spec.pos[0], spec.pos[1], spec.pos[2]};
        w.ids[owner.get()] = spec.id;
        w.index[owner.get()] = static_cast<int>(i);
        w.owners.push_back(std::move(owner));
    }
    return w;
}

cp::Options OptionsFor(const Scene& scene, const World& world) {
    cp::Options o;
    o.skip = scene.skip;
    o.object_id = [&world](const co::Owner& owner) { return world.ids.at(&owner); };
    o.player_special = [&scene](std::uint32_t id) {
        if (id < 1 || id > scene.players.size()) return false;
        const auto p = scene.players[id - 1];
        if (p.first < 0) return false;
        const int b = p.first > 127 ? p.first - 256 : p.first;
        return b != 9 ? b != 0 : p.second != 0;
    };
    return o;
}

struct Expect {
    std::vector<std::array<int, 4>> pairs;
    struct List { std::size_t count = 0; std::vector<std::pair<int, float>> first; std::pair<int, float> last = std::make_pair(-1, 0.0f); };
    std::map<std::pair<std::string, int>, List> targets;
};

std::pair<int, float> ParseEntry(const std::string& s) {
    const auto c = s.find(':');
    return {std::stoi(s.substr(0, c)), std::stof(s.substr(c + 1))};
}

void RunScene(const Scene& scene, const std::map<std::string, Expect>& loops) {
    for (std::size_t l = 0; l < cp::kLoops.size(); ++l) {
        const std::string name = "L" + std::to_string(l + 1);
        const Expect& want = loops.at(name);
        World world = Build(scene);
        const cp::Options options = OptionsFor(scene, world);
        std::vector<std::array<int, 4>> got;
        cp::TargetLists targets;
        const auto stats = cp::RunLoop(l, world.registry, options,
            [&](co::Owner& a, std::size_t ra, co::Owner& b, std::size_t rb) {
                got.push_back({world.index.at(&a), static_cast<int>(ra), world.index.at(&b), static_cast<int>(rb)});
            }, &targets);
        Check(got == want.pairs, "pair sequence differs from interpreter");
        Check(stats.record_pairs == got.size(), "stats");
        for (int s = 0; s < 8; ++s) {
            for (const char* lst : {"near", "id11"}) {
                const auto& mine = (lst[0] == 'n' ? targets.near : targets.id11)[static_cast<std::size_t>(s)];
                const auto it = want.targets.find({lst, s});
                if (it == want.targets.end()) { Check(mine.empty(), "unexpected target list"); continue; }
                const auto& exp = it->second;
                Check(mine.size() == exp.count, "target count");
                for (std::size_t i = 0; i < exp.first.size(); ++i) {
                    Check(world.index.at(mine[i].owner) == exp.first[i].first && mine[i].distance_squared == exp.first[i].second, "target entry");
                }
                Check(world.index.at(mine.back().owner) == exp.last.first && mine.back().distance_squared == exp.last.second, "target last");
            }
        }
    }
}

void Golden(const char* path) {
    std::ifstream file(path);
    Check(file.good(), "pair golden readable");
    std::string line;
    std::map<std::pair<int, int>, std::vector<std::pair<unsigned, bool>>> dispatch;
    Scene scene;
    std::map<std::string, Expect> loops;
    Expect* current = nullptr;
    int scenes = 0, loopdefs = 0, stress = 0;
    auto flush = [&] {
        if (!scene.name.empty()) { RunScene(scene, loops); ++scenes; }
        scene = Scene{};
        loops.clear();
        current = nullptr;
    };
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        std::istringstream in(line);
        std::string tag;
        in >> tag;
        if (tag == "loopdef") {
            std::string name, outer_k, same_k, inner_k, inner;
            unsigned addr;
            int outer, same;
            in >> name >> std::hex >> addr >> std::dec >> outer_k >> outer >> same_k >> same >> inner_k >> inner;
            const auto& def = cp::kLoops.at(static_cast<std::size_t>(name[1] - '1'));
            Check(def.outer_kind == outer && def.same_list == (same != 0), "loop definition");
            std::vector<int> kinds;
            if (inner != "-") { std::stringstream ss(inner); std::string t; while (std::getline(ss, t, ',')) kinds.push_back(std::stoi(t)); }
            Check(static_cast<int>(kinds.size()) == def.inner_count, "inner count");
            for (std::size_t i = 0; i < kinds.size(); ++i) Check(def.inner[i] == kinds[i], "inner kinds");
            ++loopdefs;
        } else if (tag == "dispatch") {
            int fa, fb;
            std::string handler, order;
            in >> fa >> fb >> handler >> order;
            dispatch[{fa, fb}].push_back({static_cast<unsigned>(std::stoul(handler, nullptr, 16)), order == "swap"});
        } else if (tag == "scene") {
            flush();
            in >> scene.name;
        } else if (tag == "skip") {
            for (auto& t : scene.skip) { std::string h; in >> h; t = static_cast<std::uint32_t>(std::stoul(h, nullptr, 16)); }
        } else if (tag == "players") {
            std::string p;
            while (in >> p) {
                if (p == "-") scene.players.push_back({-1, -1});
                else scene.players.push_back({std::stoi(p.substr(0, p.find(':'))), std::stoi(p.substr(p.find(':') + 1))});
            }
        } else if (tag == "owner") {
            OwnerSpec o;
            std::string t, flags, recs;
            int idx;
            in >> idx >> t >> o.kind >> t >> flags >> t >> o.range >> t >> o.id >> t >> o.pos[0] >> o.pos[1] >> o.pos[2] >> t >> recs;
            o.flags = static_cast<unsigned>(std::stoul(flags, nullptr, 16));
            Check(idx == static_cast<int>(scene.owners.size()), "owner index");
            if (recs != "-") { std::stringstream ss(recs); std::string r; while (std::getline(ss, r, ',')) o.recs.push_back(static_cast<unsigned>(std::stoul(r, nullptr, 16))); }
            scene.owners.push_back(o);
        } else if (tag == "loop") {
            std::string name;
            in >> name;
            current = &loops[name];
        } else if (tag == "pair") {
            std::string a, b;
            in >> a >> b;
            current->pairs.push_back({std::stoi(a.substr(0, a.find('.'))), std::stoi(a.substr(a.find('.') + 1)),
                                      std::stoi(b.substr(0, b.find('.'))), std::stoi(b.substr(b.find('.') + 1))});
        } else if (tag == "target") {
            std::string lst, c, first;
            int slot;
            std::size_t count;
            in >> lst >> slot >> c >> count >> c >> first;
            auto& l = current->targets[{lst, slot}];
            l.count = count;
            std::stringstream ss(first);
            std::string e;
            while (std::getline(ss, e, ',')) l.first.push_back(ParseEntry(e));
        } else if (tag == "target_last") {
            std::string lst, e;
            int slot;
            in >> lst >> slot >> e;
            current->targets[{lst, slot}].last = ParseEntry(e);
        } else if (tag == "stress") {
            flush();
            std::string l, id11, c, f, la;
            std::size_t count;
            int first, last;
            in >> l >> id11 >> c >> count >> f >> first >> la >> last;
            Scene s;
            auto add = [&](int kind, unsigned flags, unsigned id, int n) {
                for (int i = 0; i < n; ++i) { OwnerSpec o; o.kind = kind; o.flags = flags; o.id = id; s.owners.push_back(o); }
            };
            add(0, 0, 1, 1);
            add(2, 0x40, 11, 128);
            add(3, 0x40, 11, 128);
            add(4, 0x40, 11, 44);
            World w = Build(s);
            cp::TargetLists t;
            cp::RunLoop(0, w.registry, OptionsFor(s, w), nullptr, &t);
            Check(t.id11[0].size() == count && count == cp::kIdElevenCap, "stress cap count");
            Check(w.index.at(t.id11[0].front().owner) == first && w.index.at(t.id11[0].back().owner) == last, "stress order");
            Check(t.near[0].empty(), "stress near empty");
            ++stress;
        }
    }
    flush();
    Check(loopdefs == 6, "six loop definitions");
    Check(scenes >= 50, "scenes replayed");
    Check(stress == 1, "stress scene");
    // dispatch routing for every form pair
    int rows = 0;
    for (int fa = 0; fa < 14; ++fa) {
        for (int fb = 0; fb < 14; ++fb) {
            const auto r = cp::RouteFor(fa, fb);
            const auto it = dispatch.find({fa, fb});
            const std::size_t n = it == dispatch.end() ? 0 : it->second.size();
            Check(static_cast<std::size_t>(r.count) == n, "route count");
            for (std::size_t i = 0; i < n; ++i) {
                Check(r.routes[i].handler == it->second[i].first && r.routes[i].swapped == it->second[i].second, "route entry");
                ++rows;
            }
        }
    }
    Check(rows == 54, "dispatch rows");
    std::printf("pair-loop golden: %d scenes, %d loop defs, %d dispatch rows\n", scenes, loopdefs, rows);
}

void Synthetic() {
    // Default options: no skip table entries beyond the observed one, no object ids, no special owner.
    co::Registry reg;
    co::Owner a, b, c;
    const co::Shape s{2, 0, 0, 0, {}, {1, 1, 1}};
    a.Init(&s, 1, 0); b.Init(&s, 1, 2); c.Init(&s, 1, 2);
    reg.Entry(a); reg.Entry(b); reg.Entry(c);
    for (co::Owner* o : {&a, &b, &c}) o->ForceRange(100.f);
    b.pose.position = {50, 0, 0};
    c.pose.position = {500, 0, 0};
    std::vector<std::array<const co::Owner*, 2>> seen;
    cp::RunLoop(0, reg, {}, [&](co::Owner& x, std::size_t, co::Owner& y, std::size_t) { seen.push_back({&x, &y}); }, nullptr);
    Check(seen.size() == 1 && seen[0][0] == &a && seen[0][1] == &b, "range filter and order");
    // flag 0x100 removes the owner; kind-9 same-list order (i, j > i)
    b.ForceFlags(cp::kFlagNoPair);
    seen.clear();
    cp::RunLoop(0, reg, {}, [&](co::Owner& x, std::size_t, co::Owner& y, std::size_t) { seen.push_back({&x, &y}); }, nullptr);
    Check(seen.empty(), "no-pair flag");
    Check(cp::RunLoop(99, reg, {}, nullptr, nullptr).record_pairs == 0, "bad loop index");
}
} // namespace

int main(int argc, char** argv) {
    try {
        Synthetic();
        if (argc > 1) Golden(argv[1]);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "ccl_pair_tests failed: %s\n", e.what());
        return 1;
    }
    std::printf("ccl_pair_tests: %d checks passed (synthetic interpreter numbers, not retail parity)\n", checks);
    return 0;
}
