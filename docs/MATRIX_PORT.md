# First native host component: matrix operations

Reference snapshot: Jovinull/sonicheroes commit
`2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`, GameCube target `G9SE8P`.

## What actually runs

**VERIFIED by the host tests when built:** `upstream/src/game/matrix.cpp` is
compiled as an unchanged source file into the host project, using the original
`upstream/include/game/matrix.h` and `types.h`. Its sixteen reconstructed APIs
run with typed Windows-compatible dependencies supplied by
`host/src/math_bridge.cpp`.

This is a small real game-code component. It does not boot the game, load a
stage or establish that the complete game can be linked from current source.

## Evidence and explicit host boundary

| Item | Evidence/status |
| --- | --- |
| `RwMatrixTag` | **VERIFIED source layout:** 64 bytes of scalar basis rows, flags, translation and padding; no embedded target pointers. Static size/offset checks apply on the host. |
| Matrix calls and camera layout | **VERIFIED source:** `matrix.cpp` uses six helper symbols and a camera task whose pointer is at offset28h, with its camera view matrix at offset20h. Host storage replaces the original global address. |
| Points versus vectors and in-place use | **CORROBORATED:** reconstructed callers such as `rel/breakable_weight.inc` transform positions in place; `matrix.cpp` separates point and vector helpers. The host supports those calls and overlapping batches using snapshots/direction-aware iteration. |
| Rotation core | **VERIFIED source contract:** `game/fn_80195A74.cpp` normalizes an axis and passes unit axis, one-minus-cosine, sine and combine mode to the unresolved core. The host does not normalize that axis again. |
| Combine order and basis convention | **CORROBORATED API behavior:** public clean-room [librw declarations](https://github.com/aap/librw/blob/master/src/rwbase.h) and [implementation](https://github.com/aap/librw/blob/master/src/base.cpp). Row-vector mode0 replaces, mode1 computes rotation*current, mode2 current*rotation. Host formulas are independently written affine algebra, not imported library code. |
| Integer angles | **CORROBORATED:** reconstructed `miscs.cpp::njInitSinTable` fills65536 sine entries. Host generation retains its `3.141592f` expression, signed angles wrap to16 bits, cosine uses a quarter-turn offset. The unresolved original lookup bodies have not been compared. |
| Actual six helper bodies | **UNKNOWN original runtime details:** their symbols are listed but their bodies are not reconstructed in this snapshot. The host implementations are explicit compatible contracts, not claimed GameCube matches. |
| Floating point | **UNKNOWN GameCube parity:** host `std::sin`, float evaluation and the general affine inverse have not been compared against lawful GameCube inputs/observations. The inverse uses double intermediates and may differ in rounding. |

No retail machine code, game data, extracted assembly or platform SDK binary is
used by these synthetic host tests.

## Host API and safety scope

Include `port/math_bridge.hpp`. It exposes the upstream matrix types/functions,
the six typed C-linkage adapters and these host utilities:

- `Initialize`: initialize the actual upstream matrix stack and a valid default
  host camera view.
- `Current`, `Depth`, `PushIdentity`, `PushCopy`, `Pop`: checked access to the
 64-entry upstream stack. Invalid external pointer state, overflow and underflow
  fail before calling an unchecked upstream push/pop.
- `SetCameraView`: publish a finite host view matrix without touching target
  memory or an installed game process.
- `InvertAffine`: full affine inverse with nonuniform scale, in-place support
  and singular/non-finite rejection that leaves its output unchanged.

The stack remains global and single-threaded, as in the reconstructed module.
Use the checked host stack utilities for new code. Raw upstream push/pop APIs
remain unchanged and unchecked. Likewise, original `njInvertMatrix` ignores the
dependency's failure result; call it only for known nonsingular matrices. Use
`InvertAffine` for checked input. `ProjectScreen` retains the original division
by depth and640/480 scale, so callers must supply a nonzero-depth point.

The transformation helpers assume valid storage for the requested point count;
the host rejects negative counts or absent nonempty inputs, but cannot infer
arbitrary allocation bounds from bare pointers. Rotation takes a unit axis.
Computed composition/inverse matrices conservatively clear unproved fast-path
flags; flag-level retail behavior remains future validation.

## Meaningful checks

`tests/matrix_host_tests.cpp` links the real reconstructed module and covers:

- Identity state and complete64-entry stack with overflow/underflow prevention.
- Batched/scaled/translated points, vectors and current-matrix selection.
- In-place points/vectors, overlapping batches and destination/matrix aliasing.
- Positive90-degree X/Y/Z turns, wrapping integer angles and noncommutative
  pre/post/replace composition, including translation.
- General affine inversion and round trips with rotation/nonuniform scale,
  destination aliasing and rejected singular/non-finite matrices.
- Default, explicit and updated camera projection through the real upstream
  camera accessor and original 640/480 projection behavior.

A passing host test verifies this chosen host contract. It does not verify
original console gameplay, RenderWare/GX parity or rendering an actual asset.
