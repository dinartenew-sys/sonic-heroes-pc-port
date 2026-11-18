# Static collision diagnostic preview

The Windows host can read an explicit big-endian `.cl` resource and display
every stored polygon through its existing D3D11 triangle renderer. This is a
static data diagnostic. It does not execute the original collision traversal,
surface responses, player physics or gameplay, and does not boot a stage.

The format evidence and remaining runtime questions are recorded in
[COLLISION_READINESS.md](COLLISION_READINESS.md). The preview uses the bounded
`port::collision::ReadFile` reader, followed by `MakePreviewModel`. It preserves
each polygon's stored winding and original position values while expanding
the triangle corners into a host model. Polygons are included independently
of whether any serialized tree node references them. The renderer fits the
complete geometry bounds for display and applies its existing host camera;
it does not interpret the root square as clipping or traversal policy.

Each polygon receives an authored color derived from its raw attribute and
group values. The colors are diagnostics, without water, wall, death or other
surface behavior attached. Stored normals, neighbors, raw attribute/group
values, node metadata and opaque bytes remain reader data. They do not drive
an original gameplay collision system. No texture dictionary is needed: one
untextured white material is multiplied by the diagnostic vertex colors.

## Running

Use a user-owned resource with the Win32 host built in the usual way:

```text
HeroesPortHost.exe --collision private-collision.cl
HeroesPortHost.exe --collision private-collision.cl --warp --frames 120 --report local-collision.json --capture local-collision.bmp
HeroesPortHost.exe --collision-self-test --collision private-collision.cl --report local-collision-test.json --capture local-collision-test.bmp
```

Interactive controls match the world preview: arrows orbit, W/A/S/D pan,
Q/E zoom, R resets the camera, Space toggles automatic rotation, and Escape
closes the window. Automatic rotation starts disabled. Any camera navigation
also disables it. `--frames` can bound an interactive smoke run.

Collision mode is mutually exclusive with cube self-test, texture, model,
world and scene modes. `--collision-self-test` requires `--collision` and
cannot be combined with another self-test. Missing or empty collision paths,
unsupported resources and incompatible options fail explicitly. Collision
does not accept `--native`, `--model-textures`, `--world-textures` or
`--texture-index`, including index zero. It never falls back to model decoding.
Report and capture outputs must use `.json` and `.bmp` respectively, and are
checked for canonical-path or existing-file aliases of the collision input.

## Reports and verification

The report's `milestone` identifies a static collision triangle diagnostic
with no original collision behavior or gameplay. `collision_preview` is true.
The generic `model_vertices` field is the expanded rendering vertex count,
three corners per polygon; it is not the serialized position count.

| Report field | Meaning |
| --- | --- |
| `collision_positions` | Serialized position table count |
| `collision_polygons` | Stored polygon count; all are previewed |
| `collision_nodes` | Serialized node count |
| `collision_reference_occurrences` | Sum of node polygon references, including repetitions |
| `collision_referenced_polygons` | Distinct polygons referenced by any node |
| `collision_header_max_depth` | Header depth/grid parameter |
| `collision_deepest_node` | Largest stored node depth |
| `collision_bounds_min`, `collision_bounds_max` | Bounds computed from original positions |

The two depth fields need not match. Repeated node references are expected,
and the distinct referenced count may be smaller than the polygon count.
These conditions do not remove triangles from the preview.

`--collision-self-test` creates a headless 320x320 D3D11 WARP target. It uses
the same checked static renderer as the existing textured tests, reads back
the one-pixel white material, and requires all four uploaded RGBA bytes to
match `255,255,255,255`. The report records four verified texture bytes, one
unique upload and one material binding. It renders at two orientations and
requires at least 64 visible pixels and 16 changed pixels. A third white-binding
render uses the shared test path. Since the collision material is already
white, this mode does not require a named texture or a nonzero
`texture_effect_pixels` count. Existing model, world and scene self-tests retain
their named-texture and texture-contribution requirements.

The test returns nonzero on failure, without opening an error message box.
A passing report proves visible static geometry, host rotation, depth/draw
and material upload/readback for that input. It does not establish decoder
equivalence on its own, original collision behavior, gameplay correctness or
console rendering parity. Reader tests and independent input aggregates are
separate evidence.

## Observed validation, 18 November 2026

The integrated Win32 Release build passes 21 CTest groups, including an authored
collision GPU fixture and 11 negative host-option/alias checks. The final parser
suite passes 379 authored checks. All three original Seaside collision inputs
also pass independent field/byte comparisons and this static diagnostic:

| Input | Source positions / polygons / nodes | Visible / changed-view pixels | Hardware window |
| --- | --- | --- | --- |
| `s01_wt.cl` | 36 / 45 / 5 | 6,245 / 6,087 | RTX 5080, 120 frames |
| `s01_xx.cl` | 42 / 48 / 5 | 6,369 / 6,229 | RTX 5080, 120 frames |
| `s01.cl` | 8,313 / 15,048 / 22,369 | 880 / 1,410 | RTX 5080, 120 frames |

The main capture was inspected. It shows authored color groups on the raw
collision triangles from a host overview camera, without game textures or
original surface behavior. Full reports/captures remain under ignored
`build/collision-validation/`. Run `scripts/validate-collision.ps1
-BuildDirectory build/managed-win32 -Hardware` to reproduce these three checks.

Keep captures and decoded original asset data in ignored local paths. The
preview reads the supplied resource and writes only explicitly requested local
reports/captures; it does not alter the resource, the co-op installation or
the pinned upstream checkout.
