#include "port/stage_ccl_frame.hpp"

#include <memory>
#include <vector>

namespace port::stage_ccl_frame {
namespace co = ccl_owner;
namespace ce = ccl_engine;

Shadow::Shadow(const stage_ccl::World& world, ccl_shapes::PushSide body, float radius)
    : world_(world), body_(body), radius_(radius) {}

namespace {
co::Shape ShapeFor(const ccl_shapes::PushSide& side, int form, ccl_shapes::Dims dims, std::uint16_t yaw) {
    co::Shape s{};
    s.form = static_cast<std::uint8_t>(form);
    s.push_byte = side.push_byte;
    s.damage_byte = side.damage_byte;
    s.word4 = side.word4;
    s.dims = dims;
    s.angle_y = yaw;
    return s;
}
} // namespace

void Shadow::RunBodies(std::size_t first, std::size_t count, const std::array<ccl_shapes::Vec3, 3>& feet,
                       const std::array<ccl_shapes::Vec3, 3>& previous_feet, std::array<ShadowResult, 3>& out) {
    ce::Config config;
    config.damage_kind_mask = damage_.kind_mask;
    if (damage_.same_team) config.same_team = damage_.same_team;
    else config.same_team = [](std::uint32_t, std::uint32_t) { return false; };
    ce::Engine engine(config);
    co::Registry registry;
    std::vector<std::unique_ptr<co::Owner>> owners;

    auto add = [&](const co::Shape& shape, std::uint8_t kind, ccl_shapes::Vec3 pos, ccl_shapes::Vec3 prev,
                   std::uint16_t angle_y, std::uint32_t id, std::int16_t attack, std::int16_t hp) -> co::Owner* {
        auto owner = std::make_unique<co::Owner>();
        if (owner->Init(&shape, 1, kind) != 0) return nullptr;
        registry.Entry(*owner);
        owner->pose.position = pos;
        owner->pose.previous = prev;
        owner->pose.angle_y = angle_y;
        ce::Body& b = engine.Bind(*owner);
        b.object_id = id;
        b.attack = attack;
        b.hp = hp;
        owners.push_back(std::move(owner));
        return owners.back().get();
    };

    // Bodies first (registration order is pair order) with ids_ (0 by default); records get ids max + 1, max + 2, ...
    std::array<co::Owner*, 3> bodies{};
    std::array<ccl_shapes::Vec3, 3> centres{};
    for (std::size_t role = first; role < first + count; ++role) {
        centres[role] = {feet[role].x, feet[role].y + radius_, feet[role].z};
        const ccl_shapes::Vec3 prev{previous_feet[role].x, previous_feet[role].y + radius_, previous_feet[role].z};
        bodies[role] = add(ShapeFor(body_, 9, {radius_, 0, 0}, 0), static_cast<std::uint8_t>(body_.kind), centres[role], prev, 0, ids_[role],
                            damage_.body_attack, damage_.body_hp);
    }
    std::uint32_t first_record_id = 1;
    for (std::uint32_t id : ids_) first_record_id = id >= first_record_id ? id + 1 : first_record_id;
    std::vector<co::Owner*> records;
    for (std::size_t i = 0; i < world_.Size(); ++i) {
        const stage_ccl::Record& r = world_.At(i);
        records.push_back(add(ShapeFor(r.side, r.form, r.dims, 0), static_cast<std::uint8_t>(r.side.kind), r.position,
                              r.position, r.yaw, static_cast<std::uint32_t>(i) + first_record_id, damage_.record_attack,
                              damage_.record_hp));
    }
    const ce::Stats stats = engine.RunFrame(registry);
    record_hp_.clear();
    for (co::Owner* o : records) record_hp_.push_back(o ? engine.Bind(*o).hp : std::int16_t{0});
    for (std::size_t role = first; role < first + count; ++role) {
        const co::Owner* body = bodies[role];
        if (!body) continue;
        ShadowResult& res = out[role];
        res.position = body->pose.position;
        res.flags = static_cast<std::uint16_t>(body->flags() & co::kEntryClearedFlags); // drop Init's ownership bits
        res.hit_count = body->hit_count();
        const ccl_shapes::Vec3 c = centres[role];
        res.moved = res.position.x != c.x || res.position.y != c.y || res.position.z != c.z;
        // Unmodelled calls change nothing, so only calls this body took part in can make its result differ.
        res.unmodelled_calls = engine.Bind(*body).unmodelled_calls;
        res.frame_unmodelled_calls = stats.unmodelled_calls;
        res.table_delta = engine.Bind(*body).table_delta;
        res.redirect_delta = engine.Bind(*body).redirect_delta;
        res.table_pushes = engine.Bind(*body).table_pushes;
        res.hp = engine.Bind(*body).hp;
    }
}

std::array<ShadowResult, 3> Shadow::Run(const std::array<ccl_shapes::Vec3, 3>& feet,
                                        const std::array<ccl_shapes::Vec3, 3>& previous_feet) {
    std::array<ShadowResult, 3> out{};
    for (std::size_t role = 0; role < 3; ++role) RunBodies(role, 1, feet, previous_feet, out);
    return out;
}

std::array<ShadowResult, 3> Shadow::RunTeam(const std::array<ccl_shapes::Vec3, 3>& feet,
                                            const std::array<ccl_shapes::Vec3, 3>& previous_feet) {
    std::array<ShadowResult, 3> out{};
    RunBodies(0, 3, feet, previous_feet, out);
    return out;
}

bool Shadow::WriteBack(stage_team::Team& team, std::array<ShadowResult, 3>* out) {
    if (team.HasCclWorld()) return false;
    std::array<ccl_shapes::Vec3, 3> feet{}, previous{};
    const auto& now = team.Snapshot().positions;
    const auto& before = team.PreviousFeet();
    for (std::size_t role = 0; role < 3; ++role) {
        feet[role] = {now[role].x, now[role].y, now[role].z};
        previous[role] = {before[role].x, before[role].y, before[role].z};
    }
    const std::array<ShadowResult, 3> res = RunTeam(feet, previous);
    for (std::size_t role = 0; role < 3; ++role) {
        const ShadowResult& r = res[role];
        stage_team::Team::CollisionResult c;
        c.flags = r.flags;
        c.moved = r.moved || r.table_pushes != 0;
        // A reaction always sets the overlap bit (fn_8003B7C8), so it stands for "reacted" here.
        c.reacted = c.moved || (r.flags & ccl_shapes::kFlagOverlap) != 0;
        c.unmodelled = r.unmodelled_calls != 0;
        // Mirrored table writes repeat a push already in `position`; only redirected pushes are added.
        const ccl_shapes::Vec3 centre{r.position.x + r.redirect_delta.x, r.position.y + r.redirect_delta.y,
                                      r.position.z + r.redirect_delta.z};
        c.feet = {centre.x, centre.y - radius_, centre.z};
        team.ApplyCollision(role, c);
    }
    if (out) *out = res;
    return true;
}

} // namespace port::stage_ccl_frame
