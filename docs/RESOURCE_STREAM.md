# Native RenderWare chunk metadata

Reference: Jovinull/sonicheroes commit
`2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`.

## Reconstructed code and host services

This component compiles three unchanged reconstructed source units:

- `src/game/fn_80192CCC.cpp`: chunk type classification and last-header storage.
- `src/game/fn_80192D88.cpp`: header reading through the original shared helper.
- `src/game/fn_80192F38.cpp`: find a top-level chunk and check its version range.

Their original `include/game/rw_stream_chunk.h` decodes the three-word header,
including old and packed library version/build representations. Its dependencies
are `rw_engine.h`, `object.h`, `pathctrl.h`, `plugin/materialcolorchange.h` and
`types.h`. The GameCube build marks these three units Matching; this host does
not establish their console object comparison independently.

`host/src/resource_stream.cpp` supplies explicit bounded memory read/skip
services and a local error sink. Its opaque host stream is not represented as
the original engine's object layout. The original global header/error path is
serialized by a host mutex. Call the public API instead of invoking its service
symbols directly.

Serialized RenderWare chunk-header words are little-endian. The retail
`fn_80193270` always swaps words for the big-endian GameCube. On Win32/x86 its
host adapter leaves those words unchanged; compiling the retail swap here
would corrupt valid IDs and lengths. This change applies to header words only,
not to arbitrary resource payloads or GameCube texture data.

## API and bounds

`port/resource_stream.hpp` exposes `InspectMemory`, `InspectFile` and
`FindFirstMemory` without upstream types. `Inspection` reports top-level header
offset, type, payload size, decoded library version/build and the source's
complex-type classification. No nested structure is inferred from that flag.

`Limits` defaults to 256 MiB and 65,536 top-level chunks. Memory lengths must
also fit the original 32-bit size contract. The inspector checks subtraction
before advancing, rejects truncated headers/payloads and trailing incomplete
headers, and returns no partial chunk list on failure. File reads are binary,
bounded before allocation, and rejected if their observed length changes.
The inspector accepts unknown IDs and versions as metadata; that does not
establish that their resource schemas are supported.

`FindFirstMemory` first validates the complete top-level stream, then calls the
original find implementation. Its supported range is inclusive `0x31000` to
`0x35000`; versions at or below `0x33000` retain the original nonfatal warning.
Missing types and malformed/unsupported input remain distinct results.

## Validation scope

The synthetic suite links those original units and covers packed/old version
headers, little-endian words, unknown IDs, unaligned headers, zero-size chunks,
header/payload truncation, unsigned length limits, count/byte budgets, find
skipping/version boundaries, no partial results and actual binary file reads.
Fixtures contain authored bytes only and are removed after testing.

A run against a user-supplied extracted TXD/DFF can independently establish that
the original reader consumes actual resource headers on Windows. Record the
file/hash and result in ignored local evidence. Such a run is not a texture,
material, animation or geometry decoder and does not render a game asset.

Observed on 16 November 2026: the integrated Win32 Release build passed all
25 resource checks; the matrix and DX11 checks also passed (3/3 CTest tests).
`scripts/inspect-reference-resources.ps1` inspected all 236 standalone streams
in the verified local disc extraction: 213 TXDs and 23 DFFs. All top-level
headers and payload bounds passed. The ignored batch report records relative
file names, SHA-256 hashes and decoded metadata. Original payloads remain local.

## Next resource boundary

The reconstructed `one.cpp` unit contains the actual ONEFILE archive methods,
but its complete object also references allocators, the `Expand2` decompressor,
GameCube ARAM transfers and renderer/animation resource loaders. Introducing
dummy successful loaders would conceal those dependencies. Stage those
services explicitly after this reader; preserve the original code read-only.
