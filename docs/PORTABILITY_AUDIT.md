# Initial portability audit

Reference: `Jovinull/sonicheroes` commit
`c1a87472d74ce6a82051d9340e4c4f1e32276c53`, inspected 16 November 2026.
Upstream remains read-only. The existing Windows/co-op installation was not
changed by this project.

## Evidence available

**VERIFIED:** the checkout is clean and contains the configured public sources.
`tools/project.py:add_unit` uses an extracted original object when a unit is not
configured/completed. Consequently the upstream game's matching final artifact
hashes do not prove a completely reconstructed, independently buildable game.

**VERIFIED INPUTS, later on 16 November:** the user supplied a North American
revision 0 RVZ. Its decompressed disc SHA-1 matches the known reference, and its
extracted executable plus seventeen configured modules match the pinned input
hashes. Originals remain outside the read-only upstream checkout, under ignored
`orig/G9SE8P/` in the separate port project.

**UNAVAILABLE:** GameCube source build, objdiff report and retail runtime
comparison. The read-only upstream doctor reported missing reference toolchain
and build dependencies. Original-input validation and host execution do not
establish a matching source rebuild.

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

## Second selected component

Three unchanged reconstructed RenderWare chunk units now compile and execute
on Windows with explicit bounded stream, local error and little-endian host
adapters. The actual reference's 213 standalone texture dictionaries and 23
model streams pass top-level header inspection. This does not decode their
payloads or reproduce RenderWare rendering. See RESOURCE_STREAM.md.

## Next decision

The next texture milestone now decodes selected native payloads in new host
code, agrees byte for byte with an independent unchanged Dolphin decoder for
three actual samples, and displays them through DX11. The original full native
texture loader's GX/raster/allocator path is not executed. See TEXTURE_FORMAT.md
and TEXTURE_REFERENCE.md.

The static-model milestone now reads supported standard non-native DFF geometry,
frames and materials in new host code and displays two actual textured propeller
parts. Independent source-data comparisons agree; GPU rotation and texture-effect
checks pass. It does not execute the full original object/plugin loader or cover
native/skinned character geometry. See MODEL_FORMAT.md and MODEL_REFERENCE.md.

Next investigate scene/archive placement, then map platform services and
outstanding dependencies before game boot. Asset interchangeability with the
PC edition remains **UNKNOWN**.

Public references: [upstream project](https://github.com/Jovinull/sonicheroes),
[upstream FAQ](https://jovinull.github.io/sonicheroes/about/),
[Microsoft WARP device documentation](https://learn.microsoft.com/en-us/windows/win32/direct3d11/overviews-direct3d-11-devices-create-warp).
