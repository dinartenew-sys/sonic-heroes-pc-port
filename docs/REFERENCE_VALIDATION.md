# Validating the local GameCube reference

The Windows port uses a pinned public reconstruction targeting North American
GameCube Sonic Heroes, `G9SE8P`, revision 0. A matching disc header alone does
not establish that the executable and stage modules are the expected originals.

## Repeatable input check

After local extraction, run:

```powershell
powershell -ExecutionPolicy Bypass -File scripts/verify-reference.ps1
```

Defaults:

- Input directory: ignored `orig/G9SE8P/disc/`.
- Output report: ignored `build/reference-validation.json`.

To check another extracted directory, supply `-DiscRoot`. `-ReportPath` may
select another Git-ignored JSON report inside this project's `build/`, `out/` or
`local/reports/`, outside the input directory. Linked paths are rejected. The script reads originals without changing them. It does not
extract discs, download tools or compile anything.

The check requires a clean `upstream/` checkout at the commit recorded in
`upstream.lock.json`. It verifies the disc ID, first-disc index, revision and
GameCube magic in `sys/boot.bin`, then compares SHA-1 hashes for:

- `sys/main.dol`.
- Seventeen configured `files/<module>.rel` inputs.

Expected hashes come from the pinned public
`upstream/config/G9SE8P/build.sha1`. Its rebuilt output paths are mapped by
module basename to the extracted input locations; no originals are copied into
build-output paths. Unexpected manifest syntax, duplicate entries, absent
files, header disagreement or hash mismatches fail the check. A failure returns
a nonzero process exit code. Once the report destination is validated, completed
and failed checks write an ignored JSON report with relative input names,
expected/actual hashes, pass counts and reference commit; absolute user paths
are excluded.

`stage00D.rel` ships on the disc but is not one of the configured modules. The
reconstruction excludes it because its module ID duplicates `stage01D`'s.
The eighteen hashes therefore do not cover every asset on the disc.

## Observed checks, 16 November 2026

At pinned upstream commit `c1a87472d74ce6a82051d9340e4c4f1e32276c53`, the
actual extracted North American reference passed the header and all eighteen
configured hashes. Separate ignored stand-ins confirmed that missing files
fail, one corrupted executable fails with seventeen remaining matches, and a
wrong-region header fails even when all eighteen artifact hashes match.
The real originals were read-only throughout these checks.

## What a pass establishes

**VERIFIED INPUTS:** the extracted header and eighteen configured original
artifacts match the pinned reconstruction's expected North American release.
This enables subsequent source and runtime investigations with the correct
reference inputs.

**NOT ESTABLISHED:** a rebuilt GameCube executable, objdiff source matching,
complete source reconstruction, console runtime parity or a playable Windows
port. Those require separate checks. A source build may retain unreconstructed
retail objects even when its final hashes match.

The importer uses the public
[decomp-toolkit disc commands](https://github.com/Jovinull/decomp-toolkit/blob/v1.8.3-sh1/README.md#disc-verify)
to read RVZ directly. Its binary is pinned by version, source commit, URL and
SHA-256 in `tools.lock.json`, matching the GitHub release asset's published digest.
The actual decompressed disc passed the bundled Redump comparison and SHA-1
`dd752c8aa64f2f043c32be0f0bd5b8617357bfe6`.

The pinned tool can print a digest mismatch yet return zero. Consequently
`verify-disc-log.ps1` independently requires exactly one actual SHA-1 result
matching `upstream.lock.json`; an exit code alone never establishes a match.
Missing and wrong digest outputs were tested and rejected.

An extraction-complete marker tied to the image SHA-256 records successful
extraction and file count. Import refuses to reuse an unmarked, different or
count-mismatched extraction. The initial local extraction completed before the
import script was authored; its marker records that observed successful run.
The marker is completion evidence, not a substitute for hashing modified assets.

Original images, extracted executables/modules/assets and raw reports stay
local in ignored directories. Only reusable scripts and reviewed facts belong
in GitHub.
