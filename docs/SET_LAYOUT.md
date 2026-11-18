# Bounded GameCube SET placement reader

This component reads the original Heroes GameCube fixed-capacity placement
serialization. It preserves source data for later scene/object integration; it
does not instantiate objects or implement their behavior, condition flags,
communication, culling, collision or team-specific layout selection.

## Source evidence and implementation boundary

The public HeroesPowerPlant reader at commit
`f5ac4e418a142b41d81b6f28f87dc97c37ba2954` scans 2,048 records of 0x30 bytes.
Its big-endian field accesses and misc-index calculation corroborate this
reader's serialization rules. The pinned reconstruction's
`include/game/setObj.h::SETDATA_PARAM` independently corroborates positions,
integer angles, four condition groups, the combined ID, communication ID and
range. Its runtime `setBuffer` pointer is not serialized as a Windows pointer.

`host/src/set_layout.cpp` is new bounded host code. It does not execute the
original object loader or use successful dummy engine services. Public source
is evidence for the independently written parser, not imported implementation.

| Slot offset | Interpretation |
| --- | --- |
| 0x00 | Three big-endian float32 positions. |
| 0x0C | Three big-endian signed int32 angles, preserved as stored. |
| 0x18, 0x1C, 0x20, 0x24 | Four raw four-byte groups; roles remain unimplemented. |
| 0x28 | Object-list and object-type bytes; their big-endian pair is `object_id`. |
| 0x2A | Communication/link byte and range byte. |
| 0x2C | Big-endian misc-record index; zero means no referenced settings. |

Only a list/type pair of zero/zero denotes an inactive slot. Slots are sparse:
an unused record never terminates scanning. Every original 48-byte slot remains
available in `raw_slots`, including inactive fields. Only active records are
semantically decoded and checked for finite positions and valid misc indices.
Inactive bytes may be garbage; interpreting them as live positions or pointers
would lose valid sparse inputs or reject irrelevant padding.

The misc area starts at file offset 0x18000. It consists of complete 0x24-byte
records, with four opaque header bytes followed by 32 opaque settings bytes.
A nonzero index references `0x18000 + index * 0x24 + 4`; index multiplication
uses widened arithmetic before bounds checks. The reader preserves every misc
record, including unreferenced record zero. It does not validate guessed header
identifiers or interpret the settings as object-specific types.

## API and bounds

`port/set_layout.hpp` exposes `ReadMemory` and `ReadFile`. The result retains
the input length, all 2,048 raw slots, active objects with original slot indices,
and raw misc records. Active fields retain positions, integer rotations, all
four raw groups, list/type/link/range bytes, the misc index and resolved payload
offset. Failure returns no partial layout.

The fixed slot table must be complete. The remaining byte count must be a whole
number of misc records; shorter editor-written layouts or unexplained trailing
bytes are explicitly outside this first reader. Defaults limit input to 4 MiB,
active objects to 2,048 and misc records to 65,536. Counts and lengths are checked
before allocation. Referenced records must be completely present. Large or
negative-pattern indices cannot wrap into the slot table or another record.
File reads reject absent, oversized or observably changing input.

No rotation conversion is applied here. The public editor uses binary angles
and a Y/X/Z transform order, while the authored preview-scene API has its own
X/Y/Z degree convention. These are distinct boundaries: callers must explicitly
establish the original object placement/rotation contract before integration.
No object ID is assigned an invented model or gameplay implementation.

## Authored verification

The suite contains a wholly authored sparse table with entries at slots 499
and 2,047, nontrivial big-endian values, all four opaque groups and two referenced
misc records. It checks inactive raw preservation, scan order, finite active
positions, signed rotations, exact payload offsets, missing/truncated inputs,
unaligned misc tails, invalid/wrapping indices, failure without partial output,
count/byte budgets and binary file reads. No original game bytes are fixtures.

Actual input counts and independent source-data comparisons must be recorded
separately after integration. Original layouts, full dumps and raw evidence stay
local in ignored directories. Passing this reader's checks does not establish
that a scene selects the correct variant or that any placed object's behavior
works.

Primary references:
[HeroesPowerPlant layout reader](https://github.com/igorseabra4/HeroesPowerPlant/blob/f5ac4e418a142b41d81b6f28f87dc97c37ba2954/HeroesPowerPlant/LayoutEditor/LayoutEditorFunctions.cs),
[binary-angle conversion](https://github.com/igorseabra4/HeroesPowerPlant/blob/f5ac4e418a142b41d81b6f28f87dc97c37ba2954/HeroesPowerPlant/ReadWriteCommon.cs),
and [editor placement transform](https://github.com/igorseabra4/HeroesPowerPlant/blob/f5ac4e418a142b41d81b6f28f87dc97c37ba2954/HeroesPowerPlant/LayoutEditor/SetObjectHeroes.cs).
