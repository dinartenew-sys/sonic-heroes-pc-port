#pragma once

#include "port/input.hpp"

namespace port::preview_input {
// Authored host preview camera; these are not original gameplay controls.
struct Camera {
    float yaw = 3500, pitch = -4500, pan_x = 0, pan_y = 0, distance = 3.2f;
    bool auto_rotate = true;
};
struct ControllerState {
    bool armed = false;
    std::uint16_t previous_buttons = 0;
};

// Consume one already-normalized status. Inactive/error, invalid time/camera,
// or components outside main +/-72, sub +/-59, triggers 0..150 clear history
// and leave the camera unchanged. The caller normalizes RAW status once.
// Finite nonnegative elapsed time is capped at 0.1s; zero still processes edges.
// First valid input after a reset suppresses held A/B actions until release.
// A toggles rotation, B resets stationary, manual motion pauses rotation.
void Update(Camera& camera, ControllerState& state, const input::PadStatus& normalized,
            double elapsed_seconds, bool active) noexcept;
} // namespace port::preview_input
