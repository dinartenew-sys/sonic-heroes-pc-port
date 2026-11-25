#pragma once

#include "port/camera_slot.hpp"
#include "port/stage_team.hpp"

#include <cstdint>
#include <optional>

namespace port::stage_camera {
struct View {
    camera_slot::Vec3 eye, look, focus; // Stage-space positions.
    std::uint8_t leader = 0;
    std::uint64_t updates = 0;
    std::optional<std::uint32_t> obstruction_polygon;
};

// Host binding of the camera slot to the controlled team's current leader.
class Follow {
public:
    explicit Follow(const stage_team::State& initial, const stage_ground::Ground* ground = nullptr);
    void Step(const stage_team::State& team);
    const View& Snapshot() const noexcept { return view_; }
private:
    void Update(const stage_team::State& team, bool seed);
    camera_slot::Camera camera_{};
    camera_slot::Slot slot_{};
    camera_slot::Vec3 previous_anchor_{};
    camera_slot::Vec3 previous_slot_look_{};
    camera_slot::Vec3 focus_{}, blend_start_{}, blend_target_{};
    float blend_factor_ = 1;
    const stage_ground::Ground* ground_;
    float sight_distance_ = 0;
    std::int32_t yaw_ = 0;
    View view_{};
};
} // namespace port::stage_camera
