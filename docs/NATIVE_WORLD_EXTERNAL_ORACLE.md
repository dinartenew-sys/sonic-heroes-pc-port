# Constrained external native-data oracle

The native world reader has been compared with the **unchanged public `NativeDataGC` constructor** from RenderWareFile, commit `7df8dee1a27ede0cf9164245214d7c9c3afbf99a`. This is an executed external decoder, not a second authored implementation of native attribute decoding.

The smallest native sample passed first. The comparison then passed against all 63 local Seaside inspector dumps: 84,076 emitted triangles and 24,914 primitive commands. Every oriented face matched, including material ID and complete float32 position, UV, and normalized RGBA attributes. Expanded vertex counts also matched. Adjacent inspector `decode.json` reports supplied matching degenerate, primitive, display-list, and populated-leaf counters. No original buffers or decoded arrays were saved by this oracle; source assets and inspector dumps remain in ignored local directories.

## Source and execution boundary

`scripts/build-native-world-oracle.ps1` fetches five public files at the pinned commit into ignored `local/native-world-oracle/sources`, verifies their exact SHA256 values, and compiles them with the installed Roslyn `csc.exe`. It installs no runtime or SDK. The files are `NativeDataGC.cs`, `Shared.cs`, `Color.cs`, `Vertex2.cs`, and `Vertex3.cs`. Their code is unchanged, including the native reader's known limitations. The cache and resulting executable are not vendored project source.

The native reader blob is `b6714f2b82053e1ad11d9cf635023a7c9a539025`; its exact UTF8 source SHA256 is `7115e57919ae227fc2671a9d0b14f28a114c7e46da9bd9a01a82f167e12744f3`. The other files' hashes are pinned in the builder and Python adapter. A build manifest records source, authored adapter, and executable hashes. The comparison checks that manifest before execution, so stale or modified caches/executables fail.

The authored Python adapter reads the RW container, obtains each native leaf's BinMesh material order, and preflights a narrow input gate. It sends an in-memory envelope to the authored C# adapter. For each leaf, that adapter creates a fresh `Shared.MaterialList` in mesh order (duplicates retained), starts a bounded stream immediately after platform ID 6, and calls `new NativeDataGC(reader, false)`. There is no `fixFlag` retry, skipped matrix byte, patched source, or rewritten native byte decoder.

The constructor returns decoded arrays and independent attribute-index corner lists. The authored adapter expands strips using the ordering corroborated by [HeroesPowerPlant's BSP exporter](https://github.com/igorseabra4/HeroesPowerPlant/blob/f5ac4e418a142b41d81b6f28f87dc97c37ba2954/HeroesPowerPlant/LevelEditor/Models/BSP_IO_Heroes.cs). The Python comparison canonicalizes only cyclic corner rotations and compares **multisets**, preserving winding and duplicate faces. Positive and negative zero are considered equal; every other position/UV/RGBA float32 bit must match. A triangle with repeated exact positions is omitted and counted after parity advances, matching the port's stated preview policy.

This independently checks native byte decoding and indexed attributes on the gate below. It does not independently verify the authored outer-world/material parser, material names/effects, the degenerate-removal policy, front-face/culling conventions, world transforms, visibility, collision, gameplay, or broader GX features. The converter and HPP share a decoder lineage; they are not two separate native oracles.

## Accepted oracle gate

- One native world with canonical POS9/CLR0-11/TEX0-13 attributes, tight strides 12/4/8, increasing array starts, and zero trailing descriptor bytes.
- Native header and all array/display-list ranges must be complete, bounded, and unambiguous. Display lists precede arrays.
- Only VAT-0 `0x98` strips, with 3–255 corners and a zero high count byte. The original implementation reads only the low byte.
- Independent U8/U16 attribute indices are permitted, but referenced U16 values must remain below 32768. The original implementation uses signed16.
- No guessed per-corner byte, alternate VAT, normal stream, packed float alternative, secondary UV, or padded stride. The original reader ignores stride.
- Input bytes, native leaves, descriptors, meshes, commands, and corners are bounded before the external constructor executes.

All 63 examined resources meet this gate. Their largest command has 108 corners and their used U16 indices stay below the signed boundary. Broader BE16 counts, unsigned high indices, padded strides, and triangle/fan commands are covered by authored host tests, not by this external comparison.

## Reproduce

Run from the port root after building the inspector and producing private native model dumps. The builder prints only the executable path on success:

```powershell
$oracle = & .\scripts\build-native-world-oracle.ps1
& .\scripts\invoke-python.ps1 -ScriptPath .\tests\reference_native_world_external_oracle.py -ScriptArguments @(
    '--input', '.\build\archive-validation\s01\entries\S01_AFNS_07.RG1',
    '--oracle', $oracle,
    '--source-cache', '.\local\native-world-oracle\sources',
    '--port-dump', '.\build\native-world-validation\S01_AFNS_07\decoded-world.json',
    '--port-root', '.', '--report', '.\build\native-world-smallest-external-oracle.json'
)
```

For the complete examined corpus, use the directory mode. It looks up `<resource stem>/decoded-world.json` and adjacent `decode.json` for each source:

```powershell
& .\scripts\invoke-python.ps1 -ScriptPath .\tests\reference_native_world_external_oracle.py -ScriptArguments @(
    '--input', '.\build\archive-validation\s01\entries',
    '--oracle', $oracle,
    '--source-cache', '.\local\native-world-oracle\sources',
    '--port-dump-dir', '.\build\native-world-validation',
    '--port-root', '.', '--report', '.\build\native-world-corpus-external-oracle.json'
)
```

Reports contain source hashes, counters, and canonical face digests, without vertex arrays. Reports must be distinct JSON outputs inside the explicitly supplied port root's ignored `build` directory. Do not commit caches, executables, original assets, inspector dumps, screenshots, or private validation reports.
