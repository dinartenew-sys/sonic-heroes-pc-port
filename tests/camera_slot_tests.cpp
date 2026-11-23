#include "port/camera_slot.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>

namespace {
using namespace port::camera_slot;

int checks = 0;
int failures = 0;

void Check(bool condition, const char* detail) {
    ++checks;
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << detail << '\n';
    }
}

bool Near(float actual, float expected) {
    return std::fabs(actual - expected) < 0.0002f;
}

bool Near(Vec3 actual, Vec3 expected) {
    return Near(actual.x, expected.x) && Near(actual.y, expected.y) && Near(actual.z, expected.z);
}

void SmoothingAndPosition() {
    Camera camera;
    camera.distance = 2.0f;
    camera.target_distance = 4.0f;
    camera.vertical_offset = 0.0f;
    camera.target_vertical_offset = 10.0f;
    camera.pull = 0.5f;
    camera.target_pull = 1.0f;
    camera.position = {0, 0, 0};
    camera.transition_frames = 0;
    const Anchor anchor{{10, 20, 30}};
    const Focus focus{{100, 100, 100}, {0, 0, 0}};
    Slot slot;
    Output output;

    Check(Update(camera, anchor, focus, slot, output), "valid camera update succeeds");
    Check(Near(camera.distance, 2.2f) && Near(camera.vertical_offset, 1.0f) &&
              Near(camera.pull, 0.55f), "distance, height and pull approach targets by one tenth");
    const float anchorLength = std::sqrt(1400.0f);
    Check(Near(output.eye, {10.0f + 22.0f / anchorLength,
                            21.0f + 44.0f / anchorLength,
                            30.0f + 66.0f / anchorLength}),
          "normalized anchor delta determines eye and adds mode-zero height");
    Check(Near(output.camera_position, camera.position), "camera position is restored to its input value");
}

void LookBranchesAndSmoothing() {
    Camera camera;
    camera.position = {5, 0, 0};
    camera.distance = 5.0f;
    camera.target_distance = 5.0f;
    camera.relative_look = {1, 2, 3};
    camera.transition_frames = 1;
    camera.look_smoothing_age = 11;
    camera.output_status_a = 0xFE;
    camera.output_status_b = 0x81;
    const Anchor nearAnchor{{0, 0, 0}};
    const Focus focus{{100, 50, 25}, {10, 20, 30}};
    Slot slot;
    slot.timer = 29;
    Output output;
    output.reserved_00 = 43;
    output.reserved_24 = -7;

    Check(Update(camera, nearAnchor, focus, slot, output), "near branch update succeeds");
    Check(Near(output.look, {8.2f, 16.4f, 24.6f}), "distance below ten uses cached look offset then smooths by one fifth");
    Check(output.reserved_00 == 0 && output.status_04 == -2 &&
              output.status_08 == -127 && output.reserved_24 == 0,
          "output flags are zero and camera status bytes sign-extend");
    Check(slot.timer == 30 && camera.transition_frames == 0,
          "slot timer clamps at thirty and transition frame decrements");
    Check(Near(output.eye, {-5.0f, 0.0f, 0.0f}), "one remaining transition frame reaches its zero blend");

    camera = {};
    camera.position = {10, 0, 0};
    camera.pull = 0.5f;
    camera.look_vertical_offset = 8.0f;
    camera.transition_frames = -1;
    camera.relative_look = {9, 9, 9};
    Slot changing;
    changing.changing = 1;
    changing.timer = 1;
    output = {};
    const Anchor farAnchor{{0, 0, 0}};
    const Focus farFocus{{1, 2, 3}, {0, 0, 0}};
    Check(Update(camera, farAnchor, farFocus, changing, output), "far branch update succeeds");
    Check(Near(output.look, {0.15f, 8.0f * (29.0f / 30.0f), 0.0f}) &&
              Near(camera.relative_look, {10, 0, 0}),
          "distance exactly ten takes pull branch and refreshes cached offset");
    Check(changing.timer == 0 && camera.transition_frames == 0,
          "decreasing slot timer and negative transition clamp at zero");
}

void FocusBlendAndMode() {
    Camera camera;
    camera.position = {0, 0, 0};
    camera.distance = 2.0f;
    camera.transition_frames = 7;
    camera.mode = 1;
    camera.vertical_offset = 12.0f;
    camera.target_vertical_offset = 12.0f;
    camera.look_smoothing_age = 10;
    const Anchor anchor{{0, 0, 0}};
    const Focus focus{{10, 20, 30}, {90, 90, 90}};
    Slot slot;
    Output output;
    Check(Update(camera, anchor, focus, slot, output), "transition update succeeds");
    Check(Near(output.eye, {1.0f, 2.0f, 3.0f}) && camera.transition_frames == 6,
          "six remaining frames blend eye by source factor and nonzero mode omits height offset");
    Check(Near(output.look, {0, 0, 0}), "smoothing age ten still writes direct look value");

    camera.transition_frames = 4;
    const Focus roundingFocus{{5, 5, -5}, {}};
    Check(Update(camera, anchor, roundingFocus, slot, output) &&
              output.eye.x == 0.25f && output.eye.y == 0.25f && output.eye.z == -0.25f,
          "focus blend multiplies the delta by three frames before applying the source factor");
}

void RejectionIsAtomic() {
    Camera camera;
    camera.distance = std::numeric_limits<float>::quiet_NaN();
    Slot slot;
    Output output;
    const Slot beforeSlot = slot;
    const Output beforeOutput = output;
    Check(!Update(camera, Anchor{}, Focus{}, slot, output), "non-finite source state is rejected");
    Check(std::isnan(camera.distance) && slot.timer == beforeSlot.timer &&
              output.reserved_00 == beforeOutput.reserved_00,
          "rejected camera update leaves caller state unchanged");

    camera = {};
    slot.timer = 31;
    Check(!Update(camera, Anchor{}, Focus{}, slot, output), "slot timer outside source clamp range is rejected");
    Check(slot.timer == 31 && camera.transition_frames == 0,
          "invalid timer rejection is atomic");

    camera.position = {(std::numeric_limits<float>::max)(), 0, 0};
    camera.distance = 2;
    camera.target_distance = 12;
    slot.timer = 15;
    output.eye = {4, 5, 6};
    Check(!Update(camera, Anchor{}, Focus{}, slot, output),
          "finite coordinates with an overflowing squared distance are rejected");
    Check(camera.distance == 2 && slot.timer == 15 && Near(output.eye, {4, 5, 6}),
          "distance overflow leaves smoothing, timer and output unpublished");
}

} // namespace

int main() {
    SmoothingAndPosition();
    LookBranchesAndSmoothing();
    FocusBlendAndMode();
    RejectionIsAtomic();
    std::cout << checks << " camera-slot adaptation checks, " << failures << " failures\n";
    return failures == 0 ? 0 : 1;
}
