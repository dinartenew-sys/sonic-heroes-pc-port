# Original SET communication-list kernel

Status: 22 November 2026. The Win32 host executes the complete unchanged
reconstructed communication-list rebuilding source over a genuine owned native
table. Strict Release and Debug probes each passed **4,864 authored checks**
covering **2,411 sequential queries and 512 concurrent queries**, with zero
failures. A separate reviewer found no actionable issue in the API, ownership,
locking, pointer checks or independent test expectations.

This component consumes explicit runtime flags and communication IDs. It does
not activate objects, resolve serialized object types, spawn instances, select
models, load a stage, execute enemy behavior or establish retail parity. A
serialized list/type pair being nonzero is not the runtime membership test.

## Pinned source and actual ownership

The reference is `Jovinull/sonicheroes` commit
`c1a87472d74ce6a82051d9340e4c4f1e32276c53`. The selected file is
`src/game/RebuildCommunicateIdList__10TObjSetGenFUc.cpp`. Its source defines the
native record/generator views and one complete C-linkage function, whose
configured source identifier is `0x80059434`, size `0xf8`.
`configure.py:3012` classifies this source unit as Matching. That upstream
classification is separate from the host tests; no original compiler, GameCube
object comparison or retail execution was performed for this milestone.

SHA-256 after CRLF-to-LF normalization:

| Required source | SHA-256 |
| --- | --- |
| `src/game/RebuildCommunicateIdList__10TObjSetGenFUc.cpp` | `b2745c19d341835e127abc727a911cf9530194caa8af545d0786481911b3cf9d` |
| `include/types.h` | `f4550b373f541bbffb88db060b64e5a0a40ecca79e5090dddff4e3a665febbb9` |

`host/src/set_communication.cpp` includes the entire unchanged C++ file inside
the implementation namespace `port::set_communication::original`. Its original
C-linkage boundary is retained. Scoped macros give its function and array
unique C symbols, `port_set_communication_original_rebuild` and
`port_set_communication_native_records`; the scalar-header guard/macros are
restored afterward. No warning suppression or source modification is needed.

The bridge owns the C array of 2,048 typed records declared by the source.
Each call uses a local, zero-initialized native generator with 256 head
pointers and 256 tail pointers. All links use the host pointer width.

Both builds check scalar widths, standard layouts, array extents, the condition
offset `0x18` and the communication ID offset `0x2a`. The checked in-memory
sizes and offsets for the pointer-bearing fields are given in bytes.

| Native layout | Win32 | x64 |
| --- | ---: | ---: |
| Record size / alignment | `0x40 / 4` | `0x50 / 8` |
| Previous / next link offsets | `0x34 / 0x38` | `0x38 / 0x40` |
| Generator size | `0x830` | `0x1030` |
| Generator head / tail array offsets | `0x30 / 0x430` | `0x30 / 0x830` |

## Public contract and original policy

`port/set_communication.hpp` exposes:

- `RuntimeEntry`: a `uint32_t condition_flags` and `uint8_t communication_id`.
- `RuntimeTable`: exactly 2,048 entries.
- `Link`: value slot/previous/next indices.
- `Result`: success/error, head/tail indices and ordered value links.
- `Rebuild(const RuntimeTable&, uint8_t requested_id)`.

The absent-link sentinel is `0xffff`; valid slots include zero and 2,047.
No native pointer or caller-controlled native record is exposed. Runtime-table
fields must remain unchanged while the call reads them, as with an ordinary
const-reference input. The function never mutates that input; returned snapshots
are independent of the input's later mutation/destruction and later queries.

The original source clears the requested head/tail, scans slots zero through
2,047 in ascending order, and links entries satisfying both
`(condition_flags & 1) != 0` and `communication_id == requested_id`. Other flag
bits do not affect this function. Each selected record receives the actual
native previous/next pointers, including null endpoints. All IDs zero through
255 are supported.

The source's global-array contract prevents independent per-instance arenas
without changing its text. A real `std::mutex` therefore serializes access from
the first native write through original execution, checked traversal and value
copying. Every native record is zero-reinitialized on every query before the
explicit runtime flags/ID are copied. The generator is also reset each time.
This boundary is a fresh stateless query, not a persistent game-world object
database. The source itself relinks only matching records; the fresh arena
ensures stale links from previous requests cannot become public membership.

## Checked native traversal

The wrapper reserves at most 2,048 result links, then acquires the arena lock.
After original execution, every nonnull pointer is converted to an integer and
checked against the owned array's address range and record stride before it is
dereferenced. It does not subtract/order a potentially foreign C++ pointer.

The checked walk also bounds the number of visits to 2,048, rejects revisits,
requires ascending slot order, validates membership, previous/next consistency,
empty endpoints, exact eligible-record coverage and the final tail. A failure
returns an error with no partial list. No caller-supplied pointers exist and no
test hook corrupts the original source or arena to manufacture a failure.

Native array access and copying remain inside the lock. RAII releases it on
normal completion or an exception. Allocation occurs through actual standard
containers; runtime mutex, allocation and exception services come from the real
MSVC runtime. No successful SDK, factory, task or allocator placeholder is
defined. The source kernel itself allocates nothing and has no service-call
dependency; its sole external table is the real typed array above.

## Authored independent verification

The independent expectation is a stable filter of slot numbers by explicit
flags and ID. For each resulting slot, its expected previous/next values are
adjacent vector entries or `0xffff`. The expectation neither invokes the
source nor implements native pointer-list construction.

Cases cover:

- Empty/single/full lists; slots zero and 2,047; IDs zero and 255; exact endpoint
  termination and both directions of every link; a complete 2,048-entry list.
- Every slot as the sole selected member and every one of the 256 IDs over
  interleaved sparse records.
- All 32 individual condition bits plus explicit high-word combinations:
  `2`, `4`, `0x80000000`, `0xfffffffe` are excluded, while `3`, `0x80000001`
  and `0xffffffff` are included when the ID matches.
- Caller immutability, returned value copies, temporary input destruction,
  saved snapshots, repeated changes to activation/IDs, and arena reuse.
- Eight simultaneous worker threads with independent tables/IDs, each issuing
  64 queries, followed by a fresh sequential query. Workers share only atomic
  coordination/failure counts; assertions run on the main thread after joins.

Both strict configurations report **4,864 checks / 2,411 sequential queries /
512 concurrent queries / zero failures**. These are wholly authored runtime
tables, not recordings or original SET data. Concurrency tests exercise actual
mutex-backed execution but are not a formal proof against every scheduling
interleaving.

## Whole-object native proof and integration

The isolated probe is outside authored staging at
`C:\Users\dinar\Documents\Codex\set-communication-probe`. It uses installed
Visual Studio 18 Build Tools, MSVC 19.52.37029.0, Windows SDK 10.0.26100.0 and
Win32. Both configurations use `/W4 /WX /permissive- /fp:precise /utf-8` and
link `/OPT:NOREF /INCREMENTAL:NO`; configuration checks the two source hashes.
`dumpbin /headers` identifies the executable as machine `14C (x86)`.

Both local `set-communication-Release.map` and
`set-communication-Debug.map` retain the complete original function
`_port_set_communication_original_rebuild` and real global
`_port_set_communication_native_records` from `set_communication.obj`.
Linkage succeeds without reference elimination or unresolved-service stubs.
Object dependencies are genuine MSVC allocation/container, mutex, exception,
memory and security/debug runtime services. There is no GameCube SDK dependency.

Milestone 0.15 integrates the kernel in the main port. On 22 November 2026 all
31 Win32 Release CTest groups passed; the kernel's 4,864 checks and 34 replay CLI
checks also passed in Debug. The production Debug map retains the original
function and real native array. Actual independent comparisons pass all 256 IDs
in seven original SET files in each configuration. See
[SET_COMMUNICATION_REFERENCE.md](SET_COMMUNICATION_REFERENCE.md) for the explicit
replay interpretation and evidence, which do not establish activation or spawning.

The integrated target uses one normal C++17 static library, public `host/include`, private
pinned `upstream/include`, the source-path definition below, and the existing
strict host options:

```cmake
add_library(heroes_set_communication STATIC host/src/set_communication.cpp)
target_include_directories(heroes_set_communication PUBLIC host/include
  PRIVATE "${PORT_UPSTREAM_DIR}/include")
target_compile_features(heroes_set_communication PUBLIC cxx_std_17)
target_compile_definitions(heroes_set_communication PRIVATE
  PORT_SET_COMMUNICATION_SOURCE="${PORT_UPSTREAM_DIR}/src/game/RebuildCommunicateIdList__10TObjSetGenFUc.cpp")
add_executable(set_communication_tests tests/set_communication_tests.cpp)
target_link_libraries(set_communication_tests PRIVATE heroes_set_communication)
```

Retain the upstream commit/clean-tree/hash checks, add the source hash to the
lock, and link the tests with `/OPT:NOREF /INCREMENTAL:NO` plus per-configuration
maps. No extra C language, SDK, parser or game runtime library is needed by
this kernel.

## Serialized replay and unresolved spawning

A separate diagnostic may replay raw serialized condition words and
communication IDs. That operation must be explicitly labelled serialized
condition replay. It must decode the first condition group as big-endian and
read communication byte `0x2a` from **all 2,048 raw slots**, including slots
whose serialized list/type pair is zero. Filtering only the SET reader's active
object list would change this source function's input. No such replay helper is
part of this runtime API.

Neither replay nor an authored runtime table demonstrates how the original
loader sets condition bit zero. `setObj.cpp::SetEnd` calls communication
rebuilding, and enemy communication/summon code consumes such lists, but those
larger systems are not executed here. The central SET loader/factory functions
identified in the next-runtime audit remain a separate missing-source boundary.
`fn_800593D0` is not imported as a supposedly working unlink service.

The upstream MIT license is copyright 2026 Jovinull; its `NOTICE` applies to
contributor-written reconstructed source. Preserve comments, source pinning and
the existing `UPSTREAM_LICENSE.txt` attribution. No original assets, extracted
binary code, proprietary SDK or co-op files were copied or modified.
