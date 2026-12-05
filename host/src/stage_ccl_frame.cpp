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

std::array<ShadowResult, 3> Shadow::Run(const std::array<ccl_shapes::Vec3, 3>& feet,
                                        const std::array<ccl_shapes::Vec3, 3>& previous_feet) {
    std::array<ShadowResult, 3> out{};
    for (std::size_t role = 0; role < 3; ++role) {
        ce::Config config;
        config.same_team = [](std::uint32_t, std::uint32_t) { return false; };
        ce::Engine engine(config);
        co::Registry registry;
        std::vector<std::unique_ptr<co::Owner>> owners;

        auto add = [&](const co::Shape& shape, std::uint8_t kind, ccl_shapes::Vec3 pos, ccl_shapes::Vec3 prev,
                       std::uint16_t angle_y) -> co::Owner* {
            auto owner = std::make_unique<co::Owner>();
            if (owner->Init(&shape, 1, kind) != 0) return nullptr;
            registry.Entry(*owner);
            owner->pose.position = pos;
            owner->pose.previous = prev;
            owner->pose.angle_y = angle_y;
            engine.Bind(*owner).object_id = static_cast<std::uint32_t>(owners.size());
            owners.push_back(std::move(owner));
            return owners.back().get();
        };

        const ccl_shapes::Vec3 centre{feet[role].x, feet[role].y + radius_, feet[role].z};
        const ccl_shapes::Vec3 prev{previous_feet[role].x, previous_feet[role].y + radius_, previous_feet[role].z};
        co::Owner* body = add(ShapeFor(body_, 9, {radius_, 0, 0}, 0), static_cast<std::uint8_t>(body_.kind), centre, prev, 0);
        for (std::size_t i = 0; i < world_.Size(); ++i) {
            const stage_ccl::Record& r = world_.At(i);
            add(ShapeFor(r.side, r.form, r.dims, 0), static_cast<std::uint8_t>(r.side.kind), r.position, r.position, r.yaw);
        }
        if (!body) continue;
        const ce::Stats stats = engine.RunFrame(registry);
        ShadowResult& res = out[role];
        res.position = body->pose.position;
        res.flags = static_cast<std::uint16_t>(body->flags() & co::kEntryClearedFlags); // drop Init's ownership bits
        res.hit_count = body->hit_count();
        res.moved = res.position.x != centre.x || res.position.y != centre.y || res.position.z != centre.z;
        res.unmodelled_calls = stats.unmodelled_calls;
    }
    return out;
}

} // namespace port::stage_ccl_frame
