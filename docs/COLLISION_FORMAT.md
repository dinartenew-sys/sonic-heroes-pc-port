# Bounded collision resource reader

`port::collision` reads the separate big-endian `.cl` serialization identified
in COLLISION_READINESS.md. It executes new checked host code, not the original
collision loader, pointer relocations, traversal or player response. The pinned
upstream structure, constructor, reference accessor and file-loader sources are
hash-checked by the build as provenance for this format contract.

The 40-byte header supplies three file-relative table offsets, root metadata
and unsigned 16-bit counts. Positions occupy 12 bytes, polygons 32 and nodes 32.
Every fixed table must be four-byte aligned, bounded and disjoint from the
header and other nonempty tables. Table order is unrestricted. External polygon
reference lists must be two-byte aligned and cannot overlap a fixed table;
they may share storage with each other. All original bytes, including gaps,
unreferenced storage and reserved fields, remain in `Resource::raw_bytes`.

Positions and normals must be finite. Polygon indices address the complete
position table; polygon neighbors are ordinary polygon indices or `0xffff`.
Surface attribute bits, group values, stored normals and reserved bytes are
preserved without imposing guessed material behavior, unit-normal tolerances
or degeneracy policies. Source positions outside the root square are allowed;
geometry bounds are computed independently.

The node reference count selects its encoding: zero leaves the opaque word
unused, one/two decode low 15-bit IDs (low half first), and three or more read
complete unsigned BE16 IDs from an external list. Markers in the compact word
are retained. Repeated references, shared list storage, unused positions and
polygons absent from the tree union are permitted. Only index/extent and
aggregate reference budgets constrain these lists.

Node numbers must match their table indices. Parents and four neighbor IDs
must be in range; no polygon-style sentinel is invented for node neighbors.
A nonzero child index selects four consecutive children. An iterative walk
requires a single reachable tree with consistent child parents/depths, no
cycles or shared child branches, and root parent/depth zero. Header depth may
exceed the actual deepest node, but stays within the original 16-entry depth
array's 0..15 range. Grid coordinates are retained without claiming an original
point-to-node query or normalizing the serialized root-length bits.

Defaults allow 64 MiB input, 65,535 positions/polygons/nodes each, and 1,048,576
reference occurrences. Counts/offset products are checked with wide arithmetic
before allocation or access. Invalid memory/file input returns an error and an
empty resource. File reads also reject missing, truncated or observably changing
input. Empty geometry with a valid root tree can be read, but cannot produce a
geometry preview. The independent oracle has its own narrower 16 MiB/128 MiB
source/dump budgets, sufficient for the compared reference files.

`MakePreviewModel` expands every stored polygon into raw-position corners,
including polygons omitted from the tree union. A deterministic hash of raw
attributes/groups selects authored RGB colors. One untextured white material
keeps this diagnostic independent of TXD bindings. Caller-created invalid or
empty geometry throws; original material/response semantics are not attached.

`HeroesCollisionInspect --input file [--report summary.json] [--dump private.json]`
emits summary counters by default and complete decoded/source bytes only when
explicitly requested. Outputs must be distinct JSON files, with input aliases,
existing hard links and case-only output aliases rejected. Case folding is
conservative even on a directory configured for case-sensitive names. Output
identity is rechecked before the second write. Full dumps and original buffers
must remain in ignored local storage.

Authored reader tests cover compact and external lists, high unsigned indices,
nontrivial endian values, arbitrary table order, alignment/extent failures,
tree cycles/sharing/reachability, count budgets and failure cleanup. Tests also
retain nonzero reserved/padding bytes, allow unreferenced polygons and depth
differences, and verify preview validation. Host option checks cover incompatible
modes, texture options, input hard-link aliases and initially absent case-only
outputs. Independent field/byte comparisons and GPU results are separate
evidence in COLLISION_REFERENCE.md and COLLISION_PREVIEW.md.
