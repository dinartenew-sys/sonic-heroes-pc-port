#include "port/stage_camera.hpp"
#include "port/stage_ground.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace port::stage_camera {
namespace {
using camera_slot::Vec3;
constexpr double radiansPerUnit = 6.2831853071795864769 / 65536.0;
// Authored follow settings in stage units. The slot supplies the eye/look math.
constexpr float anchorHeight = 6, eyeDistance = 72, eyeHeight = 40;
constexpr float referenceDistance = 16, lookPull = .15f;
constexpr std::int32_t maxTurn = 2048;
constexpr float wallClearance = 2, sightRecoveryPerTick = 4;
// Host step for the source-observed post-switch focus blend. fn_8009AFF0
// raises its factor towards 1 and ends the switch at 1 or within one unit.
constexpr float focusBlendStep = .25f;

std::int32_t Wrapped(std::int32_t angle) noexcept {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(angle) & 0xffffu);
}

std::int32_t TurnToward(std::int32_t current, std::int32_t target) noexcept {
    auto delta = Wrapped(target - current);
    if (delta > 32768) delta -= 65536;
    return Wrapped(current + std::clamp(delta, -maxTurn, maxTurn));
}
} // namespace

Follow::Follow(const stage_team::State& initial, const stage_ground::Ground* ground) : ground_(ground) {
    camera_.distance = camera_.target_distance = eyeDistance;
    camera_.vertical_offset = camera_.target_vertical_offset = eyeHeight;
    camera_.pull = camera_.target_pull = lookPull;
    Update(initial, true);
}

void Follow::Step(const stage_team::State& team) {
    if (view_.updates == (std::numeric_limits<std::uint64_t>::max)())
        throw std::overflow_error("Stage camera update counter overflow");
    Update(team, false);
}

void Follow::Update(const stage_team::State& team, bool seed) {
    if (team.leader >= team.positions.size()) throw std::invalid_argument("Invalid stage camera leader");
    const auto& feet = team.positions[team.leader];
    const Vec3 target{feet.x, feet.y, feet.z};
    if (seed) {
        focus_ = blend_start_ = blend_target_ = target;
        blend_factor_ = 1;
    } else if (team.leader != view_.leader) {
        // After a member switch the focus blends from the previous member to
        // the new leader. Restart from the current focus so repeated handoffs
        // stay continuous.
        blend_start_ = focus_;
        blend_target_ = target;
        blend_factor_ = 0;
    } else {
        blend_target_ = target;
    }
    if (!seed && blend_factor_ < 1) {
        blend_factor_ = (std::min)(1.0f, blend_factor_ + focusBlendStep);
        focus_ = {blend_start_.x + (blend_target_.x - blend_start_.x) * blend_factor_,
                  blend_start_.y + (blend_target_.y - blend_start_.y) * blend_factor_,
                  blend_start_.z + (blend_target_.z - blend_start_.z) * blend_factor_};
        const float dx = focus_.x - blend_target_.x, dy = focus_.y - blend_target_.y,
                    dz = focus_.z - blend_target_.z;
        if (blend_factor_ >= 1 || dx * dx + dy * dy + dz * dz <= 1) {
            blend_factor_ = 1;
            focus_ = blend_target_;
        }
    } else if (!seed) {
        focus_ = target;
    }
    const Vec3 anchor{focus_.x, focus_.y + anchorHeight, focus_.z};
    const auto targetYaw = Wrapped(team.yaw);
    const auto yaw = seed ? targetYaw : TurnToward(yaw_, targetYaw);
    const auto radians = yaw * radiansPerUnit;
    auto camera = camera_;
    camera.position = {anchor.x + referenceDistance * static_cast<float>(std::sin(radians)),
                       anchor.y, anchor.z + referenceDistance * static_cast<float>(std::cos(radians))};
    camera.look_smoothing_age = seed ? 0 : 11;
    // Keep look smoothing relative to the moving leader, including during a
    // fall or a respawn. Only a change in the look direction needs to settle.
    const Vec3 focus{anchor.x + (previous_slot_look_.x - previous_anchor_.x),
                     anchor.y + (previous_slot_look_.y - previous_anchor_.y),
                     anchor.z + (previous_slot_look_.z - previous_anchor_.z)};
    auto slot = slot_;
    camera_slot::Output output{};
    if (!camera_slot::Update(camera, {anchor}, {view_.eye, focus}, slot, output))
        throw std::invalid_argument("Invalid stage camera frame");
    // At extreme coordinates float rounding may collapse the reference onto
    // the anchor. A vertical view has no horizontal axis for the renderer.
    if (std::hypot(output.eye.x - output.look.x, output.eye.z - output.look.z) < 1.0f)
        throw std::invalid_argument("Stage camera direction exceeds coordinate precision");
    View next{output.eye, output.look, focus_, team.leader, view_.updates + (seed ? 0u : 1u), {}};
    float sightDistance = 0;
    if (ground_) {
        const Vec3 ray{output.eye.x - output.look.x, output.eye.y - output.look.y, output.eye.z - output.look.z};
        const float idealDistance = std::hypot(ray.x, ray.y, ray.z);
        const auto hit = ground_->FirstObstruction({output.look.x, output.look.y, output.look.z},
                                                   {output.eye.x, output.eye.y, output.eye.z});
        sightDistance = idealDistance;
        if (hit) {
            next.obstruction_polygon = hit->polygon;
            sightDistance = (std::max)(0.0f, hit->fraction * idealDistance - wallClearance);
        }
        if (!seed) sightDistance = (std::min)(sightDistance, sight_distance_ + sightRecoveryPerTick);
        if (sightDistance < idealDistance) {
            const auto alongRay = [&](float distance) -> Vec3 {
                const float t = distance / idealDistance;
                return {output.look.x + ray.x * t, output.look.y + ray.y * t, output.look.z + ray.z * t};
            };
            next.eye = alongRay(sightDistance);
            // At a wall beside the focus the camera may be exactly at that
            // focus. Keep the viewing direction by shifting only its aim.
            if (sightDistance < wallClearance) next.look = alongRay(sightDistance - wallClearance);
        }
        if (std::hypot(next.eye.x - next.look.x, next.eye.z - next.look.z) < 1.0f)
            throw std::invalid_argument("Obstructed camera direction exceeds coordinate precision");
    }
    camera_ = camera;
    slot_ = slot;
    previous_anchor_ = anchor;
    previous_slot_look_ = output.look;
    sight_distance_ = sightDistance;
    yaw_ = yaw;
    view_ = next;
}
} // namespace port::stage_camera
