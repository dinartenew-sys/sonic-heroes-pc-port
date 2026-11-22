# Optional controller preview navigation

The static model, world, scene and collision previews accept an optional
`--controller 0`, `1`, `2` or `3`. With the preview window focused, the left
stick pans, the right stick turns the view, the left trigger moves farther
away, and the right trigger moves nearer. A toggles automatic rotation and B
resets the view, leaving it stationary. Existing keyboard controls remain
available.

```text
HeroesPortHost.exe --model private-copy.dff --model-textures private-copy.txd --controller 0
HeroesPortHost.exe --scene authored-preview.scene --controller 1
HeroesPortHost.exe --world private-world.bsp --world-textures private-copy.txd --controller 0
HeroesPortHost.exe --collision private-collision.cl --controller 0
```

Controller navigation is off by default. It is available only for interactive
3D previews; cube/texture modes and every self-test reject the option. The value
must be one digit zero through three, specified once. No controller is required
to use the previews or run validation.

These are authored host preview controls. They do not execute original player
input conversion, move a game character, boot gameplay, control the separate
PC/co-op installation or establish original camera/controller behavior.

## Real input pipeline and focus behavior

For an opted-in, navigable, nonminimized foreground window, each rendered frame
reads the selected slot through the real `port::xinput::PollSlot`, maps that raw
Windows snapshot using the established host policy, then normalizes a copied
raw status through `port::input::Normalize` exactly once. The normalized result
is consumed by the preview helper. A normalized prior frame is never reused as
raw input or normalized a second time.

The foreground check occurs before polling. Unfocused/minimized previews do
not poll or navigate. `WM_KILLFOCUS`, application deactivation and minimization
also clear button history immediately, covering loss/regain between rendered
frames. A disconnected/error status clears history and produces no controller
camera change. No stale analog value is reused.

The first valid status after startup, focus restoration, reconnect or rejected
input establishes the held-button baseline. A/B require a release and new press
to act; a held button cannot replay an old action. Current analog input may move
the view immediately. Holding A or B across subsequent frames does not repeat
the action. B wins over simultaneous A and analog movement. Manual movement
pauses automatic rotation; movement wins over a simultaneous A toggle.

The helper's inactive path leaves the camera unchanged, including its rotation
setting. The pre-existing automatic preview rotation is separate and retains
its existing frame-loop behavior. Keyboard messages retain their previous
navigation steps, reset and Space-toggle policy.

## Pure helper contract

`port/preview_input.hpp` exposes authored preview `Camera` and
`ControllerState` value types plus:

```cpp
void Update(Camera&, ControllerState&, const input::PadStatus& normalized,
            double elapsed_seconds, bool active) noexcept;
```

The helper has no window, clock, device, allocation or original game dependency.
The host supplies time and focus state. A valid elapsed value is finite and
nonnegative, capped to 0.1 seconds per update. Zero elapsed time processes button
edges but applies no analog movement. Negative/nonfinite time clears history
without camera mutation.

All five incoming camera floats must be finite; an invalid camera is left
unchanged and history is cleared. Fabricated normalized components outside
main-stick `[-72,72]`, substick `[-59,59]`, or triggers `[0,150]` are rejected
the same way. Any nonzero signed error also rejects movement/actions. This is
component-bound validation, not another implementation of original PADClamp.
Buttons without preview assignments, analog A/B and reserved bytes are ignored.

Continuous rates are authored preview policy:

| Control | Full-scale rate |
| --- | --- |
| Main X/Y | 1.5 preview pan units/second |
| Substick X | 18,000 yaw angle units/second |
| Substick Y | -12,000 pitch angle units/second |
| Left minus right trigger | 2.5 distance units/second |

The helper divides by the original normalizer's respective axis caps 72/59 and
trigger cap 150. It adds no hidden dead zone. Equal triggers cancel. Camera
bounds match existing preview controls: pan `[-5,5]`, pitch `[-15000,15000]`,
distance `[1.35,12]`, and yaw wrapped into `[0,65536)`. A finite yaw is reduced
before addition so extreme finite input cannot overflow. Reset uses the existing
view values: yaw 3500, pitch -4500, zero pan and distance 3.2.

## Headless camera/render verification

`--controller-camera-self-test --collision <CL>` runs an authored integration
check in a headless 320x320 D3D11 WARP target. The CTest fixture supplies an
authored collision resource; no original asset or physical controller is needed.
The mode cannot be combined with `--controller`, another self-test or another
resource mode. It never calls `PollSlot`.

```text
HeroesPortHost.exe --controller-camera-self-test --collision build/managed-win32/synthetic-collision.cl --report local-controller-test.json --capture local-controller-test.bmp
```

The test renders a stationary baseline, maps authored raw Windows snapshots,
executes the original normalizer once, and passes the result through the same
application camera transfer and draw functions used by interactive previews.
Independent scalar expectations check pan, yaw, pitch and trigger zoom before
the changed view is rendered. Disconnected and inactive inputs must preserve
the camera and clear edge history. A released status followed by a B press must
restore the stationary default view; the third GPU readback must match the
baseline byte for byte. The baseline must contain visible geometry, and the
changed view must differ from it.

An optional BMP capture contains the **changed view**. The report is collected
after the reset render, so its `camera_*` fields describe the **final reset
view**. `frames` is three, `colored_pixels` counts baseline non-background pixels,
and `changed_pixels` compares baseline and changed RGB values, with a
per-channel difference greater than three treated as a difference. The same
threshold distinguishes baseline pixels from the background. Captures and
reports stay in ignored local build paths.

## Verification recorded 22 November 2026

The integrated Win32 Release build passed all **34 CTest groups**. A targeted
Debug run passed all **four groups** for the collision fixture, controller
helper, controller options and controller camera GPU check. This is a full
Release suite and targeted Debug coverage; a full Debug suite is not claimed.
The integrated targets use `/W4 /WX /permissive- /fp:precise /utf-8`.

Both Release and Debug passed **107 authored helper checks**, covering
independent field effects and sign/rate expectations, elapsed-time partitioning
within the cap, long-frame capping, camera bounds/yaw wrapping, zero-time button
edges, held/released actions, reset priority, manual-rotation priority,
focus/error/reconnect gating, every nonfinite camera field, invalid time,
fabricated out-of-range normalized components, ignored fields and input
immutability. These checks consume authored normalized records. Original
normalizer/mapping tests remain separate.

Both configurations passed **27 option/integration checks**. Malformed,
missing and duplicate controller selections and incompatible self-test/resource
combinations fail promptly. An authored collision preview runs two hidden WARP
frames with default-off and each of the four selected slots; each hidden run
retains neutral camera values, and the fixture hash is unchanged. Hidden runs
require no foreground focus or connected hardware. They verify option wiring,
rendering and neutral gating.

The integrated Release and Debug controller camera reports both passed with
**three frames, 17,892 baseline colored pixels and 18,493 changed pixels**. Both
confirmed a byte-exact reset readback. The local reports are
`build/managed-win32/controller-camera-Release-self-test.json` and
`build/managed-win32/controller-camera-Debug-self-test.json`.

Before integration, an isolated probe at
`C:\Users\dinar\Documents\Codex\controller-preview-probe` compiled and
linked the staged helper and full host in Win32 Release and Debug using MSVC
19.52.37029.0 and Windows SDK 10.0.26100.0. Missing Debug dependencies were rebuilt
from unchanged production sources with matching runtime settings. Those probe
results are historical preparation; the integrated results above are the
current acceptance evidence.

No physical controller navigation session or actual focus-message sequence
under connected-device input was exercised by these authored checks. Source
review verifies that the live path gates polling on foreground focus and uses
the shared camera adapter, while the headless test verifies the authored
mapping/normalization/camera/render join. These results do not establish player
control, original camera behavior, GameCube runtime parity or retail
compatibility. This remains a host resource-preview feature.

Only authored source, tests and documentation belong in commits. Original
assets, decoded pixels, render captures, raw input recordings and local reports
remain outside commits. The separate installed game and co-op workspace are
not part of this feature.

## Integrated CMake targets

`heroes_preview_input` builds the pure helper. `preview_input_tests` links that
helper, and `HeroesPortHost` links both `heroes_preview_input` and the existing
`heroes_xinput` target. Both helper targets participate in the project's strict
compiler-option/definition loop. The existing XInput target supplies the genuine
Windows import-library and original-normalizer dependencies. There are no new
upstream source pins: these are authored host controls using the already pinned
normalizer API.

The registered groups are `preview_controller_execution`,
`preview_controller_options` and `d3d11_controller_camera`. The latter two
require `collision_fixture`, produced by `collision_decode_execution`.

```text
ctest --test-dir build/managed-win32 -C Release --output-on-failure
ctest --test-dir build/managed-win32 -C Debug -R "preview_controller_|d3d11_controller_camera" --output-on-failure
```

The second command automatically includes the collision fixture group. All
self-tests, including the new camera test, execute without controller polling.
