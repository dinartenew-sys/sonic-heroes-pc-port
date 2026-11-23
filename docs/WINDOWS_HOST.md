# Windows host bring-up

This native Windows host displays diagnostic geometry, a decoded GameCube
texture, supported static DFF models, an authored multiobject scene, or a
standard BSP world chunk through
Direct3D 11. It does not boot Sonic Heroes
gameplay or menus, and does not replace the separate PC co-op installation.

The host compiles and calls reconstructed `upstream/src/game/matrix.cpp` through
the typed host math bridge. Each frame uses `UnitMatrix`, `RotateY`, `RotateX`
and `CalcPoints` to transform eight original diagnostic cube vertices. New
Windows-only code projects those points through a simple diagnostic camera and
draws a colored, depth-tested cube with Direct3D 11. This remains the default
mode, requiring no game assets. Its camera and shaders do not claim to reproduce
the game's camera or GX behavior.

Texture mode calls the bounded `port::texture` decoder for an explicit TXD and
texture index, uploads its base image as `R8G8B8A8_UNORM`, and draws a point-sampled
quad. It composites straight alpha over an eight-pixel checkerboard. The window
preserves image aspect ratio with letterboxing; no original texture file is
changed. This shows actual decoded image data, not a complete GX/RenderWare
material or the original game's filtering, mipmapping, gamma and camera pipeline.

Model mode calls the bounded `port::model` reader for an explicit DFF. The
reader supplies world-space positions with atomic frame transforms already
applied, triangle ranges, UVs, prelit colors and material records. Named textures
must resolve exactly in the explicitly supplied `--model-textures` dictionary;
missing or unsupported referenced textures cause failure. An untextured material
uses an authored white sample multiplied by its color, not a replacement for a
missing named texture.

The renderer normalizes the model around its bounds, applies reconstructed
matrix rotations, and projects with a new host perspective camera. Homogeneous
clip positions retain perspective-correct UV interpolation. Indexed triangles
use a depth target and disable backface culling so unknown winding conventions
do not silently remove the first supported object. Material and prelit colors
multiply sampled RGBA. The basic host alpha test/blend and depth-write behavior
do not reproduce the original game's transparency sorting, lighting or plugins.
No normals, skinning, morph animation or native GX geometry are rendered here.

Model samplers honor the material's wrap/mirror/clamp/border U/V modes, with
nearest filtering for mode 1 and linear base-level filtering otherwise. Mip
filter modes still display only the decoded base image. This limited preview
does not claim the complete original sampler/material pipeline.

Scene mode reads an explicit authored preview manifest through `port::scene`.
Each object names a DFF and its texture dictionary, plus a uniform scale,
X/Y/Z rotation and translation. These transforms apply after the DFF's own
frame hierarchy. The host merges positions, indices and material ranges, then
fits the combined bounds once; it never centers or scales the objects
individually. Original relative placement is therefore retained when authored
transforms are identities. This manifest is not the game's stage/SET format.

World mode calls `port::world::DecodeWorldFile` for an explicit standard BSP
resource, binds named materials from `--world-textures`, and renders flattened
leaf geometry through the shared indexed/depth-tested path. Serialized world
positions remain unchanged in the decoded model; only the final preview fit
and camera normalize them for display. Plane/leaf/material counts, world flags
and inverse-origin metadata are reported. The origin metadata is exposed rather
than silently treated as an extra transform.

This is one supported static world resource, not a level boot. The renderer
draws decoded geometry without original BSP visibility traversal, stage
streaming, collision, triggers, gameplay, lighting or object placement. Native
GX world sectors remain outside the supported reader boundary.

## Build contract

- Native Windows executable with `wWinMain`, C++17, initially Win32/x86.
- Include `host/include` and `upstream/include`.
- Link the host with `heroes_math`, `heroes_models`, `heroes_scenes`, the world reader and
  `heroes_textures`; the latter uses the
  unchanged reconstructed chunk units through `heroes_resources`.
- Link `d3d11`, `dxgi`, `d3dcompiler` and `shell32`, plus ordinary Win32 libraries.
- The current shaders target shader model 4.0; device creation accepts feature
  levels 11.0, 10.1 or 10.0. Interactive hardware-device creation falls back to
  Windows WARP if no supported hardware device can be created.

## Running

Default launch creates a resizable window. Minimize pauses drawing and waits for
window messages. Close or Escape exits normally. Texture mode reads only the
explicit supplied TXD. The host does not write co-op files, change installed
wrappers or load `Tsonic_win.exe`.

```text
HeroesPortHost.exe
HeroesPortHost.exe --warp --frames 120 --report host-report.json
HeroesPortHost.exe --self-test --report gpu-test.json --capture gpu-test.bmp
HeroesPortHost.exe --texture private-copy.txd --texture-index 0
HeroesPortHost.exe --texture private-copy.txd --frames 120 --report texture.json --capture texture.bmp
HeroesPortHost.exe --texture-self-test --texture private-copy.txd --report texture-test.json --capture texture-test.bmp
HeroesPortHost.exe --model private-copy.dff --model-textures private-copy.txd
HeroesPortHost.exe --model-self-test --model private-copy.dff --model-textures private-copy.txd --report model-test.json --capture model-test.bmp
HeroesPortHost.exe --scene authored-preview.scene
HeroesPortHost.exe --scene-self-test --scene authored-preview.scene --report scene-test.json --capture scene-test.bmp
HeroesPortHost.exe --world private-world.bsp --world-textures private-copy.txd
HeroesPortHost.exe --world-self-test --world private-world.bsp --world-textures private-copy.txd --report world-test.json --capture world-test.bmp
```

`--self-test` creates a headless WARP device and a 128x128 RGBA render target.
It renders the actual reconstructed matrix path at two rotations, copies each
GPU target into staging memory, and checks for both a visible cube and changed
pixels. A passing check therefore requires a functioning shader, geometry,
matrix adapter, draw and readback path; clearing a screen is insufficient.
No window, message box or interactive input is used for this mode. Failure
returns a nonzero process exit code.

`--texture-self-test` requires `--texture` and creates a headless WARP target at
the decoded image's native dimensions. It checks every uploaded RGBA byte by
reading the actual GPU resource, including source alpha. It then draws the quad
and reads back every composited pixel, comparing against separate CPU alpha
arithmetic over the checkerboard. RGB may differ by at most one UNORM step;
output alpha must be 255. At least one source texel must be nontransparent, so
an entirely invisible asset cannot establish a successful display test. Failure
returns nonzero. This test verifies the Windows upload, sampling and display
path; decoder correctness needs its own independent evidence.

`--model-self-test` renders into a 320x320 WARP target. It reads back every
uploaded material texture and compares all RGBA bytes with the decoder output.
It then draws the model at two orientations and draws the first orientation
again with forced-white texture bindings. Readback must show visible geometry,
changed pixels at the second angle, and pixels affected by the actual textures.
The white-binding check is an explicit test comparison, never a runtime fallback
for a missing material. A textured-model test requires at least one named texture.
The capture is the first textured view; counters report the three-frame check.

`--scene-self-test` extends the static model checks to a combined scene. It
requires at least two declared objects, performs the same two-view and texture
contribution tests, then omits each object's mesh ranges at both views. The
report records the larger number of changed pixels for each object. At least
two objects must visibly affect those renders. An object's zero contribution
can mean it is occluded or outside those views; the host does not fabricate
visibility by moving it. Scene depth testing uses the same depth target as the
single-model path.

`--world-self-test` uses the same three-frame geometry/texture contribution
check as the static model test: two orientations plus a forced-white texture
comparison at the first orientation. Every uploaded material texture is read
back and checked exactly. World-sector decoding, plane-tree structure and
material indexing require their own parser/reference validation; a successful
draw is not independent proof of those structures.

Cube, texture, model, scene and world self-tests are separate modes. `--texture-index` defaults to
zero and selects another texture in the dictionary when supplied. Only the
base mip is displayed. Unsupported or malformed inputs fail through the
decoder rather than substituting a dummy image.

`--model` also works interactively with `--frames`, `--warp`, report and capture
options. The model rotates around its fitted center. It is a static mesh viewer,
not an original stage camera or running game object. Renderer budgets cap
material count at 4,096 and decoded material image storage at 128 MiB; model and
texture readers enforce their own input/geometry limits before rendering.

Scene and world previews start stationary. With the viewer focused, arrow keys orbit,
W/A/S/D pan, Q/E move nearer/farther, R resets the camera, and Space toggles
automatic rotation. Manual navigation pauses automatic rotation. These are
bounded host preview controls; they do not control the separate game/co-op
windows. Scene, world and model input is handled by their own window messages.
The previous single-model preview still starts with automatic rotation.

Combined scenes have aggregate limits of one million vertices, one million
triangles, 4,096 materials, 65,536 mesh ranges and 128 MiB of assigned texture
pixels. The scene loader separately limits manifest bytes and object count.
Self-tests use fixed camera settings and do not depend on keyboard input.

`--report <path>` writes a JSON result containing the selected adapter, feature
level, software-rendering flag, dimensions, frame count, checked pixel counts,
checks and any error. Texture mode adds its internal name, GX format, native
dimensions, compared/mismatched pixel counts and transparent source-pixel count.
The comparison counters apply to the native-size texture self-test; they remain
zero for an ordinary interactive run. Cube colored/changed counters apply to
the cube self-test.

Model reports add vertex/triangle/mesh and original frame/geometry/atomic counts,
textured-material count, resolved texture names and verified GPU upload bytes.
Shared immutable image payloads are uploaded and verified once per renderer.
`unique_texture_uploads` counts those payloads and `texture_bindings` counts
material bindings; their sampler settings remain independent. The 128 MiB image
budget now applies to unique RGBA bytes. See IMAGE_POOL.md for historical-counter
semantics and exact-payload deduplication checks.
In model self-test, colored/changed counters describe geometry coverage and
rotation; `texture_effect_pixels` describes the real-versus-white comparison.
Those rendering counters remain zero in an ordinary bounded window run.

Scene reports add declared object names/count and per-object visible
contribution counts for the self-test. Source frame/geometry/atomic counts are
summed across instances, not deduplicated source files. Camera pitch, pan and
distance are recorded for ordinary preview runs. Original asset and manifest
aliases are protected from output overwrites.
Version2 manifests accept explicit portable/native world resources as well as
models. `scene_models`, `scene_worlds` and `scene_native_worlds` identify the
selected source kinds. These counts describe the authored collection; they do
not imply original stage resource selection or SET object instantiation.

World reports add leaf/plane/material counts, world flags and inverse-origin
metadata. DFF frame/atomic counts remain zero for a world resource. The ordinary
geometry and texture counters retain their shared meanings; preview fitting
does not mutate decoded source coordinates.

Add `--native` to `--world` or `--world-self-test` for the supported GameCube
native GX subset. It is an explicit selection, with no fallback that guesses
another layout. Reports set `native_world` accordingly. Indexed native POS,
RGBA and UV arrays expand into the same static host geometry path; the preview
uses no original sector visibility or GX effects. Both sides are drawn, so
these images do not establish original culling/front-face behavior.

`--capture <path>` writes a 32-bit top-down BMP from actual GPU readback. In cube
self-test mode this is the second rotation; texture self-test captures the
native-size checkerboard composite. Bounded previews with `--frames` capture
the final reported frame; unbounded interactive previews capture the first.
Readback happens before `Present` because discard-swap-chain
contents after presentation are not guaranteed. Parent output directories are
created as needed. Reports require `.json`, captures `.bmp`, and output aliases
of supplied TXD/DFF/BSP resources are rejected. Captures and reports belong in ignored
build/output paths; captures contain original image data and must stay local.

`--collision <CL>` selects a separate collision triangle diagnostic with no
texture dictionary. `--collision-self-test` verifies visible/rotated geometry
and the four-byte white material upload; it does not require a texture-effect
pixel change because its material is already white. Existing textured tests
retain that requirement. Collision reports distinguish serialized position and
polygon/node/reference counts from the expanded rendering corners. See
COLLISION_PREVIEW.md for flags, evidence and the original-physics boundary.

## Scope of evidence

The cube test establishes that this host can execute one reconstructed math
component and render its output through a modern Windows API. Texture mode
adds actual resource image display and a byte/pixel check of the Windows GPU
path. Separate decoder and reference checks establish their own contracts.
Model mode adds static textured geometry display and contribution checks using
its declared host camera and material behavior.
Scene mode adds authored instance placement and shared-depth rendering of
multiple supported objects; it does not load an original game world or SET file.
World mode adds supported static standard-sector and native GX world display, without the
original world engine, full stage streaming or gameplay simulation.
These checks do not establish a matching GameCube source build, console runtime
or full appearance parity, RenderWare/GX materials, animation, input, audio,
stage modules or playable gameplay. The user's reference input hashes have been
validated independently; Windows assets have not been assumed interchangeable
with the GameCube version.
