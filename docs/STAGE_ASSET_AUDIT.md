# Seaside Hill asset and scene boundary

Inspected the verified North American revision 0 reference locally on
16 November 2026. Original files and decompressed output remain ignored and
local. This audit identifies a route to a static stage preview; it does not
establish stage gameplay, collision behavior or original scene rendering parity.

## Verified resource inventory

| Local input | Observed contents or role |
| --- | --- |
| `files/s01.one` | 76 compressed entries: 63 `.RG1` and 13 `.BSP`; every decoded entry is a RenderWare world, chunk type 11. |
| `files/s01obj.one` | 112 compressed entries: 101 DFFs, 5 UVB animations, 5 DMA animations and 1 ANM. |
| `files/textures/s01.txd` | Matching texture dictionary for the audited level-world and waterfall resources. |
| `files/s01_P1.bin` through `s01_P5.bin`, plus `s01_PB.bin` and `s01_DB.bin` | Fixed-capacity object placement variants, each 135,168 bytes. Their filename variants should remain distinct until their runtime selection is verified. |
| `files/s01_blk.bin` | 1,792 bytes; consistent with 64 records of a big-endian ID and six signed integer bounds (28 bytes). Exact runtime selection semantics remain unverified. |
| `files/s01_cam.bin` | 79,872-byte separate camera resource; not decoded by this audit. |
| `files/stage01D.rel` | Original configured stage module, already included in the eighteen reference-input hash checks. |

The independent parser consumed all 101 DFFs from `s01obj.one` as standard,
single-morph static geometry. This is input-format evidence, not proof that the
port's separate DFF reader accepts every one or implements their plugin behavior.
Examples include waterfall `S01_AFN_TAKI01.DFF` (entry 2, 67 vertices/78 triangles)
and breakable object `S01_KOWARE.DFF` (entry 10, 90 vertices/90 triangles).
Many such models have coordinates around their own origin; they are object
definitions and need separate placement information.

## ONE and compression evidence

The unchanged reconstruction's `one.cpp` and `one.h` describe a 256-by-64-byte
filename table and entry lookup by numeric ID. Actual stage archives confirm:

1. A little-endian RenderWare-like outer chunk of type 0.
2. A first child chunk of type 1 containing the 16,384-byte filename array.
3. Entry chunks whose IDs are 2 through 255 and index that array.
4. A **direct PRS bitstream** in each entry payload.

There is no extra twelve-byte compression header to skip. Although original
`ONEFILE::OpenData` advances through a chunk-header call, it passes the resulting
stream position **minus twelve** to `Expand2`, returning to the payload start.

`expasm.cpp::Expand2` reconstructs PRS literals, short and long backwards copies,
overlapping copies and the zero long-offset terminator. Its target-specific
pointer arithmetic and lack of source/output bounds should not be executed as
the Windows input-validation layer. The port supplies a bounded host decoder
with explicit failure reporting.

For an independent decompression oracle, `tests/reference_archive_oracle.py`
fetches unchanged MIT-licensed `Decompression.cs` and `Context.cs` from
Solybum/PRS commit `ff68a7fb25c327746ebd29ca5b89b561fd50c2fe`, verifies their
SHA-256 hashes, and compiles them with the installed Visual Studio Roslyn C#
compiler in ignored `local/archive-oracle/`. No .NET SDK or proprietary compiler
download is required. The two source files and helper executable are not linked
into the port. The optional harness is for known reference inputs, not a
replacement for the bounded production parser on arbitrary data.

The independent decoder successfully expanded all 76 `s01.one` and all 112
`s01obj.one` entries during this audit. The built port then explicitly exported
all 188 entries into a separate ignored review directory. **Every exported byte
matched the unchanged independent decoder: 76/76 and 112/112, zero differences.**
Raw evidence is in ignored `build/archive-reference-review/`. This verifies
extraction, not execution of the extracted stage code or resources.
The reusable comparison command is:

```powershell
py -3 tests/reference_archive_oracle.py --input orig/G9SE8P/disc/files/s01.one --port-directory build/seaside-extracted --report build/seaside-archive-oracle.json
```

The comparison directory must contain the port's explicit entry outputs using
their archive basenames. `--entry N` selects one entry. Reports record source,
input and output hashes, lengths and differing entries; original buffers stay
local and are removed from the comparison's temporary directory afterward.

## Actual visible level geometry path

Every `.RG1` in `s01.one` has world flags `0x4101000d`, including native geometry
bit `0x01000000`. These 63 worlds require a native GX resource/display-list
bridge; treating their payload as portable float geometry would be incorrect.

All thirteen `.BSP` worlds instead use flags `0x4001000d`, with that native bit
clear. Eleven `S01_K_*` worlds have no material texture names. Their collision
role is plausible but has not been proven here, so they should not be presented
as the game's main visible stage.

Two portable worlds **do** contain actual textured level geometry:

| Entry | Name | Geometry |
| --- | --- | --- |
| 55 | `S01_ONS_10.BSP` | 1,292 vertices, 1,292 triangles, 10 plane sectors and 11 leaf sectors. |
| 60 | `S01_ON_03.BSP` | 5,257 vertices, 5,745 triangles, no plane sectors and one leaf sector. |

Entry 55 is a practical first static level subset. Its two nonempty leaves
contain 514 vertices/436 triangles and 778 vertices/856 triangles; nine leaves
are empty. A reader must preserve those empty leaves rather than reject the
complete world. All selected leaf structures exactly fit the expected header,
position, prelight, UV and triangle arrays.

Its ten unique texture names all resolve in `textures/s01.txd`:

| Texture name | TXD index |
| --- | --- |
| `m1_5002` | 12 |
| `m1_2004` | 19 |
| `m1_2001` | 20 |
| `m1_1006` | 27 |
| `m1_1005` | 28 |
| `k1_rop02` | 48 |
| `k1_rop01` | 49 |
| `k1_kuj12` | 52 |
| `k1_kuj11` | 53 |
| `k1_kab12` | 55 |

The same dictionary's index 1 is `tk1_mizu`, referenced by the audited waterfall
DFFs. These exact-name matches avoid substituting unrelated textures.

### Portable world layout

Corroborated with HeroesPowerPlant's pinned RenderWareFile submodule
`7df8dee1a27ede0cf9164245214d7c9c3afbf99a`:

- The selected world struct is 64 bytes: root kind, inverse origin, aggregate
  triangle/vertex/plane/leaf counts, collision size, flags, maximum and minimum.
- A portable leaf struct begins with 44 bytes: material-list window base,
  triangle and vertex counts, maximum/minimum bounds, collision presence and
  unused fields. For selected flags, arrays follow as positions (12 bytes per
  vertex), prelight RGBA (4), UV (8), then triangles (8 bytes each).
- **World triangles differ from DFF triangles:** four little-endian u16 values
  are `(material, a, b, c)`. The leaf's material window base participates in
  resolving the world's material list.
- Native payloads and unsupported array combinations need explicit rejection.
  The observed inverse origins are negative zero; this does not establish a
  general policy for worlds with nonzero origins.

## Object placement data

The public HeroesPowerPlant reader at commit
`f5ac4e418a142b41d81b6f28f87dc97c37ba2954` uses **big-endian** SET records,
unlike portable RenderWare geometry. It scans 2,048 slots of 0x30 bytes, followed
by the separate misc-parameter area at file offset 0x18000.

| Slot offset | Stored fields |
| --- | --- |
| 0x00 | Position: three big-endian float32 values. |
| 0x0C | Rotation: three big-endian signed 32-bit angle values. |
| 0x18, 0x20 | Two four-byte flag/unknown groups used by the editor. |
| 0x1C, 0x24 | Additional four-byte groups skipped by that editor; preserve them. |
| 0x28 | Object list byte, then object type byte. A zero/zero pair is an unused slot. |
| 0x2A | Communication/link byte, then range byte. |
| 0x2C | Big-endian misc-record index. A nonzero index addresses `0x18000 + index*0x24 + 4`. |

The reconstructed `SETDATA_PARAM` corroborates positions, integer angles,
condition groups, combined unique ID, communication ID, range and a runtime
parameter pointer. Conversion from serialized misc index to that runtime
pointer and all flag meanings remain separate implementation work.

Observed active slots are P1=564, P2=574, P3=479, P4=492, P5=494, PB=13 and
DB=486. These are sparse tables; the first nonempty P1 slot is 499, so stopping
at the first empty record would lose valid placements.

Minimal public object-ID corroboration includes list/type `0001` spring,
`0003` ring, `000B` dash panel, `000E` checkpoint, `0105` moving ruin, `0180`
flower patch and `0181` sea pole. An object ID is not a gameplay implementation;
placing a static model or marker must not imply that its behavior works.

## Next concrete scene checks

1. Match the port's ONE exports against the independent PRS decoder.
2. Decode entry 55's portable world with full leaf/material/index bounds.
3. Resolve its exact textures from `s01.txd` and display that static subset in
   its original coordinate system, with an explicitly diagnostic camera.
4. Compare parsed vertices, UVs, triangles and material assignments independently
   before using SET placements for additional static props.

This route gives real stage-resource evidence while leaving the 63 native
worlds, visibility/block selection, camera playback, animation, collision and
gameplay visibly unfinished.

Primary references: pinned reconstruction `one.cpp`, `expasm.cpp` and `setObj.h`;
[Solybum PRS source](https://github.com/Solybum/PRS/tree/ff68a7fb25c327746ebd29ca5b89b561fd50c2fe/src/PRS);
[HeroesPowerPlant SET reader](https://github.com/igorseabra4/HeroesPowerPlant/blob/f5ac4e418a142b41d81b6f28f87dc97c37ba2954/HeroesPowerPlant/LayoutEditor/LayoutEditorFunctions.cs);
[public object names](https://github.com/igorseabra4/HeroesPowerPlant/blob/f5ac4e418a142b41d81b6f28f87dc97c37ba2954/HeroesPowerPlant/Resources/Lists/HeroesObjectList.ini);
and [RenderWareFile portable leaf reader](https://github.com/igorseabra4/RenderWareFile/blob/7df8dee1a27ede0cf9164245214d7c9c3afbf99a/RenderWareFile/Sections/Structs/AtomicSectorStruct_0001.cs).
