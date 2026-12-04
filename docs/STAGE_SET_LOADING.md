# Stage SET loading on Win32

Checkpoint 0.19 connects the revision-0 stage layout selection and object
record import to `StageSetRuntime`. A stage prefix and caller-supplied team
and mode select the input files. The resulting records are available to the
existing task factory and communication rebuild under their compacted slot IDs.
Checkpoint 0.20 consumes these records in the [stage generator diagnostic](STAGE_GENERATOR.md).

## Run the component

```powershell
$tool = './build/managed-win32/Release/HeroesSetRuntime.exe'
$prefix = 'orig/G9SE8P/disc/files/s01'
& $tool --stage-prefix $prefix --team-index 0 --report build/stage-import.json
& $tool --stage-prefix $prefix --team-index 0 --slot 499 --factory sample2 --ticks 32 --report build/stage-task.json
```

The first command reports every imported record, including the original bytes
and settings payload. Keep reports from original layouts under an ignored local
directory. The second explicitly selects Sample2 and supplies the diagnostic's
centered player history.

Stage selection always requests `_PB.bin` then `_DB.bin`. With a team present,
mode 2 adds `_P5.bin`. Other modes use `_P1.bin` through `_P4.bin` for team
indices 0 through 3. Omitting the team requests only the two base files.
An absent named layer contributes zero records and retains its position in
the file order. The host reports an error for an entirely absent selection,
a malformed existing file or an unsupported team index used in a lookup.

For a custom ordered set, repeat `--stage-layout path` up to three times.
Each explicit file must exist. The older `--input` diagnostic continues to
address the original file slot directly.

## Record import

The loader scans the 2,048 slots in each file and appends entries with bit 0
set in the first big-endian condition word. List/type zero is valid here.
It preserves the file slot and layout index separately from the compacted
runtime slot. The static inspector keeps its own list/type selection policy.

For each imported record, clear mask `0x52` in word 0 and `0x10` in word 2.
Copy word 3 into word 1. Keep mask `0x080000ff` from word 0 and take the
complementary bits from word 2. Positions and angles retain their serialized
bits. Finite position checks apply when native behavior consumes the placement.

Each nonzero file settings index selects 32 payload bytes after its four-byte
header. Each reference gets a separate owned copy, including repeated references.
Native settings IDs start at one. The combined capacities are 2,048 records and
1,023 payloads. The Win32 loader checks file bounds, settings indices and both
capacities before publishing the stage. File indices never become native pointers.

## Reference and checks

The local G9SE8P revision-0 DOL has SHA-1
`9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8`. The public symbol map from
`Jovinull/sonicheroes` at `c1a87472d74ce6a82051d9340e4c4f1e32276c53` is
pinned in `upstream.lock.json`. The Win32 implementation was written from
observations of these components. The repository contains no extracted instructions.

| DOL component | Address | Bytes | SHA-256 |
| --- | --- | ---: | --- |
| File read and open-failure return | `80042048` | 208 | `9592f4e9904253ec97e1adfaebae34de8868d6b591cd7354de6fe8de7d545486` |
| Caller containing table setup and filename selection | `8005A960` | 912 | `16abcf27fc5ca0aa631b93afd0ab085fa1e20e843c60cc8601a54355fd5ae16d` |
| Layout import | `8005ACF0` | 716 | `587fb6e60c8acfa8804213f289b998a581f34e9cae12f48ff01e6183eb573a48` |

The optional local comparison uses Python and Unicorn 2.1.4. It executes the
original caller's table initialization and filename branches, observes the file
requests, then runs the original PowerPC traversal and its own memcpy. The
harness supplies the caller inputs, filename formatting, file bytes and mapped
memory. The open-failure return and the caller's zeroed scratch buffer were
inspected separately. Disc I/O and a complete console runtime are outside this check.

```powershell
python tests/stage_set_reference.py --dol orig/G9SE8P/disc/sys/main.dol --report build/stage-import.json --stage-prefix orig/G9SE8P/disc/files/s01 --team-index 0
```

For an extracted local wheel, pass `--unicorn-dir path`. The verification used
the win_amd64 cp37-abi3 Unicorn 2.1.4 wheel with SHA-256
`d7107500c64ce5c168fbff6bef9485b5db1350050036f4cea568650cf8bdbdf5`.
The emulator is optional and runs separately from the native build and CTest.

The Release comparison covered 60 stage prefixes, the available base sets and
each present P1 through P5 variant. All 151 selections matched across 85,426
record observations and 81,103 settings copies. Totals include shared layers
loaded in multiple selections. Checks covered compacted order and provenance,
the four condition words, placement and ID bytes, settings indices and payloads.
All six Seaside Hill selections were included. The team-0 run loaded 1,063
records and 1,021 payloads. An explicit Sample2 trial on its compacted slot 499
ran 32 ticks in Release and Debug, freed all 13 native task allocations and
reduced the communication list from 1,010 members to 1,009 at SetEnd.

The asset-free CTest harness exercises exact capacities, overflow by one,
references shared between slots, missing named layers, malformed or missing
explicit inputs, failure after a valid first file and protected output paths.
The full suite passed all 40 groups in Win32 Release, Debug and Release
AddressSanitizer. The 48 import checks also passed with Windows PowerShell 5.1.
