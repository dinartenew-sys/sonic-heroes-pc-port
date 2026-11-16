# Initial portability audit

Reference: `Jovinull/sonicheroes` commit
`2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`, inspected 16 November 2026.
Upstream remains read-only. The existing Windows/co-op installation was not
changed by this project.

## Evidence available

**VERIFIED:** the checkout is clean and contains the configured public sources.
`tools/project.py:add_unit` uses an extracted original object when a unit is not
configured/completed. Consequently the upstream game's matching final artifact
hashes do not prove a completely reconstructed, independently buildable game.

**UNAVAILABLE:** local GameCube reference build, objdiff report, retail runtime
comparison and artifact hashes. The user has only the Windows PC game; no
`G9SE8P` original input exists in this checkout. The read-only upstream doctor
also reported missing reference toolchain/build dependencies. Host validation
does not change that result.

## Boundaries found in source

| Boundary | Evidence | Porting consequence |
| --- | --- | --- |
| Platform startup | `src/game/main.c`: OS/DVD/VI/GX/PAD initialization and RenderWare dispatcher | Replace with explicit Windows services; compiling the entry point alone cannot boot gameplay. |
| Game mode loop | `src/game/main/main.cpp`: MAIN, modules, CARD/DVD and RenderWare plugins | Requires actual module/resource implementations before menu boot. |
| RenderWare GameCube backend | `rw_gcn_core.c`, `rw_gcn_render.c`, `rw_gcn_raster.c`, `rw_gcn_allinone.c` | GX calls, display lists and inferred pointer types require a real renderer/resource bridge. dgVoodoo for the Windows DX8 game does not implement GX here. |
| PowerPC runtime | `src/dolphin/base/PPCArch.c`, `src/dolphin/gx/GXTransform.c`, `src/Runtime.PPCEABI.H/runtime.c` | PPC instructions, paired singles, cache/register and GPU FIFO operations cannot execute as native x86. |
| Pointer width | `src/game/expasm.cpp`: pointers converted through u32 in backreferences | Direct x64 compilation is unsafe; port offset arithmetic and bounds deliberately. |
| Endian/resource handling | `src/game/Endian.cpp` and chunk readers | Distinguish serialized platform endian from host memory; no blanket swapping. |

## First selected unit

**VERIFIED source scope:** `src/game/matrix.cpp` contains sixteen reconstructed
game matrix functions using scalar 64-byte `RwMatrixTag` values. It is compiled
unchanged into this Windows target, with the pinned upstream header/types.

The six external math/trig helpers and camera-global dependency are supplied
by an explicitly identified host bridge. Expected host behavior can be tested
mathematically; exact retail numeric equivalence remains **UNKNOWN** without
original-input/runtime comparison. See MATRIX_PORT.md.

The diagnostic graphics host exercises these transforms in native D3D11. It
contains authored test geometry, not Sonic Heroes assets or a gameplay scene.

## Next decision

Choose and validate a lawful resource input path: GameCube reference data if
available later, or separately investigated conversions/readers for the user's
PC files. Interchangeability is **UNKNOWN**. Then map the renderer, platform
services and outstanding module dependencies before attempting game boot.

Public references: [upstream project](https://github.com/Jovinull/sonicheroes),
[upstream FAQ](https://jovinull.github.io/sonicheroes/about/),
[Microsoft WARP device documentation](https://learn.microsoft.com/en-us/windows/win32/direct3d11/overviews-direct3d-11-devices-create-warp).
