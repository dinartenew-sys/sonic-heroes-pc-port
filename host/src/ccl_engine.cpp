#include "port/ccl_engine.hpp"

#include <cmath>
#include <cstdio>
#include <utility>

namespace port::ccl_engine {
namespace {
using ccl_owner::Owner;
using ccl_owner::Shape;
using ccl_shapes::Vec3;
namespace cs = ccl_shapes;

constexpr std::uint32_t kHandler90 = 0x800308F0, kHandler99 = 0x8003A7B0, kHandler910 = 0x800282DC,
                        kHandler91 = 0x8002FD44, kHandler912 = 0x800351F0, kHandler14 = 0x800298AC, kHandler04 = 0x8002D338, kHandler11 = 0x8002A55C;

struct Placed {
    Vec3 position{};
    Vec3 previous{};
    std::uint16_t yaw = 0;
    bool tilted = false;
    bool owner_tilted = false; // centre already rotated by the owner's x/y/z angles (valid for sphere centres only)
};

// The game's sine table (njInitSinTable): float expression with pi truncated to 3.141592f, indexed by the low 16 bits.
float TableSin(std::uint32_t index) noexcept {
    const float radians = 3.141592f * static_cast<float>((index & 0xFFFFu) * 2u) / 65536.0f;
    return static_cast<float>(std::sin(static_cast<double>(radians)));
}
void SinCos(std::uint16_t yaw, float& s, float& c, bool game_table = false) noexcept {
    if (game_table) { // 9/7 matches the game table values (interpreter, y7 probe); the other handlers fit the exact double values
        s = TableSin(yaw);
        c = TableSin(static_cast<std::uint32_t>(yaw) + 0x4000u);
        return;
    }
    const double t = static_cast<double>(yaw) * (6.283185307179586 / 65536.0);
    s = static_cast<float>(std::sin(t));
    c = static_cast<float>(std::cos(t));
}
Vec3 ToLocal(Vec3 d, float s, float c) noexcept { return {c * d.x - s * d.z, d.y, s * d.x + c * d.z}; }
Vec3 ToWorld(Vec3 d, float s, float c) noexcept { return {c * d.x + s * d.z, d.y, -s * d.x + c * d.z}; }
Vec3 Add(Vec3 a, Vec3 b) noexcept { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 Sub(Vec3 a, Vec3 b) noexcept { return {a.x - b.x, a.y - b.y, a.z - b.z}; }

// Record placement, the same rule as ccl_owner::ExportToWorld.
Placed Place(const Owner& o, const Shape& s, bool game_table = false) noexcept {
    Placed p;
    const bool fixed = (s.word4 & (ccl_owner::kWord4WorldSpace | ccl_owner::kWord4AddOffset)) != 0;
    if (s.angle_x || s.angle_z) p.tilted = true;
    const std::uint16_t oy = fixed ? 0 : o.pose.angle_y;
    p.yaw = static_cast<std::uint16_t>(oy + s.angle_y);
    Vec3 c = s.center;
    if (s.word4 & ccl_owner::kWord4WorldSpace) {
        p.position = c;
        // A world-space record has no previous record position; the handlers fall back to the owner's
        // previous position (+0x7C), not the record centre (interpreter, seed 51).
        p.previous = o.pose.previous;
        return p;
    }
    if (!fixed && (o.pose.angle_x || o.pose.angle_z)) {
        // Owner tilt (interpreter fit over 300 sphere scenes, probe t99): the centre is rotated by Ry, then Rx,
        // then Rz, each by angle * 2pi / 65536 with the sign convention of ToWorld for Ry.
        p.owner_tilted = true;
        const auto rot = [](double a) { return a * (6.283185307179586 / 65536.0); };
        const double ty = rot(o.pose.angle_y), tx = rot(o.pose.angle_x), tz = rot(o.pose.angle_z);
        double x = c.x, y = c.y, z = c.z, n;
        n = std::cos(ty) * x + std::sin(ty) * z; z = -std::sin(ty) * x + std::cos(ty) * z; x = n;
        n = std::cos(tx) * y - std::sin(tx) * z; z = std::sin(tx) * y + std::cos(tx) * z; y = n;
        n = std::cos(tz) * x - std::sin(tz) * y; y = std::sin(tz) * x + std::cos(tz) * y; x = n;
        c = {static_cast<float>(x), static_cast<float>(y), static_cast<float>(z)};
    } else if (oy) {
        float sn, cn;
        SinCos(oy, sn, cn, game_table);
        c = ToWorld(c, sn, cn);
    }
    p.position = Add(o.pose.position, c);
    p.previous = Add(o.pose.previous, c);
    return p;
}

cs::PushSide PushOf(const Owner& o, const Shape& s) noexcept { return {o.kind(), s.push_byte, s.damage_byte, s.word4}; }

struct Side {
    Owner* owner;
    std::size_t index;
    const Shape* shape;
};

bool LocalForm(std::uint32_t handler, int& form) noexcept {
    switch (handler) {
    case 0x80037490: form = 2; return true;
    case 0x800361FC: form = 3; return true;
    case 0x800383A4: form = 4; return true;
    case 0x800342CC: form = 5; return true;
    case 0x800311CC: form = 6; return true;
    case 0x80032ADC: form = 7; return true;
    case 0x8002C4C4: form = 8; return true;
    case 0x8002B11C: form = 11; return true;
    case 0x80032510: form = 13; return true;
    default: return false;
    }
}
} // namespace

Engine::Engine(Config config) : config_(std::move(config)) {}

Body& Engine::Bind(const Owner& owner) {
    auto it = bodies_.find(&owner);
    if (it != bodies_.end()) return it->second;
    Body& b = bodies_[&owner];
    b.handle = static_cast<std::uint32_t>(bodies_.size());
    return b;
}

Body* Engine::Find(const Owner& owner) {
    auto it = bodies_.find(&owner);
    return it == bodies_.end() ? nullptr : &it->second;
}

void Engine::ResetContacts(Body& body) noexcept { body.contacts = cs::ContactList{}; }

Stats Engine::RunFrame(ccl_owner::Registry& registry) {
    Stats stats;
    ccl_pairs::Options options;
    options.skip = config_.skip;
    options.player_special = config_.player_special;
    options.record_stale_target_stores = config_.record_stale_target_stores;
    options.object_id = [this](const Owner& o) {
        auto it = bodies_.find(&o);
        return it == bodies_.end() ? 0u : it->second.object_id;
    };
    ccl_pairs::RunFrame(registry, options,
                        [&](Owner& a, std::size_t ia, Owner& b, std::size_t ib) {
                            ++stats.record_pairs;
                            HandlePair(a, ia, b, ib, stats);
                        },
                        &targets_);
    return stats;
}

void Engine::HandlePair(Owner& a, std::size_t ia, Owner& b, std::size_t ib, Stats& stats) {
    const int fa = a.shape(ia).form, fb = b.shape(ib).form;
    const ccl_pairs::RouteSet routes = ccl_pairs::RouteFor(fa, fb);
    if (routes.count == 0) { ++stats.unrouted_pairs; return; }
    for (int r = 0; r < routes.count; ++r) {
        const ccl_pairs::Route route = routes.routes[static_cast<std::size_t>(r)];
        ++stats.handler_calls;
        const Side first = route.swapped ? Side{&b, ib, &b.shape(ib)} : Side{&a, ia, &a.shape(ia)};
        const Side second = route.swapped ? Side{&a, ia, &a.shape(ia)} : Side{&b, ib, &b.shape(ib)};
        const Placed p1 = Place(*first.owner, *first.shape, route.handler == kHandler14 || route.handler == kHandler04 || route.handler == kHandler11), p2 = Place(*second.owner, *second.shape, route.handler == 0x800383A4 || route.handler == kHandler14 || route.handler == kHandler04 || route.handler == kHandler11);
        struct CallTrace {
            bool on; std::uint32_t handler; const Side &s1, &s2; Body *bd1, *bd2;
            std::uint16_t f1, f2; Vec3 q1, q2; bool* modelled; const Engine* e;
            ~CallTrace() {
                if (!on) return;
                std::fprintf(stderr, "T %08x %u.%zu/%u.%zu %s flags %x>%x %x>%x move %g %g %g | %g %g %g w4 %x/%x yaw %x/%x\n", handler, bd1->handle - 1, s1.index,
                             bd2->handle - 1, s2.index, *modelled ? "ok" : "UNMODELLED", f1, s1.owner->flags(), f2, s2.owner->flags(),
                             s1.owner->pose.position.x - q1.x, s1.owner->pose.position.y - q1.y, s1.owner->pose.position.z - q1.z,
                             s2.owner->pose.position.x - q2.x, s2.owner->pose.position.y - q2.y, s2.owner->pose.position.z - q2.z,
                             static_cast<unsigned>(s1.shape->word4), static_cast<unsigned>(s2.shape->word4),
                             static_cast<unsigned>(s1.shape->angle_y), static_cast<unsigned>(s2.shape->angle_y));
            }
        };
        const cs::PushSide s1 = PushOf(*first.owner, *first.shape), s2 = PushOf(*second.owner, *second.shape);
        bool reacted = false, modelled = true, repeat_post = false;
        // Table mirror (see Body::table_delta): off for 9/6, which moves its owner without a table write;
        // 9/9 writes a different vector for its second side (table2).
        bool mirror_push = true;
        bool has_table2 = false;
        Vec3 table2{};
        CallTrace call_trace{config_.trace, route.handler, first, second, &Bind(*first.owner), &Bind(*second.owner),
                             first.owner->flags(), second.owner->flags(), first.owner->pose.position,
                             second.owner->pose.position, &modelled, this};
        std::uint16_t add1 = 0, add2 = 0;
        int local_form = 0;
        const bool sphere_handler = route.handler == kHandler99 || route.handler == kHandler90 || route.handler == kHandler910;
        if (p1.tilted || p2.tilted || ((p1.owner_tilted || p2.owner_tilted) && !sphere_handler)) {
            modelled = false;
        } else if (route.handler == kHandler912 && !(route.swapped) && first.shape->form == 9) {
            // 9/12: reference frame is the form-9 record. The handler only reads the horizontal distance, the
            // height and the radial direction, so a yawed frame (any owner or record yaw) gives the same world
            // result as an unyawed one; the interpreter matches without rotating (probe y12). Tilt stays unmodelled.
            cs::PairInput in;
            in.center1 = p1.position; in.center2 = p2.position;
            in.previous1 = p1.previous; in.previous2 = p2.previous;
            in.dims1 = first.shape->dims; in.dims2 = second.shape->dims;
            in.side1 = s1; in.side2 = s2;
            const cs::SpherePair c = cs::Resolve912(in);
            if (c.unmodelled) {
                modelled = false;
            } else {
                reacted = c.reacted;
                add1 = c.flags1; add2 = c.flags2;
                if (c.applied1) first.owner->pose.position = Add(first.owner->pose.position, c.delta1);
                if (c.applied2) second.owner->pose.position = Add(second.owner->pose.position, c.delta2);
            }
        } else if (((route.handler == kHandler14 && first.shape->form == 1) || (route.handler == kHandler04 && (first.shape->form == 0 || first.shape->form == 9))) && second.shape->form == 4) {
            // fn_8002D338 (0/4, 4/0, 4/9) is the same test with a sphere-like first body: its +0x14 radius is also the
            // vertical half extent, and the side push keeps the owner's offset from its record centre.
            const bool sph = route.handler == kHandler04;
            // fn_800298AC: form-1 cylinder (first) against a form-4 box (second) in the box frame (box owner yaw + record yaw).
            // Only the cylinder owner moves; the contact and damage calls run before the push gate, so the gate sees
            // the damage byte a damaged side just received (as in 9/11).
            float ys = 0.0f, yc = 1.0f, ns = 0.0f, nc = 1.0f;
            const std::uint16_t fyaw = static_cast<std::uint16_t>(second.owner->pose.angle_y + second.shape->angle_y);
            if (fyaw != 0) {
                SinCos(fyaw, ys, yc, true);
                // The forward rotation is built from the negated angle, so its cosine is the table entry at
                // (-yaw + 0x4000): exactly 0 for a quarter turn, not the table's sin(pi-truncated) at yaw + 0x4000.
                const std::uint32_t neg = (0x10000u - fyaw) & 0xFFFFu;
                ns = -TableSin(neg);
                nc = TableSin(neg + 0x4000u);
            }
            Vec3 d = Sub(p1.position, p2.position);
            if (fyaw != 0) d = ToLocal(d, ns, nc);
            cs::Input14 in14;
            in14.cylinder = first.shape->dims; if (sph) in14.cylinder.b = in14.cylinder.a; in14.box = second.shape->dims;
            in14.cylinder_y = p1.position.y; in14.box_y = p2.position.y;
            in14.local_x = d.x; in14.local_z = d.z;
            const cs::Contact14 c14 = cs::Resolve14(in14);
            if (c14.kind != 0) {
                reacted = true;
                add1 = c14.kind == 1 ? 0x8 : c14.kind == 2 ? 0x2 : 0x4;
                add2 = c14.kind == 1 ? 0x2 : c14.kind == 2 ? 0x8 : 0x4;
                add1 = static_cast<std::uint16_t>(add1 | cs::kFlagOverlap);
                cs::PushSide g1 = s1, g2 = s2;
                std::uint16_t fl1 = first.owner->flags(), fl2 = second.owner->flags();
                const auto sim = [this](const cs::PushSide& atk, cs::PushSide& vic, std::uint16_t& vf, Owner& vo, const Body& ab, const Body& vb) {
                    cs::DamageInput dm;
                    dm.attacker = atk; dm.victim = vic; dm.victim_flags = vf; dm.victim_hp = vb.hp;
                    dm.attacker_strength = ab.attack;
                    dm.kind_mask = vo.kind() < config_.damage_kind_mask.size() ? config_.damage_kind_mask[vo.kind()] : 0;
                    dm.same_team = config_.same_team ? config_.same_team(ab.object_id, vb.object_id) : false;
                    const cs::DamageOutcome o = cs::ApplyDamage(dm);
                    if (o.damaged) { vf = o.victim_flags; vic.damage_byte = o.victim_damage_byte; }
                };
                sim(g1, g2, fl2, *second.owner, Bind(*first.owner), Bind(*second.owner));
                sim(g2, g1, fl1, *first.owner, Bind(*second.owner), Bind(*first.owner));
                if (cs::PushAllowed(g1, g2)) {
                    add1 = static_cast<std::uint16_t>(add1 | cs::kFlagPushed);
                    Vec3 pos = first.owner->pose.position;
                    if (c14.kind == 3) {
                        const Vec3 w = fyaw != 0 ? ToWorld({c14.target_x, 0.0f, c14.target_z}, ys, yc) : Vec3{c14.target_x, 0.0f, c14.target_z};
                        if (sph) {
                            pos.x = p2.position.x + ((first.owner->pose.position.x - p1.position.x) + w.x);
                            pos.z = p2.position.z + ((first.owner->pose.position.z - p1.position.z) + w.z);
                        } else {
                            pos.x = p2.position.x + w.x;
                            pos.z = p2.position.z + w.z;
                        }
                    } else {
                        pos.y += c14.lift_y;
                    }
                    first.owner->pose.position = pos;
                }
            }
        } else if (route.handler == kHandler11 && first.shape->form == 1 && second.shape->form == 1) {
            // fn_8002A55C: two form-1 cylinders at their world record centres. A landing moves one owner in y, a side
            // contact moves both along the centre line; the contact and damage calls run before the push gates.
            cs::Input11 in11;
            in11.dims1 = first.shape->dims; in11.dims2 = second.shape->dims;
            in11.center1 = p1.position; in11.center2 = p2.position;
            const cs::Contact11 c11 = cs::Resolve11(in11);
            if (c11.kind != 0) {
                reacted = true;
                add1 = c11.kind == 1 ? 0x8 : c11.kind == 2 ? 0x2 : 0x4;
                add2 = c11.kind == 1 ? 0x2 : c11.kind == 2 ? 0x8 : 0x4;
                if (c11.kind != 2) add1 = static_cast<std::uint16_t>(add1 | cs::kFlagOverlap);
                if (c11.kind != 1) add2 = static_cast<std::uint16_t>(add2 | cs::kFlagOverlap);
                cs::PushSide g1 = s1, g2 = s2;
                std::uint16_t fl1 = first.owner->flags(), fl2 = second.owner->flags();
                const auto sim = [this](const cs::PushSide& atk, cs::PushSide& vic, std::uint16_t& vf, Owner& vo, const Body& ab, const Body& vb) {
                    cs::DamageInput dm;
                    dm.attacker = atk; dm.victim = vic; dm.victim_flags = vf; dm.victim_hp = vb.hp;
                    dm.attacker_strength = ab.attack;
                    dm.kind_mask = vo.kind() < config_.damage_kind_mask.size() ? config_.damage_kind_mask[vo.kind()] : 0;
                    dm.same_team = config_.same_team ? config_.same_team(ab.object_id, vb.object_id) : false;
                    const cs::DamageOutcome o = cs::ApplyDamage(dm);
                    if (o.damaged) { vf = o.victim_flags; vic.damage_byte = o.victim_damage_byte; }
                };
                sim(g1, g2, fl2, *second.owner, Bind(*first.owner), Bind(*second.owner));
                sim(g2, g1, fl1, *first.owner, Bind(*second.owner), Bind(*first.owner));
                if (c11.kind != 2 && cs::PushAllowed(g1, g2)) {
                    add1 = static_cast<std::uint16_t>(add1 | cs::kFlagPushed);
                    Vec3& pos = first.owner->pose.position;
                    if (c11.kind == 1) pos.y += c11.lift_y;
                    else { pos.x += c11.push_x; pos.z += c11.push_z; }
                }
                if (c11.kind != 1 && cs::PushAllowed(g2, g1)) {
                    add2 = static_cast<std::uint16_t>(add2 | cs::kFlagPushed);
                    Vec3& pos = second.owner->pose.position;
                    if (c11.kind == 2) pos.y += c11.lift_y;
                    else { pos.x -= c11.normal_x; pos.z -= c11.normal_z; }
                }
            }
        } else if (route.handler == kHandler90 || route.handler == kHandler99 || route.handler == kHandler910 ||
                   route.handler == kHandler91) {
            cs::PairInput in;
            in.center1 = p1.position; in.center2 = p2.position;
            in.dims1 = first.shape->dims; in.dims2 = second.shape->dims;
            in.side1 = s1; in.side2 = s2;
            cs::SpherePair c;
            if (route.handler == kHandler91) {
                // fn_80039D48 (form-1 push byte bit 0 set) only for 9/1 with owner A as the form-9 body.
                const bool zero_push = !(fa == 9 && fb == 1 && (second.shape->push_byte & 1));
                // fn_80039D48 uses the form-9 owner offset vector (+0x60), not the record centre.
                if (!zero_push) in.center1 = first.owner->pose.position;
                bool cp2_zero = false;
                const cs::CylinderPair cp = cs::Resolve91(in, zero_push, config_.form91_axis_select);
                if (cp.unmodelled) {
                    modelled = false;
                } else {
                    reacted = cp.reacted;
                    add1 = cp.flags9; add2 = cp.flags1;
                    if (fa == 9 && fb == 1) {
                        // Interpreter (mode-3 fuzz f1_54, f1_21): form-1 record word4 0x08 (or form-9 0x04) drops the
                        // overlap bit written to the form-1 owner (non-zero push variant only; the zero-push variant keeps it); 0x10000000 keeps the side-contact flags but moves nothing.
                        if (!zero_push && ((second.shape->word4 & 0x08u) != 0 || (first.shape->word4 & 0x04u) != 0))
                            add2 = static_cast<std::uint16_t>(add2 & ~cs::kFlagOverlap);
                        if (!zero_push && (second.shape->word4 & 0x10000000u) != 0 && (cp.flags9 & cs::kFlagSide) != 0)
                            cp2_zero = true;
                    }
                    if (cp.applied9 && !cp2_zero) first.owner->pose.position = Add(first.owner->pose.position, cp.delta9);
                    if (cp.applied1) second.owner->pose.position = Add(second.owner->pose.position, cp.delta1);
                }
            } else if (route.handler == kHandler910) {
                // fn_800282DC: the form-10 owner/record (first operand) sweeps from `start` to its owner
                // position and is tested against the other record's sphere (interpreter-verified, synthetic).
                const Vec3 cur = first.owner->pose.position;
                Vec3 start{cur.x + 0.001f, cur.y, cur.z};
                if (first.shape->word4 & cs::kWord4SweepStarted) start = first.shape->center;
                else first.owner->SetWord4(first.index, first.shape->word4 | cs::kWord4SweepStarted);
                reacted = cs::Sweep910(cur, start, first.shape->dims.a, second.shape->dims.a, p2.position);
            } else {
                c = route.handler == kHandler90 ? cs::Resolve90(in) : cs::Resolve99(in);
                reacted = c.reacted;
                add1 = c.flags1; add2 = c.flags2;
                // fn_800308F0 (0x80030F98..0x80031034): a kind-0 owner whose object id (+0x78) is at least 1
                // moves the object in pointer table 0x802AD0D0[id-1] (+0x48..0x50) instead of its own
                // position (+0x60); kind 0 with id 0 and every other kind move their own position.
                auto movesSelf = [this](const Owner& o) {
                    if (o.kind() != 0) return true;
                    auto it = bodies_.find(&o);
                    const std::int32_t id = it == bodies_.end() ? 0 : static_cast<std::int32_t>(it->second.object_id);
                    return id < 1;
                };
                auto push = [&](Owner& o, bool applied, Vec3 delta) {
                    if (!applied) return;
                    if (route.handler == kHandler90 && !movesSelf(o)) {
                        Body& b = Bind(o);
                        b.table_delta = Add(b.table_delta, delta);
                        b.redirect_delta = Add(b.redirect_delta, delta);
                        ++b.table_pushes;
                    } else {
                        o.pose.position = Add(o.pose.position, delta);
                    }
                };
                push(*first.owner, c.applied1, c.delta1);
                push(*second.owner, c.applied2, c.delta2);
                if (c.has_table2) { has_table2 = true; table2 = c.table2; }
            }
        } else if (LocalForm(route.handler, local_form) && first.shape->form == 9) {
            float ys = 0.0f, yc = 1.0f;
            const std::uint16_t fyaw = local_form == 4 ? static_cast<std::uint16_t>(second.owner->pose.angle_y + second.shape->angle_y) : p2.yaw;
            // Interpreter (seed 1023): 9/4 turns the frame by the partner owner's yaw (+0x70) even when the
            // record is world-space (word4 0x20, which drops the owner yaw from the placement above), and the
            // yawed 9/4, 9/6 and 9/7 frames are not modelled, so that combination is bounded as unmodelled.
            // Frame yaw is the placed partner yaw only. A 9/7 pair whose partner yaw is 0 but whose owner yaw is non-zero
            // (hidden owner yaw) runs in an unyawed frame; with a world-space form-9 record it is bounded as unmodelled below.
            const bool hidden_owner_yaw = p2.yaw == 0 && second.owner->pose.angle_y != 0 &&
                                          (local_form == 5 || local_form == 13);
            // 9/13 reads its previous point through the position-history lookup (fn_8003E2E4) and ignores the
            // result flag; only kind-0 owners have an entry, other kinds leave a stale stack value, so they are
            // bounded as unmodelled.
            // 9/4 also reads the mode word (0x8042C1A0, fn_800383A4 at 0x8003846C) and is only modelled for 0.
            if (hidden_owner_yaw || ((local_form == 13 || local_form == 5) && first.owner->kind() != 0) ||
                (local_form == 4 && (config_.form91_axis_select < 0 || config_.form91_axis_select > 5))) {
                modelled = false;
            } else if (fyaw != 0 && local_form != 6) {
                if (local_form == 4 && config_.form91_axis_select != 0) {
                    modelled = false; // the other mode words shift along world axes; not modelled in a yawed frame
                } else if (local_form != 2 && local_form != 3 && local_form != 4 && local_form != 7 && local_form != 8 && local_form != 11) {
                    modelled = false;
                } else {
                    SinCos(fyaw, ys, yc, local_form == 7 || local_form == 4);
                }
            }
            if (modelled) {
                cs::LocalInput in;
                in.form9 = first.shape->dims; in.partner = second.shape->dims;
                in.position = Sub(p1.position, p2.position);
                Vec3 prev1 = p1.previous;
                // 9/7 with a world-space form-9 record (interpreter, golden seed 43 and variant sweeps): the record's previous
                // point is its world offset plus the owner's own step (previous - position), not the owner's previous.
                if (local_form == 7 && (first.shape->word4 & ccl_owner::kWord4WorldSpace))
                    prev1 = Add(p1.position, Sub(first.owner->pose.previous, first.owner->pose.position));
                in.previous = Sub(prev1, p2.position);
                if (local_form == 4 || local_form == 5 || local_form == 6 || local_form == 13) {
                    Vec3 ref = p2.position;
                    // 9/6 reads the partner record centre unrotated: the owner yaw does not turn it (interpreter, synthetic).
                    if (local_form == 6 && !(second.shape->word4 & (ccl_owner::kWord4WorldSpace | ccl_owner::kWord4AddOffset)))
                        ref = Add(second.owner->pose.position, second.shape->center);
                    in.position = Sub(first.owner->pose.position, ref);
                    in.previous = Sub(first.owner->pose.previous, ref);
                }
                // 9/4 turns the frame by owner yaw + record yaw even for a world-space record (fn_800383A4 0x800387C8),
                // rotates the position and previous point and applies the mode-0
                // x shift of -b9 in the turned frame. Quarter-turn totals (0x4000, 0xC000, 0x2000+0x2000) are modelled
                // too: 1260 random-position probes match; only exact boundary ties (float noise of the table cosine) differ.
                if (local_form == 4) {
                    if (fyaw != 0) { in.position = ToLocal(in.position, ys, yc); in.previous = ToLocal(in.previous, ys, yc); in.yaw_sin = ys; in.yaw_cos = yc; }
                } else if (p2.yaw != 0 && local_form != 6) { in.position = ToLocal(in.position, ys, yc); in.previous = ToLocal(in.previous, ys, yc); }
                in.receiver = s1; in.other = s2;
                in.yawed = fyaw != 0 && local_form != 6;
                in.owner_flags = first.owner->flags();
                in.axis_mode = config_.form91_axis_select;
                if (config_.trace) std::fprintf(stderr, "L form%d pos %g %g %g prev %g %g %g d9 %g %g %g dp %g %g %g yaw %x push %x/%x w4 %x\n", local_form, in.position.x, in.position.y, in.position.z, in.previous.x, in.previous.y, in.previous.z, in.form9.a, in.form9.b, in.form9.c, in.partner.a, in.partner.b, in.partner.c, p2.yaw, s1.push_byte, s2.push_byte, s2.word4);
                cs::Contact c = local_form == 7 ? cs::Resolve97(in, s2.word4) : cs::ResolveLocal(local_form, in);
                if (local_form == 11 && c.reacted && !c.unmodelled) {
                    // fn_8002B11C runs the record and damage calls (fn_8003B7C8, fn_8003B97C) before its push gate,
                    // so the gate sees the damage byte (|0x10) a damaged side just received (interpreter seed 1115).
                    cs::PushSide g1 = s1, g2 = s2;
                    std::uint16_t fl1 = first.owner->flags(), fl2 = second.owner->flags();
                    const auto sim = [this](const cs::PushSide& atk, cs::PushSide& vic, std::uint16_t& vf, Owner& vo, const Body& ab, const Body& vb) {
                        cs::DamageInput d;
                        d.attacker = atk; d.victim = vic; d.victim_flags = vf; d.victim_hp = vb.hp;
                        d.attacker_strength = ab.attack;
                        d.kind_mask = vo.kind() < config_.damage_kind_mask.size() ? config_.damage_kind_mask[vo.kind()] : 0;
                        d.same_team = config_.same_team ? config_.same_team(ab.object_id, vb.object_id) : false;
                        const cs::DamageOutcome o = cs::ApplyDamage(d);
                        if (o.damaged) { vf = o.victim_flags; vic.damage_byte = o.victim_damage_byte; }
                    };
                    sim(g1, g2, fl2, *second.owner, Bind(*first.owner), Bind(*second.owner));
                    sim(g2, g1, fl1, *first.owner, Bind(*second.owner), Bind(*first.owner));
                    if (g1.damage_byte != s1.damage_byte || g2.damage_byte != s2.damage_byte) {
                        in.receiver = g1; in.other = g2;
                        c = cs::ResolveLocal(local_form, in);
                    }
                }
                if (c.unmodelled) {
                    modelled = false;
                } else {
                    reacted = c.reacted;
                    repeat_post = c.repeat;
                    add1 = c.form9_flags; add2 = c.partner_flags;
                    if (local_form == 6) mirror_push = false;
                    if (c.moved) {
                        Vec3 delta = Sub(c.position, in.position);
                        if (fyaw != 0 && local_form != 6) delta = ToWorld(delta, ys, yc);
                        first.owner->pose.position = Add(first.owner->pose.position, delta);
                        // 9/4 and 9/6 also store the corrected position as the owner's previous position
                        // (+0x7C); 16 of 16 moves each in the interpreter, no other handler does.
                        // Kind-0 owners read the position-history lookup instead of +0x7C, so it is unaffected.
                        if ((local_form == 4 || local_form == 6) && first.owner->kind() != 0) first.owner->pose.previous = first.owner->pose.position;
                    }
                    if (c.partner_moved) {
                        Vec3 pd = c.partner_delta;
                        if (fyaw != 0 && local_form != 6) pd = ToWorld(pd, ys, yc);
                        second.owner->pose.position = Add(second.owner->pose.position, pd);
                    }
                }
            }
        } else {
            modelled = false;
        }
        if (!modelled) {
            ++stats.unmodelled_calls;
            ++stats.unmodelled_by_handler[route.handler];
            ++Bind(*first.owner).unmodelled_calls;
            ++Bind(*second.owner).unmodelled_calls;
            continue;
        }
        ++stats.modelled_calls;
        // Table mirror: handlers that move an owner with object id >= 1 add the same push to its table object.
        const auto mirror = [this](const Owner& o, Vec3 before, const Vec3* written) {
            Body* b = Find(o);
            if (!b || b->object_id < 1) return;
            const Vec3 d = written ? *written : Sub(o.pose.position, before);
            if (d.x != 0.0f || d.y != 0.0f || d.z != 0.0f) b->table_delta = Add(b->table_delta, d);
        };
        if (mirror_push) {
            mirror(*first.owner, call_trace.q1, nullptr);
            if (second.owner != first.owner) mirror(*second.owner, call_trace.q2, has_table2 ? &table2 : nullptr);
        }
        first.owner->ForceFlags(static_cast<std::uint16_t>(first.owner->flags() | add1));
        second.owner->ForceFlags(static_cast<std::uint16_t>(second.owner->flags() | add2));
        if (!reacted) continue;
        ++stats.reactions;
        Body& b1 = Bind(*first.owner);
        Body& b2 = Bind(*second.owner);
        // fn_8003B7C8: one contact entry per side.
        const auto record = [](Body& self, Owner& so, std::size_t si, const cs::PushSide& ss, const cs::PushSide& os,
                               std::size_t oi, const Body& other) {
            self.contacts.flags = so.flags();
            self.contacts.count = so.hit_count();
            cs::RecordContact(self.contacts, ss, os, static_cast<std::int16_t>(si), static_cast<std::int16_t>(oi),
                              other.handle);
            so.ForceFlags(self.contacts.flags);
            so.set_hit_count(self.contacts.count);
        };
        // fn_8003B97C: first hits second, then second hits first.
        const auto damage = [this](Body& atk, Owner& ao, std::size_t ai, Body& vic, Owner& vo, std::size_t vi) {
            cs::DamageInput d;
            d.attacker = PushOf(ao, ao.shape(ai));
            d.victim = PushOf(vo, vo.shape(vi));
            d.victim_flags = vo.flags();
            d.victim_hp = vic.hp;
            d.attacker_strength = atk.attack;
            d.kind_mask = vo.kind() < config_.damage_kind_mask.size() ? config_.damage_kind_mask[vo.kind()] : 0;
            d.same_team = config_.same_team ? config_.same_team(atk.object_id, vic.object_id) : false;
            const cs::DamageOutcome o = cs::ApplyDamage(d);
            if (!o.damaged) return;
            vo.ForceFlags(o.victim_flags);
            vo.SetDamageByte(vi, o.victim_damage_byte);
            vic.hp = o.victim_hp;
        };
        // fn_800383A4 corner path: the record and damage calls run once per fired face.
        for (int pass = 0; pass < (repeat_post ? 2 : 1); ++pass) {
            record(b1, *first.owner, first.index, s1, s2, second.index, b2);
            record(b2, *second.owner, second.index, s2, s1, first.index, b1);
            damage(b1, *first.owner, first.index, b2, *second.owner, second.index);
            damage(b2, *second.owner, second.index, b1, *first.owner, first.index);
        }
    }
}

} // namespace port::ccl_engine
