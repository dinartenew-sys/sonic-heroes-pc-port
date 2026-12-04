# Static stage surface filtering

**Implemented surface slice; gate 12 remains incomplete.** The ground/body
filters, support metadata and focused/render tests are integrated. The earlier
[pause checkpoint](CHECKPOINT_2026-11-29.md) describes the historical draft;
the current execution matrix is recorded in [PROGRESS.md](../PROGRESS.md).

This gate-12 step adds a narrow surface-selection policy to the Windows
terrain diagnostic. Static foot support rejects polygons carrying
attribute `0x8000` or `0x2`. The body sweep rejects `0x8000`; `0x2` by itself
does not disable a wall or ceiling. Ground contact metadata retains the
raw attribute word and group value without assigning material names.

These choices use specific observations from the pinned reconstructed source.
The continuous host sweep, support selection, common four-unit body sphere and
movement response remain host-authored. This is not a complete original player
collision implementation, a friction model, or verified retail behavior.
Gate 12 remains unchecked and the fixed checklist remains 11/20 (55%).

## Source evidence and its limits

The reference is Jovinull/sonicheroes commit
`c1a87472d74ce6a82051d9340e4c4f1e32276c53`. The following public contributor
sources have normalized UTF-8/LF SHA-256 pins in
[`upstream.lock.json`](../upstream.lock.json). They are read as source evidence;
the diagnostic does not load a GameCube object or original callback at runtime.

| Source | Observed selection | Boundary |
| --- | --- | --- |
| [`fn_800574AC.cpp`](../upstream/src/game/fn_800574AC.cpp) | Rejects a stored-normal/query-direction projection above a global threshold, then rejects `0x8000` and `0x2`. | The two bit exclusions are unconditional within this callback; the projection is a separate earlier condition. |
| [`fn_800572EC.cpp`](../upstream/src/game/fn_800572EC.cpp) | Supplies that callback to both stage-octree axis-Y floor and ceiling queries, copies the selected polygon's raw attribute, and retains previous floor/ceiling attributes. | This is a specific probe path, not evidence that every original collision query uses the same mask. |
| [`fn_80056C50.cpp`](../upstream/src/game/fn_80056C50.cpp) | Accepts only polygons carrying `0x2`. | The separate object-octree floor path in `fn_800572EC` uses this predicate and reports attribute `0x2`; the bit cannot mean globally non-solid. |
| [`fn_800E55EC.cpp`](../upstream/src/game/fn_800E55EC.cpp) | Rejects `0x8000`, then checks a point against a polygon plane and a projected travel direction. | Its exact player/body call site is not established by the reconstructed callers. |
| [`fn_800E59D0.cpp`](../upstream/src/game/fn_800E59D0.cpp) | Rejects `0x8000`, then checks the point's side of the polygon plane. | This supports the narrow exclusion, not recovery of the whole continuous-body algorithm. |

The host does not port the source callbacks' global scratch storage or assume
their unknown projection thresholds. Its existing winding, 60-degree support
limit, swept-sphere geometry, numerical bounds and contact ordering still
control geometric acceptance. Applying the stage-probe mask to a complete
swept foot segment is an explicit host adaptation. Applying the observed
`0x8000` exclusion to the authored body sweep is likewise a host adaptation.

Use the numeric flag values when describing these rules. Editor conventions
such as water or barrier labels are not proof of the original player response.
Other raw bits and groups are preserved; they do not silently become a named
material, damage event, death trigger, friction coefficient or action command.

## Host query contract

- `Ground::Probe` and `Ground::SweepSupport` exclude `attribute & 0x8002`
  before accepting foot support. A rejected foreground polygon must not hide
  valid support farther along the query.
- `stage_body::Move` excludes `attribute & 0x8000` before testing a blocking
  triangle. Its existing geometric rule still leaves upward walkable faces to
  foot support. A non-walkable face carrying only `0x2` remains a body blocker.
- Ground contact metadata identifies the selected polygon and exposes its raw
  attribute and group values. Those values describe the selected support;
  there is no invented material name or gameplay response attached to them.
- The decoded resource keeps every polygon and its original metadata. Static
  previews and general geometric camera/visibility queries retain their own
  existing selection policy; filtering foot/body response does not delete
  geometry from the resource.

Required focused verification covers each exclusion alone and combined,
unrelated bits and nonzero groups, flagged faces over lower valid support,
complete swept-foot crossings, flagged wall/ceiling pass-through, and the
intentional difference between support and body handling of `0x2`. Team-level
checks must exercise the filters through normal movement. Build/test results
are recorded in the saved checkpoint's [`PROGRESS.md`](../PROGRESS.md), with
reports and captures kept in ignored local directories.

## Remaining gate-12 work

Moving-platform attachment and carried motion, solid gameplay-object response,
character-specific collision shapes and broader surface behavior remain open.
The inspected source does not establish an ice/friction mapping or a complete
character body-radius table. Effect-radius tables and hypothesized rail
friction are not substitutes for that evidence. No surface-material or
character-shape completion is claimed by this checkpoint.

## Tests and reports

`Ground::Describe` validates the polygon ID and exposes its raw unsigned
attribute/group plus a unit geometric normal. Degenerate triangles report a
zero normal and cannot support feet. `Contact` and `Support` carry the selected
metadata. `Team::Snapshot().ground_surface` and the host JSON's
`team_ground.surface` contain three optional records. Jump, unsupported flight
and spring launch clear support metadata; landing restores it.

The ground suite includes stacked excluded floors, support segment crossings,
unsigned high bits, geometric versus stored normals, invalid IDs, and team
jump/landing/spring transitions. The body suite distinguishes `0x2` from
`0x8000` for walls, ceilings and existing overlaps. Geometric camera/visibility
queries remain unfiltered, and the original decoded resource is unchanged.

`stage_surface_render` runs 28 bounded WARP scenarios. All four synthetic
rosters compare movement/flight/landing over a valid floor against identical
support beneath excluded overlays. A solid room and an otherwise identical
excluded room compare dash and ceiling contact. The low wall allows the final
flight capture to show all three members above the ceiling while preserving
the dash obstruction. The excluded geometry remains visible; it is not deleted
to make the test pass. The fixture models are authored triangles, not original
character assets. Reports/captures stay under each build directory's
`surface-check-<configuration>/<run-id>/`.
