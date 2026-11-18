# Independent GameCube SET comparison

`tests/reference_set_oracle.py` is a separately authored Python reader for the
fixed-capacity GameCube SET layout. It parses the original bytes independently
of the port's C++ implementation, then checks the port's explicit local dump.
It does not execute HeroesPowerPlant or the original game's object loader.

## Corroborating primary source

The public HeroesPowerPlant layout reader at commit
`f5ac4e418a142b41d81b6f28f87dc97c37ba2954` establishes big-endian field reads,
2,048 slots of 0x30 bytes, the zero-list/zero-type inactive rule and misc-index
addressing. The inspected cached `LayoutEditorFunctions.cs` has SHA-256
`4ee1b9461ace20ba827a21fd1a2e9b6565634cb52290fd9f96f45998bb390179`.
No editor implementation is imported or linked into the comparison script.

The oracle independently uses Python's explicit big-endian unpacking for
three float32 positions and three signed int32 rotations. It preserves four
four-byte groups at offsets 0x18, 0x1C, 0x20 and 0x24 without assigning flag or
behavior meanings. The list/type pair, communication byte, range byte, misc
index and resolved payload offset remain independent comparison fields.

## Sparse slots and misc records

Every one of the 2,048 slots is inspected. An inactive record does not end the
scan, and its other bytes are not interpreted as live floats or pointers.
This distinction matters because inactive slots may contain arbitrary data.

The misc area starts at 0x18000 and must contain complete 0x24-byte records.
Every record retains its four opaque header bytes and 32 payload bytes,
including unreferenced records and record zero. A nonzero index addresses
`0x18000 + index * 0x24 + 4`. An out-of-range active reference fails; an inactive
record's arbitrary index is preserved only in its raw bytes.

The comparison requires this full-dump shape:

- `input_bytes`.
- `raw_slots`: 2,048 arrays of 48 byte integers.
- `objects`: active records, in original slot order, with `slot_index`,
  `position`, `rotation`, `raw_groups`, `list`, `type`, `communication_id`,
  `range`, `object_id`, `misc_index` and `misc_payload_offset`.
- `misc_records`: objects containing four-byte `header` and 32-byte `bytes`
  arrays, in original record order.

## Separate semantic and byte checks

Active scalar fields, slot order, integer rotations and raw groups must agree.
Positions must produce exactly the same binary32 values after JSON parsing;
there is no broad numeric tolerance. The script also re-encodes each active
record from the decoded fields and checks its original 48-byte representation.

JSON serializers may emit negative float zero as the integer `-0`, which loses
its sign when read back. Such a sign change is reported separately and treated
as numerically immaterial in the semantic check. Only that zero sign may be
restored from the original during active-field re-encoding.

Independently, all raw slots and misc header/payload arrays are concatenated
and compared with **every original input byte**, without normalizing anything.
This exact round-trip therefore proves preservation of signed-zero bits,
inactive junk, unknown groups and unreferenced misc data. It does not rely on
the active-field reconstruction for those preserved bytes.

## Running

First export the port inspector's full dump into ignored local storage. Then:

```powershell
scripts/invoke-python.ps1 -ScriptPath tests/reference_set_oracle.py -ScriptArguments @('--input','orig/G9SE8P/disc/files/s01_P1.bin','--port-dump','build/set-validation/s01_P1/dump.json','--report','build/set-validation/s01_P1/oracle.json')
```

The report must be a separate JSON file beneath this project's ignored
`build/`; linked report files and source/output aliases are rejected. The
report contains hashes, counts, discrepancies and round-trip results, not raw
object arrays. Original files, full dumps and reports stay local.

Budgets allow at most 4 MiB of original input, 65,536 misc records and a 32 MiB
port dump. Wrong lengths, invalid byte arrays, non-finite active positions or
bad active misc references fail. The fixed table must be complete; shorter
editor-written variants are outside this selected serialization contract.

## Observed source scan and authored checks

Read-only source scans on 18 November 2026 produced:

| Original layout | Active records | First active slot | Last active slot | Misc records |
| --- | --- | --- | --- | --- |
| `s01_P1.bin` | 564 | 499 | 1,062 | 1,024 |
| `s01_P2.bin` | 574 | 499 | 1,072 | 1,024 |
| `s01_P3.bin` | 479 | 499 | 977 | 1,024 |
| `s01_P4.bin` | 492 | 499 | 996 | 1,024 |
| `s01_P5.bin` | 494 | 499 | 992 | 1,024 |
| `s01_PB.bin` | 13 | 0 | 12 | 1,024 |
| `s01_DB.bin` | 486 | 7 | 493 | 1,024 |

The integrated Win32 inspector was compared against this independent reader on
18 November 2026 for all seven files. Every active field agrees, and all 135,168
input bytes per file round-trip exactly. Each comparison reports zero field and
zero raw-byte discrepancies. Local results are in `build/set-validation/`.
`scripts/validate-set.ps1 -BuildDirectory build/managed-win32` reproduces the
seven comparisons using the locally verified embedded Python runtime.

An entirely authored in-memory layout passed the exact comparison, while
separate changes to a position, rotation, raw group, inactive byte, misc payload,
slot index and misc index were all rejected. Additional checks covered inactive
NaN preservation, signed int32 extremes, finite/type checks and JSON zero-sign
handling. No original bytes were embedded in those checks or written here.

## Proof limits

A pass establishes the selected serialization and byte-preservation contract.
It does not establish which P1/P2/P3/P4/P5/PB/DB variant the game selects,
angle conversion or transform order, unknown flag semantics, model assignment,
communication behavior, object factories, culling, collision or gameplay.
No object ID is renamed as an implemented behavior.

Primary reference: [HeroesPowerPlant big-endian layout reader](https://github.com/igorseabra4/HeroesPowerPlant/blob/f5ac4e418a142b41d81b6f28f87dc97c37ba2954/HeroesPowerPlant/LayoutEditor/LayoutEditorFunctions.cs).
