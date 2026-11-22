# Explicit serialized-condition communication replay

`HeroesSetCommunication` reads a complete supported SET layout, derives an
explicit diagnostic runtime table from all 2,048 raw slots, and executes the
unchanged reconstructed original communication-list rebuild for requested byte
IDs. The independent Python oracle partitions those raw slots into stable ID
buckets and checks every returned slot, endpoint and bidirectional link.

The required mode is **`serialized-condition-replay`**. Reading the serialized
word at `0x18` as a runtime condition word is an authored data interpretation.
This does not implement the original loader, activate objects, select factories,
instantiate models, spawn enemies or run their communication behaviors. A
serialized nonzero list/type pair and a runtime condition bit are different
tests. Neither this replay nor the original kernel proves their full loader
relationship.

## Source boundary and exact replay policy

The selected public reconstruction is `Jovinull/sonicheroes` commit
`2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`,
[`RebuildCommunicateIdList__10TObjSetGenFUc.cpp`](https://github.com/Jovinull/sonicheroes/blob/2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208/src/game/RebuildCommunicateIdList__10TObjSetGenFUc.cpp),
Git blob `b5e75929d68beaf2cc119d1f1855d923f5383d79`, normalized SHA-256
`b2745c19d341835e127abc727a911cf9530194caa8af545d0786481911b3cf9d`.
The oracle verifies this source identity before original-data work. CMake
separately verifies the pinned clean upstream checkout and source hashes.

The original function scans a real native 2,048-entry table, selecting records
whose `flags & 1` is nonzero and whose communication byte matches the requested
ID. It appends in slot order and updates native previous/next pointers and the
selected head/tail. The checked bridge owns its real typed arena, serializes
access, resets its state for each call, and returns value indices. No native
pointer or serialized offset escapes through the public result. See
`SET_COMMUNICATION.md` for ABI, lifetime, concurrency and original-source tests.

The CLI's separate replay adapter uses the existing bounded SET reader, then
visits **every** `raw_slots` entry, including zero list/type pairs. For each slot
it decodes four bytes at `0x18..0x1b` as unsigned big-endian `condition_flags` and
copies the byte at `0x2a` as `communication_id`. It supplies those values without
changing flags, inferring activation or filtering through the reader's list of
present objects. The rest of the serialized record is not overlaid as a native
runtime object. Opaque inactive positions/misc indices remain governed by the
existing reader's serialization contract.

The reader retains all 2,048 fixed `0x30`-byte slots and validates the complete
misc-record tail. Default input budget is 4 MiB, with at most 65,536 misc records;
normal present-slot position/misc validation remains in effect. A malformed
resource rejects the batch rather than supplying a partial table. The parser
and this replay implement no game object behavior.

## Bounded manifest, explicit mode and report

```text
heroes_set_communication_queries 1
# All values are decimal communication IDs, not object or slot IDs.
id 0
id 7
id 255
```

The UTF-8 text manifest supports a BOM, empty lines and `#` comments. Its first
noncomment record must declare exactly version one. Each following record is
`id` plus one complete unsigned decimal byte token. IDs must be unique and lie
in `0..255`; each batch has 1..256 queries and at most 1 MiB of manifest text.
Negative, quoted, oversized, repeated, extra or malformed tokens fail. The ID
byte domain makes 256 the complete maximum unique query set.

```powershell
build/managed-win32/Release/HeroesSetCommunication.exe --input orig/G9SE8P/disc/files/s01_P1.bin --queries build/set-communication-validation/s01_P1/ids.queries --report build/set-communication-validation/s01_P1/results.json --mode serialized-condition-replay
```

`--input`, `--queries`, `--report` and the explicit unique `--mode` are all
required. No original-activation mode is offered. Unknown, repeated, missing or
empty options fail before executing the kernel. The interpretation label is
also written into the report and command-line result.

The JSON format is `sonic-heroes-set-communication-v1`. The root records `passed`,
`mode`, `policy`, input name/bytes, fixed slot count, query count and error, plus
the constant condition/ID offsets and `no_slot: 65535`. Its counts distinguish:

- `serialized_present_count`: slots with a nonzero serialized list/type pair.
- `eligible_slot_count`: all raw slots whose replay condition bit zero is set.
- `eligible_zero_object_id_slot_count`: eligible slots with a zero list/type pair.

Each result contains `communication_id`, `ok`, `error`, `head`, `tail` and
`entries`. Every entry has numeric `slot`, `previous` and `next` indices. On a
successful empty list, head and tail are `65535` and entries are empty. That
value is an authored no-slot sentinel for an original null pointer. Nonempty
indices lie in `0..2047`. Failed result endpoints are JSON null; no partial
batch may declare success. Complete reports contain original membership-derived
data and stay local and ignored.

Exit zero means the entire requested replay succeeded, one means resource or
rebuild failure, and two means manifest/command/output error. Resource failures
write a fresh failed report with no successful result list. Early syntax/output
failures need not replace an older report, so callers must check the current
exit code. Existing JSON reports are replaced only after writing/flushing/closing
a new temporary file in their destination directory. Input/manifest identities,
case-insensitive paths, real hardlinks and output reparse ancestors are checked
before writes and again before atomic replacement.

## Independent original-data comparison

`tests/reference_set_communication_oracle.py` uses the independently authored
SET parser in `tests/reference_set_oracle.py`, then computes expectations directly
from its raw bytes. It never reads the C++ layout dump or kernel result to
construct membership. In one pass over raw slot order it appends eligible slot
indices to 256 buckets. This differs from the original function's repeated
per-ID native pointer scan.

For each of the seven Seaside variants, the oracle requests **all 256 IDs** in
one bounded batch. It checks the interpretation labels, exact counts, every ID
and success field, exact head/tail and every ordered slot/previous/next link.
Missing, duplicate, reordered or extra membership fails. Together the expected
buckets partition every eligible slot exactly once, including any zero-list/type
slot. JSON booleans cannot stand in for integer IDs or endpoints. There is no
floating-point tolerance or result-driven case selection.

```powershell
scripts/invoke-python.ps1 -ScriptPath tests/reference_set_communication_oracle.py -ScriptArguments @('--self-test')
scripts/invoke-python.ps1 -ScriptPath tests/reference_set_communication_oracle.py -ScriptArguments @('--project-root',[string]$PWD,'--cli',(Join-Path $PWD 'build/managed-win32/Release/HeroesSetCommunication.exe'),'--output-dir',(Join-Path $PWD 'build/set-communication-validation'))
```

Use the Debug executable and a separate output directory to check that
configuration. Default inputs are `s01_P1/P2/P3/P4/P5/PB/DB.bin`. Up to eight
explicit `--input` paths with distinct case-insensitive stems are supported.
`--generation-only` reads and computes coverage in memory without writing or
executing the CLI; it is explicitly labelled as generation, not agreement.
Input and report reads are bounded to the 4 MiB acceptance budget plus one
overflow-detection byte; larger inputs/reports fail.

All generated paths must lie below the selected project's ignored `build/`.
Before the first directory/file mutation, the oracle enumerates every manifest,
CLI report, error log, per-input aggregate and final aggregate across all inputs,
then checks them against every input, executable and supporting script/source.
Canonical case-folded identities protect missing Windows case aliases; existing
file identities, link counts, symlinks and junctions are also checked. The same
guard runs again per write and before each CLI report. Oracle-authored files use
atomic replacement.

Aggregate reports contain hashes, counts and discrepancy messages, without raw
slot arrays, conditions, communication-ID lists or membership/link arrays. Full
CLI reports and generated manifests remain private local diagnostics. This
validation does not upload original assets or execute the installed co-op game.

## Authored coverage and observed data

The 34-check authored CLI suite passes in Win32 Release and Debug. Its synthetic
layout checks an eligible zero-list/type slot containing opaque NaN/misc garbage,
sparse chain `0 -> 499 -> 2047`, both endpoint IDs, all 256 IDs, empty and singleton
lists, unsigned big-endian flags, and nonzero flags with bit zero clear. It also
checks mandatory mode, malformed/bounded UTF-8 manifests, BOM/comments, real
hardlink/case aliases, unchanged inputs and replacement of an earlier successful
report by a resource failure. No original game file is needed by that suite.

Authored oracle self-checks independently cover partition order, zero-list/type
eligibility, ID zero/255, head/tail/link mutations, strict integer types, missing
results, interpretation-label changes and protected-output preflight. The retained
`set_communication_oracle_output_safety.ps1` invokes the actual Python entry
point with valid authored SET bytes at aggregate, per-input aggregate, case-only
aggregate and error-log aliases. It requires specific protected-identity rejection,
unchanged input hashes and no other generated outputs before rejection.

To reproduce the separate Python-dependent output-safety checks after building:

```powershell
tests/set_communication_oracle_output_safety.ps1 -PythonPath (Join-Path $PWD 'local/tools/python-3.15.2/python.exe') -OraclePath (Join-Path $PWD 'tests/reference_set_communication_oracle.py') -ProjectRoot ([string]$PWD) -QueryTool (Join-Path $PWD 'build/managed-win32/Release/HeroesSetCommunication.exe')
```

On 22 November 2026, the integrated Win32 Release build passed all 31 CTest
groups. The original kernel's 4,864-check suite and 34-check CLI suite also passed
in Debug. The retained oracle output-safety suite passed all 16 end-to-end checks.

Actual independent comparisons passed in both Release and Debug with zero
discrepancies across all seven resources and every ID. Each configuration checked
1,792 queries, complete membership of 3,102 eligible slots, 83 nonempty lists,
and every head/tail/previous/next value. The observed per-resource coverage was:

| Seaside variant | Eligible raw slots | Nonempty communication lists |
| --- | ---: | ---: |
| P1 | 564 | 10 |
| P2 | 574 | 13 |
| P3 | 479 | 11 |
| P4 | 492 | 33 |
| P5 | 494 | 13 |
| PB | 13 | 2 |
| DB | 486 | 1 |
| Total | 3,102 | 83 |

This is 1,792 ID queries per configuration. None of these original files has
an eligible zero-list/type slot; the authored fixture verifies that boundary.
Separate local aggregate reports retain source/executable/oracle/manifest/report
hashes for each configuration. This establishes only the explicitly labelled
replay and selected original kernel, not original runtime activation, factories,
spawning, enemy behavior or gameplay.
