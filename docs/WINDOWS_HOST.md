# Windows host bring-up

This is the first native Windows rendering diagnostic for the separate port
project. It is not Sonic Heroes gameplay, a menu, a converted GameCube renderer,
or a replacement for the working PC co-op installation.

The host compiles and calls reconstructed `upstream/src/game/matrix.cpp` through
the typed host math bridge. Each frame uses `UnitMatrix`, `RotateY`, `RotateX`
and `CalcPoints` to transform eight original diagnostic cube vertices. New
Windows-only code projects those points through a simple diagnostic camera and
draws a colored, depth-tested cube with Direct3D 11. No game assets are loaded.
The diagnostic camera and shaders do not claim to reproduce game camera or GX
behavior.

## Build contract

- Native Windows executable with `wWinMain`, C++17, initially Win32/x86.
- Include `host/include` and `upstream/include`.
- Compile the host alongside `host/src/math_bridge.cpp` and the unchanged
  `upstream/src/game/matrix.cpp`.
- Link `d3d11`, `dxgi`, `d3dcompiler` and `shell32`, plus ordinary Win32 libraries.
- The current shaders target shader model 4.0; device creation accepts feature
  levels 11.0, 10.1 or 10.0. Interactive hardware-device creation falls back to
  Windows WARP if no supported hardware device can be created.

## Running

Default launch creates a resizable window. Minimize pauses drawing and waits for
window messages. Close or Escape exits normally. It does not write co-op files,
read original game data, change any installed wrapper, or load `Tsonic_win.exe`.

```text
HeroesPortHost.exe
HeroesPortHost.exe --warp --frames 120 --report host-report.json
HeroesPortHost.exe --self-test --report gpu-test.json --capture gpu-test.bmp
```

`--self-test` creates a headless WARP device and a 128x128 RGBA render target.
It renders the actual reconstructed matrix path at two rotations, copies each
GPU target into staging memory, and checks for both a visible cube and changed
pixels. A passing check therefore requires a functioning shader, geometry,
matrix adapter, draw and readback path; clearing a screen is insufficient.
No window, message box or interactive input is used for this mode. Failure
returns a nonzero process exit code.

`--report <path>` writes a JSON result containing the selected adapter, feature
level, software-rendering flag, dimensions, frame count, checked pixel counts,
checks and any error. `--capture <path>` writes a 32-bit top-down BMP from actual
GPU readback. In self-test mode this is the second rotation; in interactive mode
it is the first frame, captured before `Present` because discard-swap-chain
contents after presentation are not guaranteed. Parent output directories are
created as needed. Captures and reports belong in ignored build/output paths.

## Scope of evidence

The headless test establishes that this host can execute one reconstructed math
component and render its output through a modern Windows API. Separate math
tests establish the bridge's known contracts. Neither test verifies the original
GameCube build, floating-point parity with the console, original assets,
RenderWare/GX materials, animation, input, audio, stage modules or playable
gameplay. GameCube reference validation remains unavailable without lawful
G9SE8P inputs. The user's existing Windows assets have not been assumed to be
interchangeable with that version.
