# Independent portable-world comparison

`tests/reference_world_oracle.py` independently parses the selected non-native
RenderWare world resource and checks the port's explicit local geometry dump.
It is separately authored Python, corroborated with public RenderWareFile
commit `7df8dee1a27ede0cf9164245214d7c9c3afbf99a`. It does not execute another
engine or establish original console rendering parity.

The script reuses the independently authored model oracle's generic chunk,
material and comparison helpers. It does not import the port's C++ parser.
Portable sector traversal and array interpretation are implemented separately
from that parser. No original arrays or third-party implementations are embedded
in the tracked test.

## Actual selected resource

`s01.one` entry 55, `S01_ONS_10.BSP`, expands to 54,461 bytes and contains a
standard RenderWare world (type 11). Its flags are `0x4001000d`: native geometry
bit `0x01000000` is clear. The exact original resource has:

- 1,292 vertices and 1,292 triangles.
- Ten plane sectors and eleven leaf sectors.
- Two populated leaves (514 vertices/436 triangles and 778 vertices/856
  triangles), plus nine valid empty leaves.
- Eleven material entries with ten unique texture names, all resolved in
  `textures/s01.txd`.
- An inverse origin of negative zero on all three axes.

The `.RG1` entries in the same archive instead have native geometry enabled.
An actual native entry was rejected by the independent parser. This comparison
must not be described as support for those native worlds.

## Format checks

The selected header is 64 bytes. The independent parser validates its root
sector type, aggregate vertex/triangle/plane/leaf counts, collision size,
flags, inverse origin and declared bounds. Typed plane branches contain
left/right leaf flags and two corresponding child chunks.

A leaf's 44-byte structure header gives its material window base, triangle and
vertex counts, maximum/minimum bounds and two legacy fields. For the selected
flags, it is followed by little-endian positions, prelight RGBA, one UV set,
then eight-byte triangles. A world triangle is `(material, a, b, c)` in four
u16 words, distinct from a DFF's packed triangle order. Material names, masks,
colors and sampler fields remain part of the check.

Every selected leaf has material window base zero. Nonzero-window handling is
an explicit host contract with synthetic evidence, not a behavior independently
established by this resource. Likewise, the observed negative-zero origin does
not validate original rendering behavior for a nonzero world origin. The port
preserves serialized coordinates and exposes origin metadata separately.

## Running

The root tool exports full arrays only when explicitly asked for a local dump:

```powershell
build/win32/Release/HeroesWorldInspect.exe --input build/world-validation/s01-ons-10.bsp --report build/world-summary.json --dump build/world-model.json
py -3 tests/reference_world_oracle.py --input build/world-validation/s01-ons-10.bsp --port-dump build/world-model.json --port-report build/world-summary.json --report build/world-oracle.json
```

The oracle checks counts, bounds, every flattened position/UV/prelight value,
oriented triangle corners and material references. Because this world reader
does not transform or optimize the serialized vertices, an additional strict
comparison requires each vertex attribute to survive a float32 round-trip and
each oriented vertex-index/material assignment to match. Cyclic index rotations
are equivalent; reversed winding is not. Signed zero differences introduced by
JSON are ignored. Material grouping order may change.

`--port-report` additionally compares flags, plane/leaf counts, inverse origin
and declared bounds. A failure returns nonzero. The ignored output records only
input/dump hashes, counts and discrepancies; full source arrays stay in the
separate ignored dump. The diagnostic budget supports at most 20,000 triangles,
40,000 vertices and 1,024 planes/leaves, with bounded recursive traversal. This
is a reference check for the first static world subset, not a universal loader.

## Evidence limits

Observed again on 18 November 2026: the actual entry55 port dump passes all
source-data and optional metadata checks with zero discrepancies. The updated
host rejects the full native-family mask before parsing portable arrays. The
separate WARP test and 120-frame RTX 5080 run pass; see STATUS.md for exact
pixel/upload counts. This is an independently authored parser comparison,
not another engine's execution or a console-framebuffer comparison.

A pass establishes agreement on supported static source geometry and metadata.
It does not validate the rest of Seaside Hill, native GX worlds, visibility
selection, animated props, camera playback, transparency ordering, filtering,
lighting, collision, player movement, enemy behavior or original framebuffer
appearance. Rendering and source-data comparisons must be reported separately.

Primary references: [portable leaf fields and arrays](https://github.com/igorseabra4/RenderWareFile/blob/7df8dee1a27ede0cf9164245214d7c9c3afbf99a/RenderWareFile/Sections/Structs/AtomicSectorStruct_0001.cs),
[world header and flags](https://github.com/igorseabra4/RenderWareFile/blob/7df8dee1a27ede0cf9164245214d7c9c3afbf99a/RenderWareFile/Sections/Structs/WorldStruct_0001.cs),
and [typed plane fields](https://github.com/igorseabra4/RenderWareFile/blob/7df8dee1a27ede0cf9164245214d7c9c3afbf99a/RenderWareFile/Sections/Structs/PlaneStruct_0001.cs).
