# Original collision query execution readiness

Audit date: 2026-11-18. This is a read-only source audit for the milestone after
the static collision reader/preview. No query implementation, compile/link
probe, original gameplay execution or new parity result was produced here.

## Recommended next boundary

Execute the two unchanged segment-to-triangle functions in the complete pinned
`src/game/calc_colli.cpp` translation unit before attempting the complete
`OCTREE` queries. The useful entry points are `clDetectLS2T` and `clDetectLSY2T`.
Their reachable arithmetic is self-contained: each calls one same-unit static
intersection helper and reads the same-unit constant `1.0f`. They need no
allocator, engine instance, tree relocation, surface predicate or player state.

This is a concrete small execution candidate, not an already linked Windows
component. The literal CodeWarrior section syntax and the full translation
unit's two other external dependencies must be handled honestly. A proposed
`/Gy` plus `/OPT:REF` build must first demonstrate that the unused external
references disappear, without dummy definitions. Until then, whole-unit link
selection is a hypothesis. The current host math bridge does not resolve them.

The eventual user-facing claim should identify the component: execution of
reconstructed original segment/triangle arithmetic with authored expectations.
A host loop testing every decoded polygon would still be a host query policy;
it would not execute original tree traversal, original surface selection,
moving-sphere response or player physics.

## Source and evidence

The reference pin is `Jovinull/sonicheroes` commit
`c1a87472d74ce6a82051d9340e4c4f1e32276c53`, already established by the project.
Files were read directly under the local ignored `upstream/` checkout. Git
repository commands were denied in this audit's filesystem context, so current
HEAD/clean-state verification remains the integration owner's separate check.
The normalized octree blob hashes below agree with
[COLLISION_READINESS.md](COLLISION_READINESS.md).

Line references in this report refer to the pinned files. Primary entry points:

| Pinned source | Source line | Original symbol address | Reachable dependency |
| --- | ---: | --- | --- |
| `src/game/calc_colli.cpp` | 314 | `clDetectLS2T`, `0x800d1ce0` | Static `clIntersectTriangle` at line 255; same-unit `lbl_8042DFD8` |
| `src/game/calc_colli.cpp` | 337 | `clDetectLSY2T`, `0x800d1c04` | Static `clIntersectTriangleY` at line 284; same-unit `lbl_8042DFD8` |
| `src/game/octreeColli.cpp` | 138 | `DetectLineCollisionWithPolygons`, `0x80056440` | Tree lookup/neighbor traversal, polygon flags, predicate, encoded-name line helper |
| `src/game/octreeColli.cpp` | 216 | `DetectAxisYCollisionWithPolygons`, `0x80055ef4` | Same tree/flag dependencies, `AxisY`, encoded-name Y helper |

Addresses are identifiers from `config/G9SE8P/symbols.txt`, not callable Windows
addresses. The [triangle source](https://github.com/Jovinull/sonicheroes/blob/c1a87472d74ce6a82051d9340e4c4f1e32276c53/src/game/calc_colli.cpp#L255),
[tree query source](https://github.com/Jovinull/sonicheroes/blob/c1a87472d74ce6a82051d9340e4c4f1e32276c53/src/game/octreeColli.cpp#L138),
and [native structures](https://github.com/Jovinull/sonicheroes/blob/c1a87472d74ce6a82051d9340e4c4f1e32276c53/include/game/octree.h#L5)
are the relevant public reference boundaries.

## Primitive ABI and observable contract

Both primitive definitions have C++ linkage and this signature:

```cpp
s32 clDetectLS2T(const RwV3d* position, const RwV3d* displacement,
                RwV3d* triangle, RwV3d* answer, u32* bits);
s32 clDetectLSY2T(const RwV3d* position, const RwV3d* displacement,
                 RwV3d* triangle, RwV3d* answer, u32* bits);
```

`RwV3d` is exactly three `f32` fields, X/Y/Z, with expected size 12 and alignment
4. `types.h` defines `f32=float`, `f64=double`, `s32=signed int`,
`u32=unsigned int`, and 16-bit signed/unsigned short aliases. A Win32 bridge must
assert these sizes and IEEE-754 float representation. Use a caller-owned array
of three native `RwV3d` values and separate nonnull output storage. Although the
triangle parameter is mutable in the ABI, these two functions read its values.

Compile the original source as a separate translation unit: it defines its own
`RwV3d`. Do not textually include it with `matrix.h` or `octree.h`, which also
define that name. A small declaration bridge can use the identical native type
and forward from a checked public host type. Keep upstream headers isolated
from Windows headers; `types.h` defines `NULL`, `TRUE`, `FALSE` and `BOOL`.

The source establishes these behaviors for ordinary finite arithmetic:

- `displacement` is the complete segment vector; accepted parameter `t` is
  inclusive in `[0,1]`. It is not a normalized direction plus a separate length.
- The intersection is one-sided. `det < 0.0001` rejects, without an absolute
  value, so reversing triangle winding changes accepted approach direction.
  The unsuffixed threshold is a double literal. Barycentric edges/vertices are
  inclusive through the `u`, `v` and `u+v` comparisons.
- Ordinary rejection writes `bits=0x80` and leaves `answer` untouched. A hit
  writes the contact, sets `bits=1` and returns one. `bits` must be nonnull.
- A geometrically valid intersection with `answer==nullptr` returns zero and
  leaves `bits` unchanged. A checked host interface should always supply both
  outputs, rather than offering this as a Boolean-only test.
- The Y-specific helper uses only `displacement.y`, returning X/Z from the
  starting position. Require exactly zero X/Z displacement in its checked
  wrapper; do not silently accept a general segment there.
- Nonfinite values are not rejected in the original functions. Validate inputs
  before calling them, and bound magnitudes or reject nonfinite intermediates
  and results in the surrounding host contract. Finite serialized coordinates
  alone do not prevent subtraction/cross-product overflow.

The primitive call graph is:

```text
checked host segment API
  -> C++ clDetectLS2T
       -> static clIntersectTriangle
            -> local Subtract/Cross/Dot arithmetic
       -> same-unit lbl_8042DFD8 = 1.0f
  -> C++ clDetectLSY2T
       -> static clIntersectTriangleY
            -> local Subtract/Cross/Dot arithmetic
       -> same-unit lbl_8042DFD8 = 1.0f
```

There are no serialized pointers or byte-order-sensitive word overlays in this
reachable line arithmetic. Supply native floats after the existing explicit
big-endian decoding, preserving stored vertex order. `/fp:precise` is the
appropriate starting host contract; the pinned GC build disables floating
contraction. x86 rounding, excess precision, denormals and edge thresholds
still need evidence before numerical equivalence is claimed. The source's
`VectorComponents` pointer views are an explicit reconstruction aid and include
cross-type stores; host compiler aliasing behavior is another validation limit.

## Compiling the whole triangle translation unit honestly

`calc_colli.cpp:8–9,511–512` contains literal
`__declspec(section ".sdata2")`, rather than the portable `DECL_SECT` macro.
MSVC does not accept that CodeWarrior spelling as its normal section-placement
syntax. A future compile can keep the pinned file unchanged with a narrowly
scoped forced-include compatibility header that suppresses this decoration in
this translation unit only. It must not globally erase Windows/CRT declaration
attributes or imply equivalent section layout.

The complete translation unit additionally references exactly two external
functions, neither called by the selected line paths:

| External | Why it exists | Honest resolution options |
| --- | --- | --- |
| `extern "C" f64 __fabs(f64)` | Other geometric utilities, including coefficient and coplanar tests | Genuine typed host absolute-value adapter, or proven removal with unused functions |
| `extern "C" f32 fn_801991B4(RwV3d*)` | `clDetectS2T` push-vector magnitude at line 244 | Genuine typed host Euclidean-length adapter with explicit limits, or proven removal with unused sphere function |

Neither a constant return nor an always-successful placeholder is acceptable.
Real host math adapters would be an honest supported boundary, but host
Euclidean length is not evidence for the original table-driven square root.
If they are linked to resolve the whole unit, document that the segment tests
do not execute them and do not thereby validate sphere collision.

Importing the original length implementation is not a free alternative:

```text
fn_801991B4.cpp (vector length)
  -> fn_801991F4.cpp
       -> rw_engine.h::RW_SQRT_SPLIT
            -> RW_SQRT_TABLE
                 -> lbl_8042C9A4 + lbl_8042C990.globalsOffset
```

Those are real engine/table dependencies. `fn_801990E0.cpp` additionally uses
the reciprocal table through `fn_80199248`, the zero constant, and engine error
services `fn_8019408C`/`fn_80193FE8`. No initialized tables or error subsystem
should be invented merely to make these symbols resolve.

For the link-selection route, require a clean Win32 probe that compiles the
complete unchanged source with the scoped syntax accommodation, enables `/Gy`,
links only calls to the two segment functions with `/OPT:REF`, and supplies no
definitions of the two externals. Record the compiler/link commands, exit
status and `dumpbin`/map evidence of retained and discarded functions. A
successful release link alone must not be generalized to debug/no-reference-
elimination builds. The eventual supported build configuration must be tested.
This proof has not been run in this source audit.

## Why the complete tree query is a later boundary

Both original tree methods first clear mutable polygon flags, find the starting
leaf, fetch each node's compact polygon IDs, apply the optional predicate, load
three positions, run a broad reach test, and call their line helper. Hits shorten
the segment. They mark processed polygons and may suppress neighboring polygons
using helper result bits. They stop after a hit-containing node, otherwise
following neighbor nodes. These policies differ materially from a host loop over
every polygon.

Their exact reachable support is `ClearPolygonFlagAll`,
`GetPolygonNoInTheNode`, `CheckPolygonFlag`, `SetPolygonFlag`,
`SetNeighborPolygonFlags` and `GetNextNeighborNode` in `octreeColli.cpp`, plus
`GetNodeFromPosition` and `GetCenterPosition` in `octree.cpp`. The AxisY method
also reads `AxisY`. The line methods themselves do not allocate, but obtaining a
correct live `OCTREE` requires real buffers, initialization and ownership.

Important blockers before calling these unchanged methods:

1. `octreeColli.cpp:95–98` declares external C symbols whose names contain the
   CodeWarrior encodings `clDetectLS2T__FPC5RwV3dPC5RwV3dP5RwV3dP5RwV3dPUi`
   and `clDetectLSY2T__FPC5RwV3dPC5RwV3dP5RwV3dP5RwV3dPUi`. They are not the
   native C++ symbols emitted by MSVC for `calc_colli.cpp`. Typed forwarders are
   required. Their triangle pointer declaration is `const RwV3d*`, while the
   actual C++ definitions take mutable `RwV3d*`; caller-owned scratch triangles
   avoid casting away a genuinely immutable input. The ordinary Win32 C and
   member calling conventions must remain consistent across the bridge.
2. `AxisY` is declared C-linkage mutable data in `octreeColli.cpp:94`, whereas
   the existing reconstructed matrix source defines a C++-linkage const vector.
   Its value is `(0,1,0)`, but matching the spelling does not resolve the ABI or
   linkage difference. Do not assume linking the current math library fixes it.
3. `GetNextNeighborNode:279–348` declares an uninitialized `f32 by` and writes
   it to `boundary->y`. Its source explicitly says the retail code stores an
   uninitialized floating register and traversal uses only X/Z. Both query
   methods pass a nonnull boundary pointer. A neighbor-crossing query therefore
   reaches an indeterminate float read in this C++ reconstruction; ignoring the
   boundary afterwards does not make that a defined C++ execution. This needs
   an explicit supported compatibility decision before general tree execution.
4. `ONODE.polyIndex` is a native 32-bit pointer that doubles as an inline packed
   word for one/two references. Rebuild native records from decoded values;
   never overlay the big-endian resource bytes. For one/two references retain
   the numeric bit pattern used by the original masks; for three or more use
   real native-endian `u16` storage with a valid lifetime. Pointer/integer
   conversion behavior must be checked on the selected x86 compiler.
5. `octree.cpp` asserts `sizeof(OCTREE)==0x18c`, `ONODE==0x20`, header `0x28`
   and contact-list node `0x30`. `POLYDATA` is `0x20`. These are 32-bit native
   ABI contracts, not file-serialization permissions. Preserve field offsets,
   unsigned indices and array lifetimes. An x64 build is outside this boundary.
6. The constructor uses `lbl_8042C9A4` as an allocator object with function
   pointers at `0x134`, `0x138` and `0x140`. It masks the low twelve bits of the
   root-length float representation, initializes a 16-entry depth array and
   allocates zeroed flag buffers. The destructor releases `packedOctreeData`
   and flag buffers. A future bridge must implement real checked allocation,
   arena/header ownership and cleanup, including partial constructor failures;
   vectors' storage must not be handed to that destructor as an owned allocation.
7. Flag routines form masks with signed `1 << bit`, including bit 31, and
   combine them with `u32` buffers. Verify the selected compiler's 32-bit
   sign-bit conversion behavior rather than silently widening these expressions.
   Polygon/node flag arrays and their block masks are mutable, so concurrent
   queries on one instance also require serialization.
8. The complete octree collision unit references sphere/moving helpers,
   normalization, distance, list methods, allocation and `__fabs`, even when
   callers want only line methods. Its explicit `operator new(unsigned long)`
   declaration also needs an MSVC `size_t` compatibility check; equal width
   does not establish identical C++ parameter type. Do not assume linker
   elimination solves source compilation, or that unresolved unused services
   can be filled with successful dummies.

`GetNodeFromPosition` selects a leaf by X/Z comparisons without an outside-root
rejection. The neighbor traversal treats node-neighbor zero as an end condition.
These observations must remain distinct from the general reader's range
validation. Header depth and deepest stored node remain separate parameters;
the main file does not make them equal. No additional format rejection should
be invented to force this runtime reconstruction to fit.

## Matching evidence and unsupported moving behavior

`configure.py:1267–1268` marks both octree units `Matching`, while their source
comments describe inferred unit boundaries and native reconstruction.
`configure.py:3350` also marks `calc_colli.cpp` `Matching`. The narrower upstream
[constant-order report](https://github.com/Jovinull/sonicheroes/blob/c1a87472d74ce6a82051d9340e4c4f1e32276c53/docs/calc-colli-constant-order.md)
says all eight instruction bodies match but compiler-owned scalar constants
require a guarded object-pool permutation. The original source/compiler detail
behind that pool order is unknown. The GC build rule runs
`tools/fix_calc_colli_pool.py`; it is not a source-only complete-pool match claim
and must not be applied to a Windows COFF object.

The moving collision source is not a universal replacement for later physics.
It uses CodeWarrior pragmas, section syntax, `__frsqrte`, table reciprocal square
root and engine state. In particular, `calc_movcolli.cpp:1236–1242` deliberately
implements `clDetectMS2P_` as `CL_MOVING_NONE`, with a comment saying this is the
GameCube implementation and that the other platform body must not be imported.
That source observation is not permission to author successful no-collision
stubs for missing host dependencies. Player response, moving geometry, surface
predicates and object registration remain unsupported after the proposed
segment/triangle milestone.

## Verification gate for the next implementation

First prove compilation, linkage and actual invocation of the pinned primitive
source, with the compatibility layer and any host math dependencies identified
in the report. Authored cases should cover front-side hit, reversed winding,
back-side and parallel miss, zero-area triangle, outside barycentric region,
hits at `t=0/1`, just-outside segment endpoints, sloped triangles, and parity
between the general and Y helper for strictly vertical segments. Verify output
flags and unchanged answer storage on misses. Checked-wrapper rejection of
NaN/infinity, incompatible Y displacement and unsafe magnitudes is separate
from the unchanged original arithmetic tests.

Only after that gate, feed decoded user-owned triangle data to explicitly
labelled host-selected queries and compare against an independent analytical
expectation where possible. A visible preview or agreement with a newly authored
intersection algorithm does not by itself prove original tree behavior. General
OCTREE traversal should wait for the native ownership, ABI, indeterminate-store
and link-dependency decisions above.

## Reproducible source identities

Hashes below are computed after CRLF-to-LF normalization; Git blob SHA-1 uses
the standard `blob <byte-count>\0` prefix. They identify source text rather than
original resource data. Only this authored report is staged by the audit.

| Source | Git blob SHA-1 | Normalized SHA-256 |
| --- | --- | --- |
| `include/types.h` | `a45f3110321da4bf278b407cdd3bbf21cb0d7f5c` | `f4550b373f541bbffb88db060b64e5a0a40ecca79e5090dddff4e3a665febbb9` |
| `include/game/octree.h` | `bfbeada0ced82d4d2d89b8a5bed0214f0f094c87` | `f5778f9ff66eade151d1e0616df5c08fa19a35d3ea14d29415a70167a4548663` |
| `src/game/octree.cpp` | `3a7edf329a28854e96e67e0642fc1c505bb23472` | `37b6dc5c298b0270f63a05e1efcb815d610f87fd7784035574af91585f6578fe` |
| `src/game/octreeColli.cpp` | `3ddb3f111e06c338d2fa7c5df0961ec3477ccd20` | `2173a266493c0ea699450e6254e1e010e1d5bc198e3850d9c162a9c953b7c1ba` |
| `src/game/calc_colli.cpp` | `b5b78dc1498d01356ae350402241437e2ee2f94d` | `5a589e2d90900d50dcd4935dea251528016f93812a0200306e90ff1f5595028e` |
| `src/game/calc_movcolli.cpp` | `c87187a9a13f6bcf902d15e8fa6295846bf13bfd` | `c56c540e0c731b65f36abe01a376bf9262d677d1af2e0867f5728762b29b8b6f` |
| `src/game/fn_801991B4.cpp` | `a743ad51112d8d50199afa6bbeb769a8b01c10cb` | `364b2924b80a2253b99f6137a92d86a5f95c7ea31f74dc683ce4fc33e91b9a71` |
| `src/game/fn_801991F4.cpp` | `560a01d2a322d50a3b730a1d49d5925c07a06d9c` | `6f1138aac3d9bf4c64cb49fb14428b41f31da59399891a51ccc9f365c3a592de` |
| `src/game/fn_801990E0.cpp` | `709863ce8e90f1b01f92dacc2bca292f9fd69afb` | `679a6ccfaa06be2ed9dd69ed6ca4bcc749fc3ec248bef41fcad58616e95c8242` |
| `src/game/fn_80199248.cpp` | `b6ecb016aad76760d866648a9cee02d87d2c61b7` | `62c65665c95c5541ff3cd3f8385717d83d6d69eb323b520a677bd2df8248891c` |
| `docs/calc-colli-constant-order.md` | `8e121d7d8d9a91db3437cd4acd13f14e6cb8f53b` | `b606bc51e9c6f979efc9c9854970eef0a6ef61e24a3282f39e303756fb5dbf43` |
| `tools/fix_calc_colli_pool.py` | `a6afe69a7777165d1081a912ca01c18611861d5a` | `239c504a671c4e0bcd322d1becd55c62eb2d864fb15db62b5fbc604833d96f6c` |
