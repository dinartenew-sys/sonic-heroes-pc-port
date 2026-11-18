# Native world conversion and preview evidence

Recorded 18 November 2026. The integrated Win32 Release build passes all fifteen
CTest groups, including 202 authored native-reader checks and an authored native
world GPU fixture. No original bytes are default test fixtures.

All 63 extracted Seaside RG1 resources were inspected into ignored local dumps.
The constrained unchanged RenderWareFile native constructor agrees with these
actual dumps on 84,076 oriented attribute/material triangles and binary32
position, UV and normalized RGBA values (zero sign is immaterial). The comparison preserves duplicate
faces and orientation, allowing only cyclic corner order. It is not a full
external world-loader or renderer comparison. The source gate, known external
limitations and reproduction commands are in
[NATIVE_WORLD_EXTERNAL_ORACLE.md](NATIVE_WORLD_EXTERNAL_ORACLE.md).

The corpus contains 84,124 expanded attribute-tuple vertices, 133 populated
leaves and 24,914 primitive commands. World metadata declares 84,095 triangles;
optimized strips emit 84,076 after dropping 5,197 repeated-position candidates.
Seven resources differ. The reason remains unasserted; both declarations and
emitted counts are preserved rather than forcing equality.

| Resource | Expanded vertices | Emitted triangles | Visible / changed-view / texture-effect pixels | Verified uploaded bytes |
| --- | ---: | ---: | --- | ---: |
| `S01_AFNS_07.RG1` | 12 | 8 | 782 / 1,009 / 792 | 786,432 |
| `S01_ON_09.RG1` | 9,845 | 7,201 | 15,747 / 16,363 / 15,745 | 7,536,640 |

Both selections pass three-view WARP drawing/readback with named textures from
`textures/s01.txd`. The smallest resource also completes 120 frames on the
RTX 5080; its capture was inspected. Preview projection fits raw resource
coordinates and draws both sides. It does not establish original culling,
sector visibility, material effects, lighting, animation, collision or gameplay.

Run `scripts/validate-native-world.ps1 -BuildDirectory build/managed-win32
-Hardware` for the default selection. Supply `-WorldPath` and `-TexturePath`
for another explicit supported resource. Original expanded data, model dumps,
captures, reports and downloaded external sources/binaries stay under ignored
`build/` or `local/`. Only authored reader, adapters, tests and documentation are
committed. The co-op workspace and pinned reconstruction remain untouched.
