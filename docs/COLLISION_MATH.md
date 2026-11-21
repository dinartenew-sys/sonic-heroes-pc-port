# Reconstructed segment/triangle arithmetic on Windows

The Win32 collision math bridge executes the unchanged reconstructed
`clDetectLS2T` and `clDetectLSY2T` functions from the pinned public
`src/game/calc_colli.cpp`. Its checked public API accepts a segment and one
triangle. This executes original reconstructed query arithmetic; it does not
execute OCTREE traversal, original surface selection, moving-sphere collision,
player response or gameplay.

## Public contract

Include `port/collision_math.hpp`. `Vector` is `std::array<float,3>` and
`Triangle` is an array of three vectors in stored winding order. No serialized
pointer, engine type or SDK structure crosses this boundary.

```cpp
const port::collision_math::Triangle triangle{{
    {{0, 0, 0}}, {{0, 0, 2}}, {{2, 0, 0}}
}};
const auto query = port::collision_math::SegmentTriangle(
    {{0.5f, 1, 0.5f}}, {{0, -2, 0}}, triangle);
// query.valid_input && query.hit; contact = {0.5f, 0, 0.5f}.
```

`SegmentTriangle(start, delta, triangle)` takes the full displacement from the
start. The endpoint is `start+delta`; the argument is neither an endpoint nor
a normalized direction. `VerticalSegmentTriangle(start, y_delta, triangle)`
supplies an exactly vertical displacement to the original Y-specialized helper.

Every input component must be finite and have absolute value no larger than
`kMaximumComponentMagnitude`, currently `1e10`. This magnitude bound is an
authored host policy, not a recovered game limit. With at most `2e10` coordinate
differences, the original subtraction/cross/dot products remain within finite
float range. Tiny and zero segments/triangles remain valid inputs; the original
helper decides whether they intersect.

| Result | `valid_input` | `hit` | `source_bits` | `contact` |
| --- | --- | --- | --- | --- |
| Original helper hit | true | true | `1` | Computed segment contact |
| Original helper miss | true | false | `0x80` | Starting point, unchanged by the helper |
| Host input rejection | false | false | `0` | Zero-initialized; helper was not called |

`error` is nonempty only for rejected input. Check `valid_input` and `hit` before
using a contact as a collision. The bridge always provides nonnull local answer
and bit output storage, initialized before the original call. It copies all
three positions into local mutable native scratch; public inputs remain
unchanged. No caller storage is reinterpreted as an original struct.

The original functions are one-sided: their determinant check is
`det < 0.0001`, without an absolute value. Reversing winding changes which
approach direction can hit. Barycentric triangle boundaries and segment
parameters `t=0` and `t=1` are inclusive. The threshold is the original
unsuffixed double literal. The Y helper uses only Y displacement and keeps the
start's X/Z, which is why the public vertical function takes a scalar.

## Source integration and real dependencies

`collision_math_bridge.cpp` includes the complete existing pinned source under
the implementation namespace `port::collision_math::original`. The integrated
`heroes_collision_math` CMake target defines `PORT_COLLISION_SOURCE` as the
absolute existing `calc_colli.cpp` path and supplies its sibling upstream
`include` directory. No original source file
is copied or rewritten. The public API uses only standard-library types.

The original file defines its own three-float `RwV3d`. Native size, alignment,
field offsets, scalar widths and IEEE float properties are checked by static
assertions. Its four CodeWarrior `__declspec(section ".sdata2")` decorations
are suppressed by a macro active only around that pinned include. All macro
states, including `NULL`, the upstream type guard and vector helper macros,
are restored afterwards. Windows/CRT headers are included before this scope.
This compatibility accommodation does not reproduce GameCube section layout.

An initial `/W4 /WX` build reported MSVC C4701 for potentially uninitialized
`coliVec` in the unexposed original `clDetectS2T` sphere function. The bridge
suppresses only diagnostic 4701 while compiling the pinned include, then
restores the warning state before authored adapter/wrapper code. It does not
initialize or rewrite the original sphere body, expose it, or treat this build
accommodation as evidence that sphere queries are supported. All authored code
continues to compile with `/W4 /WX`.

The full translation unit references two external math functions in other,
unexposed paths. Both have genuine typed host implementations, renamed only
during the source include to avoid accidental linkage to another subsystem:

- `__fabs(double)` forwards to `std::fabs` as
  `port_collision_math_host_fabs`.
- `fn_801991B4(RwV3d*)` computes Euclidean vector length with `std::sqrt`, using
  double intermediates, as `port_collision_math_host_vector_length`.

The length role is established by the pinned `fn_801991B4.cpp`, which calls
the original table square root on squared vector length. This host adapter
does not execute or reproduce that table implementation. Both adapters are
unexercised by the exposed segment functions: those call only their same-unit
static triangle intersection helper and read the same-unit `1.0f` constant.
No engine globals, allocation callbacks, missing services, successful dummies
or fake SDK structures are supplied. Sphere and other math functions present
in the included source are implementation details with no supported public API.

This route deliberately resolves the whole translation unit instead of relying
on unproved `/Gy`/`/OPT:REF` removal of unrelated externals. Debug linkage with
`/OPT:NOREF` is configured for `collision_math_tests`, so it also verifies the real adapters resolve
the retained object references. Release may optimize or discard unused paths;
that does not change the supported API or establish those paths' correctness.

## Source identity and limits

The upstream pin is `Jovinull/sonicheroes` commit
`2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`. The integration owner independently
verified clean HEAD and the audited Git blobs. Project configuration checks
the clean upstream commit and CRLF-to-LF normalized source SHA-256 values in
`upstream.lock.json` before compiling the existing file:

| Source | Git blob SHA-1 | Normalized SHA-256 |
| --- | --- | --- |
| `src/game/calc_colli.cpp` | `b5b78dc1498d01356ae350402241437e2ee2f94d` | `5a589e2d90900d50dcd4935dea251528016f93812a0200306e90ff1f5595028e` |
| `include/types.h` | `a45f3110321da4bf278b407cdd3bbf21cb0d7f5c` | `f4550b373f541bbffb88db060b64e5a0a40ecca79e5090dddff4e3a665febbb9` |
| `src/game/fn_801991B4.cpp` (role evidence only) | `a743ad51112d8d50199afa6bbeb769a8b01c10cb` | `364b2924b80a2253b99f6137a92d86a5f95c7ea31f74dc683ce4fc33e91b9a71` |

The original GC build marks the collision math unit `Matching` but uses guarded
constant-pool reordering, documented in upstream
`docs/calc-colli-constant-order.md`. That GC ELF transformation is not applied
to the Windows build. Compiling unchanged reconstructed arithmetic and passing
authored tests establishes this component's Windows execution, not native GC
instruction identity or original hardware numerical parity.

The source's reconstruction-specific component pointer views and the selected
MSVC floating-point behavior remain part of the supported compiler boundary.
The integrated target uses Win32 MSVC, C++17,
`/W4 /WX /permissive- /fp:precise /utf-8`.
PowerPC rounding, contraction, denormals, edge tolerances and original surface
predicates need separate comparison evidence. Full tree-query readiness is
covered in [COLLISION_QUERY_READINESS.md](COLLISION_QUERY_READINESS.md).

## Verification and integrated use

The authored tests exercise the two original functions through the checked
bridge, including contact coordinates, source hit/miss bits, one-sided winding,
triangle/segment boundaries, parallel and degenerate misses, misses beyond the
segment, sloped geometry, agreement of general and vertical queries, immutable
input storage, and host rejection of nonfinite/unsafe input.

The initial isolated Win32 probe used VS2022 MSVC `19.44.35230.0` and Windows
SDK `10.0.26100.0`, with the compiler options above:

| Configuration | Build/link | Actual execution |
| --- | --- | --- |
| Release | Passed | 7 groups, 1,504 checks, zero failures; CTest passed |
| Debug | Passed with explicit `/OPT:NOREF` | 7 groups, 1,504 checks, zero failures; CTest passed |

`dumpbin /headers` identified the Debug executable as machine `14C (x86)` and
PE32 magic `10B`. Its recorded link command contains `/OPT:NOREF` and
`/MACHINE:X86`. The generated map retains both original line helper symbols,
`clDetectS2T`, `clGetTriangleVectorCoef_CrsP`, `clIsCrossLS2VonPlane`,
`clDistanceP2L2`, and both `port_collision_math_host_*` adapters from
`collision_math_bridge.obj`. This demonstrates actual complete-object link
resolution with real adapters, rather than assuming unused references vanish.
Retained symbols are not a claim that the unexposed functions were executed.

Milestone 0.12 integrates the same bridge and authored tests into the main
project. The 21 November 2026 Win32 Release run passes all 24 CTest groups,
including `original_collision_math_execution` with 7 groups and 1,504 checks.
The unchanged primitive also runs through the exhaustive host query and batch
CLI: 511 host-policy checks, 24 CLI checks and independent actual-data comparison
of 70 queries in each of Release and Debug pass. See
[COLLISION_QUERY.md](COLLISION_QUERY.md) and
[COLLISION_QUERY_REFERENCE.md](COLLISION_QUERY_REFERENCE.md) for their separate
selection rules, numerical tolerances and limits.

Both the probe and integrated build compile the existing source directly
through `PORT_COLLISION_SOURCE`; no original source is copied or modified.
Authored tests require no game asset, and no original arithmetic was changed to
satisfy them. Probe projects, diagnostic logs, objects, maps, executables and
actual-data reports remain ignored local outputs. The integrated public header,
bridge, test source, CMake wiring and source pins preserve the compatibility
macro/warning scope and explicit supported API boundary described above.
