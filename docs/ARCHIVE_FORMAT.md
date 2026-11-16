# Bounded ONE archive and Expand2 reader

This component indexes the GameCube ONE wrapper and expands a selected entry
into a bounded byte vector. It does not invoke resource loaders, allocate retail
RenderWare objects, relocate camera data or transfer anything to GameCube ARAM.

## Source evidence and host boundary

The pinned reconstruction's `src/game/one.cpp`, `include/game/one.h` and
`docs/one-unit-evidence.md` establish a filename table with 256 slots of 64
bytes and entry lookup by chunk IDs 2 through 255. The archive's outer chunk
has type 0; its first child has type 1 and exactly 16,384 filename bytes.
The entry ID directly selects its table slot. The following chunks contain
compressed payloads rather than nested RenderWare headers.

`src/game/expasm.cpp` defines `Expand2(void*, void*)`. Its algorithm consumes
interleaved control bits/literals and backward copies, with an explicit end
marker. The reconstructed function accepts neither input length nor output
capacity. It also converts pointers through 32-bit unsigned addresses and
forms pointer values for wrapped negative offsets. Those assumptions are not
a portable, bounded Windows interface.

Consequently `host/src/archive.cpp` is new host code, not an unchanged execution
of the original expander. Its control-flow rules follow that reconstructed
source using byte indices and checked backward distances. It calls the existing
unchanged reconstructed RenderWare chunk reader at the wrapper/index boundaries.
It does not compile the complete `one.cpp` unit with dummy graphics loaders.

## Serialization and decompression

RenderWare wrapper/entry header words use little-endian serialization. Names
are raw terminated strings in their fixed slots; no blanket byte swapping is
applied to the file. Entry names are metadata only and the library never treats
them as output paths or writes original data to disk.

The compressed payload begins immediately after its own chunk header. The
original archive helper reads a header and then subtracts twelve from the
stream position before calling `Expand2`; this points to the beginning of the
compressed stream, not twelve bytes into it.

The bounded host expander supports these rules:

- Control bits are consumed least-significant first, reloading a new control
  byte after eight bits; literal/copy operand bytes remain interleaved.
- A one bit emits one literal byte.
- A zero followed by another zero encodes a 2-to-5-byte short copy, with a
  backward distance of 1 through 256.
- A zero followed by one reads a little-endian 16-bit operand. Zero is the
  stream end marker. Otherwise its upper thirteen bits encode a distance of
  1 through 8,192; the low three bits select length 3 through 9, or an additional
  byte stores length minus one (length 1 through 256).
- Copying proceeds forward one byte at a time so an overlapping reference can
  repeat bytes it has just emitted. It never forms an out-of-range pointer.
- At most three arbitrary archive alignment bytes may follow the end marker.
  Padded payload sizes must be divisible by four; an exact unpadded stream is
  also accepted. Actual archives contain padding other than zero, including
  allocator/debug fill and leftover arbitrary bytes. Padding is not output.

## Bounds and API

`port/archive.hpp` exposes `ReadOneMemory`, `ReadOneFile`,
`ExtractOneEntryMemory`, `ExtractOneEntryFile` and the raw `ExpandMemory` helper.
The index records entry ID, name, full-file compressed offset/size and decoded
header version. Extraction returns selected entry metadata, output bytes and
the compressed byte count consumed through the end marker.

Defaults limit input to 256 MiB, one expanded entry to 128 MiB and the archive
to 254 data entries. The wrapper/table/entry bounds and versions are checked,
active names must terminate within their slot, and reserved/duplicate/out-of-range
IDs fail. A table-only archive is valid and remains empty. A malformed stream,
unavailable entry, backward reference before output, absent end marker or exceeded
budget fails without partial expanded data. File reads reject observed length
changes. These checks are host hardening, not claimed original failure behavior.

## Authored checks and actual investigation

The suite writes its own test bitstreams and ONE fixtures. It checks control
reloads, literal and overlapping copies, short/long distance limits, inline and
extended lengths, empty output, nonzero alignment bytes, truncated operands,
invalid references, output budgets, wrapper/table/ID/name validation and actual
file I/O. No extracted game bytes are fixtures. `archive_tests --write-fixture`
optionally emits the authored archive into an ignored build directory.

Actual candidate inventories include:

- `playmodel/so_dff.one`: named Sonic locator/eyelid DFF entries and camera TMB
  entries. Successful extraction does not imply the character skinning or
  animation pipeline is implemented.
- `playmodel/be_dff.one`: bee character/locator/eyelid and wing DFF entries.
- `s01.one`: Seaside Hill resources with `.RG1` and `.BSP` names. Their expanded
  buffers begin with RenderWare world chunks; a world/sector reader is a separate
  component from the current static DFF clump reader.
- `s28.one`: a small world archive with one `S28_DN.BSP` resource.

Original archives, expanded resources, raw source comparisons and complete
inventories stay local in ignored directories. Passing synthetic tests alone
does not establish all-archive coverage or runtime compatibility. Independent
reference-byte comparisons and actual downstream resource checks must be
recorded separately.

## Observed verification, 16 November 2026

The archive suite passed all 40 checks. A fresh exported source snapshot of the
0.6 checkpoint built with Win32 MSVC and passed all ten CTest groups, while the
main working copy independently progressed on the next world reader.

The local port exported all entries from `s01.one` (76), `s01obj.one` (112) and
`playmodel/so_dff.one` (10). All 198 outputs match the unchanged Solybum/PRS C#
decoder byte for byte. That MIT implementation is pinned to commit
`ff68a7fb25c327746ebd29ca5b89b561fd50c2fe` with source hashes and built separately
under ignored `local/archive-oracle/`; it is not linked into the port.

The tracked `tests/reference_archive_oracle.py` is the repeatable driver.
Reports retain input/output hashes and consumed lengths under ignored
`build/archive-validation/`. This establishes expansion correctness for these
selected archives, not resource-loader behavior or all-format support.
