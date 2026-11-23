#include "port/stage_team.hpp"
#include "port/stage_ground.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace port::stage_team {
namespace {
using set_runtime::Vec3;
constexpr double tau = 6.2831853071795864769;
constexpr std::uint16_t switchButtons = input::kButtonX | input::kButtonY;
constexpr std::uint16_t teamButtons = switchButtons | input::kButtonA;

// Host point-foot movement at 60 Hz. Heights and speeds are in stage units.
constexpr float spawnRise = 4, spawnDrop = 64, stepHeight = 2;
constexpr float elevatedSpawnDrop = 256;
// A one-unit horizontal interval rises by at most sqrt(3) on a walkable face.
constexpr float groundSampleSpacing = 1;
constexpr float jumpSpeed = 3.5f, gravity = .25f, maxFallSpeed = 12;

// fn_80091830 maps these thirteen locator modes to three base formations.
constexpr std::uint8_t roleForMode[] = {0, 1, 2, 2, 0, 1, 1, 0, 1, 2, 0, 1, 2};

// Host flat-ground layout and travel in stage units per simulation tick.
// The two follower positions are ordered by role, cycling from the leader.
struct Formation { float stride; float side[2]; float forward[2]; };
constexpr Formation formations[] = {
    {1.50f, {-7, 7}, {-10, -10}},
    {1.00f, {-9, 9}, {-4, -4}},
    {1.20f, {-3, 3}, {-9, -18}},
};

std::int32_t WrapYaw(std::int32_t yaw) noexcept {
    return static_cast<std::int32_t>(static_cast<std::uint32_t>(yaw) & 0xffffu);
}

Vec3 Rotate(float side, float forward, std::int32_t yaw) {
    const double angle = yaw * (tau / 65536.0);
    const double sine = std::sin(angle), cosine = std::cos(angle);
    return {static_cast<float>(side * cosine + forward * sine), 0,
            static_cast<float>(forward * cosine - side * sine)};
}

Vec3 FollowerTarget(const State& state, std::uint8_t role) {
    const auto slot = (role + 2u - state.leader) % 3u;
    const auto& formation = formations[state.leader];
    const auto offset = Rotate(formation.side[slot], formation.forward[slot], state.yaw);
    const auto& origin = state.positions[state.leader];
    return {origin.x + offset.x, origin.y, origin.z + offset.z};
}
} // namespace

Team::Team(stage_locator::Start locator, const stage_ground::Ground* ground)
    : ground_(ground), start_yaw_(WrapYaw(locator.yaw)) {
    if (!std::isfinite(locator.x) || !std::isfinite(locator.y) || !std::isfinite(locator.z) ||
        locator.formation < 0 || locator.formation >= 13)
        throw std::invalid_argument("Invalid team start locator");
    state_.leader = roleForMode[locator.formation];
    state_.yaw = start_yaw_;
    state_.positions[state_.leader] = {locator.x, locator.y, locator.z};
    for (std::uint8_t role = 0; role < state_.positions.size(); ++role) {
        if (role != state_.leader) state_.positions[role] = FollowerTarget(state_, role);
    }
    if (ground_) {
        state_.terrain_enabled = true;
        for (std::size_t role = 0; role < state_.positions.size(); ++role) {
            auto& p = state_.positions[role];
            const auto contact = ground_->Probe(p.x, p.y, p.z, spawnRise, spawnDrop);
            if (!contact) {
                // Neutral locators may start in the air (Chaotix starts 220 units
                // above Seaside Hill). Verify a floor and keep the original height.
                if (locator.state == 0) { // ENUM_STAGE_START_STATE_NONE
                    const auto floor = ground_->Probe(p.x, p.y, p.z, 0, elevatedSpawnDrop);
                    if (floor) {
                        // Both ends of the fall must resolve a single gravity tick.
                        if (p.y - gravity == p.y || floor->y - gravity == floor->y)
                            throw std::invalid_argument("Team start height exceeds airborne movement precision");
                        continue;
                    }
                }
                throw std::invalid_argument("Team start has no walkable surface within the spawn window");
            }
            p.y = contact->y;
            state_.grounded[role] = true;
            state_.ground_polygon[role] = contact->polygon;
        }
        spawn_positions_ = state_.positions;
        spawn_polygons_ = state_.ground_polygon;
        start_leader_ = state_.leader;
    }
}

void Team::MovePlanar(std::size_t role, float dx, float dz) {
    auto& p = state_.positions[role];
    if (state_.grounded[role]) {
        // Use the same contact window for a short stride and a long follower
        // correction. Each accepted contact becomes the next probe's height.
        const auto samples = static_cast<unsigned>(std::ceil(std::hypot(dx, dz) / groundSampleSpacing));
        for (unsigned sample = 1; sample <= samples; ++sample) {
            const float fraction = static_cast<float>(sample) / static_cast<float>(samples);
            const auto contact = ground_->Probe(p.x + dx * fraction, p.y, p.z + dz * fraction,
                                                stepHeight, stepHeight);
            if (!contact) {
                state_.grounded[role] = false;
                state_.ground_polygon[role].reset();
                break;
            }
            p.y = contact->y;
            state_.ground_polygon[role] = contact->polygon;
        }
    }
    p.x += dx;
    p.z += dz;
}

void Team::StepVertical(std::size_t role, bool jump) {
    auto& p = state_.positions[role];
    auto& speed = state_.vertical_speed[role];
    auto& supported = state_.grounded[role];
    auto& polygon = state_.ground_polygon[role];
    if (supported) {
        if (!jump) return;
        speed = jumpSpeed;
        ++state_.jumps;
        supported = false;
        polygon.reset();
    }
    speed = (std::max)(-maxFallSpeed, speed - gravity);
    if (speed < 0) {
        const auto contact = ground_->Probe(p.x, p.y, p.z, 0, -speed);
        if (contact) {
            p.y = contact->y;
            speed = 0;
            supported = true;
            polygon = contact->polygon;
            ++state_.landings;
            return;
        }
    }
    p.y += speed;
    ++state_.airborne_ticks;
}

void Team::Step(const input::PadStatus& pad) {
    bool jump = false;
    if (pad.error == 0) {
        const auto buttons = static_cast<std::uint16_t>(pad.buttons & teamButtons);
        const auto pressed = static_cast<std::uint16_t>(buttons & ~previous_buttons_);
        previous_buttons_ = buttons;
        jump = (pressed & input::kButtonA) != 0;
        const auto switching = buttons & switchButtons;
        if ((pressed & switchButtons) && (switching == input::kButtonX || switching == input::kButtonY)) {
            const auto oldLeader = state_.leader;
            const bool backwards = switching == input::kButtonX;
            state_.leader = static_cast<std::uint8_t>((oldLeader + (backwards ? 2 : 1)) % 3);
            // Preserve the team's world anchor when handing over control.
            std::swap(state_.positions[state_.leader], state_.positions[oldLeader]);
            std::swap(state_.grounded[state_.leader], state_.grounded[oldLeader]);
            std::swap(state_.ground_polygon[state_.leader], state_.ground_polygon[oldLeader]);
            std::swap(state_.vertical_speed[state_.leader], state_.vertical_speed[oldLeader]);
            state_.last_switch = backwards ? 6 : 7; // fn_80091830 queued form
            ++state_.switches;
        }
        if (pad.stick_x || pad.stick_y) {
            // PADClamp caps a cardinal axis at 72. Saturate the disk as a final
            // bound for callers supplying a pair outside its octagonal range.
            const float x = pad.stick_x, y = pad.stick_y;
            const float scale = formations[state_.leader].stride /
                                (std::max)(72.0f, std::hypot(x, y));
            const auto step = Rotate(x * scale, y * scale, start_yaw_);
            MovePlanar(state_.leader, step.x, step.z);
            const auto turn = static_cast<std::int32_t>(std::lround(std::atan2(x, y) * (65536.0 / tau)));
            state_.yaw = WrapYaw(start_yaw_ + turn);
        }
    } else {
        // A button already down on reconnect must be released before it can switch.
        previous_buttons_ = teamButtons;
    }
    for (std::uint8_t role = 0; role < state_.positions.size(); ++role) {
        if (role == state_.leader) continue;
        const auto target = FollowerTarget(state_, role);
        const auto& position = state_.positions[role];
        // fn_800EE4D0 turns a leader-relative slot and applies one quarter of
        // the gap as velocity. This host tick integrates the planar step.
        MovePlanar(role, .25f * (target.x - position.x), .25f * (target.z - position.z));
    }
    if (ground_) {
        for (std::size_t role = 0; role < state_.positions.size(); ++role)
            StepVertical(role, jump && role == state_.leader);
        // A diagnostic stage can have open edges. Restart the formation after
        // passing beneath all possible support, retaining the observed counters.
        for (const auto& p : state_.positions) {
            if (p.y >= ground_->Resource().bounds_min[1] - spawnDrop) continue;
            state_.leader = start_leader_;
            state_.yaw = start_yaw_;
            state_.positions = spawn_positions_;
            state_.ground_polygon = spawn_polygons_;
            for (std::size_t role = 0; role < spawn_polygons_.size(); ++role)
                state_.grounded[role] = spawn_polygons_[role].has_value();
            state_.vertical_speed.fill(0);
            ++state_.void_recoveries;
            break;
        }
    }
}
} // namespace port::stage_team
