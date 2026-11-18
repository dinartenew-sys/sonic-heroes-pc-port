# Independent collision serialization comparison

`tests/reference_collision_oracle.py` is an authored Python reader for the
big-endian `.cl` resource contract. It reads the original file separately from
the port's C++ reader and compares every serialized field with an explicit
local inspector dump. A second check compares every retained raw byte.
Neither check executes the original collision engine, a console loader,
HeroesPowerPlant, or original traversal and response behavior.

## Corroborating primary source

The primary reference is `Jovinull/sonicheroes` at pinned commit
`2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`. These four files were independently
read in the local read-only upstream checkout on 18 November 2026. Their
CRLF-to-LF-normalized Git blob identities match the readiness audit:

| Pinned source | Git blob SHA-1 |
| --- | --- |
| `include/game/octree.h` | `bfbeada0ced82d4d2d89b8a5bed0214f0f094c87` |
| `src/game/octree.cpp` | `3a7edf329a28854e96e67e0642fc1c505bb23472` |
| `src/game/octreeColli.cpp` | `3ddb3f111e06c338d2fa7c5df0961ec3477ccd20` |
| `src/game/fn_8004B920.cpp` | `506340345e431906a1c57c535b27866dba88395d` |

The [structures](https://github.com/Jovinull/sonicheroes/blob/2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208/include/game/octree.h)
and [size assertions and constructor](https://github.com/Jovinull/sonicheroes/blob/2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208/src/game/octree.cpp)
support a 40-byte header, 32-byte node, 32-byte polygon and 12-byte position.
The native GameCube pointer members occupy serialized 32-bit fields.
The [stage loader](https://github.com/Jovinull/sonicheroes/blob/2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208/src/game/fn_8004B920.cpp)
adds the file base to the three fixed-table offsets. This oracle retains
bounded offsets and never casts them to native pointers.

[`GetPolygonNoInTheNode`](https://github.com/Jovinull/sonicheroes/blob/2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208/src/game/octreeColli.cpp)
establishes the compact-reference discriminator: zero references produce an
empty list; one uses `word & 0x7fff`; two use that value first and then
`(word >> 16) & 0x7fff`; three or more use an external u16 list. The oracle
reads external IDs as complete big-endian u16 values without masking bit 15.
It retains the raw word independently even for empty and compact lists.

The same source loads each polygon's three vertex indices in stored order
and tests `0xffff` as absent polygon adjacency. No equivalent node-neighbor
sentinel is inferred. `GetNodeFromPosition` uses four consecutive X/Z children.
The constructor masks low bits of its working root-length float and uses a
16-entry half-length array. The oracle preserves the serialized root length
verbatim, and compares header depth separately from stored node depths.
The source labels some reconstructed boundaries and loader-helper roles as
inferred or unknown; none is promoted into a runtime-equivalence claim here.

No upstream implementation is imported, linked, generated or executed by the
oracle. The explicit field layout and other audit context are documented in
`docs/COLLISION_READINESS.md`.

## Inspector dump contract

The JSON root requires `format: "sonic-heroes-collision-v1"` and these keys:

- `header`: `file_size`, `node_offset`, `polygon_offset`, `position_offset`,
  `root_center` (three float32 values), `root_length`, `max_depth`,
  `polygon_count`, `position_count`, `node_count`.
- `positions`: every three-component position, in original table order.
- `polygons`: every record in original order, with `indices` (three u16),
  `neighbors` (three u16), `normal` (three float32), `attribute` (u32),
  `group` (u16), `reserved` (two byte integers).
- `nodes`: every record in original order, with `number`, `parent`,
  `first_child`, `neighbors` (four u16), `reference_count`,
  `raw_reference_word` (u32), `grid_x`, `grid_z`, `depth`,
  `reserved` (seven byte integers), `references` (all decoded polygon IDs,
  in encoded order, including repeated IDs).
- `raw_bytes`: one byte integer for every original file byte, in file order.

Unknown additional dump fields are permitted. Required integer fields cannot
be JSON booleans. Missing records or keys, duplicate JSON keys, invalid byte
arrays and nonstandard NaN/Infinity JSON constants fail. Attribute words,
groups and reserved bytes remain opaque values without response-policy names.

## Independent semantic and complete-byte checks

Header metadata and offsets, positions, all polygon fields and all node fields
must agree, including raw reference words and decoded references. Finite float
values must encode to exactly the same binary32 representation after JSON
parsing. There is no absolute or relative numeric tolerance. The only semantic
exception is the sign of zero: JSON may emit `-0` as an integer, losing that
sign when parsed. Such variations are counted explicitly.

After field agreement, the oracle separately re-encodes all decoded header,
position, polygon and node fields and all external reference occurrences,
checking their original serialized bytes. Only an immaterial float zero sign
may be restored during this semantic reconstruction. Unknown bytes are left
outside the semantic claim.

Independently, `raw_bytes` must reproduce the entire original file exactly,
including signed-zero bits, reserved fields, table gaps, list gaps and trailing
padding. This comparison does not normalize any byte and does not substitute a
hash-only comparison for byte comparison. Both its SHA-256 and discrepancy
count are reported. The semantic and raw checks catch different failures: a
retained source byte array cannot hide a decoded-field error, and decoded
fields cannot conceal a lost unknown byte.

## Bounds and selected supported contract

The oracle permits at most 16 MiB of original input, a 128 MiB JSON dump and
1,000,000 total node polygon-reference occurrences. Serialized table counts
are u16. It validates the actual and declared lengths, finite root/position/
normal floats, positive root length, header and stored depths at most 15,
four-byte-aligned nonempty fixed tables, and all fixed-table extents before
reading records. Fixed tables cannot overlap one another or the header.

Polygon position and nonsentinel neighbor indices must be in range. Node
numbers must equal their table indices; parents and all node neighbors must
be in range. External lists must be even-aligned, wholly in bounds and outside
the header and fixed tables. Shared or overlapping external lists are allowed
when each list is independently valid. Compact words are never treated as
offsets. Reference totals are bounded before reference-array decoding.

The selected tree contract requires root parent/depth zero, four-child ranges
in bounds, matching child parent/depth, and all nodes reachable exactly once
from root zero. Iterative traversal and visited-node checks bound work and
reject cycles or multiply reached children. Empty tables, deeper layouts or
files with alternative parent/sentinel conventions are explicitly unsupported
variants, not established corrupt game files.

The oracle does not require every polygon to be tree referenced, every
position to lie in the root square, or deepest stored depth to equal the
header parameter. Those requirements would reject the inspected main file.
It preserves nonzero reserved and unknown bytes instead of assuming zero.

## Running and report safety

Export the inspector's full dump into ignored local storage, then run:

```powershell
scripts/invoke-python.ps1 -ScriptPath tests/reference_collision_oracle.py -ScriptArguments @('--input','orig/G9SE8P/disc/files/collisions/s01_wt.cl','--port-dump','build/collision-validation/s01_wt/dump.json','--report','build/collision-validation/s01_wt/oracle.json')
```

`--input <path> --scan-only` prints aggregate source metadata without arrays.
It may also receive `--report <path>`. `--self-test` runs authored in-memory
fixtures without original input files. The project-local embedded Python
runtime runs this script directly because it imports only the standard
library; no sibling-module import or package installation is required.

Reports must be JSON beneath this project's ignored `build/`. Report paths
through symlinks or junctions, linked report files, nonregular destinations,
and aliases to the source or dump are rejected. Reports are written through
an atomic temporary-file replacement. They contain aggregate counts, hashes,
discrepancies and proof limits, not original positions, polygons, node arrays
or raw bytes. Original files and complete dumps remain local and uncommitted.

## Independently observed source scans

Read-only source scans on 18 November 2026 produced the following independent
results; these are source-decoding observations, not a C++ comparison result:

| Input | Bytes | Positions | Polygons | Nodes | Header depth | Deepest node | Reference occurrences | Referenced polygons |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| `s01.cl` | 1,452,332 | 8,313 | 15,048 | 22,369 | 13 | 10 | 83,457 | 15,046 |
| `s01_wt.cl` | 2,224 | 36 | 45 | 5 | 1 | 1 | 70 | 45 |
| `s01_xx.cl` | 2,408 | 42 | 48 | 5 | 1 | 1 | 78 | 48 |

| Input | Node `[start,end)` | Polygon `[start,end)` | Position `[start,end)` | External lists first offset / maximum end | Uninterpreted gap bytes |
| --- | --- | --- | --- | --- | ---: |
| `s01.cl` | `[155232,871040)` | `[871040,1352576)` | `[1352576,1452332)` | `40 / 155228` | 4 |
| `s01_wt.cl` | `[192,352)` | `[352,1792)` | `[1792,2224)` | `40 / 180` | 12 |
| `s01_xx.cl` | `[208,368)` | `[368,1904)` | `[1904,2408)` | `40 / 196` | 12 |

All declared file lengths agree with actual lengths. Every fixed table ends
at the next table and the position tables end at EOF. Every external-list
offset is even. All polygon reserved bytes, node reserved bytes and uncovered
gap bytes are zero in these inputs. The implementation nevertheless retains
them exactly. Source SHA-256 values independently match the readiness audit:

| Input | SHA-256 |
| --- | --- |
| `s01.cl` | `b2b0a2d057a999a586b28f452a05e0a4dfc6d4e8d7d2a6066bbe8b4fd1ccaa73` |
| `s01_wt.cl` | `76e8ed632c7eb891deb4f7e74a002a86cd396eb5a1c27fd000baa265bfe0698a` |
| `s01_xx.cl` | `77962d38d5d5d45aec79d82c93db7a298407f8a275858a5866785ceefe54cef5` |

The main file's zero/one/two/external-reference node counts are
9,588 / 1,415 / 2,224 / 9,142. Each auxiliary file has one empty root and four
external-list nodes. The main file has nine raw attribute words and 90 groups;
`s01_wt.cl` has attribute `0x00000002` and one group; `s01_xx.cl` has attribute
`0x00010000` and two groups. No flag meaning is inferred by this comparison.

Authored self-checks cover zero/one/two/external references, compact high-bit
markers and ordering, unmasked external high bits, shared external storage,
repeated occurrences, nonzero reserved/unknown bytes, float32 changes and zero
signs, field and raw-byte mutations, malformed offsets/lengths/alignment,
nonfinite values, unsigned indices, reference budgets, child cycles and
unreachable nodes. No original bytes are embedded in those fixtures.

The project-local embedded Python runtime passed 54 authored checks. Two
additional hardlink cases were explicitly skipped because the current Windows
sandbox denied hardlink creation; the same-file and link-count rejection
guards remain implemented. Ordinary input/output aliases, destination scope,
suffix checks and atomic report replacement were exercised successfully.

## Observed C++ dump comparison

On 18 November 2026, the independent reader compared all three actual Win32
inspector dumps in `build/collision-validation/{s01_wt,s01_xx,s01}/dump.json`.
Every header field, position, polygon field, node field and decoded reference
agreed. All semantic reconstructions and complete raw-byte comparisons had
zero discrepancies:

| Input | Semantic differences | Raw-byte differences | Semantic JSON zero-sign variations |
| --- | ---: | ---: | ---: |
| `s01_wt.cl` | 0 | 0 | 20 |
| `s01_xx.cl` | 0 | 0 | 13 |
| `s01.cl` | 0 | 0 | 1,266 |

The retained raw-byte hashes equal the original input hashes above. Zero-sign
variations affect only semantic JSON representation; each raw sign bit was
preserved exactly. These comparisons ran entirely in memory using the staged
authored script and local original/dump files; no original arrays were copied
to staging. The command above or validation wrapper creates persistent local
aggregate reports when run from the integrated project.

## Proof limits

A pass establishes the selected serialization and complete-byte-preservation
contract for the compared input. It does not establish original grid traversal,
surface-bit semantics, group behavior, node clipping, neighbor suppression,
one-sidedness, contact ordering, edge tolerances, moving transforms,
sphere/capsule sweeps, player response or retail compatibility. A static
triangle preview or authored host ray test must retain its own narrower label.
