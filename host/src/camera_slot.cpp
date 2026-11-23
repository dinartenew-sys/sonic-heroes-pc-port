#include "port/camera_slot.hpp"

#include <cmath>
#include <limits>

namespace port::camera_slot {
namespace {
bool Finite(float value) noexcept { return std::isfinite(value); }

bool Finite(Vec3 value) noexcept {
    return Finite(value.x) && Finite(value.y) && Finite(value.z);
}

std::int32_t SignExtend(std::uint8_t value) noexcept {
    return value < 0x80 ? value : static_cast<std::int32_t>(value) - 0x100;
}

bool Finite(const Camera& camera) noexcept {
    return Finite(camera.relative_eye) && Finite(camera.relative_look) &&
           Finite(camera.position) && Finite(camera.distance) &&
           Finite(camera.vertical_offset) && Finite(camera.pull) &&
           Finite(camera.look_vertical_offset) && Finite(camera.target_distance) &&
           Finite(camera.target_vertical_offset) && Finite(camera.target_pull);
}

bool Finite(const Output& output) noexcept {
    return Finite(output.eye) && Finite(output.look) && Finite(output.camera_position);
}

} // namespace

bool Update(Camera& camera, const Anchor& anchor, const Focus& focus, Slot& slot,
            Output& output) noexcept {
    if (!Finite(camera) || !Finite(anchor.target) || !Finite(focus.eye_target) ||
        !Finite(focus.smoothed_look) || slot.timer < 0 ||
        slot.timer > 30 || camera.transition_frames == (std::numeric_limits<std::int32_t>::min)()) {
        return false;
    }

    Camera nextCamera = camera;
    Slot nextSlot = slot;
    Output nextOutput = output;

    nextCamera.vertical_offset = nextCamera.vertical_offset +
        0.1f * (nextCamera.target_vertical_offset - nextCamera.vertical_offset);
    nextCamera.distance = nextCamera.distance +
        0.1f * (nextCamera.target_distance - nextCamera.distance);
    nextCamera.pull = nextCamera.pull + 0.1f * (nextCamera.target_pull - nextCamera.pull);

    Vec3 delta{
        anchor.target.x - nextCamera.position.x,
        anchor.target.y - nextCamera.position.y,
        anchor.target.z - nextCamera.position.z,
    };
    const float deltaSquared = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
    if (!Finite(deltaSquared)) return false;
    if (deltaSquared > 0.01f) {
        const float inverseLength = 1.0f / std::sqrt(deltaSquared);
        delta.x *= inverseLength;
        delta.y *= inverseLength;
        delta.z *= inverseLength;
    }

    float eyeX = anchor.target.x + nextCamera.distance * delta.x;
    float eyeY = anchor.target.y + nextCamera.distance * delta.y;
    float eyeZ = anchor.target.z + nextCamera.distance * delta.z;
    if (nextCamera.mode == 0) eyeY = eyeY + nextCamera.vertical_offset;

    nextCamera.relative_eye = {eyeX - anchor.target.x, eyeY - anchor.target.y,
                               eyeZ - anchor.target.z};

    --nextCamera.transition_frames;
    if (nextCamera.transition_frames < 0) {
        nextCamera.transition_frames = 0;
    } else {
        const float frames = static_cast<float>(nextCamera.transition_frames);
        eyeX = eyeX + 0.016666668f * (frames * (focus.eye_target.x - eyeX));
        eyeY = eyeY + 0.016666668f * (frames * (focus.eye_target.y - eyeY));
        eyeZ = eyeZ + 0.016666668f * (frames * (focus.eye_target.z - eyeZ));
    }

    const Vec3 away{nextCamera.position.x - anchor.target.x,
                    nextCamera.position.y - anchor.target.y,
                    nextCamera.position.z - anchor.target.z};
    const float awayLength = std::sqrt(away.x * away.x + away.y * away.y + away.z * away.z);
    Vec3 look;
    if (awayLength < 10.0f) {
        look = {anchor.target.x + nextCamera.relative_look.x,
                anchor.target.y + nextCamera.relative_look.y,
                anchor.target.z + nextCamera.relative_look.z};
    } else {
        const float pull = 1.0f -
            (nextCamera.pull * static_cast<float>(nextSlot.timer)) / 30.0f;
        look.x = nextCamera.position.x +
                 (anchor.target.x - nextCamera.position.x) * pull;
        const float atY = nextCamera.position.y;
        const float deltaY = anchor.target.y - atY;
        look.y = atY + deltaY * pull;
        const float atZ = nextCamera.position.z;
        const float deltaZ = anchor.target.z - atZ;
        look.z = atZ + deltaZ * pull;
        look.y = look.y + nextCamera.look_vertical_offset *
            (1.0f - static_cast<float>(nextSlot.timer) / 30.0f);
        nextCamera.relative_look = {nextCamera.position.x - anchor.target.x,
                                    nextCamera.position.y - anchor.target.y,
                                    nextCamera.position.z - anchor.target.z};
    }

    if (nextSlot.changing != 0) {
        --nextSlot.timer;
        if (nextSlot.timer <= 0) nextSlot.timer = 0;
    } else {
        ++nextSlot.timer;
        if (nextSlot.timer >= 30) nextSlot.timer = 30;
    }

    if (nextCamera.look_smoothing_age > 10) {
        nextOutput.look = {
            focus.smoothed_look.x + 0.2f * (look.x - focus.smoothed_look.x),
            focus.smoothed_look.y + 0.2f * (look.y - focus.smoothed_look.y),
            focus.smoothed_look.z + 0.2f * (look.z - focus.smoothed_look.z),
        };
    } else {
        nextOutput.look = look;
    }
    nextOutput.eye = {eyeX, eyeY, eyeZ};
    nextOutput.camera_position = nextCamera.position;
    nextOutput.reserved_00 = 0;
    nextOutput.status_04 = SignExtend(nextCamera.output_status_a);
    nextOutput.status_08 = SignExtend(nextCamera.output_status_b);
    nextOutput.reserved_24 = 0;

    if (!Finite(nextCamera) || !Finite(nextOutput)) return false;
    camera = nextCamera;
    slot = nextSlot;
    output = nextOutput;
    return true;
}

} // namespace port::camera_slot
