# Collision resource readiness

Audit date: 2026-11-18. This is a read-only format and data audit, not a collision implementation or a gameplay-parity result.

## Decision

A bounded static `.cl` triangle reader is viable for the three inspected stage resources. Their fixed tables are small enough for the current host, all table extents are exact, every polygon vertex index is valid, every position and stored normal is finite, and every polygon has nonzero geometric area. The first manageable file is `s01_wt.cl`: 2,224 bytes, 36 positions, 45 polygons and five tree nodes. Use it to prove byte decoding and an explicitly labelled static overlay. Its surface behavior must remain separate from the reader.

The next geometry gate should include `s01_xx.cl`, then the full `s01.cl`. The main file exercises compact node references, 22,369 nodes and nine raw attribute values. A first reader can consume the polygon table directly and preserve the serialized tree as validated metadata. It should not depend on reconstructing the original collision traversal or responses.

## Scope and provenance

The inputs were read in place from:

`C:\Users\dinar\SonicHeroesPCPort\orig\G9SE8P\disc\files\collisions\`

No original file, decoded vertex array, polygon array, model, image or other original-data dump was staged. Only this authored report was written. No implementation, project, co-op workspace, upstream source, SDK or game download was changed or added.

The local upstream branch reference and the project lock both identify `Jovinull/sonicheroes` commit `c1a87472d74ce6a82051d9340e4c4f1e32276c53`. Five important local source files were normalized from CRLF to LF and their Git blob hashes independently matched GitHub's exact pinned-file metadata:

| Pinned upstream source | Git blob SHA-1 |
| --- | --- |
| `include/game/octree.h` | `bfbeada0ced82d4d2d89b8a5bed0214f0f094c87` |
| `src/game/octree.cpp` | `3a7edf329a28854e96e67e0642fc1c505bb23472` |
| `src/game/octreeColli.cpp` | `3ddb3f111e06c338d2fa7c5df0961ec3477ccd20` |
| `src/game/fn_8004B920.cpp` | `506340345e431906a1c57c535b27866dba88395d` |
| `src/game/fn_8007D6D0.cpp` | `ffabe75f84a7ce114646026ef053a0e7d9340d2e` |

The public editor reference is `igorseabra4/HeroesPowerPlant` commit `f5ac4e418a142b41d81b6f28f87dc97c37ba2954`. Its collision reader was inspected as source; it was not executed during this audit. Important file blobs are `CollisionRenderer.cs` = `198c554835692a3c6c5d3b7b8b52896a30fda236`, `CollisionSystem.cs` = `bccce759cf7e80a9cea7a41c7140e4bd13422012`, and `CLFile.cs` = `53a9e5e8517ad0c12b0c8a261f8e9055a6b5f6d8`.

## Serialized contract supported by the sources and inputs

These files are a separate big-endian collision format, not RenderWare world chunks. The editor explicitly selects big-endian reads and verifies that the first word equals the input length. Its reader seeks to vertices at `vertexOffset + i*12` and polygons at `polygonOffset + i*32`. The upstream GameCube loader adds the file base to the three header offsets; a host reader must retain them as bounded offsets and must not cast their serialized values into native pointers. See [editor reader](https://github.com/igorseabra4/HeroesPowerPlant/blob/f5ac4e418a142b41d81b6f28f87dc97c37ba2954/HeroesPowerPlant/CollisionEditor/CollisionRenderer.cs#L80), [upstream file loader](https://github.com/Jovinull/sonicheroes/blob/c1a87472d74ce6a82051d9340e4c4f1e32276c53/src/game/fn_8004B920.cpp#L13), and [upstream structures](https://github.com/Jovinull/sonicheroes/blob/c1a87472d74ce6a82051d9340e4c4f1e32276c53/include/game/octree.h#L8).

### Header: exactly 0x28 bytes

| Offset | Width | Meaning |
| --- | --- | --- |
| `0x00` | BE u32 | Total serialized file bytes |
| `0x04` | BE u32 | Node-table offset from file start |
| `0x08` | BE u32 | Polygon-table offset from file start |
| `0x0c` | BE u32 | Position-table offset from file start |
| `0x10` | 3 BE float32 | Root center X/Y/Z |
| `0x1c` | BE float32 | Root square length |
| `0x20` | BE u16 | Header depth/grid parameter: upstream `maxDepth`, editor `basePower` |
| `0x22` | BE u16 | Number of polygons |
| `0x24` | BE u16 | Number of positions |
| `0x26` | BE u16 | Number of nodes |

The runtime constructor masks off the low twelve bits of the root-length float representation before deriving its X/Z grid, and uses the header depth parameter in `1 / (1 << maxDepth)`. It stores half-lengths in a 16-entry depth array. Stored node depth and the header parameter are therefore separate checks; equality is not a valid requirement for the inspected main file. See [constructor and grid calculations](https://github.com/Jovinull/sonicheroes/blob/c1a87472d74ce6a82051d9340e4c4f1e32276c53/src/game/octree.cpp#L18).

### Position: 0x0c bytes

Three BE float32 components X/Y/Z. Polygon indices address this complete file-level array with unsigned 16-bit zero-based indices. The upstream collision routines load `vertexData[polygon->vertexIndexNo[0..2]]` in stored order. See [line query](https://github.com/Jovinull/sonicheroes/blob/c1a87472d74ce6a82051d9340e4c4f1e32276c53/src/game/octreeColli.cpp#L162).

### Polygon: 0x20 bytes

| Offset | Width | Meaning |
| --- | --- | --- |
| `0x00` | 3 BE u16 | Position indices a/b/c |
| `0x06` | 3 BE u16 | Polygon-neighbor indices; `0xffff` is the absent-neighbor sentinel in runtime tests |
| `0x0c` | 3 BE float32 | Stored polygon normal |
| `0x18` | BE u32 | Raw surface attribute bits |
| `0x1c` | BE u16 | Raw group index |
| `0x1e` | 2 bytes | Reserved/padding bytes |

Preserve the normal, raw attribute word and group independently. These are not RenderWare material indices. The editor writer emits four attribute bytes, then the group halfword and a zero halfword, corroborating the upstream structure. See [editor writer](https://github.com/igorseabra4/HeroesPowerPlant/blob/f5ac4e418a142b41d81b6f28f87dc97c37ba2954/HeroesPowerPlant/CollisionEditor/CollisionSystem.cs#L417) and [neighbor filtering](https://github.com/Jovinull/sonicheroes/blob/c1a87472d74ce6a82051d9340e4c4f1e32276c53/src/game/octreeColli.cpp#L100).

### Node: 0x20 bytes

| Offset | Width | Meaning |
| --- | --- | --- |
| `0x00` | BE u16 | Node number |
| `0x02` | BE u16 | Parent node number |
| `0x04` | BE u16 | First of four consecutive children; zero means leaf |
| `0x06` | 4 BE u16 | Neighbor node numbers |
| `0x0e` | BE u16 | Number of polygon references |
| `0x10` | BE u32 | Packed polygon IDs or external-list offset, depending on reference count |
| `0x14` | BE u16 | Grid X coordinate (`nx`) |
| `0x16` | BE u16 | Grid Z coordinate (`nz`) |
| `0x18` | u8 | Stored node depth |
| `0x19` | 7 bytes | Reserved/padding bytes |

The reference-count discriminator is essential. For one reference, the ID is `word & 0x7fff`. For two, the runtime reads low 15 bits first, then `(word >> 16) & 0x7fff`. For three or more, the field represents a list of BE u16 polygon IDs after file-relative pointer relocation. Do not mask external-list IDs with `0x7fff`, and do not interpret the inline word as an offset. All 2,224 two-reference nodes in the inspected main file have a high-bit marker in that word. The unpacking is explicit in [GetPolygonNoInTheNode](https://github.com/Jovinull/sonicheroes/blob/c1a87472d74ce6a82051d9340e4c4f1e32276c53/src/game/octreeColli.cpp#L17).

Although upstream names the structure `OCTREE`, the observed branch layout splits X/Z into four children. `GetNodeFromPosition` uses child offsets 0..3 and X/Z comparisons. The editor names it a quadtree. This naming difference does not change the serialized layout. See [runtime traversal](https://github.com/Jovinull/sonicheroes/blob/c1a87472d74ce6a82051d9340e4c4f1e32276c53/src/game/octree.cpp#L68).

## Local aggregate observations

| Input | File bytes | Positions | Polygons | Nodes | Header depth parameter | Deepest stored node |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| `s01.cl` | 1,452,332 | 8,313 | 15,048 | 22,369 | 13 | 10 |
| `s01_wt.cl` | 2,224 | 36 | 45 | 5 | 1 | 1 |
| `s01_xx.cl` | 2,408 | 42 | 48 | 5 | 1 | 1 |

| Input | Node table `[start,end)` | Polygon table `[start,end)` | Position table `[start,end)` |
| --- | --- | --- | --- |
| `s01.cl` | `[155232,871040)` | `[871040,1352576)` | `[1352576,1452332)` |
| `s01_wt.cl` | `[192,352)` | `[352,1792)` | `[1792,2224)` |
| `s01_xx.cl` | `[208,368)` | `[368,1904)` | `[1904,2408)` |

All first-word lengths equal actual file lengths. The fixed tables are contiguous in all three files, and the positions end exactly at EOF. External node-reference lists lie wholly in the prefix between byte 40 and the node table, with even offsets. Their maximum ends are 155,228 / 180 / 196 respectively; the remaining bytes before the node tables are padding. A general reader should validate ranges rather than hardcode these observed offsets.

Geometry checks across all three inputs found:

- Zero nonfinite position or normal components.
- Zero out-of-range position indices or non-sentinel polygon-neighbor indices.
- Every declared position used by at least one polygon; maximum indices 8,312 / 35 / 41.
- Zero repeated-index or exact-zero-area polygons.
- Every stored normal points with the corresponding stored winding; zero zero-length normals, and zero normal squared-length deviations greater than 0.001 from one.
- Zero nonzero polygon or node reserved bytes.

Tree checks found no invalid node numbers, parents, child ranges, node-neighbor numbers, external-list ranges, or polygon references. Every node is reachable from node zero, without revisiting a child; each child's parent and depth agree with its branch. Node neighbor values are all ordinary in-range values in these inputs; do not invent a `0xffff` node-neighbor rule from the separate polygon-neighbor sentinel.

The main file has 9,588 zero-reference nodes, 1,415 one-reference nodes, 2,224 two-reference nodes and 9,142 external-list nodes. There are 83,457 node polygon-reference occurrences; repeated polygon references across spatial nodes are expected. Their union covers 15,046 of 15,048 polygons. The two unreferenced polygons have raw attribute `0x00000100`. The auxiliary files cover all their polygons with 70 / 78 reference occurrences.

Do not require all polygons to be tree-referenced, all positions to lie inside the declared root square, or the deepest node to equal the header depth parameter. Those would reject the actual main file. Eight of its positions lie slightly outside the declared X/Z root square. The root square is spatial metadata, not a substitute for the computed geometry bounds. No traversal or clipping policy is inferred from that observation.

### Attribute observations and semantic limits

`s01.cl` raw BE attribute histogram:

| Attribute | Polygons |
| --- | ---: |
| `0x00000000` | 4,330 |
| `0x00000001` | 2,079 |
| `0x00000010` | 1,010 |
| `0x00000020` | 780 |
| `0x00000080` | 68 |
| `0x00000100` | 5,885 |
| `0x00000180` | 255 |
| `0x00008000` | 330 |
| `0x00080000` | 311 |

`s01_wt.cl` has 45 polygons with `0x00000002`. `s01_xx.cl` has 48 with `0x00010000`. Raw group counts are 90 / 1 / 2, spanning 0..89 / 0 / 0..1.

The editor's import shortcuts label byte patterns corresponding to water (`0x00000002`), death (`0x00010000`), wall (`0x00000100`), barrier (`0x00008000`) and triangle jump (`0x00080000`). These are primary editor conventions, not a demonstrated complete runtime material system. Preserve bits and groups verbatim and leave response policy unimplemented. See [editor flag shortcuts](https://github.com/igorseabra4/HeroesPowerPlant/blob/f5ac4e418a142b41d81b6f28f87dc97c37ba2954/HeroesPowerPlant/CollisionEditor/CollisionSystem.cs#L158).

Runtime behavior is context dependent: one pinned predicate rejects `attribute & 0xC002`, requires `attribute & 0x80000`, and tests the stored normal against a direction. The object system also applies an `lattr_Ignore` mask. This supports retaining an opaque attribute bitfield rather than assigning one universal response per value. See [predicate](https://github.com/Jovinull/sonicheroes/blob/c1a87472d74ce6a82051d9340e4c4f1e32276c53/src/game/fn_8007D6D0.cpp#L19) and [object collision filter](https://github.com/Jovinull/sonicheroes/blob/c1a87472d74ce6a82051d9340e4c4f1e32276c53/src/game/object.cpp#L1432).

### Input identities

| Input | SHA-256 |
| --- | --- |
| `s01.cl` | `b2b0a2d057a999a586b28f452a05e0a4dfc6d4e8d7d2a6066bbe8b4fd1ccaa73` |
| `s01_wt.cl` | `76e8ed632c7eb891deb4f7e74a002a86cd396eb5a1c27fd000baa265bfe0698a` |
| `s01_xx.cl` | `77962d38d5d5d45aec79d82c93db7a298407f8a275858a5866785ceefe54cef5` |

## Recommended first implementation boundary

The reviewable first component is a bounded, read-only static collision resource decoder with explicit BE scalar reads. Expose positions, stored polygon order/normal/attribute/group, header metadata, and aggregate validation counters. Compute geometry bounds from positions. Avoid native struct overlays or relocations, because the serialized 32-bit offsets and the host's pointers are different contracts.

Use checked wide arithmetic for `offset + count*stride`; enforce file, vertex, polygon, node and total-reference budgets before allocations. Validate finite floats, positive root length, every fixed-table extent, position indices, polygon neighbors, child groups, depth bounds and external-reference extents. Validate node cycles with a visited set if exposing the tree. Preserve unknown/reserved bytes, or reject them as an explicitly unsupported variant; their meaning has not been established by this audit.

A static triangle list can include every polygon independently of tree membership. Keep any ray/segment test an explicit host query with authored expectations. A renderer overlay or host intersection result must not be described as execution of original collision behavior.

The initial verification set should include authored small fixtures and malformed offsets/counts, unsigned indices, inline one/two-reference nodes, external lists, repeated tree references, cycles, nonfinite coordinates, and budget exhaustion. Then read the three user-owned files locally and compare aggregate geometry against an independent reader. The editor code can inform that comparison, but its rendering loader duplicates vertices for coloring, skips polygon adjacency, and does not load the serialized node reference lists; its rendered vertex counts and reconstructed tree are not a raw-format oracle.

## Unresolved runtime work

The pinned source contains useful collision routines, but comments identify inferred boundaries and hypotheses. The loader's `fn_8004B6DC` registration/relocation helper is declared at this boundary without an implementation found in the searched pinned C++ sources. The static reader does not need that helper because it never produces console pointers.

Original equivalence still requires evidence for predicate selection, all surface-bit meanings and combinations, group use, stage/object collision layers, moving geometry and transforms, neighbor suppression, one-sidedness, edge tolerances, contact ordering, sphere/capsule sweep behavior, and player response. The root-length bit masking and compact node format also need to be preserved if original grid traversal is later ported. This audit establishes neither those semantics nor a playable collision system.
