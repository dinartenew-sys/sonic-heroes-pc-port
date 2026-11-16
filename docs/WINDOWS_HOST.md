# Windows host bring-up

This native Windows host displays diagnostic geometry or an explicitly selected
decoded GameCube texture through Direct3D 11. It does not boot Sonic Heroes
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

## Build contract

- Native Windows executable with `wWinMain`, C++17, initially Win32/x86.
- Include `host/include` and `upstream/include`.
- Link the host with `heroes_math` and `heroes_textures`; the latter uses the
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

Cube and texture self-tests are separate modes. `--texture-index` defaults to
zero and selects another texture in the dictionary when supplied. Only the
base mip is displayed. Unsupported or malformed inputs fail through the
decoder rather than substituting a dummy image.

`--report <path>` writes a JSON result containing the selected adapter, feature
level, software-rendering flag, dimensions, frame count, checked pixel counts,
checks and any error. Texture mode adds its internal name, GX format, native
dimensions, compared/mismatched pixel counts and transparent source-pixel count.
The comparison counters apply to the native-size texture self-test; they remain
zero for an ordinary interactive run. Cube colored/changed counters apply to
the cube self-test.

`--capture <path>` writes a 32-bit top-down BMP from actual GPU readback. In cube
self-test mode this is the second rotation; texture self-test captures the
native-size checkerboard composite. Interactive mode captures the first frame,
before `Present` because discard-swap-chain
contents after presentation are not guaranteed. Parent output directories are
created as needed. Reports require `.json`, captures `.bmp`, and output aliases
of the supplied TXD are rejected. Captures and reports belong in ignored
build/output paths; captures contain original image data and must stay local.

## Scope of evidence

The cube test establishes that this host can execute one reconstructed math
component and render its output through a modern Windows API. Texture mode
adds actual resource image display and a byte/pixel check of the Windows GPU
path. Separate decoder and reference checks establish their own contracts.
These checks do not establish a matching GameCube source build, console runtime
or full appearance parity, RenderWare/GX materials, animation, input, audio,
stage modules or playable gameplay. The user's reference input hashes have been
validated independently; Windows assets have not been assumed interchangeable
with the GameCube version.
