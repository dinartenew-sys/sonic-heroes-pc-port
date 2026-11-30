# Collision shape evidence and integration requirements

Gate 12 still uses a host-authored four-unit sphere for every member. This
audit does not establish original character dimensions or replace that sphere.
Reference: Jovinull/sonicheroes commit
`2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`; source hashes are pinned in
[`upstream.lock.json`](../upstream.lock.json).

## What the reconstructed source establishes

| Source | Observation | Limit |
| --- | --- | --- |
| `include/game/c_colli_react.h` | `CCL_INFO` contains four byte fields, a 32-bit attribute, center, three scalar dimensions, a reactor pointer and three angles. | This generic object-contact record is not a per-character body profile. |
| `src/game/Init__7C_COLLIFP8CCL_INFOiUc.cpp` | `C_COLLI::Init` copies `count` records of 0x30 bytes into owned storage, clears hit state and calculates a range. The byte at offset 1 selects the range formula. | This local reconstruction calls that byte `kind`; the shared header calls it `form`. Neither name proves the primitive's meaning. |
| `src/game/CalcRange__7C_COLLIFv.cpp` | Each record contributes center length plus an extent: selector 0 uses x, 8 uses x+y, 1/2/3/10/11 use length(x,y), and other selectors use length(x,y,z). | A bounding range is not a narrow collision shape. The source explicitly leaves primitive names unknown. |

The GameCube record layout is:

| Offset | Serialized field |
| --- | --- |
| 0x00..0x03 | Four one-byte values (`kind`, `form`, `push`, `damage` in the shared header) |
| 0x04 | Big-endian 32-bit attribute |
| 0x08 | Three big-endian floats for the center |
| 0x14 | Three big-endian floats for dimensions a/b/c |
| 0x20 | 32-bit GameCube reactor pointer |
| 0x24 | Three big-endian 32-bit angles |
| 0x30 | End of record |

Do not overlay a native C++ structure on these bytes. An x64 reactor pointer
changes the native layout, and the original pointer must never be dereferenced
by the host. These records also must not be mistaken for the static collision
resource's triangle records or the authored translating-box representation.

## Evidence still required before character integration

1. Trace each character's initialization and action-dependent changes to the
   actual collision records. The generic initializer alone supplies no roster
   mapping, default dimensions, center convention or state transitions.
2. Trace primitive dispatch and contact consumers. A range formula cannot
   distinguish a capsule from another shape with the same bounding radius,
   or establish which record controls terrain response versus object hits.
3. Validate any original table reads against the verified local executable's
   section mapping and record bounds. Keep extracted records and dumps ignored;
   commit only independently reviewable source, contracts and authored tests.
4. Integrate supported shapes consistently across terrain and solid sweeps,
   final-overlap detection, recovery and diagnostic rendering. Check shape
   transitions in confined space, each roster, and both host pointer widths.

Current status: source inspection established the generic layout and range
selection above, but did not establish the player mapping or primitive dispatch.
No character-specific numeric dimensions can be inferred from this evidence.
The next source investigation should locate the player initialization callers
and their record arguments, then follow the selected primitive's contact path.

The Win32 CMake configure check passed with the three new source pins, checking
all locked source hashes and the clean, pinned upstream checkout.
The current runtime verification remains the matrix recorded in PROGRESS.md;
this audit executes no new gameplay component and claims no retail parity.
