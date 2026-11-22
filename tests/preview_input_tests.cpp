#include "port/preview_input.hpp"

#include <cmath>
#include <cstring>
#include <iostream>
#include <limits>

namespace {
using port::input::PadStatus;
using port::preview_input::Camera;
using port::preview_input::ControllerState;
using port::preview_input::Update;
int checks = 0, failures = 0;
void Check(bool condition, const char* label) {
    ++checks;
    if (!condition) { ++failures; std::cerr << "FAIL: " << label << '\n'; }
}
bool Near(float actual, float expected) { return std::fabs(actual - expected) < 0.002f; }
bool Equal(const Camera& a, const Camera& b) {
    const float first[]{a.yaw,a.pitch,a.pan_x,a.pan_y,a.distance};
    const float second[]{b.yaw,b.pitch,b.pan_x,b.pan_y,b.distance};
    return std::memcmp(first, second, sizeof(first)) == 0 && a.auto_rotate == b.auto_rotate;
}
void Step(Camera& camera, ControllerState& state, PadStatus pad = {}, double seconds = 0.1, bool active = true) {
    const auto saved = pad;
    Update(camera, state, pad, seconds, active);
    Check(std::memcmp(&pad, &saved, sizeof(pad)) == 0, "normalized input stays unchanged");
}
void FieldsAndTime() {
    Camera camera; ControllerState state; PadStatus pad;
    pad.stick_x = 72; Step(camera, state, pad);
    Check(Near(camera.pan_x,0.15f) && camera.pan_y == 0 && camera.yaw == 3500 && camera.pitch == -4500 && camera.distance == 3.2f,
          "main X pans only horizontally");
    Check(!camera.auto_rotate, "manual navigation pauses automatic rotation");
    camera = {}; state = {}; pad = {}; pad.stick_y = 72; Step(camera, state, pad);
    Check(Near(camera.pan_y,0.15f) && camera.pan_x == 0 && camera.yaw == 3500 && camera.pitch == -4500 && camera.distance == 3.2f,
          "main Y pans only vertically with raw up positive");
    camera = {}; state = {}; pad = {}; pad.substick_x = 59; Step(camera, state, pad);
    Check(camera.yaw == 5300 && camera.pitch == -4500 && camera.pan_x == 0 && camera.pan_y == 0 && camera.distance == 3.2f,
          "right X orbits only yaw");
    camera = {}; state = {}; pad = {}; pad.substick_y = 59; Step(camera, state, pad);
    Check(camera.pitch == -5700 && camera.yaw == 3500 && camera.pan_x == 0 && camera.pan_y == 0 && camera.distance == 3.2f,
          "right Y orbits only pitch");
    camera = {}; state = {}; pad = {}; pad.trigger_left = 150; Step(camera, state, pad);
    Check(Near(camera.distance,3.45f) && camera.yaw == 3500 && camera.pitch == -4500 && camera.pan_x == 0 && camera.pan_y == 0,
          "left trigger zooms out only");
    camera = {}; state = {}; pad = {}; pad.trigger_right = 150; Step(camera, state, pad);
    Check(Near(camera.distance,2.95f), "right trigger zooms in");
    camera = {}; state = {}; pad.trigger_left = 150; Step(camera, state, pad);
    Check(camera.distance == 3.2f && camera.auto_rotate, "equal triggers cancel without pausing rotation");
    Camera whole, split; ControllerState wholeState, splitState;
    pad = {}; pad.stick_x = 31; pad.stick_y = -45; pad.substick_x = -27; pad.substick_y = 38; pad.trigger_right = 93;
    Step(whole, wholeState, pad, 0.1);
    for (int i = 0; i < 10; ++i) Step(split, splitState, pad, 0.01);
    Check(Near(whole.yaw,split.yaw) && Near(whole.pitch,split.pitch) && Near(whole.pan_x,split.pan_x) &&
          Near(whole.pan_y,split.pan_y) && Near(whole.distance,split.distance), "elapsed partition preserves integrated movement before clamps");
    Camera delayed, capped; ControllerState delayedState, cappedState;
    Step(delayed,delayedState,pad,50); Step(capped,cappedState,pad,0.1);
    Check(Equal(delayed,capped), "long frame caps at one tenth second");
}
void EdgesAndGating() {
    Camera camera; ControllerState state; PadStatus pad; pad.buttons = port::input::kButtonA;
    Step(camera,state,pad,0);
    Check(camera.auto_rotate && state.armed, "first valid held toggle is suppressed even at zero time");
    Step(camera,state,{},0); Step(camera,state,pad,0);
    Check(!camera.auto_rotate, "new A edge toggles at zero elapsed time");
    Step(camera,state,pad,0.1); Check(!camera.auto_rotate, "held A does not repeat");
    Step(camera,state,{},0); Step(camera,state,pad,0); Check(camera.auto_rotate, "second released-and-pressed A edge toggles again");
    const auto before = camera;
    Step(camera,state,pad,0.1,false);
    Check(Equal(camera,before) && !state.armed && state.previous_buttons == 0, "focus/inactive input clears edges without camera movement");
    Step(camera,state,pad); Check(camera.auto_rotate, "held A on refocus has no stale edge");
    pad.error = -1; pad.stick_x = 72; Step(camera,state,pad);
    Check(Equal(camera,before) && !state.armed, "disconnect neutralizes stale movement and button state");
    pad.error = 0; pad.stick_x = 0; Step(camera,state,pad);
    Check(camera.auto_rotate, "held A on reconnect is suppressed");
    Step(camera,state,{},0); Step(camera,state,pad,0); Check(!camera.auto_rotate, "release and press after reconnect restores actions");
    for (const std::int8_t error : {std::int8_t{-3},std::int8_t{1},std::int8_t{-128}}) {
        camera = {}; state = {true,0}; pad = {}; pad.error = error; pad.buttons = port::input::kButtonB; pad.substick_y = 59;
        const auto saved = camera; Step(camera,state,pad);
        Check(Equal(camera,saved) && !state.armed, "all nonzero error values suppress actions");
    }
    camera = {6000,7000,2,3,9,true}; state = {true,0}; pad = {};
    pad.buttons = port::input::kButtonA | port::input::kButtonB; pad.stick_x = 72; pad.substick_x = 59; pad.trigger_left = 150;
    Step(camera,state,pad);
    Camera reset; reset.auto_rotate = false;
    Check(Equal(camera,reset), "reset wins simultaneous toggle and movement, leaving stationary defaults");
    camera = {}; state = {true,0}; pad = {}; pad.buttons = port::input::kButtonA; pad.stick_x = 72;
    camera.auto_rotate = false; Step(camera,state,pad);
    Check(!camera.auto_rotate && camera.pan_x > 0, "manual movement wins simultaneous rotation toggle");
    camera = {}; state = {}; pad = {}; pad.buttons = port::input::kButtonX | port::input::kButtonStart;
    pad.analog_a = pad.analog_b = pad.reserved = 255;
    Step(camera,state,pad); Check(Equal(camera,Camera{}), "unassigned buttons and opaque fields do not change camera");
}
void BoundsAndInvalidInputs() {
    Camera camera{65500,-14900,4.99f,-4.99f,1.4f,true}; ControllerState state;
    PadStatus pad; pad.stick_x = 72; pad.stick_y = -72; pad.substick_x = 59; pad.substick_y = 59; pad.trigger_right = 150;
    Step(camera,state,pad);
    Check(camera.pan_x == 5 && camera.pan_y == -5 && camera.pitch == -15000 && camera.distance == 1.35f &&
          camera.yaw >= 0 && camera.yaw < 65536, "positive/negative camera bounds and yaw wrapping");
    camera = {20,14900,-4.99f,4.99f,11.99f,true}; state = {}; pad = {};
    pad.stick_x = -72; pad.stick_y = 72; pad.substick_x = -59; pad.substick_y = -59; pad.trigger_left = 150;
    Step(camera,state,pad);
    Check(camera.pan_x == -5 && camera.pan_y == 5 && camera.pitch == 15000 && camera.distance == 12 &&
          camera.yaw >= 0 && camera.yaw < 65536, "opposite camera bounds and negative yaw wrapping");
    camera = {}; camera.yaw = (std::numeric_limits<float>::max)(); state = {}; Step(camera,state);
    Check(std::isfinite(camera.yaw) && camera.yaw >= 0 && camera.yaw < 65536, "finite extreme yaw safely wraps before addition");
    for (const double seconds : {-1.0,std::numeric_limits<double>::infinity(),std::numeric_limits<double>::quiet_NaN()}) {
        camera = {}; state = {true,0}; pad = {}; pad.buttons = port::input::kButtonA; pad.stick_x = 72;
        const auto saved = camera; Step(camera,state,pad,seconds);
        Check(Equal(camera,saved) && !state.armed && state.previous_buttons == 0, "negative/nonfinite time rejects camera mutation and clears history");
    }
    const std::array<float Camera::*,5> fields{&Camera::yaw,&Camera::pitch,&Camera::pan_x,&Camera::pan_y,&Camera::distance};
    for (auto member : fields) {
        camera = {}; camera.*member = std::numeric_limits<float>::quiet_NaN(); state = {true,0};
        const auto saved = camera; Step(camera,state,{});
        Check(Equal(camera,saved) && !state.armed, "every nonfinite camera field rejects mutation");
    }
    const std::array<std::int8_t PadStatus::*,4> axes{&PadStatus::stick_x,&PadStatus::stick_y,&PadStatus::substick_x,&PadStatus::substick_y};
    for (auto member : axes) for (const int invalid : {-128,127}) {
        camera = {}; state = {true,0}; pad = {}; pad.*member = static_cast<std::int8_t>(invalid);
        const auto saved = camera; Step(camera,state,pad);
        Check(Equal(camera,saved) && !state.armed, "fabricated out-of-range normalized axis rejected");
    }
    for (auto member : {&PadStatus::trigger_left,&PadStatus::trigger_right}) {
        camera = {}; state = {true,0}; pad = {}; pad.*member = 151;
        const auto saved = camera; Step(camera,state,pad);
        Check(Equal(camera,saved) && !state.armed, "fabricated out-of-range normalized trigger rejected");
    }
    camera = {}; state = {}; pad = {}; pad.stick_x = 72;
    Step(camera,state,pad,0); Check(Equal(camera,Camera{}), "zero elapsed ignores axes and preserves rotation");
}
} // namespace
int main() {
    FieldsAndTime(); EdgesAndGating(); BoundsAndInvalidInputs();
    std::cout << checks << " authored preview controller checks, " << failures << " failures\n";
    return failures ? 1 : 0;
}
