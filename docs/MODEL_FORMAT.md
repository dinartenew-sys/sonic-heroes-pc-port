# First static DFF model reader

The host now has a bounded reader for ordinary, non-native RenderWare clumps.
It produces static indexed triangles, prelit vertex colors, one UV set, material
RGBA and named texture references, with atomic frame-world transforms baked into
positions. It does not run the original RenderWare object/raster/plugin system.

## Source evidence and boundary

`host/src/model.cpp` is new host code. At each structural container boundary it
calls `port::resource::InspectMemory`, executing the already pinned, unchanged
reconstructed chunk reader/classification units. It does not compile a complete
original geometry/clump loader or claim to reconstruct one.

The public clean-room [librw geometry implementation](https://github.com/aap/librw/blob/18532c2e13efbc1aa43f0b00b4459831f9414de0/src/geometry.cpp)
corroborates standard geometry serialization: counts/flags, optional surface
properties before version `0x34000`, prelit colors, texture coordinates, packed
triangles, morph sphere/presence flags and vertex/normal arrays. Its
[frame implementation](https://github.com/aap/librw/blob/18532c2e13efbc1aa43f0b00b4459831f9414de0/src/frame.cpp)
corroborates serialized right/up/at/position basis rows, signed parent indices
and local-times-parent world composition. The host parser and affine arithmetic
are independently written; no external implementation is vendored here.

Actual selected GameCube DFFs contain this portable, little-endian standard
geometry representation. This is different from the big-endian native texture
payloads. No blanket GameCube byte swap is used for DFF fields.

## Supported static scope

- One clump containing a frame list, geometry list and atomic instances.
- Finite little-endian frame matrices, including nonidentity parent chains.
  Parent indices and cycles are checked without recursive traversal.
- Standard non-native geometry with one morph target, explicit vertex positions,
  optional validated normals, optional prelit RGBA and zero or one UV set.
- Packed triangle words decoded as `v0 = high(word0)`, `v1 = low(word0)`,
  `v2 = high(word1)`, `material = low(word1)`; all indices are checked.
- Material lists, including reuse of an earlier material, material color,
  filter/addressing bits and bounded terminated texture/mask names.
- Render-enabled atomic instances. Shared geometry can produce several bounded
  instances, each transformed by its own frame. Output indices are global and
  grouped into material mesh ranges. Bounds are recomputed from transformed
  positions rather than trusting serialized bounding spheres.

Native GX geometry, skin plugins, multiple morph targets, multiple UV sets and
clump lights/cameras fail explicitly. Other extension payloads remain opaque;
their effects are not implemented. The reader does not reproduce skinning,
animation, material effects, original lighting, pipeline selection or scene
behavior. The current viewer is a static, unlit preview using actual geometry
and texture data.

## Bounds and public API

`port/model.hpp` exposes `DecodeDffMemory` and `DecodeDffFile`. Results contain
vertices, indices, meshes, materials, world bounds and original frame/geometry/
atomic counts. Failure returns no partial model.

Defaults allow up to 256 MiB of input, 1,048,576 vertices, 1,048,576 triangles
and 65,536 frames/geometries/materials/atomics. Structure and array lengths are
checked before count-sized allocations. Aggregate source geometry and expanded
instance output have separate budget checks. Non-finite coordinates, matrices,
UVs or normal values fail, as does overflow during affine composition. File
reads check the observed size before and after reading.

Source counts include non-rendered atomic entries. Geometry and material lists
are validated even when an entry is not referenced by a visible atomic. Only
render-enabled atomic triangles appear in the returned preview model.

## Authored checks and actual candidate

The synthetic tests create their own textured tetrahedron and never embed game
assets. They check packed triangle order, UVs and prelit color, material texture
names/reuse, frame rotation/translation composition, parent cycles, finite
values, invalid vertex/material/atomic indices, native/skin/morph rejection,
truncation and aggregate/expanded output budgets. `model_tests --write-fixture`
also emits that authored DFF for an asset-free GPU rendering test. Its material
references the texture fixture `authored_rgba_test`.

An actual first candidate is `obj09_PropellerLeafBase.dff`: 54 vertices,
48 triangles, two identity frames, one render-enabled atomic and one material
referencing `d_propa6`. The corresponding texture is in `textures/stg09.txd`.
The handle/top variants provide additional standard geometry and material
ranges. Original model/texture files and generated inspection/rendering reports
stay local in ignored paths. Actual executable/independent comparison and GPU
results must be recorded separately; compilation alone establishes none of them.

Observed on 16 November 2026: the integrated Win32 Release build passed all
36 model checks and all seven CTest tests. Actual Base and Top propeller parts
passed independent geometry comparisons, GPU draw/rotation/texture-effect
checks and bounded RTX 5080 runs. A separate `rain_ita.dff` comparison passed
its translated four-frame hierarchy. See STATUS.md for exact counts and limits.
