# Exhaustive host segment query

`port::collision_query::Segment(resource, start, delta, limits)` executes the
unchanged reconstructed `clDetectLS2T` primitive through the checked
`collision_math::SegmentTriangle` bridge. This layer adds a new, explicit host
policy over a decoded collision resource: test every stored polygon in table
order and select the nearest contact-derived segment fraction. It does not
implement the original collision tree query, spatial traversal, surface
selection, object registration, collision response or player physics. Retail
query compatibility remains unverified.

`delta` is the complete segment displacement. The endpoint is `start + delta`;
passing an endpoint as the third argument gives a different segment. Coordinates
retain the resource's raw axes, units, order and winding. The original primitive
is one-sided and retains its inclusive segment/triangle boundaries and small
determinant cutoff. Zero displacement and degenerate triangles are valid misses.

## Bounded validation and selection

Before any primitive call, the query checks:

- `limits.max_polygons <= 65535`, stored polygon count within that budget, and
  at most 65535 stored positions;
- header polygon/position counts exactly match the corresponding vectors;
- every start, displacement and stored position component is finite and has
  absolute magnitude at most `collision_math::kMaximumComponentMagnitude`
  (`1e10`, a host arithmetic bound rather than a recovered game limit);
- every polygon position index addresses the position table, every polygon
  neighbor index addresses the polygon table or is `0xffff`, and every stored
  normal component is finite.

All positions and polygons are checked, including unreferenced positions and
polygons after an apparent nearest hit. Invalid caller-created geometry fails
the entire query without a partial hit. The primitive boundary repeats its own
validation when invoked. Unexpected primitive rejection, non-finite contact,
unexpected result bits or an invalid recovered fraction also fails the entire
query.

Node fields, references, root/spatial metadata, derived bounds and raw file bytes
are deliberately unused. Duplicate references do not repeat tests, and polygons
absent from every node still participate. Stored normals are retained as opaque
finite metadata; they do not determine winding or replace the triangle normal.
Attribute/group bits do not filter any polygon or implement material behavior.
This geometry query does not revalidate a resource's unconsumed spatial graph;
`collision::ReadMemory`/`ReadFile` remain the serialization boundary.

Each stored polygon is tested once through the original primitive using local
scratch. On a hit, the query copies the entire stored `collision::Polygon`
record unchanged: position and neighbor indices, stored normal, raw attribute,
group and reserved bytes. Caller resources, start and displacement are never
modified.

## Contact-derived fraction

The bridge returns the original float contact rather than its internal `t`.
The host chooses the displacement component with largest absolute magnitude
(first axis on an equal-magnitude tie) and computes
`(double(contact[axis]) - double(start[axis])) / double(delta[axis])`.
The resulting double is a parameter derived from a rounded float contact. It
does not restore the original internal float parameter or establish an exact
geometric distance. Float-resolution ties choose the lowest polygon table
index, even where exact geometry would distinguish the contacts.

The fraction must be finite and within `[0,1]`. There is one precise endpoint
rounding allowance: a fraction above one is clamped to one only when the
dominant-axis contact exactly equals the float evaluation of
`start[axis] + delta[axis]`. The unchanged primitive has already checked its
internal float `t` against `[0,1]`; monotonic float multiply/add cannot place its
contact beyond that rounded endpoint. This allowance uses no geometric epsilon,
does not alter the original contact or hit decision, and applies to either
displacement sign. Any other out-of-range fraction fails.

Authored tests demonstrate the allowance with start `0.01f`, displacement
`0.13f` and a wall at `0.14f`: the primitive hits, while the direct double ratio
of the returned float values is approximately `1.0000000429841205`. The result
retains the exact contact and reports fraction one. A wall beyond the segment
still misses. A separate large-origin case documents distinct geometry whose
float contacts collapse to a deterministic table-index tie.

## Result contract

- `ok` distinguishes valid queries from failure; `hit` is meaningful only when
  `ok` is true.
- A hit includes `polygon_index`, the complete stored `polygon`, original float
  `contact`, contact-derived double `fraction` and original `source_bits == 1`.
- A valid miss preserves `start` as contact and leaves fraction zero. For a
  nonempty table, `source_bits == 0x80` comes from the original miss primitive.
  An empty polygon table is a valid miss with zero source bits because no
  primitive was called; its stored positions are still validated.
- `tested_polygons` equals the stored polygon count on every successful query,
  including zero displacement and degenerate misses. The loop never exits
  early for a hit.
- Any failure returns `ok == false`, `hit == false`, a descriptive error and
  fresh default output fields. In particular, zero source bits and zero
  `tested_polygons` on failure do not prove no primitive calls happened before
  an unexpected execution failure.

Selection is deterministic by the smallest recovered fraction and then lowest
stored polygon index for exact double ties. All output polygon metadata is
meaningful only when `ok && hit`.

## Authored verification

`collision_query_tests.cpp` uses only authored floor/wall/degenerate geometry
and metadata. It covers nearest hits in either table order, exact and
float-resolution ties, all dominant axes, one-sided winding, segment endpoints,
raw metadata retention, repeated/unreferenced polygon references, full
unsigned 65535-record limits, empty tables, late malformed geometry, nonfinite
and over-bound inputs, budgets, retained results and unchanged caller resources.
These expectations test this host policy while executing the pinned original
primitive; they do not establish original spatial selection or surface response.
