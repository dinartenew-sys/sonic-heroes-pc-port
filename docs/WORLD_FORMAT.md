# First portable world-sector reader

This component reads the standard, non-native RWWorld representation found in
selected `.BSP` resources. It exposes static preview geometry through the
existing `model::Model` type, plus world/sector metadata. It does not create the
original RenderWare world engine, collision system, culling pipeline or game
stage state.

## Evidence and implementation boundary

`host/src/world.cpp` is new bounded host code. It invokes the existing
reconstructed chunk reader at world, material and sector container boundaries.
No original world loader is stubbed into reporting successful game loading.

The public RenderWareFile reader used by Heroes Power Plant corroborates the
serialized world and sector structures at pinned commit
`7df8dee1a27ede0cf9164245214d7c9c3afbf99a`:

- [World header](https://github.com/igorseabra4/RenderWareFile/blob/7df8dee1a27ede0cf9164245214d7c9c3afbf99a/RenderWareFile/Sections/Structs/WorldStruct_0001.cs).
- [Leaf header/arrays and Heroes triangle order](https://github.com/igorseabra4/RenderWareFile/blob/7df8dee1a27ede0cf9164245214d7c9c3afbf99a/RenderWareFile/Sections/Structs/AtomicSectorStruct_0001.cs).
- [Plane header](https://github.com/igorseabra4/RenderWareFile/blob/7df8dee1a27ede0cf9164245214d7c9c3afbf99a/RenderWareFile/Sections/Structs/PlaneStruct_0001.cs)
  and [plane children](https://github.com/igorseabra4/RenderWareFile/blob/7df8dee1a27ede0cf9164245214d7c9c3afbf99a/RenderWareFile/Sections/PlaneSection_000A.cs).

The parser is independently written; no external implementation is vendored.
Actual input bytes and an independent structural reader provide additional
selected-resource validation, recorded separately from the synthetic tests.

## Supported format

The current reader requires a 64-byte world struct inside one type-11 world
chunk, a material list, and one root sector. Header fields declare root type,
inverse-origin metadata, aggregate vertex/triangle/plane/leaf counts, flags and
world bounds. All native-family flags (`0x0F000000`), including pre-instanced
layouts, and embedded collision-sector byte blocks fail
explicitly. Legacy world headers and multiple UV sets are not implemented.

Plane sectors (type 10) contain a 24-byte struct and two ordered children.
Axis offsets 0/4/8 select X/Y/Z. Each child leaf/type flag must agree with the
corresponding leaf or plane chunk. Traversal is iterative and bounded by the
declared counts; it does not consume the call stack for a deep tree.

Leaf sectors (type 9) have a 44-byte header and checked vertex attributes and
triangle arrays. Valid empty leaves remain represented in the metadata. Their
two bounding vectors are normalized componentwise into min/max because public
field labels and actual vector ordering are inconsistent. The full world
declared bounding vectors remain available separately; preview model bounds
are recomputed from actual positions.

Selected standard data uses little-endian floats and indices. Positions remain
in their serialized coordinate system. Packed normals, when present, occupy
four bytes per vertex and are skipped for the unlit preview. Prelit RGBA and one
UV set are retained. Heroes world triangles store four 16-bit values in order
`material, a, b, c`, which differs from the DFF packed triangle representation.
All vertex and material references are checked before output.

The material-window base is added to a leaf-local material index using widened
arithmetic. The actual selected Seaside Hill leaves have base zero; nonzero
base handling is currently an explicit host contract tested with authored
fixtures, not independently established by those actual resources.

Likewise the inverse-origin vector is exposed as metadata without adding a
translation to stored positions. The inspected actual resources contain zero
origins. Nonzero metadata preservation is tested synthetically; original engine
semantics for a nonzero world origin remain unverified.

## Bounds, API and scope

`port/world.hpp` exposes `DecodeWorldMemory` and `DecodeWorldFile`.
`DecodeResult` contains the static model, flags, plane count, declared bounds,
inverse origin and leaf metadata with vertex/index ranges and material windows.
The compatible model's DFF-only frame/geometry/atomic counts remain zero.

Input, vertex, triangle, material, plane and leaf counts have explicit budgets.
Each struct must exactly match its attribute arrays. Header totals must equal
the traversed data. Finite position/UV/plane/bound values and valid indices are
required. Material grouping uses only encountered triangle groups rather than
allocating an all-material bucket array for every empty leaf. Failure returns
no partial world. File reads reject missing, oversized or changing inputs.

Authored tests cover two textured leaves/materials, a nonzero material window,
unchanged positions with nonzero origin metadata, empty leaves, packed normals,
colors, UVs, triangle order, bad split axes/children, count disagreement,
non-finite values, bad indices/windows, native-data rejection and budgets.
`world_tests --write-fixture <path>` also emits a synthetic world referencing
the existing `authored_rgba_test` texture for a game-data-free GPU test.

## Actual first candidate

`s01.one` entry 55 (`S01_ONS_10.BSP`) expands to 54,461 bytes and contains
1,292 vertices, 1,292 triangles, ten planes and eleven leaves; nine leaves are
empty. Its materials reference textures in `textures/s01.txd`.
Entry 60 is another larger standard textured world resource. Many `.RG1`
resources use native GX sectors and are explicitly outside this reader.

A successful preview is a static resource subset. It does not establish a
complete visible Seaside Hill map, original material effects, collision,
physics, gameplay, animation, spatial culling or console framebuffer parity.
Original archives/resources and raw inspection/rendering outputs remain local
in ignored directories; actual comparison and rendering results are recorded
separately.

Revalidated 18 November 2026: all 42 world checks and all twelve integrated
CTest groups pass in a fresh managed build. Actual entry55 geometry agrees with
the separate reader and passes WARP/hardware preview checks. See STATUS.md for
evidence and implementation limits.
