# Native collision point lookup readiness

Status: authored Win32 execution proven in isolated Release and Debug builds on
2026-11-21. This component constructs the original `OCTREE`, selects a leaf with
its unchanged `GetNodeFromPosition`, and obtains X/Z with its unchanged
`GetCenterPosition`. It does not execute `octreeColli.cpp`, line/sphere tree
queries, neighbor traversal, surface policy, object registration or player
physics. Retail numerical/runtime parity remains unverified.

## Source boundary and identity

The reference is `Jovinull/sonicheroes` commit
`2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`. The bridge textually compiles the
complete unchanged `src/game/octree.cpp` into the private implementation
namespace `port::collision_tree::original`. Scoped preprocessor changes restore
the source's header guards and `types.h` macros, and rename only its allocator
global to `port_collision_tree_host_allocator`. No original source text is
rewritten; no SDK substitute, warning suppression or fake game service is required.

SHA-256 identities after CRLF-to-LF normalization:

| Reference source | SHA-256 |
| --- | --- |
| `src/game/octree.cpp` | `37b6dc5c298b0270f63a05e1efcb815d610f87fd7784035574af91585f6578fe` |
| `include/game/octree.h` | `f5778f9ff66eade151d1e0616df5c08fa19a35d3ea14d29415a70167a4548663` |
| `include/types.h` | `f4550b373f541bbffb88db060b64e5a0a40ecca79e5090dddff4e3a665febbb9` |

The bridge requires `PORT_OCTREE_SOURCE` to identify that pinned source path.
Integration must retain the existing upstream commit, clean-tree and normalized
source-hash checks. Native static assertions require Win32 pointer width,
`OCTREE=0x18c`, `ONODE=0x20`, `OCTREE_FILE_HEADER=0x28`, `POLYDATA=0x20`,
`ColliPolyLinearListNode=0x30`, the pointer/depth field offsets, and the three
allocator callback offsets. IEEE binary32 and 16/32-bit scalar sizes are checked.

## Checked public contract

`port::collision_tree::ReadMemory` and `ReadFile` accept serialized data and use
the existing bounded collision parser. They return a move-only `Tree` or an
explicit error. An externally constructed or mutated `collision::Resource`
cannot bypass tree validation. The parser checks table/list extents, unsigned
indices, count/reference budgets, max depth 15, matching node numbers, valid
parents, consecutive four-child ranges, child parent/depth consistency, graph
reachability, and absence of cycles/shared branches before native construction.
This proves finite traversal and bounds every half-length-array access.

Additional native preflight applies the source's low-twelve-bit root-length
mask to a temporary copy. A masked nonpositive length is rejected. The original
serialized header length remains available from `HeaderMetadata()`;
`EffectiveRootLength()` reports the source's effective value. The boundary also
rejects sizes above signed-32-bit range and nonfinite root/grid arithmetic,
checking root subtraction, grid multiplication, offset addition and final
center/split addition before calling the native allocator. Grid coordinates are
preserved; they are not required to match an invented geometric subdivision.

`Tree::LocateNode({x,y,z})` rejects nonfinite components. The original source
uses X/Z only, takes the positive half on `>=` split ties, and does not reject
outside-root points. Those policies are preserved. Its `GetCenterPosition`
writes X/Z only; host-created output initializes Y to the input point's Y.
The source's uninitialized `rootMinPos.y` is never read. The returned node is a
value snapshot with serialized metadata and polygon reference IDs. The IDs are
read from the reconstructed native record: counts one/two use the encoded
pointer word and 15-bit masks, while counts three or more read owned native-endian
`u16` lists without masking. No native address escapes the API.

The original constructor's `totalMemory` keeps its file-size metadata; it is not
a measurement of host allocations. The original root-mask type punning is
retained unchanged under the selected MSVC x86 `/fp:precise` contract. This is
source execution on this compiler, not a portable-aliasing or GameCube arithmetic
equivalence claim.

## Native ownership and failure handling

The implementation owns native node, polygon and vertex vectors plus a reserved
flat external-reference vector. Its exact reference-occurrence reserve prevents
pointer invalidation as lists are appended. Inline pointer words are never
dereferenced. Arrays live at stable addresses within a heap-owned implementation;
moving a `Tree` transfers that implementation.

The packed native header is a genuine `malloc` allocation with an explicitly
constructed header object. All three source allocator callbacks are real,
typed host `malloc`/`calloc`/`free` services. The source constructor allocates its
two zeroed flag buffers through them. On success, the unchanged destructor frees
the packed header and both buffers, then host vectors are destroyed.

The original constructor returns early if a calloc callback returns null, leaving
ownership fields indeterminate. The host callbacks instead throw on allocation
failure. A fixed three-entry construction ledger tracks the header and successful
flag allocations without allocating itself. A constructor exception skips the
original destructor, and the ledger frees those allocations exactly once. On
success the ledger commits ownership to the source destructor. Real allocation
failure therefore cannot yield an accepted partially constructed native tree.

`PORT_COLLISION_TREE_TESTING` enables private fault injection and allocation
counters in a separate test variant only. No test hook appears in the public
header or is needed by the production library. The production and test variants
must not be linked into the same executable.

## Isolated authored proof

The read-only parent was `C:\Users\dinar\SonicHeroesPCPort`; authored source,
header, tests and this document were staged separately. No original collision
asset or original vector array is embedded in the fixtures or staging.

The local probe is `C:\Users\dinar\Documents\Codex\native-collision-tree-probe`.
It uses genuine installed Visual Studio 18 Build Tools, MSVC 19.52.37029.0,
Windows SDK 10.0.26100.0, and the Visual Studio Win32 generator. Both configurations
compile with `/W4 /WX /permissive- /fp:precise /utf-8` and link with
`/OPT:NOREF /INCREMENTAL:NO`. Configure rejects altered normalized source hashes.

Replay using the installed `cmake.exe` under
`Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin`:

```powershell
cmake -S C:/Users/dinar/Documents/Codex/native-collision-tree-probe `
  -B C:/Users/dinar/Documents/Codex/native-collision-tree-probe/build `
  -G "Visual Studio 18 2026" -A Win32
cmake --build C:/Users/dinar/Documents/Codex/native-collision-tree-probe/build --config Release
cmake --build C:/Users/dinar/Documents/Codex/native-collision-tree-probe/build --config Debug
```

Run each `build/<configuration>/collision_tree_tests.exe` with a writable authored
fixture output path. Both runs passed **87 authored checks, zero failures**.
Cases cover one/five/nine nodes, all quadrants at both levels, exact and adjacent
split boundaries, root boundaries and outside-root extremes, initialized center
Y, raw metadata, compact high-bit one/two IDs, external unsigned IDs above 32767,
zero-geometry root ownership, input-byte and output-snapshot independence, move and replacement destruction,
mask behavior, header depths zero/fifteen, invalid preflight before native
allocation, and injected failure of header/first-calloc/second-calloc allocation.
Every ownership group returned the live native allocation count to zero.

`dumpbin /headers` identifies the executable as machine `14C (x86)`. Both local
`collision-tree-Release.map` and `collision-tree-Debug.map` retain the original
constructor/destructor, both lookup methods, mini-list add/delete, and collision
list constructor/destructor/insert/delete from `collision_tree.obj`, alongside
the unique `_port_collision_tree_host_allocator` data symbol. This proves the
whole source object links with genuine dependencies without dead-code removal.
List methods are linked evidence only; the public lookup tests do not call them.

A separate production library compiled without `PORT_COLLISION_TREE_TESTING`
also links the staged batch diagnostic CLI in both configurations with strict
warnings and `/OPT:NOREF`. Its source map retains the whole original object and
does not contain the private test-hook symbols.

## Integrated verification

Milestone 0.13 integrates this boundary with separate production and instrumented
test libraries. The Win32 Release build passes all 26 CTest groups. Its 87
native-tree checks and 37 batch CLI checks also pass in Debug. The integrated
production Debug map retains the complete original object with `/OPT:NOREF`
and no fault-injection/counter symbols.

Actual Release and Debug CLI comparisons each pass 16,986 point queries against
the three original collision files. Independent half-open regions cover every
serialized leaf, with additional split, adjacent-float, outside-root and Y
cases. All node metadata, reference IDs and float32 center values agree. See
[COLLISION_TREE_REFERENCE.md](COLLISION_TREE_REFERENCE.md) for the independent
algorithm, coverage and exact comparison contract. Full reports containing
original centers or node references stay local and ignored. This evidence does
not establish retail runtime or original line/sphere traversal parity.
