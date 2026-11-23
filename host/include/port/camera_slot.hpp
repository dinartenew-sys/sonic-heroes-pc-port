#pragma once

#include <cstdint>

namespace port::camera_slot {

struct Vec3 {
    float x = 0;
    float y = 0;
    float z = 0;
};

// Explicit host values for the inputs and state consumed by cameraSlotUpdate.
// They carry no original pointer layout and are not connected to stage players.
struct Anchor {
    Vec3 target;
};

struct Focus {
    Vec3 eye_target;
    Vec3 smoothed_look;
};

struct Slot {
    std::int32_t changing = 0;
    std::int32_t timer = 30;
};

struct Camera {
    std::int32_t look_smoothing_age = 0;
    std::int32_t transition_frames = 0;
    Vec3 relative_eye;
    Vec3 relative_look;
    Vec3 position;
    float distance = 0;
    float vertical_offset = 0;
    float pull = 0;
    float look_vertical_offset = 0;
    float target_distance = 0;
    float target_vertical_offset = 0;
    float target_pull = 0;
    std::int32_t mode = 0;
    std::uint8_t output_status_a = 0;
    std::uint8_t output_status_b = 0;
};

struct Output {
    std::int32_t reserved_00 = 0;
    std::int32_t status_04 = 0;
    std::int32_t status_08 = 0;
    std::int32_t reserved_24 = 0;
    Vec3 eye;
    Vec3 look;
    Vec3 camera_position;
};

// Applies the reconstructed camera-slot update to caller-owned state. The
// caller supplies the anchor, focus and slot explicitly. Returns false without
// publishing changes when the numeric state is outside the supported range.
bool Update(Camera& camera, const Anchor& anchor, const Focus& focus, Slot& slot,
            Output& output) noexcept;

} // namespace port::camera_slot
