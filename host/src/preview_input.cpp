#include "port/preview_input.hpp"

#include <algorithm>
#include <cmath>

namespace port::preview_input {
namespace {
bool Valid(const Camera& camera) noexcept {
    return std::isfinite(camera.yaw) && std::isfinite(camera.pitch) && std::isfinite(camera.pan_x) &&
           std::isfinite(camera.pan_y) && std::isfinite(camera.distance);
}
bool Valid(const input::PadStatus& pad) noexcept {
    return pad.error == 0 && pad.stick_x >= -72 && pad.stick_x <= 72 && pad.stick_y >= -72 && pad.stick_y <= 72 &&
           pad.substick_x >= -59 && pad.substick_x <= 59 && pad.substick_y >= -59 && pad.substick_y <= 59 &&
           pad.trigger_left <= 150 && pad.trigger_right <= 150;
}
float Wrap(float yaw) noexcept {
    const float result = std::fmod(yaw, 65536.0f);
    return result < 0 ? result + 65536.0f : result;
}
} // namespace

void Update(Camera& camera, ControllerState& state, const input::PadStatus& pad,
            double elapsed_seconds, bool active) noexcept {
    if (!active || !Valid(pad) || !Valid(camera) || !std::isfinite(elapsed_seconds) || elapsed_seconds < 0) {
        state = {};
        return;
    }
    const std::uint16_t pressed = state.armed ? static_cast<std::uint16_t>(pad.buttons & ~state.previous_buttons) : 0;
    state.armed = true;
    state.previous_buttons = pad.buttons;
    if (pressed & input::kButtonB) {
        camera = {};
        camera.auto_rotate = false;
        return; // Reset wins over a simultaneous toggle or movement.
    }
    if (pressed & input::kButtonA) camera.auto_rotate = !camera.auto_rotate;
    const float seconds = static_cast<float>((std::min)(elapsed_seconds, 0.1));
    const float panX = pad.stick_x / 72.0f, panY = pad.stick_y / 72.0f;
    const float orbitX = pad.substick_x / 59.0f, orbitY = pad.substick_y / 59.0f;
    const float zoom = (static_cast<int>(pad.trigger_left) - pad.trigger_right) / 150.0f;
    if (seconds > 0 && (panX != 0 || panY != 0 || orbitX != 0 || orbitY != 0 || zoom != 0))
        camera.auto_rotate = false;
    camera.pan_x = (std::clamp)(camera.pan_x + panX * 1.5f * seconds, -5.0f, 5.0f);
    camera.pan_y = (std::clamp)(camera.pan_y + panY * 1.5f * seconds, -5.0f, 5.0f);
    camera.pitch = (std::clamp)(camera.pitch - orbitY * 12000.0f * seconds, -15000.0f, 15000.0f);
    camera.distance = (std::clamp)(camera.distance + zoom * 2.5f * seconds, 1.35f, 12.0f);
    // Reduce a finite caller yaw before adding, avoiding finite-input overflow.
    camera.yaw = Wrap(Wrap(camera.yaw) + orbitX * 18000.0f * seconds);
}
} // namespace port::preview_input
