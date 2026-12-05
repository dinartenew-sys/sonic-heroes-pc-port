# Collision shape evidence and integration requirements

Gate 12 still uses a host-authored four-unit sphere for every member. This
audit does not establish original character dimensions or replace that sphere.
Reference: Jovinull/sonicheroes commit
`c1a87472d74ce6a82051d9340e4c4f1e32276c53`; source hashes are pinned in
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

## Contact responders are a separate source path

The pinned `CCL_REACTOR` declarations and definitions describe responses on a
generic collision record. `TRANS` adds a translation and clears output pitch
and roll; `TRANSROTS` adds a translation and sets pitch and roll; `TURNTABLE`
adds translation, applies a yaw-driven horizontal offset around its stored
direction and adjusts the returned angles; `PUSHPULL` accumulates the supplied
position in its parameter vector and returns `CCL_REACTION_PUSHPULL`. These
classes do not define a body's primitive, dimensions or surface material.

`fn_8003CC18` selects a hit polygon from object types 4 and 5 when the player's
collision/action flags allow it. `fn_80040860` refreshes the player collision
block and selects an object hit. It forms a vector from the object/player
position offset, replaces its y component with a constant, normalizes it and
scales it by the negative player speed. It writes the push vector, velocity and
yaw, then updates the action frame from that velocity. This establishes one
reconstructed player/object response path, while the selected hit categories
and its relation to the initialized character records remain unresolved.

A symbol search of the pinned reconstructed C++ finds the reactor constructors
and virtual `React` definitions, but no reconstructed call-through that links
them to those player hit paths. The support selector returns an object and a
polygon; it does not establish platform transform ownership or carry policy.
Keep these APIs separate from character shape and terrain material decoding
until their creation and dispatch paths are traced. The added source pins cover
`c_colli_react.cpp`, `fn_8003CC18.cpp` and `fn_80040860.cpp`.

## Evidence still required before character integration

1. Trace each character's initialization and action-dependent changes to the
   actual collision records. The generic initializer alone supplies no roster
   mapping, default dimensions, center convention or state transitions.
2. Trace primitive dispatch and contact consumers, including the link between
   generic reactor calls and player hit responses. A range formula cannot
   distinguish a capsule from another shape with the same bounding radius,
   or establish which record controls terrain response versus object hits.
3. Validate any original table reads against the verified local executable's
   section mapping and record bounds. Keep extracted records and dumps ignored;
   commit only independently reviewable source, contracts and authored tests.
4. Integrate supported shapes consistently across terrain and solid sweeps,
   final-overlap detection, recovery and diagnostic rendering. Check shape
   transitions in confined space, each roster, and both host pointer widths.

## Verified local initialization trace

A static scan of the user-supplied `main.dol`, after matching its SHA-1 to the
pinned input manifest, found 36 direct linked branches to `C_COLLI::Init` at
`0x8003C200`. This scan covers direct calls in DOL text sections; it does not
claim to enumerate indirect calls, inlined initializers or REL callers.

Twelve early callers form three groups. At each call, the local scan checked
the argument-building instructions: object offset 0x28, record-array address,
record count, and collision kind 0. Each complete array fits a mapped DOL
section. The corresponding functions have symbol-map entries but no
reconstructed C++ bodies in the pinned checkout.

| Candidate constructors | Shared record array | Record count |
| --- | --- | --- |
| `80071968`, `80071E04`, `800721F0`, `80072610` | `80246468` | 6 |
| `8007C0A4`, `8007C480`, `8007C82C`, `8007CC84` | `80249B64` | 2 |
| `80087FE4`, `80088398`, `8008873C`, `80088ADC` | `8024CD28` | 4 |

Direct calls to all twelve constructors occur in `fn_8009D9D0`. Its jump table
at `0x8024FCB4` maps selectors 0..11 as follows:

| Selector | Constructor | Selector | Constructor | Selector | Constructor |
| --- | --- | --- | --- | --- | --- |
| 0 | `80088ADC` | 1 | `80072610` | 2 | `8007CC84` |
| 3 | `8008873C` | 4 | `800721F0` | 5 | `8007C82C` |
| 6 | `80088398` | 7 | `80071E04` | 8 | `8007C480` |
| 9 | `80087FE4` | 10 | `80071968` | 11 | `8007C0A4` |

The local check matched each table target to its direct constructor call.
These selectors are not the host `Character` enum. Do not assign character
names from their numeric order or infer twelve distinct default shape sets
when the observed initial arrays are shared. Constructor writes after `Init`,
later action changes and the terrain/object consumers still need tracing.
Nor does an array record's range formula prove its narrow collision primitive.

The ignored investigation script and reports are under
`build/surface-verification-current/shape_callers.py`, `shape-callers.json`,
`shape-player-candidates.json`, `shape-construction-callers.json` and
`shape-constructor-dispatch.json`. Extracted disassembly remains local too.
The scan decoded control flow and arguments; it did not execute original
player initialization or test retail collision behavior.

## Roster identities and the first-record reset

A second hash-verified local scan follows constructor resource-string references.
Matching the ordinary texture basenames to the existing named model/animation
rosters in `host/src/team_assets.cpp` gives this selector order:

| Selectors | Characters, in selector order |
| --- | --- |
| 0, 1, 2 | Sonic, Knuckles, Tails |
| 3, 4, 5 | Shadow, Omega, Rouge |
| 6, 7, 8 | Amy, Big, Cream |
| 9, 10, 11 | Espio, Vector, Charmy |

The four 16-byte roster rows at `0x8024E400` select speed, flight, then power;
the host roster stores speed, power, then flight. This mapping is static
resource-reference evidence, not execution of a character constructor.
Class-name pointers alone are insufficient: all four power constructors assign
`TObjKnuckles`, all four flight constructors assign `TObjMiles`, and all four
speed constructors assign `TObjSonic`. In particular, `fn_80071968` references
Vector resources despite assigning the shared `TObjKnuckles` name.

All twelve constructors directly call `fn_8003FBD8` after `C_COLLI::Init`.
The newly pinned reconstructed reset helper, corroborated against the original
instruction bytes, writes through the pointer at player offset `0x38`:

- First record dimension a (`+0x14`) receives player float `+0x898`.
- Dimension b (`+0x18`) receives player float `+0x8A8`.
- Dimension c (`+0x1C`) receives a product of `+0x898` and two pooled constants.

`Init` stores the copied-array pointer at collision-object offset `0x10`;
the constructors place that collision object at player `+0x28`, giving `+0x38`.
This establishes a shared post-copy dimension-reset path. It does not establish
all intervening aliasing, the origins of the player floats, later mutations,
or the primitive/contact meaning of the first record (form 9 in these arrays).
The source helper calls these speed/physics values, while other local source
views call the same pointer a frame. Those inferred names must not substitute
for tracing the owning storage and its consumers.

The additional ignored probes/reports are `shape_identity.py`,
`shape-identities.json`, `shape_reset.py` and `shape-reset-callers.json` under
`build/surface-verification-current/`. No extracted records or disassembly are
part of this checkpoint. Next trace the writers of `+0x898`/`+0x8A8`, the form-9
consumer and action-dependent updates before choosing host character shapes.

The Win32 CMake configure check passed with the collision source pins, checking
all locked source hashes and the clean, pinned upstream checkout.
The current runtime verification remains the matrix recorded in PROGRESS.md;
this audit executes no new gameplay component and claims no retail parity.

## Bounded host implementation of two form-9 overlap paths

The hash-verified local scalar oracle executed the original form-9/form-9 and
form-9/form-0 predicate fragments for 216 authored cases. It supplied centers
directly and checked the PPC branches, including strict tangency and the
irrelevance of dimensions one and two. This did not execute full collision
dispatch, transforms, response, terrain or the game runtime.

`host/include/port/ccl_shapes.hpp` and `host/src/ccl_shapes.cpp` implement only
those two narrow-phase pair paths. The code preserves their three-dimensional
center-distance comparison and single-precision operation order. It does not
select forms, determine hit attributes, return a contact normal, or connect a
CCL record to a player, stage object or the translating-solid solver.
`tests/ccl_shapes_tests.cpp` covers the two predicates, axis-aligned tangency,
near-tangent values, diagonal distance, ignored extra dimensions and a
large-coordinate tangency case.

The helper target and its 13 assertions passed in Win32 Release, Win32 Debug,
Win32 Release AddressSanitizer and x64 Release. The full Visual Studio 2026
Win32 Release build and all 70 CTest groups passed, including the existing
authored host rendering suites. Those rendering tests do not display this
helper. Character dimensions, action changes, material mapping, moving and
rotating object integration, and push/pull response remain unresolved. Gate 12
stays unchecked; see PROGRESS.md for the exact checklist and verification state.

## Initial per-character form-9 dimensions (static, 1 December 2026)

`scripts/audit_character_shape_parameters.py` (hash-checked DOL, no execution)
reproduces the construction-time dimensions of the first collision record:

- The three arrays seen by `C_COLLI::Init` (power 6 records, flight 2, speed 4)
  carry an identical first record: kind 0, form 9, attribute `0x420`, dimensions
  placeholder `(4, 4, 0.65)`. The placeholders are then overwritten.
- Each constructor stores its selector 0..11 into player `+0x761` and `+0x763`;
  `fn_8003EE58` copies the 0x84-byte row of table `0x80241560` indexed by
  `+0x763`, and `fn_8003FBD8` writes dimension a from row `+0x70`, b from row
  `+0x80`, and c as `k1 * (a * k2)` with pooled factors `0.65` and `0.25`.
- Using the roster order already recorded above, the table gives **six distinct
  (a, b) pairs across the twelve characters**: Omega, Big, Vector, Cream and
  Charmy each differ from the other seven, Rouge differs only in b, and the
  remaining seven (including Sonic) share one pair. The form-9 predicates use
  dimension a only, so Omega's, Big's and Vector's radii exceed, and Cream's
  and Charmy's fall below, the host's common radius-4 sphere. The exact values
  are in the ignored `build/shape-dims/character-shape-parameters.json`.

Limits: these are construction-time values only. The class update paths
(`fn_8007A2CC`, `fn_80086818`, `fn_8006F86C`) change radius and height
conditionally, the form-9 center convention is the verified direct center, and
how terrain and moving-object response consume the record is not traced. The
host sphere remains in use; do not replace it with these numbers until the
update branches and terrain consumer are qualified. Gate 12 stays 11/20.

## Action-dependent dimension changes in the class updates (static)

Instruction words at the dimension stores are asserted by
`scripts/audit_character_shape_parameters.py`; the exact pooled values go to
its ignored report. In all three update functions `r28` is the player, `r29` an
action record (`lha 0(r29)` is its action id), `r30` the player block at
`+0x760` (so `+0x138`/`+0x148` are the `+0x898`/`+0x8A8` parameters and
`+0x258` is the `+0x9B8` link), and `r31` the record array (player `+0x38`).

- **Dimension a (all three classes).** a is rewritten every update: it takes one
  pooled smaller radius, **the same value in all three classes**, when the
  linked object's `+0x140` equals 4 and a class test passes, and otherwise the
  construction value from `+0x898`. The class test is: flight and power, player
  `+0x628` equals 5 or 3 (and, for both, action id 54 also forces the smaller
  value; flight adds action 55 with `+0x150 == 58`); speed, the result of
  `fn_800892A0(link)` is nonzero. So a takes **two values per character**, not one.
- **Dimension b and the center offset.** All classes build a vertical offset
  `(0, +0x8A8, 0)`, rotate it with `fn_8003E9B4` and add the action position.
  Flight changes it only for selector 11 (Charmy): the offset and b both become a
  pooled constant plus `+0x8A8`. Speed never writes b. Power writes b equal to
  the vertical offset on every path, replacing `+0x8A8` with a selector-specific
  pooled addition only when two link helpers (`0x80091F54`, `0x80091FAC == 2`)
  hold, for selectors 4 (Omega), 7 (Big) and 10 (Vector), with different
  constants depending on whether the link's `+0x140` equals 3.
- **Dimension c** is not written by these updates; it keeps the reset value.

So the host needs at least a per-character radius with a "reduced" mode, and
power-class Omega/Big/Vector have a state-dependent vertical extent. Not traced:
what the link's kinds 3/4, `+0x628` values 3/5, `0x80091F54`/`0x80091FAC`/
`0x800892A0` represent (likely dash/ball or carried states, unverified), the
rotation output, and how terrain and objects consume form 9. The host sphere
stays; Yawed 9/2, 9/3, 9/8 and 9/11 partners are connected through `Record::yaw`
(see "Rotated partners and moving platforms" below). Gate 12 remains 11/20.

### Link-state helpers decoded (pinned source, checked against the DOL)

The three helpers have reconstructed bodies in the pinned checkout. The
second argument of each is the record at player `+0x9B8`, which the pinned
source calls the team record; its word at `+0x140` is its mode.

- `fn_800892A0(player)` returns 1 when the player word at `+0x9B0` is zero. The
  speed-class smaller radius needs this, in addition to link mode 4.
- `fn_80091F54(link, id)` returns 1 when the registered handle for `id`
  (table `lbl_802AD070`) is among the link's active members (count at
  `+0x39`, handles from `+0x134`). Power calls it with the player's byte `+0x760`.
- `fn_80091FAC(link)` maps link mode to a group: modes 3, 9 and 12 return 2;
  modes 4, 7 and 10 return 0; modes 5, 6, 8 and 11 return 1; modes 0-2 return
  themselves.

So the earlier guess that the link states are dash/ball/carried states is
**wrong**: they are team-record modes. In the power class, Omega/Big/Vector
vertical-extent changes apply when the player is a member and the link mode is
3, 9 or 12 (mode 3 takes one constant set; 9 and 12 take the other). The reduced
radius requires link mode 4 plus the class test. The meanings of team modes 3,
4, 9 and 12, of player `+0x9B0`, and of player `+0x628` values 3 and 5 are
**not** established; the pinned comments call mode 3 "team play" and mention
formations, but name no gameplay state. No host rule changed; Gate 12 is 11/20.

## Form-9 consumers: object-versus-object only (static, 3 December)

Source: reference DOL `9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8`, jump tables read from the image.

- `fn_80026490` dispatches on the form byte (+1) of two records. The first-level
  table at 0x802414C4 (13 entries plus an out-of-range slot) sends form 9 to
  0x800264DC, which indexes the second-level table at 0x8024148C by the other
  record's form (bounds 0..13). Resulting form-9 pairs:
  9/0 `fn_800308F0`, 9/1 `fn_80039D48` (push byte +2 non-zero) else `fn_8002FD44`,
  9/2 `fn_80037490`, 9/3 `fn_800361FC`, 9/4 `fn_800383A4`, 9/5 `fn_800342CC`,
  9/6 `fn_800311CC`, 9/7 `fn_80032ADC`, 9/8 `fn_8002C4C4`, 9/9 `fn_8003A7B0`,
  9/10 `fn_800282DC` (operands swapped), 9/11 `fn_8002B11C`, 9/12 `fn_800351F0`,
  9/13 `fn_80032510`.
- No form value in 0..13 routes to a polygon or terrain handler. Form 9 is
  therefore consumed only through C_COLLI object-versus-object tests. Terrain
  contact is a separate path: the octree sweep with the plane-side callbacks
  recorded earlier. Host stage collision must not reuse the form-9 overlap code.
- `fn_80026490` has 32 call sites, all inside 0x80021A94..0x80026430 (the
  form-pair wrapper family before it). `Entry__7C_COLLI` has 23 call sites; those
  at 0x800718D0, 0x8007BFF4 and 0x80087EC0 lie inside the power, flight and
  speed class updates, so player records enter the C_COLLI list from there.
- Not yet traced: the bodies of the thirteen handlers, so the actual response
  (push-out versus damage-only) of each pair is unknown.

## Pair handler 9/9 `fn_8003A7B0` decoded (static, 3 December)

Reference DOL `9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8`; hand-decoded with
`scripts/ppc_dol_disasm.py` (its rlwinm masks decoded by hand). Constants read
from the image: r2-relative pool values 0.0, 0.5099999905, 0.4900000095 and
0.01. Arguments are (r3, owner1 r28, record1 r29, owner2 r30, record2 r31).

- **World centre:** each record centre is the record centre (+8..+0x10) plus the
  owner offset vector at owner+0x60..0x68. A record flag in the word at +4
  (mask 0x20) uses the raw record centre; mask 0x8000 selects an
  owner-rotated variant (rotation built from the owner angles at +0x6C/+0x70/+0x74
  through helpers 0x80196050/0x80195790/0x8019941c). The matrix helpers are not
  verified.
- **Overlap test:** squared horizontal-plus-vertical centre distance is compared
  with `(a1 + a2)^2`, where `a` is the record dimension at +0x14. This is a
  sphere-sphere test using dimension a only, matching the earlier form-9
  predicate finding. Overlap calls `fn_8003B7C8` (hit recording) and
  `fn_8003B97C`.
- **Response direction and depth:** the separation vector has its Y component
  forced to 0.0, so the push is horizontal. If its squared length is below
  0.01 the direction is the fixed constant (0, 0, 0.1-pool value) instead of a
  normalised vector. Depth is `(a1 + a2)` minus the centre distance (an
  frsqrte Newton sequence).
  **Correction (4 December, whole-frame interpreter runs):** the centre distance in the depth is the
  full three-dimensional distance (the Y component is dropped only from the direction), so
  `depth = (a1 + a2) - |c1 - c2|` with `|.|` in 3-D; the direction is the horizontal part normalised
  (fallback (0, 0, 0.1) when its squared length is below 0.01). The earlier wording above implied the
  horizontal distance and was wrong. The first side gets `dir * 0.49 * depth`, the second
  `-(that vector) * 0.51 * depth`, computed even when side 1 is gated out. Synthetic interpreter
  observation, not retail parity.
- **Gating:** owner halfword +0 is an object kind. Two byte tables
  (0x80241358 = 01 00 02 02 04 04 08 08 FF 02 00 00 and
  0x80241364 = 10 FF 20 20 40 40 80 80 00 80 00 00, indexed by kind) are ANDed
  with the other record's push byte (+2). (Superseded: the polarity differs per
  table; see "Correction to the shared gating text" in the 9/7 section below.)
  Owner flag word +8 gets bit 0x01 on every overlap that reaches that point and
  bit 0x10 when the push proceeds. A push is also suppressed when both records
  have mask 0x4000 in their +4 word and the second record has damage-byte
  (+3) bit 0x10.
- **Effect:** the first owner receives `dir * depth * 0.49` and the second
  receives the opposite sign, each added to the owner offset vector at +0x60 and,
  when owner+0x78 is non-zero, to the vector at +0x48..0x50 of the object in the
  pointer table at 0x802AD0D0 (index = owner+0x78 minus one). The second side
  reads as `depth * 0.51` for that table update but multiplies the already
  scaled `dir * depth * 0.49` by `0.51 * depth` for its own offset update. I
  could not reconcile that asymmetry from the code alone; it is recorded as
  observed, not as intended behaviour.
- **9/0 `fn_800308F0`:** same shape (centre build, squared distance through
  0x800D71DC against `(a1 + a2)^2`, same record flags and table gating), with
  extra branches on owner kind 0 that are not decoded. 9/1 and the other pairs
  are untraced.

Consequence for the host: the original form-9 versus form-9 response is a
mostly even horizontal push-apart between two spheres, not a vertical solid
response. It does not give floors, ceilings or platform behaviour.

## Pair handler 9/1 `fn_80039D48` decoded (static, 3 December)

Reference DOL `9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8`. Correction to the
9/9 section above: the decoder's `or rA,rS,rB` operands print swapped, so the
`or r27,r3,r27` family are `mr r27,r3` (prologue) and `mr r3,r27` (call set-up).
That does not change any 9/9 finding. Pool constants used here: 0.6, 0.4, 0.01,
2.0, 0.5, 0.1. Arguments: owner r28 / record r29 are the form-9 side (reads
dims a, b, c at +0x14, +0x18, +0x1C); owner r30 / record r31 are the form-1 side
(reads dims a, b). This handler runs when the form-1 record's push byte (+2) is
non-zero; the zero-push variant `fn_8002FD44` is decoded in the third pass below; the centre statement here is superseded.

- **Form-9 centre here:** the owner offset vector (+0x60..0x68), shifted by
  minus or plus b along one axis chosen by a global word at 0x8042C1A0
  (values 0..5 = -X, +X, -Y, +Y, -Z, +Z; other values leave the vector
  unshifted). The record's own centre is not added. The meaning of that global
  is not identified. The form-1 centre is built as in 9/9.
- **Vertical spans:** form 9 occupies `[y - b, y + b]` and form 1 `[y2 - b2, y2 + b2]`
  (assuming the default Y selection).
- **Branch A, landing:** horizontal distance squared below `(c1 + a2)^2`, form-1
  top above form-9 bottom, and form-1 top below `0.6 * bottom1 + 0.4 * top1`
  (the lower two fifths of form 9). The form-9 owner is lifted by
  `top2 - bottom1 - 0.01`, its fields +0x6C and +0x74 are zeroed, owner flag word
  +8 gets 0x08 and the other owner 0x02.
- **Branch B, head bump:** horizontal distance squared below `(a1 + a2)^2`,
  form-9 top above form-1 bottom but below form-1 bottom plus 2.0. The form-9
  owner is moved by `bottom2 + 0.01 - top1` (downward), flags: +0x02 on form 9,
  +0x08 on form 1.
- **Branch C, side contact:** vertical spans overlap and the 0.6/0.4 point lies
  below the form-1 top. The separation vector has Y forced to 0; penetration is
  `distance - a1 - a2`; contact only when negative. Both owners get flag 0x04; the
  form-9 owner stores the horizontal direction at +0x54 and +0x5C and receives
  a push scaled by `(penetration - 0.1)` and 0.5. The second-side split was not
  read.
- **Shared gating:** the same tables and bits as 9/9 (tables at 0x80241358 and
  0x80241364, overlap bit 0x01, push bit 0x10), with flag bits 0x02/0x04/0x08 as
  below/side/above contact reports.

Consequence: unlike 9/9, this pair gives a real stand-on-top, head-bump and side
push using a vertical extent, so a cylinder-like form-1 record is a candidate
platform surface for characters. The host still has no verified mapping from
in-game objects to form 1.

## Pair handler 9/1, zero-push variant `fn_8002FD44` decoded (static, 3 December)

Reference DOL `9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8`, hand-decoded. Used when
the form-1 record's push byte (+2) is zero. Pool constants: 0.8, 0.2, 0.45.
Arguments as in `fn_80039D48`: owner r28 / record r29 form 9, owner r30 / record
r31 form 1.

- **Shapes:** form 9 is treated as a vertical extent `[y - a, y + a]` with
  horizontal radius a only (it does not read b or c here, unlike the non-zero
  push variant). Form 1 uses horizontal radius a2 and half-height b2.
  Centres are built with the same 9/9 helpers. There is no axis-selector global
  in this variant.
- **Horizontal gate:** squared horizontal-plus-vertical centre distance (the
  distance helper result `f30`, which includes the Y difference) must be below
  `(a1 + a2)^2`.
- **Branch A, form 9 lands on form 1:** form-9 bottom below form-1 top and
  below `0.8 * top2 + 0.2 * bottom2`. The form-9 owner's Y (+0x64) is raised by
  `top2 - bottom1`; flags +0x08 on form 9, +0x02 on form 1. The push gating
  (kind tables, 0x4000 pair rule and damage bit 0x10) runs from the form-9
  owner's side. After that, if owner word +2 (a hit-list count) is at least 1
  and the stored entry names these two owners and records, the entry's flags
  gain 0x02. Meaning of that list not decoded.
- **Branch B, form 1 lands on form 9:** form-1 bottom below form-9 top and
  `0.8 * top1 + 0.2 * bottom1` below form-1 bottom, i.e. the form-1 bottom sits
  in the upper fifth of form 9. The form-1 owner's Y is raised by
  `top1 - bottom2`; flags +0x02 on form 9, +0x08 on form 1; gating runs from the
  form-1 owner's side.
- **Branch C, side push:** vertical spans overlap. Y is zeroed, the horizontal
  direction normalised (fallback direction when its squared length is under
  0.01), penetration is `(a1 + a2) - distance`, and each owner moves by
  `dir * penetration * 0.45` in opposite directions in its own offset vector
  (+0x60..0x68). The direction is stored on the form-9 owner at +0x54/+0x5C.
  Both owners get flag 0x04. Unlike 9/9, the object table at 0x802AD0D0 is not
  updated.

Together with the non-zero variant, form 9 versus form 1 is a vertical-capsule
style test with stand-on-top, head-bump and side response; the push byte only
chooses which dimensions form 9 contributes (a, b, c versus a alone).

## Pair handler 9/0 `fn_800308F0` decoded (static, 3 December)

Reference DOL `9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8`, hand-decoded. Pool
constants: 0.0, 0.01, 0.1, 0.49. Arguments as in the other form-9 handlers
(owner r28 / record r29 form 9, owner r30 / record r31 form 0). The mask values
below come from rlwinm fields decoded by hand.

- **Shapes and test:** both records are spheres read through dim a only; the
  distance helper at 0x800D71DC returns a value compared with `(a1 + a2)^2`.
  Overlap calls `fn_8003B7C8` then `fn_8003B97C`.
- **Direction:** normally the horizontal separation (X and Z, Y forced to 0),
  with the fixed fallback direction when its squared length is below 0.01.
  If the form-0 record's word at +4 has mask 0x10000000 set, the direction is
  instead purely vertical: `(0, y1 - y2, 0)`, normalised the same way.
- **Amount:** `((a1 + a2) - distance) * 0.49` along that direction, applied
  symmetrically: added to owner r28 and subtracted from owner r30. Unlike 9/9,
  there is no second 0.51 factor, so the split is even.
- **Direction record:** the direction X and Z are stored at owner r28 +0x54 and
  +0x5C only when the form-9 record's +4 word has mask 0x08 clear and the form-0
  record's mask 0x04 is clear.
- **Gating:** same kind tables, 0x4000 pair rule, damage bit 0x10 and flag bits
  0x01/0x10 as the other pairs, evaluated once per side.
- **Where the push lands:** only an owner whose kind (+0) is 0 and whose +0x78
  index is positive has the push added to the object-table vector
  (+0x48..0x50 of the entry in the pointer table at 0x802AD0D0, index
  +0x78 minus one). Every other owner, and a kind-0 owner with no valid index,
  gets it added to its own offset vector +0x60..0x68. Kind 0 is therefore the
  class that owns a table-backed object (player or similar); this is inferred,
  not confirmed by a name.

Consequence for the host: form-9 versus form-0 and form-9 versus form-9 are
spherical pushes, symmetric for 9/0 and nearly so for 9/9. Only form 1 gives a
vertical stand-on-top response in the form-9 family decoded so far.

## Form-9 pair handler comparison (pattern census, 3 December)

`python -I scripts/compare_form9_pair_handlers.py DOL [REPORT.json]` checks the DOL
hash, lists each handler with `scripts/ppc_dol_disasm.py` and counts static
patterns: calls to `fn_8003B7C8` (hit recording), float stores to an owner
offset vector (+0x60/+0x64/+0x68 off a non-stack register), stores into an
object-table entry (+0x48/+0x4C/+0x50 off r3), calls to the owner-rotation
helper 0x80195790, and `ori r0,r0,imm` flag writes. These are counts of
instruction patterns, not decoded behaviour, and an `ori` through another
register is missed. Output (offset stores / table stores / hit calls):

| Pair | Hits | Offset stores | Table stores | Note |
|---|---|---|---|---|
| 9/0 | 1 | 12 | 6 | decoded: symmetric sphere push |
| 9/1 (push) | 3 | 4 | 4 | decoded: landing, head bump, side |
| 9/1 (no push) | 3 | 8 | 0 | decoded |
| 9/2 | 1 | 10 | 6 | oriented shape; also 0x8001F0xx geometry helpers |
| 9/3 | 2 | 12 | 6 | two oriented shapes, flags 0x01..0x10 |
| 9/4 | 8 | 6 | 5 | many hit records, flag 0x04 twelve times |
| 9/5 | 3 | 5 | 5 | oriented, 0x8001Fxxx helpers, sqrt-style call 0x801C8948 |
| 9/6 | 7 | 18 | 0 | no rotation calls, seven hit records |
| 9/7 | 3 | 18 | 9 | largest oriented handler |
| 9/8 | 1 | 6 | 3 | oriented, only flags 0x02/0x04/0x08 |
| 9/9 | 1 | 6 | 6 | decoded: sphere push |
| 9/10 | 3 | 0 | 0 | swapped operands; no offset or table stores, no flag ORs found |
| 9/11 | 3 | 18 | 9 | oriented, same flag set as 9/7 |
| 9/12 | 2 | 12 | 6 | oriented, calls 0x80041B64 |
| 9/13 | 0 | 2 | 0 | no hit recording and no flag ORs found |

Reading, with that caveat:

- Every handler except 9/10 and 9/13 both records hits and moves an owner
  offset, so form 9 has a physical response against forms 0..9, 11 and 12. The
  physical ones with owner rotation (9/2, 9/3, 9/5, 9/7, 9/8, 9/11, 9/12) use
  oriented partner shapes; 9/4 and 9/6 record many separate hits, which suggests
  several sub-shapes or probes per partner.
- 9/10 records hits but moves nothing and sets no flags, so it looks like a
  trigger-only pair. 9/13 records no hit and writes an offset only twice, which
  suggests a special case rather than a general collision.
- Handlers 9/2, 9/3, 9/7, 9/8, 9/11 and 9/12 share a 24- or 18-rotation shape
  of code, likely one oriented-box family; this is a code-shape resemblance, not
  a decoded identity. The next decode target should be 9/7 or 9/11 (identical
  flag counts), since a form of that family is the likeliest solid or platform
  surface.

## Pair handler 9/11 `fn_8002B11C` decoded (static, 3 December)

Reference DOL `9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8`, hand-decoded; the
listing is `build/pairs/8002b11c.lst` (ignored). Register roles here differ from
the earlier handlers: form-9 owner r30 / record r28, form-11 owner r31 / record
r29 (entry moves are `mr r30,r4; mr r28,r5; mr r31,r6; mr r29,r7`). Pool
constants: 0.0, 0.01, 0.05, 0.5, 1.0.

- **Form 11 is an oriented cylinder-like shape.** Its record carries three
  angle words at +0x24, +0x28 and +0x2C (turned into a rotation by 0x800D7B00,
  0x800D7AE4 and 0x80195790, then inverted by 0x80195B5C), plus dims a (+0x14),
  b (+0x18) and c (+0x1C). Form 9 contributes its dim a (call it a1) only.
- **Test:** the form-9 centre is moved into the form-11 local frame (0x8019941C).
  The local horizontal distance is `d = sqrt(x^2 + z^2)`. A hit requires
  `d < a1 + a`, `d > c - a1` and `|y| < b + a1`. So `a` and `c` bound a
  ring-shaped horizontal region, `b` is a half-height along the local Y axis.
  Which of `a` and `c` is the inner radius is not established from the code
  alone; the arithmetic below is exact, the naming is not.
- **Cap contact** (`|y| > b - a1`): local push `(0, (b + a1) - y - 0.05, 0)` for
  `y > 0`, or `(0, -b - a1 - y + 0.05, 0)` for `y < 0`, rotated back to world
  space (0x8019947C). It is added in full to the form-9 owner's offset vector
  (+0x60..0x68, and to the object-table entry at 0x802AD0D0 when the owner is
  kind 0 with a valid +0x78 index) and subtracted in full from the form-11
  owner, each side gated separately by the same kind tables and bits as the
  other pairs. Flags: form-9 owner +0x08 and form-11 owner +0x02 when the
  centre of form 9 is above the form-11 centre, the reverse when below. The
  flag step runs only if the absolute value of a rotation-matrix element (offset
  296 in the local frame) is above 0.5, so a form-11 object tipped more than
  about 60 degrees from upright reports no standing contact. A hit-list entry
  in the form-9 owner at +0x14 gains bit 0x02 under the same record-mask rules
  as the other handlers.
- **Wall contact** (`|y| <= b - a1`): two branches split on `d` against
  `c + a1`. Both use the local horizontal direction `(x, 0, z) / d` (fallback
  `(1, 0, 0)` when its square is below 0.01), set flag 0x04 on the form-11
  owner, and push radially: one by `(c - a1) - d` (negative, toward the axis) and
  the other by `(a1 + a) - d` (away from the axis). The result is rotated back to
  world space and applied with the same separate gating and sign convention as
  the cap.
- **Hit records:** three calls to `fn_8003B7C8`, one per branch.

Consequence for the host: this is the first pair with a real platform-like
surface, an oriented upright cylinder or tube that a character can stand on
(flag 0x08 only when it is within about 60 degrees of upright), bump a head
against, or be pushed out of radially. A character is a sphere of radius a1 here
(not a, b and c as in 9/1), and the push is one full vector per gated side, not
an even split.

## Pair handler 9/7 `fn_80032ADC` decoded in outline (static, 3 December)

Reference DOL `9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8`, hand-decoded; listing
`build/pairs/80032adc.lst` (ignored). Roles: form-9 owner r31 / record r28,
form-7 owner r30 / record r29 (`mr r31,r4; mr r28,r5; mr r30,r6; mr r29,r7`).
This is an outline; sub-branch arithmetic that I did not fully read is marked.

- **Form 7 is an oriented box.** Its record has the same angle words (+0x24,
  +0x28, +0x2C) and dims a (+0x14, local X), b (+0x18, local Y) and c (+0x1C,
  local Z) as form 11. The form-9 centre is rotated into the box frame
  (0x8019947C). Form 9 here is not a plain sphere: its record dims are
  chosen as `(f30, f29) = (a, b)` normally, or `(c, a)` when the absolute value
  of one rotation-matrix element of the form-9 owner is above 0.5 (a tilted
  character), for the horizontal and vertical half-extents. The exact meaning of
  that tilt substitution is not established.
- **Broad test:** per-axis `|local offset| < form-9 extent + box half extent`
  for all three axes, with the same strict-tangency exclusion seen in the other
  handlers (an unordered compare folded with `cror`).
- **Branch on the form-7 record word +4, mask 0x04000000:**
  - set: edge or radial variant. One hit record, flag 0x04 on both owners, a
    horizontal local direction with the 0.01 fallback `(1, 0, 0)`, and a push of
    `(a1 + c2) - d` rotated back to world space. The normalised direction is
    stored at form-9 owner +0x54/+0x58/+0x5C through 0x80199248 when the
    squared length exceeds 25.0. Details of that last threshold are
    approximate.
  - clear: box variant below.
- **Box variant, vertical branch:** local push `(b2 + f29) - y - 0.05` for a form 9
  above the box centre or the mirrored value below, applied in full to each
  gated side as in 9/11. Flags 0x08 (form 9) and 0x02 (box) only when the form-9
  owner's tilt element is above 0.5 and the form-9 half-height equals the
  record's c; the reverse flags are set when the form 9 is below. One hit
  record.
- **Box variant, side branch:** hit record with flag 0x04 on both owners, a
  local direction projected onto the dominant horizontal axis (X or Z,
  whichever the normalised direction is larger on), a push of
  `(a1 + a2)` or `(a1 + c2)` minus that component, and rotation back to world
  space. Applied through the shared gating, with object-table updates for kind 0
  owners as in 9/9 and 9/0.
- **Same shared gating:** kind tables at 0x80241358 and 0x80241364, the 0x4000
  pair rule, damage bit 0x10, bits 0x01 and 0x10.

Consequence: 9/7 is the box counterpart of the 9/11 cylinder: stand-on-top,
head-bump and side contact against an oriented box whose half extents are the
form-7 record's a, b and c. Standing flags need the form-9 character to be near
upright.

## Rotation and vector helpers verified by emulation

`scripts/verify_matrix_helpers.py` runs the reference DOL's own helper code in a
small Gekko interpreter (integer subset, single floats, paired-single loads and
stores and the `ps_*` arithmetic with the default quantiser) and compares it with
an analytic model. The report goes to ignored `build/matrix/report.json`. This
checks the helpers' arithmetic on synthetic inputs. It is a source observation,
not retail runtime parity.

| Helper | Result |
| --- | --- |
| `fn_800D7B00` sin, `fn_800D7AE4` cos | 65536 units per turn; max error 1.3e-6 against `math.sin/cos` (table generated by the 0x800D7B18 formula) |
| `fn_80195790(m, axis, mode, 1-cos, sin)` | mode 0 equals the Rodrigues rotation, max error 2.8e-8 for X, Y, Z |
| same, modes 1 and 2 | mode 1 premultiplies and mode 2 postmultiplies the new rotation; both match the model to 6.5e-8. Mode 3 and above reach an error path at 0x80195A2C. The earlier note naming mode 3 as postmultiply was wrong. |
| `fn_80196050(m, pos, 0)` | identity rotation, translation stored at +0x30/+0x34/+0x38 |
| `fn_8019941C` | affine transform, max error 4.5e-7 |
| `fn_8019947C` | rotation-only transform, max error 1.2e-7 |

Layout fact: matrices are row-vector (`v * M`) with rows at stride 0x10 and the
translation in row 3 (+0x30). The rotation block is therefore the transpose of the
usual column-vector form. Host code that consumes these matrices has to keep that
convention, or transpose once at the boundary.

The owner matrix built by the pair handlers (translation from owner +0x60, then
Y, Z, X rotations in mode 1) now has a verified meaning for 9/7 and 9/11.

## Pair handler 9/7 `fn_80032ADC` run in the interpreter (3 December)

The 1500-line body was driven with synthetic owners and records in the Gekko
interpreter (`scripts/probe_pair_9_7.py`, built on `scripts/verify_matrix_helpers.py`)
instead of being read line by line. Two table-driven approximations (sqrt at
0x801991F4, reciprocal square root at 0x80199248, tables built at run time and
absent from the static image) are replaced by exact math in the probe; the hit
recorder and the sin/cos table run as in the image, and `fn_8003E2E4` (object
table lookup) is a no-op. Results are source observations on synthetic inputs, not
retail runtime parity. Roles: form-9 owner O9 / record R9, form-7 owner O7 /
record R7.

**Correction to the shared gating text above.** The two kind tables are not both
"zero suppresses". Both listings (9/9 and 9/7) agree:

1. `table1[kind of the receiving owner] & push byte of the other record` must be
   **non-zero**, otherwise no push (0x80241358).
2. The 0x4000 pair rule: if both records carry 0x4000 in their +4 word and the
   other record's damage byte has its bit set, no push.
3. `table2[kind of the other owner] & push byte of the receiving record` must be
   **zero** (0x80241364). Then owner flag +8 gets 0x10 and the push is applied.

Probe confirmation: receiving kind 2 with other push byte 2 passes table 1; box
kind 0 with form-9 push byte 0x10 is blocked by table 2, push byte 0 passes. The
owner flag word is a **halfword** at +8 (`lhz`/`sth`), not a 32-bit word.

**Inputs the handler reads (box variant):**

- Form-9 centre = owner +0x60 vector (+ record centre).
- Reference position: for a non-zero owner kind it is the owner field at
  +0x7C/+0x80/+0x84 (previous position); for kind 0 it is the object-table vector
  selected by owner +0x78 (looked up through `fn_8003E2E4`). The handler takes
  `reference - current`, rotates it into the box frame (rotation-only helper) and
  adds the local current position, giving the **previous local position**.
- Overlap test, per local axis: `|x| < a9 + a7`, `|y| < b9 + b7`, `|z| < a9 + c7`
  (record dims a, b, c; a7, b7, c7 are the box half extents). Probe: box
  (2, 1, 3), form 9 (0.8, 1.0, 0.5): overlap ends at x = 2.8 and at y = 2.0.
- The box orientation matrix comes from record R7's angles (+0x24/+0x28/+0x2C).
  The "tilt" test reads that **box matrix's local-Y element** (offset +0x14 of the
  3x4 block), not the form-9 owner's rotation (the earlier outline said owner).
  When its magnitude is at most 0.5 (box leaning more than 60 degrees) the
  horizontal and vertical half-extents used below are `(f30, f29) = (b9, a9)`;
  when the box is near upright they are `(c9, b9)`. (Earlier outline had these
  as (a, b) / (c, a); the probe numbers favour this reading: with the upright box
  the side branch begins at `|x| >= a7 + c9`, here 2.5.)

**Box variant (record +4 mask 0x04000000 clear):**

- **Side branch**, taken when `|x| >= a7 + f30` or `|z| >= c7 + f30`: one hit
  record, flag 0x04 on both owners. Local direction is the current local
  position, with the previous local position as fallback when it is shorter than
  0.1. It is reduced to the dominant horizontal axis (X or Z, whichever
  component is larger), normalised and rotated to world space (stored at O9
  +0x54/+0x58/+0x5C). Push depth is `(a9 + a7) - |x|` along X or
  `(a9 + c7) - |z|` along Z, applied **in full to the form-9 owner** (O7 only
  receives the opposite push if the shared gating passes in the other direction).
  Probe: form 9 at x = 2.79 or 2.5 ends exactly at x = 2.8 (`a9 + a7`); at
  x = -2.5 it ends at -2.8. **Decoded from the listing (0x80033db8..0x80034048, 4 December):** the horizontal
  direction is the current local `(x, 0, z)`, or the previous local one when `len^2 <= 0.01`, or `+x` when that
  is also `<= 0.01` (so the "radial fallback" is just `+x`). It is normalised, the weaker axis is zeroed (a tie
  keeps both), then normalised again. If the direction still has an x component the depth is `(a9 + a7) - |x|`,
  else `(a9 + c7) - |z|`, and the push is `direction * depth`, so a tie pushes diagonally. The `a7^2 + c7^2`
  radial branch at 0x80033fa4 needs a zero direction and is unreachable after the `+x` fallback. Partner word4
  `0x10000000` skips only the form-9 position write (0x80034118); flags and the partner push stay.
- **Vertical branch**, otherwise: one hit record. **The face is chosen by the sign
  of the previous local Y**, not the current one: previous Y above the box centre
  lands on top, at or below it lands on the underside. Final local Y is
  `±(b7 + f29 - 0.05)` with the other axes unchanged, i.e. 1.95 for the probe
  box and an upright form 9 whatever the current Y inside the overlap. Flags:
  landing on top gives the form-9 owner 0x08 and the box owner 0x02; the
  underside gives 0x02 and 0x08. Both include 0x01 (overlap) and, on the
  receiving owner, 0x10 (push applied).
- Rotated boxes: the same push is computed in the box frame and rotated back, so
  a box turned 20 degrees about local Z pushes a standing character along the
  tilted top (probe: form 9 at (0.5, 1.2, 0.2) above a box with Z angle 0x1000
  ends at (0.105, 2.154, 0.2)). A box turned 90 degrees about X or Z is treated as
  a wall: the push comes out along the box's own horizontal axis.

**Edge variant (record +4 mask 0x04000000 set):** one hit record, flag 0x04 on
both owners, direction from the current local position (fallback `(1, 0, 0)`),
normalised, pushed by `(a9 + c7) - d` and rotated to world space. In the probe a
form 9 at x = 1..2.5 is pushed along Z to z = 3.8 (`a9 + c7`), ignoring Y, i.e.
this variant is a horizontal ejection from a bar-like shape, not a landing
surface.

**Consequence for the port.** The box handler is a swept test: landing versus
bumping depends on where the character was last frame. A host port needs the
previous-position field (owner +0x7C..0x84 or the object-table vector) as a
first-class input, otherwise a surface that is entered from the side would
snap to the top or bottom. The numbers above give a regression table for a
future host implementation; they are not a claim about retail behaviour.

Unverified: kind-0 owners through the object table (stubbed), `fn_8003B7C8` hit-list contents (count stays 0 in the probe because
the list array is not modelled), and the push applied to O7.

## Remaining form-9 pair handlers probed in the interpreter (3 December)

`scripts/probe_form9_pairs.py` drives 9/2, 9/3, 9/4, 9/5, 9/6, 9/8, 9/10, 9/12
and 9/13 the same way as the 9/7 probe (synthetic owners and records, the DOL's own
code, sqrt tables replaced by exact math, `fn_8003E2E4` stubbed to return a chosen
previous position). Overlap extents were measured along +X, +Y and +Z on a 0.1
grid while one dimension at a time was scaled, so the numbers below are
**measurements to within 0.1**, not decoded formulas. Form-9 dims are
(a9, b9, c9) = (0.8, 1.0, 0.5); partner dims (a, b, c) = (2.0, 1.0, 3.0).
Handlers receive (form-9 owner, form-9 record, partner owner, partner record);
that order is confirmed for 9/2, 9/3, 9/4, 9/6, 9/8 and 9/10 (responses move the
form-9 owner) and unresolved for 9/12.

| Pair | Overlap extent (axis: dependence) | Response seen | Status |
|---|---|---|---|
| 9/2 | exact formula below (3 December, second pass): reaction `rho < a9 + a` and `abs(y) < b9 + b` | side push to `a9 + a - 0.1`, landing at `+-(b9 + b)` | **decoded**, 0 mismatches on 900 random cases (upright partner) |
| 9/3 | exact formula below: same reaction test as 9/2 | landing at `+-(b9 + b - 0.05)` by previous local y, side push to exactly `a9 + a` | **decoded**, 0 mismatches on 900 random cases (upright partner) |
| 9/4 | landing rule exact below (yaw 0, mode 0); side pushes exact only for the side-entry case: x `|x - b9| < a + a9`, z `|z| < c + a9` | landing at `y = +-(b + b9) -+ 0.01` | **landing and swept side-push classification decoded** (0 mismatches on 1,500 and 3,167 random cases); yaw, modes 1 to 5 and flag bits not covered |
| 9/6 | exact structure below (mode 0, upright, partner flag bit clear): x- band, x+ band, then a yz wedge or swept face | x- face `-a + 0.001`, x+ face `a + 2*b9`, yz faces `+-(E - 0.001)` | **decoded**, 1 float-tie mismatch of 1,200 random cases |
| 9/8 | exact formula below: capsule, axis segment half length `b`, radius `a9 + a` | push out to exactly `a9 + a` from the nearest segment point | **decoded**, 0 mismatches on 900 random cases (upright partner); NaN on the exact axis |
| 9/10 | **superseded (4 December, sixth pass):** swept segment test, see "9/10 decoded" below; the early 0.1-grid measurement of `a + a9 - 0.1` was a point-test approximation | hit recording only, nothing moved | decoded |
| 9/12 | see "Pair handlers 9/5, 9/12, 9/13" below | | decoded on synthetic input (formula fitted, rotated frame and vertical push covered); no known retail source of form-12 records |
| 9/13 | see section below | one-sided slab, pushed to `c9 + 0.4` | decoded in the probe |
| 9/5 | see section below | sloped box top | decoded in the probe (earlier "none" was a probe filter and unhooked libm `tan`) |

### Exact formulas for 9/2, 9/3 and 9/8 (3 December, second pass)

Derived by reading the listings in `build/pairs/<addr>.lst` (local, ignored)
and checked with `python -I scripts/fit_form9_pairs.py DOL fit 2|3|8`, which
compares models against the Gekko interpreter on 900 randomized synthetic cases
each (three seeds; dims 0.3 to 2 for the form-9 record, 0.5 to 3 for the
partner, positions within +-4; the previous position is random too). All
three report **0 mismatches**. Scope: synthetic interpreter observations, not
retail parity; the partner is **upright with zero yaw and sits at the origin**
(the code goes through a local-frame transform, the tilt-dependent branches
are not exercised); form-9 record dims are `(a9, b9, c9)` (+0x14/+0x18/+0x1C),
partner `(a, b, c)`. Position `(x, y, z)` is the form-9 centre in the partner
frame, `rho = hypot(x, z)`. Responses move the form-9 owner; the push gating,
flag half-words and the object-table update are the common ones from the 9/7
section. Constants come from the small-data area: 0.0, 0.1, 1.0, 0.01, 3.0, 0.05.

**9/2 `fn_80037490` (cylinder).** Reacts when `rho < a9 + a` and
`abs(y) < b9 + b`; ORs 0x4 into the partner owner flags (form-9 flags 0x11/0x5
for a side push).

- Side push when `y^2 < (b9 + b - 3.0)^2`: `pos_h += n_h * (a9 + a - rho - 0.1)`
  with `n_h = (x, z) / rho`. The factor is not clamped, so for `rho` in
  `(R - 0.1, R)` the character is pulled inward. If `rho^2 < 0.01` the
  direction falls back to `(0, 0, 1)` scaled by `0.1 * (R - rho - 0.1)`.
  Horizontal components apply only when the partner record flag 0x10000000
  is clear; y is always applied.
- Else, if `rho < c9 + a`: landing, `y := sign(y) * (b9 + b)` (flags: top 0x19/0x6,
  bottom 0x11/0x4).
- Else (`rho` in `[c9 + a, a9 + a)`): nothing moves; flags 0x1 and 0x4 only.
  This explains the earlier "no move" observation.

**9/3 `fn_800361FC` (cylinder, swept).** Reacts under the same test as 9/2 with
`T = b9 + b`.

- If `rho < c9 + a`: landing, `y := +(T - 0.05)` when the previous local y is
  positive, otherwise `-(T - 0.05)` (previous y of exactly 0 goes down).
  Observed flags: top 0x19/0x3, bottom 0x13/0x9.
- Else: side push to exactly `R = a9 + a`: `pos_h += n_h * (R - rho)` (no 0.1
  bias, unlike 9/2). Flags 0x11/0x5.
- The listing has swept-crossing comparisons, but the early `abs(y) < T` gate
  makes them reduce to the landing case. A tilt-dependent branch (matrix element
  against a constant) swaps which dimensions are used; not modelled.
- Partner word4 `0x0C000000` bits (4 December, listing `0x80036af0` tests the mask and jumps to the
  contact tail at `0x800370e4`; fitted on 290 targeted interpreter scenes): the same reaction gate
  (`rho < a9 + a`, `|y| < b9 + b`), but no landing at all, even for `rho < c9 + a`. The push is radial to
  `rho = a9 + a` with flags 0x11/0x5. The direction is the normalised local `(x, z)`; a length squared
  `<= 0.01` falls back to the previous `(x, z)`, then to `+z`. With bit `0x04000000` the x component is
  zeroed after normalising (not renormalised), so only `z += n_z (R - rho)` moves; `0x08000000` alone
  moves both axes. y never changes.

**9/8 `fn_8002C4C4` (capsule).** Segment on the partner axis of half length
`b`, radius `R = a9 + a`.

- Gate: `rho^2 < R^2`, otherwise nothing.
- If `abs(y) <= b`: side push, `(x, z) *= R / rho`, y unchanged; ORs 0x4 into
  the partner flags; flags 0x11/0x5. On the exact axis (`rho = 0`) the
  normalisation is 0/0 and **all three coordinates become NaN**.
- Else cap tests, **top first regardless of the sign of y**: if
  `rho^2 + (y - b)^2 < R^2` the top sphere (centre `+b`) is used, otherwise if
  `rho^2 + (y + b)^2 < R^2` the bottom one (centre `-b`), else nothing. The push
  places the point at distance `R` from the chosen centre along the direction
  to it. Flags top 0x11/0x3, bottom 0x11/0x9. A point below the segment whose
  top-sphere distance is also under `R` is therefore pushed relative to the
  **top** centre; this is what the earlier nearest-point model missed (11 of 300
  cases).

#### Remaining undecoded in this pass

- **9/4 `fn_800383A4`** (1,641 lines): the landing rule is decoded (3 December,
  fourth pass; synthetic interpreter observations, partner yaw 0, mode word 0,
  record flags clear, not retail parity). Roles: r27/r28 form-9 owner and
  record, r29/r30 partner; locals `X = x - b9` (mode 0 shift; the whole of the
  old "~1.0 horizontal margin"), `Z = z`, previous point `(px, pz)` **without**
  the `b9` shift, `f19 = y - b9`, `PY = py + b9`, `f4 = b_p + b9 - 1`,
  `f7 = X^2 + Z^2 - px^2 - pz^2` (current closer to the partner axis than the
  previous point). The partner centre is at y = 0. Landing blocks are tried
  top first:
  - *Top* (writes `y = b_p + b9 - 0.01`, flags 0x19 on the form-9 owner, 0x2 on
    the partner) when either (1) `f19 <= b_p + 0.01`, `PY >= f4`
    (`PY >= b9` if the partner record word +32 is non-zero), `|X| < c9 + a_p` and
    `|Z| < c9 + c_p`; or (2) record flag bit 0 clear, `f7 < 0`,
    `f19 <= b_p + 1`, `y >= f4`, `PY >= f4`, `|X| < a9 + a_p`, `|Z| < a9 + c_p`.
  - *Bottom* (writes `y = -b_p - b9 - 0.01`, flags 0x13/0x8) when
    `y + b9 > -b_p - 0.01`, (`PY <= -f4` or (`PY <= -b_p` and `y <= -b_p`)),
    and both the current `(X, Z)` and the previous `(px, pz)` are inside the
    0.99-scaled box `|.| < 0.99 * (a9 + a_p)` by `0.99 * (a9 + c_p)`.
  - Landing writes also depend on the owner-type tables at `0x80244...`
    and record bytes (`3(r30)`), all at harness defaults here. x and z are
    unchanged. Otherwise control reaches the side-push section (`0x80039028`
    onward, signature-classified with `r0` 0 to 4).
  `fit 4` checks this with **0 mismatches of 1,500** random cases (half with the
  previous point near the current one; two float-boundary ties were seen at
  other seeds and are not model errors) and the side-entry sub-model with 0 of
  2,400 (x push `+-(a_p + a9 - 0.001)` with `y_out = y - b9`; z push
  `+-(c_p + a9 - 0.001)` with `x_out = x - b9`, `y_out = y - b9`, flags 0x15).
  **Swept side-push classification (decoded, 3 December, fifth pass; synthetic
  interpreter observations, yaw 0, mode word 0, flags clear, not retail parity):**
  when no landing fires and `-b_p - b9 + 0.3 < y < b_p + b9 - 0.01` (the previous y
  does not matter), the section pushes to one horizontal face of the box with
  half extents `Hx = a_p + a9`, `Hz = c_p + a9`. The current point is
  `(X, Z) = (x - b9, z)`, the previous one `(px, pz)` unshifted. Result is flags
  0x15 (partner 0x4), x push `(+-(Hx - 0.001), y - b9, z)` or z push
  `(x - b9, y - b9, +-(Hz - 0.001))`.
  - Previous point inside the box (`|px| < Hx`, `|pz| < Hz`): the current point
    must also be inside, else no push. The face is the one nearest the previous
    point (smaller `H - |s|`), sign from the previous coordinate.
  - Previous point outside: the segment previous -> `(X, Z)` must cross the box
    (slab entry time in `[0, 1]`, entry before exit); the pushed face is the entry
    face of the later-entering slab, so a point that tunnels all the way through
    is still pushed back to the face it entered.
  `fit 4` checks this with **0 mismatches of 3,167** random cases (5 seeds,
  `model4_swept`; 833 further cases skipped because the landing rule fires or a
  decision value is within 2e-3 of a boundary, where float rounding flips
  results; seen ties: equal face distances, `PY` vs `f4`, `|Z|` vs `c9 + c_p`).
  The sub-block structure in the listing (`0x80039028` to `0x80039cac`, with
  `0x8003b7c8`/`0x8003b97c` response calls) was not traced line by line; the
  rule is a fit to the interpreter, not a transcription. Nonzero yaw, modes 1 to
  5 and set record flag bits remain uncovered.
- **9/6 `fn_800311CC`** (1,233 lines): fully decoded for mode word 0, upright
  partner and the partner record flag bit that enables the x/y intersection
  writes clear (synthetic interpreter observations, not retail parity). Locals:
  `Xc = b9 - x`, `Xp = b9 - px` (the mode-0 flipped and shifted x), `y`, `z`
  current and previous. The listing has six lfs permutations selected by the
  mode word. Blocks in order:
  - *x- face (A)*: `f5 = Xc - b9`; skipped if `f5 > a_p`. With
    `f2 = 0.6*f5 + 0.4*(Xc + b9)` it fires when `a_p < f2` or
    (`Xp - b9 > a_p - 0.1` and `Xc < Xp`). If `|z| < c9 + c_p` and
    `|y| < c9 + b_p` the result is `x = -a_p + 0.001` (flags 0x19); otherwise no
    response.
  - *x+ face (B)*: `f2 = Xc + b9`; if `-a_p < f2 < 2 - a_p` and
    `|z| < a9 + c_p`, `|y| < a9 + b_p` the result is `x = a_p + 2*b9` (0x13);
    otherwise no response.
  - *yz section (C)*: needs `f2 > -a_p` and `a_p > f5`; `E1 = a9 + c_p`,
    `E2 = a9 + b_p`. If the previous point is inside the yz box, the current
    one must be too (else no response) and the previous `(z, y)` is classified by
    a wedge (minimum penetration against `E1`/`E2` with the long axis offset by
    `|E1 - E2|`) to z-, z+, y- or y+; the push writes `z = +-(E1 - 0.001)` or
    `y = +-(E2 - 0.001)` (0x15). If the previous point is outside, the swept
    faces are tried: z- (needs dz > 0 and `pz <= -E1 <= z` with the y crossing
    inside `+-E2`), otherwise z+ at `+E1`; then y- (dy > 0, `py <= -E2 <= y`,
    z crossing inside `+-E1`), otherwise y+ at `+E2`. A z push writes
    `z = F +- 0.001` and a y push `y = F +- 0.001` (0x15).
  `fit 6` gives 1 mismatch of 1,200 random cases (a float32 band-boundary tie at
  `x = -a_p`). Not covered: modes 1 to 5, a set partner flag bit, tilted
  partners.
- Rotated or tilted partners for 9/2, 9/3 and 9/8, and the kind-0 owner path
  through the object table, are not covered.

Overall reading: the form-9 pair family is a set of shapes with the same
two-table push gating (see the 9/7 section for its corrected polarity) and
the same previous-position convention. Spheres (9/9, 9/0, 9/10, 9/8 radially),
a cylinder (9/2, 9/11), boxes (9/3, 9/4, 9/6, 9/7) and a capsule (9/8) are
represented. Solid-ground-like surfaces are the box and cylinder handlers
(9/2, 9/3, 9/4, 9/6, 9/7, 9/11) with landing on the top face, selected by
previous position. Not established: why the box-like handlers differ, the
semantic names of forms 2 to 6, 8, 12 and 13, and anything about forms
above 13.

Open items in this pass (superseded by the next section for 9/5 and 9/13): every number
above is for upright, axis-aligned partners and synthetic dimensions.

## Pair handlers 9/5, 9/12 and 9/13 (static read plus interpreter, 3 December)

Source observations on synthetic owners in the Gekko interpreter running the
reference `main.dol` (SHA-1 9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8). Not
retail runtime evidence. Probe: `scripts/probe_form9_shapes.py` (one
interpreter reused); trace helper `scripts/trace_form9_pair.py`. The earlier
"no reaction" for 9/5 came from two probe defects: libm `tan` (0x801C9278)
was unhooked, giving inf, and position-only reactions were filtered out.
`ceil` (0x801C8948) was previously mis-hooked as sqrt. Both are now exact.
Dimensions for the numbers below: form 9 `(a9,b9,c9) = (0.8,1.0,0.5)`,
partner `(a,b,c) = (2,1,3)`, upright, previous position equal to current.

### 9/13 `fn_80032510`: one-sided slab in the partner frame

- Hit region (stationary): X `|x| <= a + a9 - 0.1` (±2.7), Y from
  `-(b + b9) + 0.1` (-2.9) to `b9 - 0.1` (0.9), Z from far below (about -29.5
  at x=y=0, a swept subdivision limit) up to `c9 + 0.2` (0.7).
- Response: form 9's partner-frame Z is set to `c9 + 0.4` (0.9) when it lies
  below that plane inside the X/Y region; X and Y are untouched. Above the
  plane nothing happens. So it is a one-way floor or gate along the partner's
  local Z (a "walk through from behind, solid from the front" plate).
- Extents scale with a9 (X) and b, b9 (Y, both sides); partner `c` changes
  nothing; the plane height follows c9.
- Previous position matters: when form 9 came from far across X, it is placed
  on the side it came from (-0.5 at x from -8), i.e. a sweep test.
- Partner rotation turns the frame (angle words at record +0x24/+0x28/+0x2C
  rotate the slab normal); partner moving carries the plane.
- No hit recording, no flag changes, record +4 flags 0x20/0x8000/0x200 and the
  push-byte gating gave no difference in this probe.

### 9/5 `fn_800342CC`: sloped box top (landing and head bump)

- Hit region (stationary): X `|x| <= a + a9 - 0.1` limited; measured ±2.4 for
  a=2, a9=0.8 (a9 widens X by +0.4 per +0.4... see probe), Y from `-(b + b9)
  - 1` to `b + 0.0`, Z ±3.7 (grows with c, not a).
- Landing: form 9 is lifted to y = `b9 + ...` =0.999 (flags 0x19 on the 9
  side, 0x02 on the partner side, i.e. the usual ground contact pair).
  Coming from below with previous y negative, it is not lifted; the head-bump
  response sets 0x13/0x08 and leaves y at the contact (-0.3).
- Tilt: only the record word at +0x2C changes the top surface. Angle 0x1000
  slopes it (y = 0.667, 1.081, 1.496 at x = -1, 0, 1: slope about 0.414 =
  tan 22.5 degrees); 0x2000 (45 degrees) lifts only at x=1 (1.827) and
  rejects x<=0; 0x4000 gives a flat 1.999 (b + b9 plus ...); 0xF000 mirrors
  0x1000. +0x24 and +0x28 had no effect. So the surface is a ramp whose angle
  is the +0x2C Z-axis rotation word, with `tan` evaluated through libm.
- Not resolved: the exact c- and a-dependence of extents beyond the table
  probes (X grows with a and c9; Y with b and b9; Z with c and b9 is not
  confirmed), and which record flag selects the head-bump branch. Flags
  0x20/0x8000/0x200/0x02/0x08 on the partner record did not change results.

### 9/12 `fn_800351F0`: first pass (superseded; argument order later settled below)

- Called as (form 9 first, partner second) it reacts only at one point of the
  swept grid (form 9 at (0,-1,0): pushed to x=-2.0, flags 0x11/0x05).
- Called with the two owners swapped it reacts everywhere inside |x|<=2.1,
  y>=-1..2 and pushes the second owner along X to the side opposite the
  centre, to x = `20/7 - (20/21)*y` at x=0 (2.857, 2.381, 1.905 at y=0,0.5,1;
  3.81 at y=-1) and ±(2.1 to 2.7) off-centre, flags 0x15/0x01. The linear
  dependence on y with slope b-related suggests a cone- or ellipse-like
  quadratic, not a box.
- It calls `0x80041B64` (a table or spatial helper not yet decoded). The shape
  formula and which argument is the oriented one remain open; this blocks a
  host implementation. Next step: trace register values at the quadratic and
  decode 0x80041B64.

### 9/12 trace follow-up and `0x80041B64` (static plus interpreter, 3 December)

`0x80041B64` is a six-entry slot lookup, not a shape helper. It compares its
argument (owner +0x78, the owner index) against the six words at
`0x80241C98` (values 1, 2, 3, 4, 5, 6) and returns the slot 0..5, or -1 when
there is no match. 9/12 calls it twice (at `0x80035D38` and `0x80036094`).
For a slot >= 0 the pushed owner's displacement is also added to
`+0x48/+0x4C/+0x50` of the object at `0x802AD0D0[slot]`, so a pushed
player-slot owner drags that second object along. `0x80041B64` does not
affect the shape.

Structure of `fn_800351F0` (from the listing and the trace): both records'
offset vectors (+8..+0x10) are rotated by their owner angles and added to the
owner positions; the relative vector is rotated into the first record's frame,
giving a horizontal radius `rho = sqrt(x^2 + z^2)` (f31) and height `y`
(stack +0x3C). A profile term is computed from the other record's `a` (+0x14)
and `b` (+0x18): `f5 = k * b` with `k` from the constant pool (-32536(r2)),
a closed-form quadratic root over `(a*k - ...)` when `a != f5` and a linear
fallback when `a == f5`. Gates then compare it with `a` of the first record,
`+-(b_first + b_second)` in y and `rho <= a_first + a_second`. On success it
records hits (`0x8003B7C8`, `0x8003B97C`), ORs 0x01 into the flags, applies
the same two-table push gating, and adds the offset (stack +0x20..0x28) to the
pushed owner.

Measured (owners passed swapped, form 9 `(0.8,1,0.5)`, partner `(2,1,3)`):

- The push distance at the origin depends on form 9's `a` and `b` only (partner
  a, b, c and form 9's c made no difference once the partner a >= 1.0; partner
  a 0.5 gave no reaction). a=0.3,0.5,0.8,1.0,1.5 give 0.92, 1.6, 2.857, 4.0,
  10.29; b=0.5,0.8,1,1.5,2 give 6.67, 3.2, 2.857, 2.584, 2.5. The value jumps
  to the linear branch (1.0 at a=2.0, b=1), so `k` is 2.0.
- Along Y the push falls linearly, 0.952 per unit, to 0 at y=3.0; along X it
  falls by 0.381 per unit and changes side at x=0 (a one-sided push away from
  the centre line). Any Z offset gave zero push with the reaction flags still
  set (21/1).
- Unswapped, it reacts at one grid point only, so the retail argument order is
  the swapped one, but the closed form of the push distance is not fitted.

Blocked: a host implementation needs the exact quadratic (the constant at
-32536(r2) and the combination at 0x8003596C..0x80035994) written as a
formula and checked at many points, plus real record dimensions from a form-12
owner. This pass identified the helper and the data dependence only. Probe:
`scripts/probe_form9_12.py`.

### 9/12 push formula fitted (3 December)

Source observation from the interpreter on 400 random synthetic cases; not
retail evidence. `scripts/fit_form9_12.py` compares a closed form with the
handler (upright records, previous position equal to current, owners passed
swapped): all 330 reacting cases agree within 0.0005 and the gate agrees in
399 of 400.

Roles (corrects the earlier loose wording above): the reference record
(r28/r30, the "partner") defines the frame and the gate radius `A = +0x14`.
The other record (r29/r31) supplies `(a, b) = (+0x14, +0x18)` and its owner
is the one pushed; it moves by the negative of the computed vector. Constants
from the pool: k = 2.0, 0.5, 0.05 and a 0.01 squared-distance threshold.

In the reference frame, with `x, z` the horizontal offset of the pushed record
from the reference record, `rho = hypot(x, z)`, and `y` the local height
(the world-Y offset negated for an upright reference):

- **Contact segment:** the straight line from `(rho 0, y +b)` to
  `(rho a, y -b)`, slope `-2b / a`.
- **Hit gate (second path):** `rho <= A + a` and `-(A + b) <= y <= A - b`.
  A first path (distance to the segment foot under `A`, foot parameter above
  zero, distance under `b`) adds a few more hit points; one such point
  appeared in 400 random cases.
- **Foot parameter:** `f6 = y + b`; if `a == 2b` then
  `f30 = 0.5 * (f6 - rho - a)`, otherwise
  `f30 = (4ab^2 + 2ab*f6 - rho*a^2) / (a^2 - 4b^2)`.
- **Push:** a horizontal move of `rho - 2*f30` along the unit vector from the
  pushed record toward the reference axis. When `rho^2 <= 0.01` the direction
  falls back to the previous-position offset and, if that is also that small,
  to +X (1,0,0). The vector is rotated back by the reference frame and
  subtracted from the pushed owner (r31). Vertical position is unchanged. The
  pushed owner therefore ends at local radius `-2*f30` on the opposite side of
  the axis: a mirror, not a depenetration along the nearest surface.
- **Responses:** hit recording `0x8003B7C8`/`0x8003B97C`, flag 0x01 on the
  receiving owner, 0x04 and 0x10 under the shared two-table push gating, and
  the slot drag of `0x80041B64` for owners whose index maps to a slot.
- Not covered: rotated reference frames, the second push path
  (`0x80035B90..0x80035E78`, a vertical push along local Y from the previous
  position), real form-12 dimensions, and why a 2:1 `a:b` profile is used.
  The mirror push looks implausible as a gameplay surface for these
  synthetic dimensions, so retail use cannot be assumed from this fit.

### 9/12 argument order, rotated frame and vertical push (3 December)

Source observations from the Gekko interpreter on synthetic inputs and a
static read of the dispatcher; not retail evidence. Probe and fit:
`scripts/fit_form9_12_retail.py` (and a `ang9` option in
`scripts/probe_form9_shapes.py`).

- **Argument order settled.** `fn_80026490` keeps `r3..r7` unchanged and
  indexes the first-level table with the form of the `r5` record (form 9) and
  the second-level table with the form of the `r7` record (form 12). Entry 12
  (0x800265A8) calls `0x800351F0` directly, with no swap (only 9/10 swaps). So
  the retail order is `[_, form-9 owner, form-9 record, form-12 owner,
  form-12 record]`. The handler's reference record (`r28`) is therefore the
  **form-9** record: it sets the frame and the gate radius `A = +0x14`. The
  **form-12** record supplies `(a, b) = (+0x14, +0x18)` and its owner (`r31`)
  is the one moved by `-v`. The earlier probes used the swapped order, so the
  form labels in the previous section were reversed; the geometry, gate and
  formula are unchanged and were re-fitted in the retail order.
- **Both owners can be pushed.** With the shared push gating satisfied on both
  sides, the form-9 owner moves by `+v` and the form-12 owner by `-v` (equal
  and opposite, checked at one point: 3.462, 1.154 each way). Fits compare the
  form-12 owner with the form-9 push byte set and the form-12 push byte clear.
- **Rotated frame:** only the yaw word at record `+0x28` of the reference
  (form-9) record enters. With yaw words 0x0000, 0x4000 and 0x2000 the
  closed form matches 62, 63 and 63 reacting random cases with worst error
  0.0009 and no mismatch; the gate agrees except for one first-path hit per
  run. The words at `+0x24` and `+0x2C` (pitch, roll) changed nothing at 0x1000
  and 0x2000.
- **Vertical push path (`0x80035B90..0x80035E78`).** Taken instead of the
  horizontal push when the previous local height of the reference relative to
  the pushed owner is below `-(A + b)` (prev y of -2.0 with `A + b = 2` still
  takes the horizontal path; -4.0 takes the vertical one). The form-12 owner
  then moves purely up by `dy = y + (A + b) - 0.05` (`y` the current local
  height), ending 0.05 below the lower gate bound. Checked at eight
  (A, a, b, y) points, all equal to the formula. Scanning previous heights up to
  +4 never produced a downward vertical push, so the mirrored branch in the code
  (for a flipped reference) is not exercised here.
- **Form-12 dimensions are not in code.** A static scan of the DOL for a form
  byte store of 12 (`li rN,12` then `stb rN,1(rM)` within eight instructions)
  found nothing, so form-12 records are filled from stage/object data, not a
  constructor in `main.dol`. Real `(a, b)` values need that data and are still
  open, as is the reason for the 2:1 `a:b` profile.
- Shape: a contact segment from `(0, +b)` to `(a, -b)` in the form-9 frame
  (a slanted, cone-like contact), with a mirrored horizontal push and, from
  below, a vertical lift. Use on real stages cannot be assumed from this.

### Where form-12 records come from (static search, 3 December)

Static scan only; nothing was executed and no retail parity is claimed.

- **No form-12 record is passed to `C_COLLI::Init`.** Two scans of the
  36 direct calls in `main.dol` and the relocation-resolved calls in the stage
  REL modules (`scripts/scan_collision_init_forms.py`; `stage01D.rel`,
  `stage03D.rel` ... `stage40D.rel`) read the initial form byte (+1) of each
  record array. The DOL arrays hold forms 0, 1, 3, 8, 9, 10 and 11. The REL
  arrays hold forms 0 to 8 and 11. Form 12 and 13 never appear.
  About 80 REL call sites index the array with a computed offset or a
  DOL-relative reference and were not fully resolved.
- **No code constant-stores form 12.** No `li rN,12` followed by a byte store
  to offset 1 exists in `main.dol` or any REL executable section within 40
  instructions.
- So the 9/12 dimensions `(a, b)` cannot be read from stage data or code
  here: either form 12 is set by a path the scan misses (an index-computed
  array or a copied record) or the 9/12 entry is unused in the retail game.
  Treat the fitted geometry as the handler's behaviour only.

#### Follow-up: the unresolved REL call sites (3 December)

Static scan again, rewritten as `scripts/scan_collision_init_forms.py`
(replaces the earlier ad hoc scan; the "about 80 unresolved" figure above came
from a resolver that required `addi r4,r4,..`). It finds `C_COLLI::Init` calls
from the REL relocation tables and takes the array from the nearest preceding
address relocation, whether module-relative or a DOL address.

- 1,322 call sites across the stage modules: 1,192 with a fixed array, 128
  that index the array (`mulli rX,48`), and 2 whose array pointer is loaded at
  runtime (`stage09D.rel` at 0x86db8 and `stage40D.rel` at 0x70644).
- Forms seen at the start of those arrays: 0, 1, 2, 3, 4, 5, 6, 7, 8 and 11.
  **No array starts with or contains form 12 or 13.** Index-addressed arrays
  have no known length, so they were read until the first impossible form
  (above 13); a few stray values in direct arrays (33, 96, 99, 137) are
  over-reads of one-record arrays whose call site passes a pointer variable
  rather than a table.
- Also sites that copy another object's array (for example a call that loads
  `+0x28` of a global object) share records that originate from the same
  static arrays and add no new forms.

What remains unproven: (1) a form byte written at runtime by code not
matched by the simple constant-store scan (for example copied from a computed
value); (2) the 2 runtime-pointer sites; (3) that the 9/12 table entry is
simply unused in the retail game. The static evidence favours (3) or (1) but
does not separate them; only a runtime watch on record form bytes in an
emulator or a trace of retail play could. Form 13 (handler 9/13) is in the
same position, even though a retail slab was also decoded for it.

#### Follow-up: runtime writers of the form byte and the two runtime-pointer sites (3 December)

Static only; nothing was executed on retail data. Scratch scanners live in the
ignored `build/form12/`.

- **The two runtime-pointer sites are not new form sources.**
  - `stage40D.rel` 0x70644: the array is static (a 4-record table in the data
    section; every record has form 8 and the same dims) and only the count is
    loaded at runtime (`lwz r5,0x170(r31)`). Records past the fourth are
    zero-filled or unrelated data, so a count above 4 would read form 0 or
    junk, not 12.
  - `stage09D.rel` 0x86db8: a 3-record static array (forms 0, 3, 8) whose
    record 1 is patched at runtime by a byte-wise copy of the first word from
    another static record (form 3), then passed to Init. The patched value is
    form 3 again.
- **Stores to record offset +1 (`stb rS,1(rA)`).** 505 sites in the DOL and 571
  in the stage/other REL code sections. Where the stored value is a visible
  `li` constant (all DOL sites, then the REL ones), the values are 0, 1, 2, 3,
  4, 5, 6, 7, 10, 14, 18, 32, 34, 51, 56..58, 67, 68, 84..86, 101, 102,
  118, 119, 128, 255 and -1/-121. **None is 12 or 13.** The remaining sites
  copy a byte from another record (`lbz` +1), reload a stack slot, or compute
  the value in registers. Those copy forms that already exist; the 16 stack-slot
  sequences in the DOL near 0x801603BC to 0x80160A08 look like a paired
  record swap or sort and would only move existing forms around.
- **Half/word stores at +0.** A scan of `sth`/`stw` at offset 0 with a constant
  whose low or high byte is 12 or 13 found only three sites, all in
  `movieD.rel` (not collision code), so they are not form writes.
- **Conclusion (static).** No path in the DOL or the stage RELs that I could
  find writes or copies a value of 12 or 13 into a collision record, and no
  initial record has it. The pair-table entries for 9/12 and 9/13 look **unused
  by retail data**; the decoded handlers are best read as dormant or leftover
  code. This stays unproven for the computed-value stores (a register-built
  form byte) and for data outside the REL/DOL (for example anything loaded
  from other files); only a runtime watch on the form byte would close it.

## Team modes 3, 4, 9, 12 and player fields +0x9B0, +0x628 (static, 3 December)

Source: reference DOL `9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8`, listings by
`scripts/ppc_dol_disasm.py` and ignored jump-table reads; pinned-source comments
are cited where used. Everything here is static reading of the DOL on this
checkout; no code was executed for these names, and nothing is retail parity.
Names are working names in the port, not names from the game. Confidence is
high (H), medium (M) or low (L).

### Team mode (`+0x140` of the record at player `+0x9B8`)

- **Formation group (H).** `fn_80091830` and `fn_80091FAC` (pinned source) fold
  modes into three groups: A = {0, 4, 7, 10}, B = {1, 5, 6, 8, 11}, C = {2, 3, 9, 12}.
  `fn_80089204` ties group C's modes 2 and 12 to player selectors 2, 5, 8, 11 (`+0x761`),
  i.e. selector mod 3 equals 2, which the roster order recorded above makes the
  power class. So **A = speed formation, B = flight formation, C = power
  formation** (M: the selector-to-class step relies on the roster order only).
- **Modes 0, 1, 2: base formation, one per group (H for the count, M for the
  names).** Stored with a literal at `0x8012C368` (0), `0x800998CC` (1),
  `0x80098D6C` and `0x8009A158` (2). The two mode-2 stores first copy the old mode to `+0x144`,
  copy the current-member index `+0x3A` to `+0x3B` and clear `+0x148`.
- **Mode 3: power-formation "team play" base (M).** Its only literal store is
  `0x80099000`. The code at `0x80098FC0` picks a base mode from a table
  (`0x8024FB00`, 12 entries): group A gives 0, B gives 1, C gives **3 when the
  team phase `+0x154` equals 14 (0xE) and 2 otherwise**; out-of-range gives 13.
  Consumers treat "mode 3, or mode 2 with more than one member (`+0x121`)" as the
  same "plays as a team" state (`fn_800464AC`, `fn_80045D88`, `fn_80047384`, pinned
  comments), and `fn_80091FAC` groups 3 with 2. Why phase 14 is "team play" is unknown.
- **Mode 4: temporary regroup overlay (H for behaviour, M for the name).**
  Stores at `0x800994D0`, `0x80099548`, `0x80099564`. Each saves the previous
  mode to `+0x144`, writes 4 and clears `+0x148`; the first variant then
  issues follower-state requests: member `+0x3A` gets request 0, every other
  member gets request 5 unless its `+0x628` is 0x11 or 0x12. `fn_80091624`
  (`0x80091624`) undoes it: it copies `+0x144` back to `+0x140` and re-derives
  the group. Mode 4 sits in group A, so formation and group logic treat it as the
  speed side, and `fn_80089204` lets it pass only for the leader rank (`+0x9B0` equals 0).
  The smaller-radius rule (flight/power: `+0x628` is 3 or 5; speed: rank 0)
  therefore applies **during the regroup overlay**, when followers hold request 5. What triggers
  the overlay in play is not traced.
- **Modes 10, 11, 12: base modes 0, 1, 2 entered under phase 0x13 (M).**
  `0x80099028..0x8009906C`: when `+0x158` equals 19 (0x13) the new mode becomes
  10 for base 0, 11 for base 1, 12 for base 2; base 3 stays 3. The same team
  phase 0x13 is the "formation move" start used by `fn_800914A4`/`fn_80092DB8`.
  So **12 is the power-formation base while a formation move is starting**, not
  an independent mode. The matching store block at `0x800992D4..0x80099340` is the
  same triple and is not separately explained. Name unconfirmed as formation-move.
- **Modes 7, 8, 9: per-group alternates (L).** `0x80093E7C..0x80093E9C` maps the
  current group (A to 7, B to 8, C to 9; a second block at `0x800999DC..0x80099A04`
  does the same). The entry condition is inside the large team update
  `fn_80093290` and was not decoded, so 9 is only "power-group alternate, written
  by the group-to-mode map". The pinned `fn_80089204` treats 3 and 9 identically (rank 0).
- **Modes 5 and 6: formation-follow modes (M).** `0x80093D7C`/`0x80093D88`: count
  members whose `+0x628` is not 0x11/0x12 and whose action `+0x6F0` equals 4;
  fewer than 2 gives 6, otherwise 5. `fn_8009AFF0` offsets the focus point along
  the member facing in these modes, and `fn_8008A5C0` rotates followers by
  slot times 0x5555 (mode 5) or faces them away from the leader (mode 6).
- **Mode 13: none/idle sentinel (L).** Written by the fall-through at `0x80099010`
  and `0x800988AC` and similar, no consumer found.

Unknown for the port: the exact triggers of 4, 7, 8, 9 and the meaning of team
phases `+0x154` 14 and 0x13 beyond the above. Connecting Team/solid response needs
only: formation group A/B/C and "regroup overlay (mode 4)".

### Player field `+0x9B0`: team rank (H)

Writers: `0x80092C18/0x80092C48` (`fn_80092C00`), `0x800954E4/0x80095514` and
`0x8009CB94/0x8009CBC4`, `0x8009DE20/0x8009DE2C` (initial). All do the same:
the member at current-index `+0x3A` gets **0**, the following members, taken
cyclically by `(+0x3A + j) mod count`, get 1, 2, ... So `+0x9B0` is the member's
rank in the cycle starting at the controlled member (0 = controlled leader). Readers
confirm it: `fn_800892A0` (true when 0), `fn_800892B0` (true when non-zero),
`fn_80089204` (rank 0 required for modes 0, 1, 3-11 groups), `fn_800894A4` (rank
plus 1 indexes `lbl_8024E440[group][variant][rank-1]`, rank 0 treated as 1), and
`fn_8008A5C0`/`fn_8008FE1C` (slot times 0x5555 angle). Not the speed-class test
alone: the host rule "speed reduced radius needs rank 0" stands.

### Player field `+0x628`: follower state (H structure, M for names)

Triple at `+0x628` (current), `+0x62C` (previous), `+0x630` (pending request,
-1 none). `fn_800898F0` writes the request. `fn_80089524` (`0x80089540..`) applies
it each update: previous = current, current = request, request = -1, then
dispatches on the current value (jump table `0x8024DA4C`, 0..15; larger values do
nothing here). Initial value (`0x8009DDEC..0x8009DE00`): 0 for the member `+0x3A`, 1 for the others.
Mode set on entry by the dispatch: state 2 and 6 set `+0x6F0` to 0x29;
8 sets 0x14, 9 sets 0x13, 10 sets 0x17, 11 sets 0x16, 12 sets 0x19, 13 sets 0x18,
14 sets 0x3C, 15 sets 0x1B. States 8..13 are the "formation move" family
(`fn_80089134`). Values with other roles:
- **0 = controlled/leader state, 1 = ordinary follower** (`fn_8008915C` tests 0).
- **3 and 5** reduce the player radius (flight/power class test above); 5 is
  also the request every follower gets in the mode-4 overlay (M).
- **0x11 (17) = excluded from team targeting (M).** `fn_800E22AC`, `fn_800E27D8`,
  `fn_8008A3C4` refuse attack/wall direction/arrival; `fn_8008FBB8` targets another
  player. **0x12 (18) = unavailable member (M):** skipped by leader selection
  (`fn_80092AFC`, `fn_800929E0`, `fn_80092F58`), blocks `fn_800AAF64`. Which
  game situation (down, offscreen, carried) causes 0x11/0x12 is not traced.
- 4, 7: no entry found; the names of the rest are unknown.

### Skipped modes of `fn_800E299C` (`+0x6F0` mode, not team mode)

Same decode as above, with the formation-move lists in pinned comments:
| Mode | Evidence | Working name | Conf. |
| --- | --- | --- | --- |
| 18 (0x12) | `fn_80089524` treats it as a no-op mode; `fn_8008FE1C` pairs it with 0x28 under team byte `+0x265`; `fn_800E0CC8` sends a slot in 0x12 or 0x28 to action 0x3D | team-managed standby | L |
| 26 (0x1A) | in the 0x13..0x1B formation-mode set (`fn_80092DB8`); set at `0x80089BBC` when a follower is near and the speed is low | formation mode | M |
| 27 (0x1B) | same set; state 15 maps to it; `fn_80044844` (`+0x639..` counters cleared) | formation mode (state 15) | M |
| 28 (0x1C) | pinned `fn_8007A640`: "team state 1" | team-state-1 mode | L |
| 31 (0x1F) | `fn_8008FBB8` switch case near other listed actions; no setter found | unknown | L |
| 33, 42, 44, 45, 51 (0x21, 0x2A, 0x2C, 0x2D, 0x33) | `fn_80098528` lists 0x21, 0x2A..0x2D, 0x33, 0x55 as **formation-move modes** that block team blast; `fn_8004443C`/`fn_8004448C` set 0x2C/0x2D/0x2E | formation move | M |
| 40 (0x28) | `fn_8008FE1C`, `fn_800E0CC8` as above (same pairing as 0x12) | team-managed standby | L |
| 43 (0x2B) | idle (pinned `fn_80043BA4`) | idle | H |

Reading: the sweep is skipped for team-driven formation moves and standby, which
move the player along scripted paths, plus idle. This fits "skip body push-out when
the team script drives the position"; it is an inference, not tested.
Yawed 9/2, 9/3, 9/8 and 9/11 partners are connected through `Record::yaw`
(see "Rotated partners and moving platforms" below). Gate 12 remains 11/20.

## Host connection of the decoded form-9 pair responses (synthetic)

`port::ccl_shapes` (host/src/ccl_shapes.cpp) implements the decoded pair
responses; `port::stage_ccl::World` (host/src/stage_ccl.cpp) holds host-authored
upright, unrotated partner records; `Team::SetCclWorld` is an opt-in hook (null by
default, so existing Team behavior is unchanged) that runs after each Team step
against the three bodies (centre = feet + 4, radius 4) using the previous-feet
position as the swept convention. Every expectation is a **synthetic**
reading of the reference DOL (static reading plus the Gekko interpreter fits in
`scripts/fit_form9_pairs.py`); retail parity is unverified. The golden file
`tests/data/form9_pair_expectations.txt` is produced by
`scripts/emit_form9_expectations.py` from those pure models (1250 cases, forms
2, 3, 4, 6, 8; unstable cases within +-1.5e-3 jitter are dropped).

Connected: push gating (table1/table2, the 0x4000 pair rule, kinds >= 12 refuse),
owner flags 0x01/0x02/0x04/0x08/0x10, and 9/0, 9/1 (non-zero push: landing and
head bump), 9/2, 9/3, 9/7 (box variant), 9/8, 9/9, 9/10 (swept segment, sixth pass), 9/11
(cap contact), 9/6 axis choice and 9/4 landing and swept side push (mode 0,
yaw 0, flag bits clear).

Assumptions made explicit in code: 9/2 partner flag 0x10000000 is clear; 9/9 and
9/0 coincident-centre fallback direction is (0,0,0.1); the 9/9 depth uses the
horizontal distance with delta2 = -delta1 (second side not reconciled); the 9/7
previous-position fallback uses horizontal length < 0.1; the Team's owner kind
and push bytes are a caller-supplied host choice.

Not implemented as of 3 December (returns `unmodelled` or is refused; the 4 December pair-engine sections below list what is still unmodelled and bounded): 9/5, 9/12, 9/13 (no record of
forms 12/13 exists in reference data); 9/4 and 9/6 other modes; 9/7 edge variant
and radial fallback; 9/11 wall contact; 9/1 side contact and the zero-push variant
(`fn_8002FD44`; only its overlap gate is connected, the landing conditions are
ambiguous in the static read); yawed 9/4, 9/6 and 9/7 partners and every tilted
(X/Z) partner; any platform carry (none exists in the reference pair path);
the kind-0 object-table path; material mapping and the owner lifecycle (see "SET ownership"); the SET-ID to object-class factory. Crush: the
reference has no crush rule (see "Crush and squeeze policy" below); only its emergent
order dependence and the contact/damage routines are modelled.
Yawed 9/2, 9/3, 9/8 and 9/11 partners are connected through `Record::yaw`
(see "Rotated partners and moving platforms" below). Gate 12 remains 11/20.

## Rotated partners and moving platforms (static plus interpreter, 3 December)

Reference DOL `9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8`; interpreter runs of
`scripts/fit_form9_rotated.py` and `scripts/scan_owner_motion_fields.py`.
Synthetic owners; not retail parity.

**There is no carry in the pair path.** Reading `fn_80032ADC` (9/7) through its
broad test and running 9/2, 9/3, 9/4, 9/6, 9/7, 9/8 and 9/11 with the partner
owner's stored previous position (+0x7C/+0x80/+0x84) changed to an unrelated
point (`fit_form9_rotated.py DOL carry`: 21 cases) gives byte-identical results.
No handler reads the partner's previous position. The form-9 previous
position is carried into the **current** partner frame, so a platform that moved
or turned between frames is not tracked: a rider is only pushed out of the
solid, never moved with it. A static scan of the text sections for
+0x60/+0x7C copy and delta patterns (407 functions touch those displacements,
many of them unrelated structures) found no rider-carry routine reachable from
the pair path; the scan is an indication, not a proof for the whole DOL. Pushes can
apply to both owners under the shared gating, so a platform owner may itself be
pushed by a character; the host keeps partner records fixed.

**Frame construction (9/7, `0x80032ADC`..`0x80033164`).** Matrices are row-vector
with translation in row 3 (+0x30). The owner pose (owner position and
owner angles +0x6C/+0x70/+0x74, word values, 65536 per turn) transforms the
record offset (+8/+0xC/+0x10) to the world centre. Record flag word (+4)
bits: 0x20 world-space record (offset used as is), 0x8000 offset added to the owner position
without rotation, 0x200 selects the owner rotation order (set: Y, Z, X; clear: Z,
X, Y), 0x04000000 edge variant (known), 0x10000000 and 0x4000 (as before). The
partner frame is then the centre translation, the conditional owner rotations, then the
record angles (Y +0x28, Z +0x2C, X +0x24, `0x80195790` mode 1), inverted with
`0x80195B5C`; the form-9 centre is moved to local space with `0x8019941C`
and the previous position is rotated with the rotation-only helper `0x8019947C`.
This **corrects** the earlier statement that the box matrix comes from the
record angles alone: the owner angles take part unless 0x20 or 0x8000 is set.

**Interpreter observations (partner at the origin, upright dims (2, 1, 3)):**
- Single-axis checks: a point `local` is placed at `world = local * Rrow(axis,
  +angle)` (`Rrow` the transpose of the column Rodrigues matrix of
  `scripts/verify_matrix_helpers.rot_model`, i.e. for yaw `x' = c*x + s*z`,
  `z' = -s*x + c*z`). The Y and Z conventions are unique; the X sign could
  not be told apart by those probes.
- Yaw: for 9/2, 9/3, 9/8 and 9/11 the result is the upright local-frame response
  rotated by the same yaw, for every tested yaw, for owner yaw alone, record yaw alone and
  their sum (the two angles add), with flags 0, 0x200, 0x8000 and 0x20
  (`fit_form9_rotated.py DOL`, rows marked `Y`). 160 interpreter cases are in
  `tests/data/form9_rotated_expectations.txt`
  (`scripts/emit_form9_rotated_expectations.py`), run by `stage_ccl_tests`.
- **Unresolved:** 9/7's side branch is not yaw-equivariant. For the local point
  (2.5, 0.2, 0.3), which pushes to x = 2.8 upright, the 24-step sweep of the total yaw
  (15 degree steps, any previous position, owner or record angle) gives side
  push or top push in an irregular pattern (`STSSTSSTSTTSSTSSTSSTSSTS`); the
  top-face cases of 9/7 and the others are equivariant. 9/4 and 9/6 are not
  equivariant either (their swept classification is the open part). I do not
  have the reason, so yawed 9/4, 9/6 and 9/7 are not modelled.
- Tilted (X/Z) partners: for tilts of about 5 degrees the rotated-frame response
  holds; at tilts of about 66, 110 and 275 degrees a side push turns into a push
  along local Y. A world-vertical rule is present that I did not decode.
  Three-axis composition order was not settled (candidates `XZY` or `XYZ`, in
  the chain notation of `fit_form9_rotated.py`). Not implemented.

**Host behaviour.** `port::stage_ccl::Record::yaw` (owner +0x70 plus record
+0x28, 16-bit units) rotates the form-9 position and previous position into the
partner frame and the corrected position back (9/2, 9/3, 9/8, 9/11). A yawed 9/4, 9/6 or
9/7 record is skipped and reported as `unmodelled`. There is no carry and
the host's separate solid-body platform carry is unchanged. The form-9 body in
that test is the host sphere (dims (radius, 0, 0)).

## Crush and squeeze policy (static plus interpreter, 3 December)

Reference DOL `9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8` (read statically and run in
the Gekko interpreter by `scripts/probe_hit_damage.py` while the local copy still
had that hash). Synthetic owners; **not retail parity.**

**The reference has no explicit crush rule.** `fn_800215A8` (one call per exec
frame, see "Pair-loop engine" below) runs six distinct pair loops
(sphere broad phase, per-record word4 category table at 0x8024137C, word4 bit
0x10 skip, kind push tables). Each pair handler writes the owner position (+0x60)
and flag halfword (+8) directly. There is no accumulation buffer, no clamp, no
relaxation and no pass that compares opposing pushes. Consequences, all emergent:

- Opposing pushes from two records in one frame apply one after the other; the
  later handler overrides the earlier one (last writer wins), so the result
  depends on record order. A body between two solids ends up inside one of them.
- Pushes are not bounded; terrain is not re-swept after pair pushes within a step.
- The push flag (+8 bit 0x10), the 0x4000 pair rule and the damage byte (+3)
  gate who may be moved (`PushAllowed`); none of them triggers a kill or eject.
- Nothing ejects, kills or ignores a squeezed character by itself.

**Damage is the only harm path**, and it is attack-based, not pressure-based.
`fn_8003B7C8` records a contact in an 8-entry list at owner+0x14 (free when byte 1
is 0xFF), bumps the count at +2 and sets +8 bit 0x01 even when the list is full;
it skips when the own word4 has 0x08 or the other has 0x04. `fn_8003B97C` damages
the victim when its word4 has 0x400, the attacker damage byte level (`&3`) exceeds
the defence (`(b&0xC)>>2`), the kind table at 0x80241370 (indexed by victim kind)
ANDed with the attacker damage byte is non-zero, the pair is not same-team for
kinds 0/1/9 (via `fn_800419BC`), and the victim is not already damaged and guarded
(0x20 and 0x80). It then sets flag 0x20 and damage byte |= 0x10; HP drops by 1
(word4 0x800), is kept (word4 0x20000) or drops by the attacker's +4. A solid with
a zero damage byte therefore never damages.

Interpreter finding: 3000 damage cases and 1500 hit-list cases matched the Python
models with 0 mismatches (after making the interpreter honour BO/BI on `bclr`;
form-9 golden output was unchanged by that fix).

Host: `RecordContact` and `ApplyDamage` in `port::ccl_shapes` (the kind-table mask
and same-team result are caller inputs). After the local DOL was restored to the
pinned hash, `tests/data/hit_damage_expectations.txt` (1500 interpreter rows, 120
effective of 3000 generated; kind table `32 32 64 64 128 128 0 0 0 32 0 0`) was
emitted and `DamageGolden` in `tests/ccl_response_tests.cpp` checks it.
`stage_ccl::World::Resolve` already applies records in insertion order;
`OpposingPushesAreOrderDependent` in `tests/stage_ccl_tests.cpp` pins that.

Not implemented here (the pair-loop filters are now in `port::ccl_pairs`, below): terrain re-sweep, wiring contact/damage into `Team` and stage crusher
objects (SET ownership).

## Material mapping: polygon attribute predicates (4 December)

Scope: terrain POLYDATA attribute word at +0x18 (host `Resource::polygons[].attribute`),
not the CCL_INFO record word at +4 (that is the form-9 pair world above).

**The reference has no material enum.** The word is an opaque bit field and every
consumer applies its own mask through a polygon-accept callback handed to the
octree/sweep walkers. "Material mapping" is therefore a table of
callback -> mask, not id -> behavior.

Interpreter-verified (the real DOL callback instructions run in the Gekko
interpreter on 1239 synthetic words incl. every single bit, 0 mismatches with the
model; `scripts/probe_material_mapping.py`, golden
`tests/data/material_mapping_expectations.txt`):

| callback | accepts / returns true when |
| --- | --- |
| `fn_80056C38` | `attr & 0x10000` (death query) |
| `fn_80056C50` | `attr & 0x2` (water query) |
| `fn_80089490`, `fn_8008FDF4` | `(attr & 0x8002) == 0` |
| `fn_8008FE08` | `(attr & 0x2) == 0` |
| `fn_801354A4` | `(attr & 0x8080) == 0` |
| `fn_8007DC44` | `(attr & 0xC002) == 0 && (attr & 0x80000)` |
| `fn_800EBAF4` | `(attr & 0x8000) == 0` |

The interpreter needed `andi.`/`andis.`, `and.`, `cntlzw` and `mfcr`; they were
added to `scripts/verify_matrix_helpers.py` and the existing form-9 and
hit-damage probes still show 0 mismatches.

Static reading only (callers and octree choice; not executed): the water octree
(`0x8042C154`, object/water set) forces floor attribute `0x2` on a hit; the death
octree (`[r13-0x6c08]`) is queried with the 0x10000 callback; the stage octree
(`0x8042C150`) feeds floor/body probes (`fn_800572EC` probe struct at player
+0x98C). Bit names (water 0x2, barrier 0x8000, death 0x10000, triangle-jump
0x80000) come from these callers; 0x100 = wall comes from the editor only.
`fn_8007D6D0` also reads the polygon normal against constants that read as zero
in the static image here, so it was not modelled.

Not found: any friction/slip, ice, slope-slide or speed-modifying consumer of
any attribute bit (bits 0x1, 0x4-0x80, 0x100-0x4000 have no confirmed consumer),
and the consequences of a death or water hit (kill/splash) are not decoded or
applied.

Host: `port/surface_material.hpp` (predicates + `Classify`), and
`Team::EnableSurfaceMaterials(true)` (default off) which fills
`State::ground_material` and `death_surface_ticks`/`water_surface_ticks` from the
support polygon. It applies no kill, water or movement response. A water-attribute
floor is rejected as support by `AcceptSupport` (as the reference callbacks do),
so it never counts as ground (a team cannot even start on it). Test `surface_material_synthetic_expectations`.

## SET ownership of collision records (4 December 2026)

**Owner = the C_COLLI object embedded in each placed object** (usually at object
+0x28): +0 u16 kind, +2 u16 hit count, +8 u16 flags, +0xA u16 record count, +0xC float
range, +0x10 record array (0x30-byte CCL_INFO), +0x14 hit slots (8 x 8 bytes),
+0x60 position, +0x6C/+0x70/+0x74 angles, +0x7C previous position. The "owner
+0x70" of the earlier sections is this yaw. Lifecycle, executed in the Gekko
interpreter on the real DOL with the allocator (`0x800575C8`), memmove
(`0x801C0290`), delete (`0x80057578`/`0x800575F4`), reactor destructor
(`0x800B1EA4`) and the table-driven runtime sqrt (`0x801991F4`, whose table is
filled at run time) hooked. `scripts/probe_set_ownership.py DOL check`: **71 rows,
0 mismatches** (synthetic interpreter numbers, not retail parity).

| Stage | Function | Result (interpreter-verified) |
| --- | --- | --- |
| construct | `__ct__7C_COLLIFv` `0x8003C618` | plain stores: no records, counts 0 (static reading) |
| register shapes | `Init` `0x8003C200` | copies `count*0x30` bytes to a private array, flags `\|= 0x8000` (`\|= 0x40` for kinds 2, 3, 7), stores kind and count, clears, `CalcRange`; returns -1 when the allocation fails |
| range | `CalcRange` `0x80021384` | max over records of `\|centre\| + extent`, then `1.01 * max`, or 25.0 when max < 0.1. Extent per form: 0 -> a; 8 -> a+b; 1, 2, 3, 10, 11 -> `sqrt(a^2+b^2)`; others -> `sqrt(a^2+b^2+c^2)` |
| each frame | `Entry` `0x8003BC38` | hit count 0, flags `&= ~0x13F`, record byte 3 `&= ~0x10`, hit slots reset (bytes 0/1 = 0xFF, +2 `&= ~3`, +4 = 0); then kind 0..9 appends the owner to that kind's list unless the cap is reached (the append is silently dropped); kinds above 9 are cleared only |
| not running | `ClearInfo` `0x8003BE78` | same clearing, no registration |
| frame reset | `fn_800215A8` | zeroes all ten kind counters after the pair loops, saving the kind-2 and kind-3 counts to the counters at r13+0x9430/0x9432 (consumer not examined) |
| free | `__dt__7C_COLLIFv` `0x8003C52C` | per record: decrement the shared reactor refcount (+0x20), destroy the reactor at <= 0 and clear the slot; delete the array when flags has 0x8000; delete the object when the delete argument is > 0. It never touches the lists, which are rebuilt each frame |

Per-kind lists (from the `Entry` jump table at `0x80241534`): kind 0 list
`0x8029D740` cap 16; 1 `0x8029D780` 128; 2 `0x8029D980` 128; 3 `0x8029DB80` 128;
4 `0x8029DD80` 256; 5 `0x8029E180` 128; 6 `0x8029E380` 128; 7 `0x8029E580` 128;
8 `0x8029E780` 256; 9 `0x8029EB80` 16. The interpreter fills each list to its cap
(5200 random objects, 300 per kind in the golden) with the extra entries dropped.

**Who creates, updates and frees.** The placed object's own constructor
(TObject ctor, C_COLLI ctor, then `Init(info, count, kind)`), its per-frame Exec
(game running and parent alive: `prePos = pos`, copy the parent's position and
angles, then `Entry`; otherwise `ClearInfo`; the bobsleigh volume is the pattern),
an optional "SetCollisionParameter" step that edits record angles and calls
`CalcRange` again (jump panel), and its destructor. Objects that skip `Entry` in a
frame are absent from every pair loop that frame (static reading of the six loops
at `0x80021848`..`0x8002461C`, which read the lists only).

**Owner kind and bytes.** Both are caller literals in `Init` (kind) and in the
record data (form byte 1, push byte 2, damage byte 3, word4 +4); nothing derives
them. A survey of literal `Init` calls in the matched upstream sources (static
reading, 38 call sites, not every object class): kind 4 x 22 (switch, target,
reel, weight ext, laser fence, collision volumes, o_s01 objects), kind 3 x 12
(most enemies, gadget bomb), kind 1 x 4 (effects, bobsleigh attack), kind 5 x 1
(case object, 7 records). The bobsleigh volume passes the kind at run time.

**Host (opt-in).** `port/ccl_owner.hpp`: `Owner` (Init, ClearInfo, EditShape,
Free), `Registry` (Entry, BeginFrame, per-kind caps, saved kind-2/3 counts),
`UpdateFromParent` (the Exec pattern) and `ExportToWorld`, which turns listed
owners into `stage_ccl::World` records for `Team::SetCclWorld`. World centre =
owner position + record centre rotated by the owner yaw; word4 0x20 uses the raw
centre, 0x8000 adds it unrotated; the record yaw is the owner yaw (unless 0x20 or
0x8000) plus record +0x28. Records with X/Z tilt (owner or record) are skipped and
counted, and records with word4 bit 0x10 are skipped (static reading of the pair
loops). Nothing connects it by default. Test `set_ownership_synthetic_expectations`
(`tests/data/set_ownership_expectations.txt`).

**Unverified / not done.** The pair loops are decoded below ("Pair-loop engine"); the
`ccl_owner` export itself still does not filter by kind pair, the caller selects kinds
with a mask. Which stage SET IDs create which object classes
and records is not decoded (the host has no object factory). Host limit of 16
records per owner. The runtime sqrt table accuracy is unknown (the probe uses an
exact sqrt).


## SET record to object entry lookup (the factory step, 4 December 2026)

Source observations on synthetic tables in the Gekko interpreter running the reference
`main.dol` (SHA-1 9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8); not retail runtime evidence.
Probe `scripts/probe_set_factory.py` (47 rows, 0 mismatches), golden
`tests/data/set_factory_expectations.txt`, host model `host/include/port/set_factory.hpp`
(opt-in; nothing in `Team` calls it), test `set_factory_tests`.

- **Interpreter-verified.** In `fn_800595BC` (the per-record SET spawn step, loop at
  `0x80059AAC..0x80059B28`, repeated at `0x80059C5C` and `0x8005A17C`): the record's flag
  word at `+0x18` has bits `0x08000040` cleared; the record is stored in the current-record
  global at `r13-27344`; the null-terminated list of entry pointers at `*(r13-27360)` is
  scanned in order, comparing each entry's halfword `+0x1C` with the record halfword `+0x28`
  (first match wins, duplicates are never reached); the entry's word `+0xC` (create hook) is
  called through that index. An absent id gives index -1 and reads the word before the list
  (the host does nothing instead).
- **Static reading only.** Each object class in the stage RELs fills a 0x2C-byte
  `ObjectEntry` from a `.ctors` function (`upstream/src/rel/*_register.cpp`, 279 files set
  `+0x1C`): `+0` name, `+4/+8/+0xC/+0x10` load/unload/create/reset, `+0x14` flags, `+0x1C`
  SET object ID word, `+0x1E` always 2 in the samples read, `+0x24/+0x28` editor field type
  string and labels. Observed IDs: ring 3, hint ring 4, push/pull switch 6, jump panel 0xF,
  iron ball 0x15, goal ring 0x1B, scroll ring 0x207; stage-specific classes put the stage
  in the high byte (0x1405 s14 bomb switch, 0x909 spring mush). The entries are individual
  `.bss` records, not a contiguous table, and the registration code does not call a DOL
  registry; how the list at `r13-27360` is filled was not found.
- **Not decoded.** The code that fills that list, the range test and other conditions gating
  the spawn in `fn_800595BC`, what the create hooks do with the record, and the other
  consumer of the same list at `0x8005B1EC` (it returns an index). The host `Spawn` only
  applies the flag clear, the lookup and the hook; no stage RELs are loaded.


## Pair-loop engine (4 December 2026)

Source observations from running the reference `main.dol` (SHA-1
9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8) in the Gekko interpreter on **synthetic**
owner scenes; **not retail parity** (unverified). Probe `scripts/probe_pair_loops.py`
(`check`: 366 scene/loop runs, 0 mismatches; `emit` writes the golden), golden
`tests/data/pair_loop_expectations.txt`, host `host/include/port/ccl_pairs.hpp` /
`host/src/ccl_pairs.cpp` (opt-in, nothing in `Team` calls it), test
`ccl_pair_loop_synthetic_expectations`. Scenes were built from a description (owners per
kind with flags, range, id, position, record word4 values, the word4 skip table and ten
player slots), written into interpreter memory, and each loop function was run with only
`fn_80026490` replaced by a logging stub; the real distance helper `0x800D71DC`, the
player predicate `0x800AB32C` and the loop code ran. Seeds 0..39 use kind-0 ids 1..6 with
0x40 flags; seeds 40..59 use ids 0..12 without 0x40 flags (see the quirk below); one
stress scene overfills the 256-entry id-11 list.

**Interpreter-verified.**
- Six loops, called in this order from `fn_800215A8`: L1 `0x8002461C` outer kind 0,
  same-list pass, inner kinds 2,3,4,5,6,7,8,9; L2 `0x8002358C` outer 1, no same-list
  pass, inner 0,2,3,4,5,9; L3 `0x80022508` outer 9, same-list, inner 2..7; L4
  `0x80021D9C` outer 3, same-list, inner 4,5; L5 `0x80021AF0` outer 4, no same-list,
  inner 5; L6 `0x80021848` kind 5 same-list only.
- Order: the same-list pass runs first (i, then j > i); then for each outer owner in list
  order, the inner kinds in the listed order and their owners in list order.
- Owner filter: skip when `(A.flags | B.flags) & 0x100`; broad phase is strict
  `dist2 < (A.range + B.range)^2` in single precision (positions +0x60, range float +0xC).
- Record filter (stride 0x30, count u16 +0xA, word4 at +4): skip when
  `recB.w4 & T[A.kind]` or `recA.w4 & T[B.kind]` (T at `0x8024137C`, observed
  0x40000,0,0x80000,0x80000,0x100000,0x100000,0x200000,0x200000,0,0x400000,0,0), or when
  either word4 has 0x10. Survivors go to `fn_80026490(arg, A, recA, B, recB)`.
- Special owner (L1 and L2 only): scan kind-0 entries 0..count-2 (the last is never
  examined); ids 1..10 map to player slot id-1 through `*(0x802AD0F0 + slot*4)`; the
  predicate `0x800AB32C` is true when the signed byte +0x761 is non-zero and not 9, or is 9
  and byte +0x6A0 is non-zero. The first true owner is special. L1: A special and B kind
  2..5 skip pairs where `(recA.w4 | recB.w4) & 0x20000000`; L2: the same when B is special
  (inner kind 0).
- Target side lists (L1 only; the other loops have the code dead because it needs
  A.kind == 0): when `dist2 < 160000.0` and `B.flags & 0x40` and 1 <= A.id(+0x78) <= 6,
  append (B, dist2, 0 terminator) to the per-slot list. B.id 11: counter `0x802AD050`,
  cap 256, entries at `0x802A9000 + slot*2056`; otherwise counter `0x802AD040`, cap 656,
  entries at `0x8029EBC0 + slot*5256`. At the cap the append is skipped. Only the 256 cap
  was exercised.
- Dispatch table of `fn_80026490`: 54 form-pair routes over record forms 0..13 (e.g. 9/0
  `0x800308F0`, 9/9 `0x8003A7B0`, 0/1 `0x8002FD44`, 4/4 `0x80029088`; `swap` = args as B,A),
  listed in the golden and in `kRoutes[]`. Forms 5,6,7,13 as owner A have no handler; forms
  11 and 12 against 0/9 call two handlers. The routes name handlers only; no handler effect
  is part of the engine.

**Reference quirk, not modelled.** When A.id is outside 1..6 (including 0) the L1 target
code skips the counter update but still stores the entry (B, dist, 0) through a stale
pointer left from the previous append (register or stack slot), overwriting the next free
slot or writing through an uninitialized pointer. The pair sequence is unaffected. Scenes
avoid it, and an earlier statement that memory matched for ids 0..12 was weaker than
claimed: it holds only for the quirk-free scene families above.

**Static reading only (the frame function's own steps).** The six loops L1..L6 were run
from the DOL in the interpreter; the wrapper `fn_800215A8` itself was not run as a whole: it calls ChangeWorld
`0x80052DD4`, sets `0x802AD060 = {0,-1,-1,-1}`, clears the target counters and first entry
words for 8 slots, calls PushMatrixEx `0x8001F2EC`, L1..L6, PopMatrixEx `0x8001F2D4`, and
then zeroes the kind counters (saving the kind-2/3 counts). A normal frame calls it **once**
per exec frame (`action.cpp` after `fn_80016BBC`); the earlier "three passes per step" claim
was wrong: repeated calls appear only in restart/transition code.

**Unverified / not done.** Retail parity; handler internals and how contacts, hit slots and
damage are recorded through the pair path (at the time of this section the routes were not wired to the host resolvers; the opt-in `ccl_engine` now wires them, with the remaining mismatches and skips listed in `PROGRESS.md`);
whether handler choice depends on record bytes (not established); the stale-pointer quirk;
the near-list cap 656; behaviour of the frame function; broad-phase coordinates beyond the
synthetic scenes. Gate 12 stays unchecked (11/20).


## Pair-loop engine wired to the form-9 handlers (4 December 2026)

Source observations from the reference `main.dol` (SHA-1
9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8) run in the Gekko interpreter; **synthetic
scenes, not retail parity**. Probe `scripts/probe_pair_engine.py` (`emit` writes
`tests/data/pair_engine_expectations.txt`, 80 scenes), host `host/include/port/ccl_engine.hpp`
and `host/src/ccl_engine.cpp` (opt-in: a caller builds an `Engine`, binds owners and calls
`RunFrame`; nothing in `Team` or stage code does), test `ccl_engine_synthetic_expectations`.

**Scene construction.** Owners are written into interpreter memory (kind, hit count, attack,
hit points, flags, range, record pointer, position, object id; records at +0x200 with
form, push byte, damage byte, word4, centre, dimensions). The real `fn_800215A8` loops
L1..L6 run with the real `fn_80026490` dispatcher and the real handlers; only the frame's
ChangeWorld/PushMatrixEx/PopMatrixEx calls are replaced by no-ops. Afterwards owner flags, hit
count and list, hit points, damage bytes and positions are read back. The kind table
(0x80241370) is read from the DOL.

**Decoded and verified against the interpreter (synthetic).**
- Pair loops feed handler calls, each routed pair running the handler then recording through
  `fn_8003B7C8` (hit list, count, flag 0x01) and `fn_8003B97C` (damage), in that order for both
  sides.
- 9/1 route `0x8002FD44` picks the cylinder-push variant `0x80039D48` when the form-1 record
  push byte has bit 0 set (earlier host code used `push == 0`; `stage_ccl.cpp` now uses the bit).
- The L1 stale-pointer store (A.id outside 1..6) is now modelled: the entry goes through the
  pointer left by the previous append, no count update (`TargetLists::stale`); verified on the
  quirk scene (near list count 3, entries 2,3,4, stale stores 2,3,4 at indexes 3.., terminator -1).

**Result (second pass, 4 December).** Of 80 scenes, **36 are still skipped** (they call a handler the
host does not model) and **12 of the remaining 44 mismatch** the interpreter (was 28 of 44; printed per
scene by the test; the counts are pinned in `ccl_engine_synthetic_expectations`). A per-call
comparison (every handler call's flags and position moves, interpreter against host) finds **33 of the
80 scenes identical on every call**; the other 47 have a first differing call that is either an
unmodelled handler (31 scenes: 0x8002FD44 x9, 0x8002B11C x6, 0x800311CC x5, 0x800383A4 x3,
0x800298AC x3, 0x80032ADC x2, and 0x8002C4C4, 0x8002D338, 0x800361FC one each) or a modelled handler that
differs (16 scenes, below).

Fixed in this pass (all verified against the interpreter on the 80 scenes):
- Harness bug: the fn_8003E2E4 stub was keyed by object id, but the handlers pass id - 1; the
  previous-position lookup returned no entry for kind-0 owners with local handlers. The golden file
  was regenerated (80 lines of difference).
- 9/9 depth and direction (see the 9/9 section), including the second-side push.
- 9/7 broad test is inclusive (<=) at exact tangency on all three axes.
- Partner-side push: the partner receives the opposite of the ungated form-9 move, with flag 0x10,
  when `PushAllowed(partner as receiver, form-9 side)` passes. Verified for 9/9, 9/7, 9/3 (mostly),
  9/11, 9/8 (4 of 5). 9/4 and 9/6 never push the partner in the interpreter (11 reacting calls where
  the generic gate allows it, 0 pushes) and are cleared in `ResolveLocal`.

Remaining bounded mismatches (interpreter against host, 16 scenes with a modelled first diff):
- 9/2 partner push (seeds 52, 53, 56): the generic gate predicts a partner push (0x10 and an opposite
  move) where the interpreter gives none; seeds 17, 23, 66 and 70 push the partner and agree. The
  distinguishing condition was not found (handler `0x80037490` has three 0x10 store sites that load
  r28/r30 with separate gate calls); the partner gate of 9/2 is therefore unexplained.
- 9/3 `0x800361FC` landing flag bits (seeds 7, 30): host 0x13/0x1B where the interpreter gives 0x19/0x13.
- 9/4 `0x800383A4` (seeds 9, 13, 21, 29, 32, 40, 49, 62): side/edge flag bits and one 0.5 position
  offset (modes other than 0 and record flag bits are not modelled).
- 9/6 `0x800311CC` (seed 61, 0.25 position difference), 9/8 `0x8002C4C4` (seed 8: the host moves
  the pair twice the interpreter's distance; partner 0.25 push in the second call), 9/0 `0x800308F0`
  (seed 73, 0.46 against 0.64 horizontal push on the partner).
These are scene-level numbers, not retail parity. Mismatch counts include cascades: one wrong flag
early in a scene changes later calls.
**The engine is therefore still not a verified reproduction of the reference frame.**

**Third pass (4 December): 4 mismatches and 25 skipped on the 80 golden scenes** (was 12 and 36).
A 660-scene local fuzz (`scripts/probe_pair_fuzz.py`, output ignored; partner forms 1 to 13) gives
**0 compared-and-mismatching and 205 skipped** for the same host code. Decoded or corrected against the
interpreter (synthetic, not retail parity):
- 9/1: both variants are connected. The form-9 centre is the owner position, not the record centre
  (earlier text in this file saying otherwise is superseded). The zero-push variant
  `fn_8002FD44` has three branches (A, B, C) and the non-zero-push variant has a side contact; the global
  `0x8042C1A0` is an axis select (`form91_axis_select`, default 0). 9/2 cap contact never pushes the partner.
- 9/3 landing: target height follows the previous local y sign; the reported face is up when the current y > 0 (corrected 4 December: a previous y of exactly zero lands down but still reports the top face, seeds 160000/170000; the older rule `previous y != 0` was only a hand-written test expectation). The older test "9/1 zero-push reports not implemented" was updated to "is modelled".
- 9/4: top landing is `PY >= f4` (corrected 4 December, seed 1001; it was strict before); the swept side push needs 0 <= entry <= 1 and exit >= entry; the
  form-9 centre is the owner position; partner word4 0x08 clears partner flags, 0x04 clears the form-9 side/above
  bits, 0x04000000/0x10000000 select undecoded paths (skipped). Neither 9/4 nor 9/6 pushes the partner.
- 9/6 first branch is strict (`f5 < ap`); owner position is the centre; partner word4 0x08 clears overlap.
- 9/8 halves each move when both the form-9 and the partner move pass the gate (8 of 8 fuzz cases); same
  word4 0x04000000/0x10000000 skip as 9/4.
- 9/11 cap is inclusive (`|y| <= b + a1`).
Still mismatching (seeds 40, 41, 51, 73): 9/4 0.5 y offset when the record centre is non-zero (seed 40);
hit-list count (seed 41); 9/3 with a rotated (yaw 0xC000) frame (seed 51); 9/0 push on the partner,
0.47/0.43 against the host's 0.64/0.79 (seed 73). Handlers bounded as unmodelled and explicitly not implemented:
9/5, 9/12, 9/13 (no records of forms 12/13 in the reference data, 9/5 not exactly decoded), 9/11 wall contact,
9/6 other modes, 9/7 edge/radial, 0x800298AC, 0x80032ADC, 0x8002D338, 0x80029088, 0x8002C4C4, 0x800268EC, and
every non-form-9 pair. Because mismatches are not zero, the engine is NOT connected to `Team::SetCclWorld`.

**Fourth pass (4 December): 1 mismatch and 25 skipped on the 80 golden scenes** (was 4 and 25).
Fixed against the interpreter (synthetic, not retail parity): 9/4 and 9/6 store the corrected position
as the owner's previous position (+0x7C) for kind != 0 owners; a world-space record has no previous record
position, so handlers fall back to the owner's +0x7C; 9/0 depth uses the full 3-D centre distance with a
horizontal direction (`k = 0.49 * (r - dist3D)`). Seed 41 remains: 9/10 (0x800282DC) is a swept-sphere
segment test (previous to current owner position, closest point to the other record, radii sum), host models
a point test. Fresh-seed checks beyond the fitted set still FAIL: 2 of 200 scenes (fuzz base 41000) and
10 of 180 (`random_scene` seeds 1000..1299 subset run) mismatch; these are open, uninvestigated. The default
fuzz (440 scenes) shows 0. Not connected to `Team::SetCclWorld` (mismatches are not zero).

**Fifth pass (4 December): fresh-seed root causes** (synthetic interpreter numbers, not retail parity).
Counts, all against the Gekko interpreter running the real DOL: fuzz base 41000 (440 scenes) 2 -> 0
mismatching (141 skipped); `random_scene` seeds 1000..1299 (300 scenes) 18 -> 11 mismatching (86 skipped);
80-scene golden 1 -> 1 (seed 41) with 25 skipped (the earlier "2 of 200 / 10 of 180" were counts on
subsets; the numbers here are the full runs of the current files).
- 9/1 non-zero push (`fn_80039D48`): the above/below reports (form-9 0x08, form-1 0x02, and the head-bump
  mirror) are set whether or not the push is allowed; only the delta and the pushed flag 0x10 are gated
  (fuzz 41000 f1_15, engine bug, fixed).
- 9/3 with partner word4 0x04000000 selects another branch of `fn_800361FC` (interpreter z move -0.112 instead of
  a landing, fuzz 41000 f3_38): bounded as unmodelled (explicit skip), not decoded.
- Form-9 record word4 low bits act symmetrically to the partner bits (interpreter sweep over forms
  2/3/4/6/7/8/11 x word4 bits {0,4,8,0xC} on both sides): in 9/4 form-9 0x04 clears the partner flags (like
  partner 0x08) and form-9 0x08 clears the form-9 side/above bits (like partner 0x04); in 9/6 form-9 0x04 clears
  the partner overlap bit. Forms 3, 7, 8, 11 show no effect. The fuzz generator never sets these bits on the
  form-9 side, so only `random_scene` exercised them (fixed).
- Tried and rejected: applying the same rule to 9/2 (form-9 0x08 or partner 0x04 clears the form-9 overlap)
  fixes one sweep scene but breaks three others, so it is not in the engine.
Still mismatching on `random_scene` 1000..1299 (11 seeds), classified but NOT fixed: 9/10 swept-segment test
(1089, 1264, golden 41; host models a point test, hit counts differ); 9/4 position differences (1001, 1023,
1116, 1119); 9/0 partner move (1140); 9/4 with form-9 word4 0x20 adds a partner bit the host sets (1095, one
sample, bit not decoded); 9/1 with partner word4 0x08 where the interpreter makes no call at all yet its
final flags differ (1255); flag-only differences in 1173; hit count only in 1236. Because mismatches are not
zero the engine is still NOT connected to `Team::SetCclWorld`.

**Static only / unverified.** Retail parity; the unmodelled handlers (non-form-9 pairs); tilted
owners or records; yaw for forms 4/6/7; partner-owner flags for most local handlers; the 656
cap beyond the stale-store quirk; connection to `Team::SetCclWorld` (nothing wires engine
results into the world export). Gate 12 stays unchecked (11/20).

**Sixth pass (4 December): 9/10 (`fn_800282DC`) decoded and modelled; 0 of 80 golden mismatches** (synthetic
interpreter numbers, not retail parity). Read from the DOL listing and checked with
`scripts/probe_pair_910.py` (direct handler calls, float32 model, 0 mismatches on 200 and 1500 random cases, 17 to 20 percent hits, both start modes). The handler receives the form-10 owner/record first (r4/r5) and the
other owner/record second (r6/r7):
- radius sum `R = rec5.a + rec7.a` (the +0x14 dimensions; no `-0.1`);
- `cur` = first owner position (+0x60); `start` = the first record's centre (+8..+0x10, raw) when its word4
  has `0x40000000`, otherwise `(cur.x + 0.001, cur.y, cur.z)` and the handler **sets word4 `0x40000000`** on that
  record (a persistent side effect; nothing in this handler refreshes the centre);
- sphere centre `C` = the second record placed as for every other handler (word4 0x20 raw, 0x8000 plus owner
  position, otherwise rotated by the owner angles plus position);
- `out` = the nearest point on the infinite line through `cur` with direction `cur - start`
  (`fn_800D7044`, `t = dot(C - cur, d) / dot(d, d)`). No hit unless `dist(C, out) < R`. Then: hit if
  `dot(cur - out, start - out) < 0` (nearest point on the segment), else if `dist(cur, C) < R`, else if
  `dist(start, C) < R` (`fn_800D7218`: `(x*x + y*y) + z*z`, square root only above 0);
- a hit calls `fn_8003B7C8` and `fn_8003B97C` (the generic contact and damage recording the engine already
  does); nothing is moved and no flag is set by the handler itself. A zero-length segment divides 0 by 0 and
  never hits.
Host: `ccl_shapes::Sweep910` plus the engine route; the old `Resolve910` point test remains only for
`stage_ccl`'s own world, which has no swept history. Counts, all against the Gekko interpreter running the real
DOL: golden 1 -> 0 of 80 mismatching (25 skipped, unchanged); `random_scene` seeds 1089 and 1264 and the
hit-count-only seed 1236 now match; `random_scene` 1000..1299 11 -> 8 mismatching (86 skipped, unchanged);
fuzz base 41000 0 of 440 mismatching (141 skipped); default fuzz (base 7000) 0 of 440 mismatching (136 skipped). Still mismatching on
`random_scene` (unchanged causes, not fixed): 9/4 position differences (1001, 1023, 1116, 1119), 9/0 partner
move (1140), 9/4 form-9 word4 0x20 (1095), flag-only differences (1173), 9/1 with partner word4 0x08 where the
interpreter makes no call (1255). Because mismatches are not zero the engine is still NOT connected to
`Team::SetCclWorld`. Unexplained: the retail role of the 0.001 first-frame offset and which code refreshes the
stored start centre, since `fn_800282DC` never writes it.

## Pair engine root-cause pass for the 9/4 position differences (4 December, synthetic interpreter numbers)

Scope: opt-in host pair engine versus the real DOL frame run in the Gekko interpreter on synthetic
scenes. Not retail parity. Random-scene seeds 1000..1299 went from 8 of 300 mismatching to 0 of 300
(skips 86 to 92). Golden 0 of 80 (25 skipped), fuzz 7000 0 of 440 (136 skipped), fuzz 41000 0 of 440
(141 skipped) are unchanged.

- 9/4 top landing ties: `PY >= f4` lands (seeds 1001, 1116, 1173). The earlier strict form was wrong.
- 9/4 swept side push, previous point inside the box: when the two face distances are equal the axis
  with the smaller half extent wins, x when those are equal (seed 1119, 1168, fuzz f4_14).
- Form-9 record word4 0x08 or partner word4 0x04 drops mask 0x0E (not 0x0C) of the form-9 flags (seed 1095).
- 9/1 non-zero-push side contact writes only the side flag, not overlap (seed 1255).
- Unmodelled, listed skip: a world-space (word4 0x20) record whose partner owner has a non-zero yaw
  turns the 9/4, 9/6 and 9/7 frames in the interpreter (seed 1023). Bounded as skip.
- 9/0 `fn_800308F0` with a kind-0 owner: the pushed flag is set but the position is not moved
  (seed 1140; a minimal sweep over word4, push byte, geometry and prev shows kind 2 is moved, kind 0 is not).
  Empirical rule, mechanism not decoded; it matches every scene in all four golden sets.
- Open caveat: the 9/1 above/below branches still set overlap; untested with partner word4 0x8.


## Pair engine seventh pass: 9/12 host model (4 December)

`ccl_shapes::Resolve912` and the engine's 9/12 branch model the decoded closed form on synthetic scenes:
gate `rho <= A+a and -(A+b) <= y <= A-b` in the form-9 frame, horizontal mirrored push `d = rho - 2*f30`, and the vertical path when the previous local y is below `-(A+b)` (`dy = y + (A+b) - 0.05`, flags 0x01 plus 0x10 on a side that moved).
Bounded as unmodelled (explicit skips, never silently passed): yawed records, and the band `rho <= A+a`, `A-b < y <= A+b`, where the interpreter also reacts through the undecoded distance-to-segment path (found via fuzz scene f12_28; a 60-case residue of hits outside both my gate and my segment guess shows the exact rule is still unknown).
Results against the Gekko interpreter on synthetic scenes (not retail parity): golden 0 of 80 mismatching, 25 skipped; fuzz 7000 0 of 440 (100 skipped, was 136); fuzz 41000 0 of 440 (106, was 141); random scenes 1000..1299 0 of 300 (92); dense 9/12 set (400 scenes, base 90000) 0 mismatches, 84 skipped.
Forms 12 and 13 have no records in retail data found by static scan, so 9/12 and 9/13 are probably dormant.
Not attempted in this pass (explicit skips): 9/13 (disassembly dumped, undecoded), 9/5, 9/11 wall, 9/6 other modes, 9/7 edge, and the helpers 0x800298AC, 0x8002D338, 0x800268EC, 0x80029088, 0x8002A55C.


## Pair handler 9/13 decoded and modelled (4 December)

`fn_80032510` read from the DOL listing and fitted against the Gekko interpreter on synthetic scenes (not retail parity).
It reads the previous form-9 point through the position-history lookup `fn_8003E2E4`, takes the delta to the current owner position, and walks the path in 2.5-unit steps: `ceil(len/2.5)` steps (a zero-length path counts as 0.01, one step), then the current point.
Each point is lifted by form-9 `b9` and tested in the upright partner frame: `y+b9 > -b`, `y-b9 < b`, `x+a9 > -a`, `x-a9 < a`, `z-a9 < 0`, `z > -30` (partner `c` has no effect on the outcome).
The first point inside the slab stops the walk: owner x is set to that point's x and z to `a9 + 0.1`; y is never stored. No flags, hits or push gating.
Host: `ccl_shapes::Resolve913`, routed through `ResolveLocal` and the engine's local-frame branch using the owner position and owner previous position.
Bounded as unmodelled: yawed or hidden-yaw frames, tilt, and non-kind-0 form-9 owners (the harness lookup only returns a previous point for kind-0 owners; other kinds leave a stale stack value).
Results: golden 0 of 80 mismatching (25 skipped); fuzz 7000 0 of 440 (79 skipped, was 100); fuzz 41000 0 of 440 (84, was 106); random scenes 0 of 300 (92); dense 9/13 set (400 scenes, base 95000) 0 mismatches, 181 skipped.


## Pair engine eighth pass: reach census and variant handlers (4 December, synthetic interpreter numbers)

Scope: opt-in host pair engine versus the real DOL frame in the Gekko interpreter on synthetic scenes. Not retail parity.

Census (source observation, counts only, `scripts/census_pair_reach.py`): static scan of the `C_COLLI::Init` call sites from the stage-module relocations; index-addressed arrays are read until the first form above 13. Records reached per partner form: 0:574, 1:109, 2:71, 3:112, 4:471, 5:16, 6:2, 7:130, 8:157, 11:15. Selector features among them: partner word4 `0x04000000` on 5 form-4, 2 form-6, 18 form-7 and 54 form-8 records; `0x10000000` on 16 form-4, 14 form-3 (all with a non-zero angle word) and 2 form-7 records; no form-3 record has `0x04000000`; all 15 form-11 records carry a non-zero angle word at +0x24. No asset bytes are recorded here.

Modelled in this pass (all fitted against the interpreter):
- 9/8 with partner word4 `0x04000000` (z kept, `z = copysign(sqrt(r^2 - x^2), z)`) and `0x10000000` (y from `bp + sqrt(r^2 - rho)`), flags 0x11 / 0x3, 0x5 or 0x9 by face; both bits together stay unmodelled. Randomised fit `scripts/fit_form9_8_variants.py`: 0 mismatches.
- 9/4 swept side push with `0x04000000` (x axis skipped) and `0x10000000` (x and z kept, y pushed by `b9`).
- 9/7 edge variant (partner word4 `0x04000000`): only z moves; with `R = a9 + c7`, side `s = -1` when previous z < -0.1 else +1, `u = s*z`, new `z = s*(u < 0 ? R + 2u : R)`, flags 0x15 / 0x5. 500 random cases, 0 mismatches. The radial fallback stays unmodelled.
- 9/11 wall contact, upright frame: direction `(x, z)/d` (or +x when `d^2 < 0.01`), `d <= c + a1` pushes out to `a1 + a`, otherwise in to `c - a1`; flags 0x11 / 0x5. The yawed frame uses the same rule in the partner-local frame (`ToLocal`/`ToWorld`). Seed 1115 differed because 9/11 runs the record and damage calls (fn_8003B7C8, fn_8003B97C) BEFORE its push gate: a side damaged by the other record already carries damage byte |0x10 when `PushAllowed` runs, which blocks the form-9 move when both word4 have 0x4000 (e.g. form-9 damage byte 0x42 against a damageable partner). The engine now simulates the damage on copies of both push sides and re-resolves the gate for form 11. Synthetic interpreter numbers only.

Explicit skips (reason): 9/5 (the response depends on the swept previous position and an x-dependent surface even at zero angles; too large for this pass; 16 retail records), 9/6 other modes (2 retail records, 0x04000000; mode-0 host rules still match the fuzz with these word4 bits), 9/3 with word4 `0x04000000` (no retail record), 9/13 and the dormant forms 12/13 (by instruction), yawed 9/11 wall, 9/8 with both bits, helper handlers 0x800298AC, 0x8002D338, 0x800268EC, 0x80029088, 0x8002A55C (not decoded; they appear only as unmodelled routes).

Results: golden 93 scenes (2 new 9/11 wall scenes, 11 variant scenes added earlier) 0 mismatching, 19 skipped (before this pass 80 scenes, 25 skipped); fuzz 7000 0 of 440 (66 skipped, was 73); fuzz 41000 0 of 440 (67, was 78); random scenes 1000..1299 0 of 300 (77, was 92). Fresh seeds fuzz 90000 and 120000 show 3 mismatches (f4_9, f4_24, f1_28): these are 9/4 scenes with partner word4 0x1000 / 0x400 and a 9/1 scene; none enters a branch added in this pass, and they are unexplained.


## Pair handler 9/5 decoded and modelled, flat case (4 December)

`fn_800342CC` (size 0xF24) read from the DOL listing and fitted against the Gekko interpreter on synthetic scenes (not retail parity; it is not a 9/4 variant: the earlier attempt to route it through the 9/4 code gave mismatches and was reverted).
Sweep prelude as in 9/13 (previous point from `fn_8003E2E4`, 2.5-unit steps, `ceil(len/2.5)` steps with a zero-length path counted as 0.01), then the current point once. Each point is lifted by form-9 `b9`; partner dims are `pa, pb, pc`, form-9 dims `a9, b9, c9`.
First gate: `|lz| < pc + a9`. Then the first matching branch ends the walk:
- Landing: `|lz| < pc + c9`, `|lx| < pa + c9`, `pb - 3 < y <= pb` (y of the unlifted point). New owner y = `y + ((pb - y_p) - 0.001)`; flags 0x19 / 0x2.
- Head bump: `|lx| < pa + c9`, `-pb <= y + 2*b9 <= -pb + 3`. New y = `y + ((-pb - ly) - b9)` unless owner flag 0x08 is set (then y is kept); flags 0x13 / 0x8.
- Side: `|lx| < pa + a9` and lifted `ly` in `(2 - pb - a9, pb + a9 - 4)` (non-empty only when `pb + a9 > 3`). The wedge is chosen by `s = lz*hx + lx*f22`, `d = lz*hx - lx*f22` (`hx = pa + a9`, `f22 = pc + a9`); the push `v` goes to the face with 0.999 scaling and position moves by `0.3 * v`; flags 0x15 / 0x4.
The partner is never pushed. Host: `ccl_shapes::Resolve915` (`LocalInput::owner_flags` carries the form-9 owner flags), routed through `ResolveLocal`.
Bounded as unmodelled: yawed or tilted frames and non-kind-0 owners (same harness limit as 9/13).
Results: golden 93 scenes 0 mismatching, 19 skipped (unchanged); fuzz 7000 0 of 440 (44 skipped, was 66); fuzz 41000 0 of 440 (47, was 67); random scenes 1000..1299 0 of 300 (77); dense 9/5 set (400 scenes) 0 mismatches, 208 skipped; targeted side-branch set (400 scenes, large partner, owner near faces) 0 mismatches, 0 skipped, with 13 side pushes, 44 vertical moves and 343 flag-only reactions.


## Pair handler 9/6 other axis modes (interpreter, 4 December)

fn_800311CC (9/6) reads a mode word, the global at 0x8042C1A0 (r13 - 27584). The host carries it as
`Config::form91_axis_select` / `LocalInput::axis_mode`; the interpreter image has it as 0. The only
store to it in the DOL (0x8002181C, inside the init function at 0x8002171C, called from 0x8001D020)
writes 3, so the retail value is probably 3 (static observation only). The same word is read by 9/4
(0x8003846C), 9/1, 0x80032238 and helper 0x8003B688.

Modes 0..5 are six axis permutations of the same body. With PRIM = [0,0,1,1,2,2],
Y-role = [1,1,2,2,0,0], Z-role = [2,2,0,0,1,1], the mode-0 frame is (sg*p[PRIM], p[Y], p[Z]) with partner
dims (d[PRIM], d[Y], d[Z]); odd modes negate the plane axis (sg = -1). `Resolve96Mode` runs
`Resolve96` in that frame and maps the contact back. Fitted standalone against the interpreter
(0 mismatches over 2000 random plus 7500 near-contact cases) and through the engine with the new
golden header `mode N` (probe scripts take env `PAIR_AXIS_MODE`). A mode outside 0..5 is unmodelled.

Results (synthetic interpreter scenes, forms 6,1,8, 60 per form, 180 scenes per mode): modes 1, 2, 4, 5
0 mismatches; mode 3 two mismatches, both 9/1 scenes with a kind-9 form-9 owner and word4 0x4000
(f1_21 position, f1_54 an extra overlap flag on the form-1 owner), cause not found. A mode-3 default
scene golden (80 scenes) has 0 mismatches and 34 skips. The standard mode-0 goldens are unchanged
(93/19, 440/44, 440/47, 300/77). 9/4 stays bounded as unmodelled for non-zero modes. This does not
establish retail parity.

## Pair handler 9/4 other axis modes (interpreter, 4 December)

The 9/6 permutation does not carry over to 9/4 (a standalone permutation fit failed for modes 2 to 5). The listing at
0x8003846C shows why: fn_800383A4 reads the same word (0x8042C1A0) only to pick how the form-9 centre (owner offset
+0x60..+0x68) is shifted by b9 (the form-9 record's +0x18): mode 0 x - b9, 1 x + b9, 2 y - b9, 3 y + b9, 4 z - b9,
5 z + b9. The body after that is shared. Host: `Resolve94` runs the mode-0 body at the position moved by
D = shift(m) - shift(0); a side push keeps that result, every other outcome moves back by D, and partner word4
0x10000000 keeps x and z and moves only y. Standalone fit against the interpreter: 3500 random cases, 0 mismatches.
Through the engine (fuzz forms 4, 100 scenes per mode, golden header `mode N`): modes 2 to 5 0 mismatches, mode 1 one
(f4_37: the interpreter records two hits for owner 1, the host one; partner word4 0x04, kind-0 owner, cause not
found). Mode-3 default scene set: 0 mismatches, 20 skips (was 34 with 9/4 bounded). Mode-0 goldens unchanged
(93/19, 440/44, 440/47, 300/77). Modes outside 0..5 stay unmodelled. Synthetic interpreter scenes, not retail parity.

## Pair handler 9/1 mode-3 mismatches resolved (interpreter, 4 December)

The two mode-3 9/1 mismatches had word4 causes, found by varying one record field at a time in the interpreter
(`f1_21`, `f1_54`). In the non-zero-push variant (fn_80039D48, form-9 owner against form-1 record):
- Form-1 record word4 0x08 (or form-9 record 0x04) drops the overlap bit written to the form-1 owner. The zero-push
  variant keeps it (fresh scenes f1_7, f1_106, f1_116 showed this).
- Form-1 record word4 0x10000000 keeps the side-contact reaction and its flags (0x15 / 0x05) but the form-9 owner does
  not move (same bit as 9/4's keep-x/z case). Landing branches were not seen to change.
Host: both rules sit in the 9/1 branch of `ccl_engine.cpp`. Results: mode-3 set (180 scenes) 0 mismatches; fresh seeds
(PAIR_FUZZ_BASE 91000, 150 scenes) modes 0 and 3 0 mismatches; seeds 92000 (100 scenes) modes 1, 2, 4, 5 0 mismatches;
the mode-0 goldens are unchanged (93/19, 440/44, 440/47, 300/77). Synthetic interpreter scenes, not retail parity.

## Pair handler 9/4 corner double hit (interpreter, 4 December)

Fuzz scene `f4_37` (mode 1) showed two contact entries on the partner where the host recorded one. A call trace of the
Gekko interpreter shows fn_800383A4 called once, then fn_8003B7C8 and fn_8003B97C each called twice from two different
sites inside the handler (0x800394D8 and 0x80039894). The swept side push (DOL 0x80039428..0x80039A74) tests the entering
x face (A when dx > 0, B otherwise) and then the entering z face (C when dz > 0, D otherwise) as independent tests with
inclusive bounds, the crossing coordinate interpolated in float. A path through the slab corner (both faces crossed at
exactly the corner, easy to hit on the quarter-unit fuzz grid) fires both: the record and damage calls run twice, and
the later z-face result is the stored position.
Host: `Contact::repeat` set by `Resolve94Body` (slab-entry branch, force-z not set); `ccl_engine.cpp` runs the record
and damage calls once per fired face. Results: f4_37 matches; 9/4 modes 1..5 (100 scenes each) 0 mismatches; mode-0
goldens unchanged (93/19, 440/44, 440/47, 300/77). Fresh seeds 60000, 60001, 60003 (150 scenes, modes 0, 1, 3 respectively) each showed one
other mismatch, resolved below.
Synthetic interpreter scenes, not retail parity.

### 9/4 forced-z side push needs the path to touch the x slab (interpreter, 4 December)

With partner word4 0x04000000 the host moved the owner while the interpreter did not react (fresh `f4_42`, `f4_41`,
`f4_39`). All three had the path outside the x half extent hx = a_p + a9 at both ends. Treating x as a full slab
constraint broke many scenes, so the narrow rule is kept: forced-z returns no reaction when |px| > hx and |X| > hx (strict;
`f4_0` has px exactly on hx and does react). Results: seeds 60000/60001/60003 0 mismatches; seed 70000 (mode 0) 0;
standard goldens unchanged. Seed 70002 (mode 2) `f4_59` was open here and is resolved below.
Synthetic interpreter scenes, not retail parity.

### 9/4 side push starting exactly on the slab face (interpreter, 4 December)

`f4_59` (mode 2, partner word4 0x1000, owner x exactly on a_p + a9): varying one field at a time showed the reaction does
not depend on the previous x and word4 0x1000 is irrelevant. After the mode shift the previous x lies exactly on the slab
face with zero x velocity, and the interpreter treats that as touching (flags 0x25 / 0x05, no move). The host's parallel-axis
rejection used `|s0| >= h`; it is now `|s0| > h` (the face itself is inside). Making the inside-start end test
inclusive too broke many scenes and was reverted. Results: seed 70002 0 mismatches, all other 9/4 sets and standard goldens unchanged.
Synthetic interpreter scenes, not retail parity.

- Yawed 9/11 wall (4 December): the bail-out is removed and the damage-before-gate order for 9/11 is modelled. Synthetic interpreter numbers: golden 0 of 93 (17 skipped, was 19), fuzz 7000 and 41000 0 of 440 each (44 and 47 skipped), random scenes 1000..1299 0 of 300 (71 skipped, was 77), 838 fresh form-11 fuzz scenes (seeds 210000, 230000, 250000) 0 mismatches 0 skipped. Not retail parity; gate bar stays 11/20.
- Pair handler 9/7 side-branch direction rules decoded (4 December): the radial fallback is `+x`, a tie between |x| and |z| pushes diagonally, and partner word4 `0x10000000` skips the form-9 position write. Synthetic interpreter numbers: golden 0 of 93 (17 skipped), fuzz 7000 and 41000 0 of 440 each, random scenes 0 of 300 (71 skipped), 120 targeted 9/7 side-branch scenes and 600 fresh form-7 fuzz scenes (seeds 310000, 330000) 0 mismatches (one fresh scene, f7_55, exposed the 0x10000000 rule). Not retail parity; gate bar stays 11/20.
- Pair handler 9/3 with partner word4 `0x04000000` / `0x08000000` decoded (4 December): radial side push without landing, x zeroed for `0x04000000`; 9/3 landing face now follows the current y even when the previous y is exactly zero. Synthetic interpreter numbers: golden 0 of 93 (17 skipped), fuzz 7000 and 41000 0 of 440 each (41 and 43 skipped, were 44 and 47), random scenes 1000..1299 0 of 300 (71 skipped), 290 targeted scenes and fresh form-3 fuzz seeds 160000..190000 0 of 1200 mismatching with 0 skipped. Not retail parity.
- Pair handler 9/6 yaw handling decoded (5 December): 9/6 ignores the partner record's yaw and owner yaw entirely (identical interpreter results for yaw 0 and 0x4000 across 160 contact-rich scenes, 96 with hits) and reads the partner record centre without the owner-yaw rotation, so the host no longer skips 9/6 for yawed or hidden-owner-yaw partners. Synthetic interpreter numbers: golden 0 of 93 (13 skipped, was 17), fuzz 7000 and 41000 0 of 440 each, random scenes 1000..1299 1 of 300 mismatching (seed 1126, a 9/2 -> 9/6 -> 9/3 chain whose fourth hit the host misses; unresolved, was a skip), fresh form-6 fuzz 0 of 300 (base 7000) and 1 of 200 (base 9500, f6_182: 9/6 with partner word4 0x4000 hits twice, yaw 0, not a yaw effect). Not retail parity.
- Pair handler 9/7 yaw skips decoded (5 December): 9/7 turns its frame by the partner yaw (owner yaw plus record angle) using the game's sine table (float pi 3.141592f, indices low 16 bits; the exact double sin/cos breaks diagonal ties), and with a world-space partner record (word4 0x20) and a yawed owner the interpreter result is the unrotated frame, so both are now modelled. A yawed 9/7 whose form-9 record is world-space (word4 0x20) is still skipped (golden seed 43: the vertical push side disagrees). Synthetic interpreter numbers: golden 0 of 93 (12 skipped, was 13), fuzz 7000 and 41000 0 of 440 each, random scenes 1000..1299 1 of 300 mismatching (seed 1126, the open 9/2, 9/6, 9/3 chain; 48 skipped, was 50), 800 targeted yawed and world-space scenes 0 mismatching, fresh form-7 fuzz bases 9500 and 12000 0 of 500 with 0 skipped. Not retail parity.
- Pair handler 9/4 yaw skips decoded (5 December): 9/4 turns its frame by partner owner yaw plus record yaw (even for a world-space record) using the game sine table, rotates the form-9 position and previous point, and applies the mode-0 x shift of -b9 in the turned frame. Quarter-turn totals (0x4000, 0xC000) still disagree with the interpreter on about 12% of probes and stay unmodelled. Synthetic interpreter numbers: golden 0 of 93 (10 skipped, was 12), fuzz 7000 and 41000 0 of 440 each, yaw probes 0 of 400 mismatching (non-quarter-turn), random scenes 1000..1299 1 of 300 (seed 1126, unchanged). Not retail parity.
- Pair handler 9/8 with partner word4 `0x14000000` decoded (5 December): both bits together behave exactly as `0x10000000` (y push, `bp + sqrt(R^2 - rho)`), 0 mismatches in 900 random interpreter cases; the host no longer skips it. Synthetic interpreter numbers: golden 0 of 93 (10 skipped, unchanged: no golden scene carries the bits), fuzz 7000 and 41000 0 of 440 each, new probe of 300 scenes with partner word4 `0x14000000` 0 mismatching (115 with hits). Not retail parity.
- Pair handler 9/12 segment band decoded (5 December): fn_800351F0 (0x80035A38..0x80035AA8) also reacts when the distance from the point (rho, y) to the foot (f30, yseg) on the segment is below A, f30 > 0 and |yseg| < b, with yseg = -2b (f30 - a) / a - b; the same push follows as for the plain gate. The old band skip is removed. Synthetic interpreter numbers: golden 0 of 93 (10 skipped), fuzz 7000 0 of 440 (37 skipped, was 41), fuzz 41000 0 of 440 (38, was 43), dense 9/12 set base 90000 0 of 400 with 0 skipped (was 84). Not retail parity.
- Pair handler 9/12 yawed frames (5 December): fn_800351F0 builds a yaw matrix from both records and owners, but its result reads only the horizontal distance, the height and the radial direction, so any owner or record yaw gives the same world result as an unyawed frame. The host drops the yaw skip and applies no rotation. Probes y12 and y12b (13 yaw configurations including random 16-bit yaws, 840 scenes, about 180 with hits and 100 horizontal moves) match the Gekko interpreter 0 of 840. Tilted owners stay unmodelled. Synthetic interpreter only, not retail parity.
- Pair handler 9/4 quarter-turn totals (5 December): the quarter-turn skip is removed. With random (non-grid) positions, 1260 probes at totals 0x4000, 0xC000, 0x2000+0x2000, 0x8000 (owner, record and mixed splits) match the interpreter in all but one scene, a z-face tie (local z equal to c + c9, float noise of the game table cosine of about 6e-7). The earlier 12% mismatches came from quarter-unit grid positions sitting exactly on face boundaries, so grid ties at quarter turns can still differ from the interpreter. Golden skips 10 to 8 (`kExpectedSkipped`), 0 mismatches; fresh 9/4 fuzz 63000 0 of 300. Synthetic interpreter only, not retail parity.
- Pair handler 9/2 mid-plane band (5 December): when t = b9 + b is within about 0.1 of 3 the side test `y^2 < (t - 3)^2` is empty or tiny, yet for local y in (-0.1, 0.1] the interpreter takes a different reaction: y unchanged, +z by `0.1 * (t - |y|)` (the rho < 0.1 fallback form, whatever rho is), flags 0x11 and partner 0x4, no partner push. The regular side branch still wins where `y^2 < (t - 3)^2`; outside the band the landing and flag-only branches are unchanged. Fixes random scene seed 1126 (9/2 into 9/6 into 9/3 chain). Golden skips unchanged (8), 0 mismatches; rs1000 0 of 300 (was 1), fresh 9/2 fuzz 64000 0 of 400. Exact boundary ties (|y| = 0.1, |y| = |t - 3|) can differ by float noise. Synthetic interpreter only, not retail parity.
- Pair handler 9/6 swept corner contact (5 December, fuzz f6_182): when the previous point is outside the yz box and the swept test fires two faces in one call (z face and y face, a path through the box corner), fn_800311CC records the contact and damage twice, as 9/4 does at a slab corner; `Contact.repeat` is now set for 9/6 when more than one swept face fires. The earlier single face cases are unchanged. Golden skips unchanged (8), 0 mismatches; rs1000 0 of 300, f6_95 0 of 200 (was 1), fresh 9/6 fuzz 66000 0 of 500. Synthetic interpreter only, not retail parity.
- Pair handler 9/7 world-space form-9 record (5 December, golden seed 43): the yawed-9/7 skip is removed. For a word4 0x20 record the handler's previous point is the record's world offset plus the owner's own step (owner previous minus owner position), not the owner's previous; this is applied before the frame yaw turns it (yawed frames use the game sine table, as before). Only 9/7 follows this rule; 9/2, 9/3 and 9/8 keep the owner previous (random scene seed 1059). Variant sweep: 105 targeted scenes over owner yaw, record yaw, position and previous, plus 300 random scenes (yaws 0x1000..0xC000, centres, word4 0x20/0x420/0x20420), and 300 fresh form-7 fuzz scenes (base 61000) all 0 mismatches. Golden skips 7 (was 8). Synthetic interpreter only, not retail parity.
- Pair handler 1/4 and 4/1, 0x800298AC (5 December): form-1 cylinder owner A (radius a, half height b) against a form-4 box owner B (a, b, c). The delta A minus B is rotated into B's frame by minus (owner angle_y + record yaw) with the game sine table; the matrix uses the negated angle, so a quarter turn gives an exact zero cosine (the host forward rotation uses that, not sin at yaw + 0x4000). Inside test (strict): |lx| < a_A + a_B and |lz| < a_A + c_B. Landing: A_bot < B_top and B_top < 0.6 A_bot + 0.4 A_top, flags A 9 and B 2, lift (B_top - 0.01) - A_bot. Head bump: A_top > B_bot and 2 + B_bot > A_top, flags A 3 and B 8, lift (0.01 + B_bot) - A_top. Side: vertical spans overlap, flags A 5 and B 4, diagonal split of the box face picks -x, +x, -z or +z, and A moves to 0.001 inside that face (world position = B record position plus the rotated target). The record and damage calls run before the push gate, so the gate sees the fresh damage byte; only A moves. Synthetic interpreter numbers: golden 0 of 93 (4 skipped, was 7), fuzz 7000 and 41000 0 of 440 each, random scenes 1000..1299 0 of 300 (21 skipped), 1800 fresh 1/4 probe scenes 0 mismatches except diagonal-region exact ties (float noise). Not retail parity; gate bar stays 11/20. Lines above that list 0x800298AC as undecoded are superseded.
- Pair handler 0/4, 4/0 and 4/9, 0x8002D338 (5 December): sphere-like owner A (form 0 or 9) against a form-4 box owner B. Same frame rotation, strict inside test, landing, head bump and diagonal-split side rules and flags as the 1/4 handler 0x800298AC, with two differences: A's vertical half extent equals its radius (+0x14 holds a, so b := a for form 0 and form 9 alike), and the side move is B record position plus ((owner A position minus record A position) plus the rotated target), so A's owner offset from its record centre is kept (1/4 ignores it). It also writes a rotated normal into owner A (+0x54..+0x5C), which the tests do not compare. Both forms reuse `Resolve14` with b set to a. A form-9 owner that sorts first is routed to the existing 9/4 handler 0x800383A4 instead. Synthetic interpreter numbers: golden 0 of 93 (3 skipped, was 4), fuzz 7000 and 41000 0 of 440 each, random scenes 1000..1299 0 of 300 (20 skipped), 1500 fresh 0/4 scenes 0 mismatches apart from exact boundary ties. Known remaining gap (existing 9/4 handler, not this one): a form-9 sphere owner with yaw 0x4000 against a box owner yawed 0x4000/0x8000/0xC000 (f04_4, f04_168, f04_244). Not retail parity; gate bar stays 11/20. Lines above that list 0x8002D338 as undecoded are superseded.
- Pair handler 1/1, 0x8002A55C (5 December): two form-1 cylinders at their world record centres (same placement as 1/4). Horizontal test is squared centre distance below (r1+r2)^2. Landing bands use 0.7/0.3 (not 1/4's 0.6/0.4): record 1 lands on record 2 when bot1 < top2 and 0.7*top2+0.3*bot2 < bot1 (owner 1 moves up by top2-0.001-bot1, flags 0x8 and 0x2); the mirrored case moves owner 2 up by 0.001+top1-bot2 (flags 0x2 and 0x8). Otherwise vertical overlap gives a side contact (flags 0x4 both): owner 1 moves by the unit horizontal normal times 0.45*(r1+r2-dist), owner 2 moves by minus the unscaled unit normal (fallback normal (0,0.1) below squared length 0.01). Contact and damage calls run before the two push gates, each side gated separately. Owner 1 also gets the normal stored at +0x54/+0x5C (not compared). Synthetic interpreter numbers: golden 0 of 93 (3 skipped, unchanged), fuzz 7000 and 41000 0 of 440 each, random scenes 1000..1299 0 of 300 (11 skipped), 500 fresh 1/1 scenes 0 mismatches. Not retail parity; gate bar stays 11/20.
- 9/0 push target decoded (5 December), `fn_800308F0` 0x80030F98..0x80031034: the owner-kind rule found empirically at seed 1140 is the object-id branch. A kind-0 owner whose object id (+0x78) is at least 1 adds the push to the object in pointer table 0x802AD0D0 entry id-1 (+0x48..0x50), not to its own position (+0x60); kind 0 with id 0, and every other kind, move their own position. The engine now tests the id. Synthetic interpreter numbers (not retail parity): golden 0 of 93 (3 skipped), fuzz 7000 and 41000 0 of 440 each, rs1000 0 of 300, 400 fresh 9/0 scenes with kinds 0/2/3 and ids 0..3 0 mismatching (30 moved kind-0 id-0 owners in that set).
- Fresh-seed items f4_9, f4_24 and f1_28 no longer mismatch: every saved fuzz file (7000, 41000, 63000, 64000, 90000, 120000, fresh, dense sets) is 0 compared-and-mismatching with the current engine.
- 4/4 (0x80029088) and 4/10 (0x800268EC) stay unmodelled: 4/4 is a ~1300-instruction oriented-box test through the matrix library, 4/10 needs an exact-zero float result from a line-line helper.
- Owner tilt for the sphere handlers 9/9, 9/0 and 9/10 (5 December): an untilted-record centre on a tilted owner (+0x6C/+0x74 non-zero) is rotated by Ry, then Rx, then Rz (angle * 2pi / 65536, sign as ToWorld for Ry); the interpreter picked this order and sign out of 48 candidates on 300 of 300 scenes. `Place` applies it and only the sphere handlers use the result; every other handler, and any tilted record (+0x24/+0x2C), stays unmodelled. 400 synthetic tilted scenes (132 with hits) are 0 mismatching and 8 are in the golden file (101 scenes, 3 skips). Interpreter-only, not retail parity.
- Authored-record and damage comparison (5 December): the legacy `stage_ccl::World` has none of the pair-loop word4 filters (`fn_8003B7C8` skips a contact when the own word4 has 0x08 or the other's has 0x04), so on authored records with those bits it reacts where the engine and the interpreter stay quiet. Two word4 rules found in the interpreter: the 9/2 ring branch (flags only) drops the form-9 overlap bit when the partner word4 has 0x04, unless the partner is kind 1 (the side and cap branches keep it); the 9/1 non-zero-push side branch always gives the form-9 owner the overlap bit, whatever either word4 says. Damage uses the kind mask at 0x80241370 (`32 32 64 64 128 128 0 0 0 32 0 0`) and the team rule of `fn_800419BC` in a zeroed image (ids 7..10 map to themselves, id 0 is its own team, every other id maps to 0). Kind-1 records against team bodies reach handlers the engine bounds as unmodelled. Synthetic interpreter observations, not retail parity.
