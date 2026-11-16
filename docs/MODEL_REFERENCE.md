# Independent static-model comparison

`tests/reference_model_oracle.py` is a separately authored Python reader for
standard, non-native, single-morph RenderWare DFF clumps. It compares the port's
local full model dump with an independently parsed reference file.

This is less independent than executing another complete engine's loader. Its
format and matrix conventions are corroborated with public librw commit
`18532c2e13efbc1aa43f0b00b4459831f9414de0`; it does not execute librw or establish
original game rendering parity. No librw implementation is copied or linked.

## Actual reference candidates

The local verified GameCube reference contains these useful standard DFFs:

| Model | Geometry | Material texture references |
| --- | --- | --- |
| `obj09_PropellerLeafBase.dff` | 54 vertices, 48 triangles, one morph target | `d_propa6`, found at `textures/stg09.txd` index 36. |
| `obj09_PropellerLeafHandle.dff` | 67 vertices, 60 triangles, one morph target | `d_propa6` and `d_ivya1`, matching TXD indices 36 and 49. |
| `obj09_PropellerLeafTop.dff` | 177 vertices, 210 triangles, one morph target | `d_propc1` and `d_propb6`, matching TXD indices 34 and 35. |

Each prop uses two identity frames, with parent indices -1 and 0. Its single
atomic references frame 1, geometry 0 and flags 5. Thus these models exercise
actual textured 3D geometry and multiple material references without requiring
animation or native GX display-list reconstruction.

The separate `rain_ita.dff` has four frames with nonzero translations. It is a
useful later hierarchy check; the identity prop models alone do not validate a
nontrivial parent transform. Its texture `rainfx1.01` is present at
`textures/rain_ita.txd` index 5.

## Interpretation checked

- DFF chunk, frame and portable geometry fields are little-endian; native TXD
  image byte order does not apply to these geometry records.
- Serialized triangle words are `(b, a, material, c)`, interpreted as the
  oriented triangle `(a, b, c)`.
- Frame vectors are rows in the matrix; a child's world matrix is its local
  matrix multiplied by its parent's world matrix. Atomic frame transforms are
  applied before comparing flattened positions.
- Geometry flags select prelight colors and texture-coordinate sets. Prelight
  bytes are normalized to floats for comparison with the port's vertex data.
- Material indices resolve through each geometry's material list, including
  shared references. Texture names, mask names, material colors and sampler
  flags remain part of the comparison.

## Running

The root tool explicitly writes full asset data only to an ignored local dump:

```powershell
build/win32/Release/HeroesModelInspect.exe --input orig/G9SE8P/disc/files/obj09_PropellerLeafBase.dff --report build/base-metadata.json --dump build/base-model.json
py -3 tests/reference_model_oracle.py --input orig/G9SE8P/disc/files/obj09_PropellerLeafBase.dff --port-dump build/base-model.json --report build/base-oracle.json
```

The oracle compares frame/geometry/atomic counts, bounds, every flattened
position/UV/color value and oriented triangle corners with their material
metadata. Cyclic rotations of a triangle are equivalent; reversed winding is
not. Triangles may be grouped differently by material without failing.
Floating-point comparisons allow relative tolerance 1e-6 and absolute tolerance
1e-5 because Python and Win32 evaluate frame transforms differently.

This diagnostic deliberately limits itself to small static models with ordered
acyclic frame parents: at most
20,000 vertices and 5,000 triangles per geometry, with 5,000 flattened triangles.
Its independent comparison is intended for the first props, not every stage or
arbitrary animated character. Reports contain counts, input/dump hashes and
discrepancies; raw vertex arrays remain only in the separately requested local
dump. No original asset arrays, images or dumps belong in GitHub.

## Observed comparison, 16 November 2026

The integrated port dump agrees with this reader for the Base propeller part
(54 vertices / 48 triangles), Top (177 / 210, two materials) and `rain_ita.dff`
(25 / 32, four frames with nonzero translations). Each reports zero
discrepancies in supported data. Base and Top also pass the separate DX11 WARP
geometry/rotation/texture-effect checks and 120-frame RTX 5080 runs. The rain
check was data-only; no GPU result is claimed for it.

## Proof limits

A passing comparison establishes agreement on supported static source geometry,
its frame placement, UVs, prelight colors and material references. It does not
validate camera placement, lighting, texture filtering, depth ordering,
transparency, skinning, animation, collision, gameplay or original framebuffer
appearance. DX11 drawing is checked separately.

Primary references: [librw geometry streaming](https://github.com/aap/librw/blob/18532c2e13efbc1aa43f0b00b4459831f9414de0/src/geometry.cpp),
[librw frame hierarchy and streaming](https://github.com/aap/librw/blob/18532c2e13efbc1aa43f0b00b4459831f9414de0/src/frame.cpp),
and [librw clump/atomic streaming](https://github.com/aap/librw/blob/18532c2e13efbc1aa43f0b00b4459831f9414de0/src/clump.cpp).
