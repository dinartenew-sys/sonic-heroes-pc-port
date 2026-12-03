# Gate 12 continuation checkpoint — 1 December 2026

Resume in `C:\Users\dinar\SonicHeroesPCPort` on branch
`codex/collision-surface-groundwork`, repository
`dinartenew-sys/sonic-heroes-pc-port`. Read `AGENTS.md`, `PROGRESS.md`,
`docs/STAGE_SOLIDS.md` and `docs/COLLISION_SHAPES.md` first.

## User workflow and goal

Only ChatGPT or Claude may make project progress; do not use DeepSeek or other
AI agents. The active goal covers Gate 12 only. The goal manager allows one
unfinished goal, so after Gate 12 is actually verified, create the next goal to
continue through the remaining gates. Keep advancing that sequence through
port acceptance. Do not mark Gate 12 complete until its whole definition of
done is integrated and verified.

The private GitHub issue is
[Gate 12: player/object collision response and surface behavior](https://github.com/dinartenew-sys/sonic-heroes-pc-port/issues/1).
It requires moving platforms, solid gameplay-object collision, source-supported
character shapes, surface behavior, and push/pull response, with host execution
and rendering in Win32 Release, Debug, Release AddressSanitizer and x64 Release.

## Current checkpoint

The fixed checklist remains **11/20 (55%)**; Gate 12 is open. The host has
bounded translating AABB solids, support tracking/carry, terrain transfer,
moving-wall response, task-owned translating tracks, and authored diagnostic
render fixtures. Existing cases include terrain-wall carry, descending support
transfer to terrain, horizontal transfer onto a rising ramp, adjacent-deck
handoffs at different heights, and concurrent opposing support motion. These
are synthetic host behaviors, not recovered original SET ownership or retail
physics.

A fresh Visual Studio 2026 Win32 Release configure/build passed. It used the
Visual Studio 18 2026 generator, MSVC 19.52.37029 and Windows SDK 10.0.26100.
All **69/69 CTest groups** passed. The host renderer passed 16 interacting-solid
WARP runs, 16 concurrent-support WARP runs, and 28 surface WARP runs. These use
software rendering and authored models/boxes. Logs and captures are local at
`build/gate12-vs2026-baseline/`; they are not committed.

The committed `scripts/verify_rotation_scalar.py` also passed against the
locally supplied DOL whose SHA-1 is
`9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8`: 65,536 sine entries, 24 lookups and
28 replace-mode matrix cases. It does not qualify paired-single matrix
composition or vector transforms. A local attempt to add combine-mode matrix
cases faults in the original routine at `0x80195680`; that experiment was
removed, and the committed verifier was restored and rerun successfully.

## Remaining work

The common radius-4 host sphere is still used for every member. Original
character-shape and action-update evidence is incomplete, so do not replace it
using model bounds, constructor class labels or unverified extracted values.
Rotation output, complete action-dependent dimensions, material mapping,
crush/death policy, rotating platforms, push/pull response and original SET
ownership are also incomplete. Do not change the 11/20 bar for this checkpoint.

Start with the original character-shape update trace in
`docs/COLLISION_SHAPES.md` and `docs/CHECKPOINT_2026-11-30.md`. Resolve matrix
composition/vector-transform evidence and action-dependent dimension branches,
then implement only the host geometry and response supported by that evidence.
For each integrated gate slice, build and run host execution/rendering checks
in the four required Windows configurations. Keep `upstream/` read-only, the
co-op workspace separate, and original assets, extracts, builds and captures
out of commits.

## Follow-up source slice, 1 December 2026

Added `port::ccl_shapes` with only the original form-9/form-9 and form-9/form-0
strict overlap predicates, plus 13 authored tests. The complete Win32 Release
build passed and all **70/70 CTest groups** passed, including rendered moving
solid, concurrent support and surface fixtures. The new helper target and its
test passed separately in Win32 Release, Win32 Debug, Win32 Release
AddressSanitizer and x64 Release. It is not wired to Team movement, stage
objects or rendering, so this is a verified partial slice, not Gate 12
completion. The common host radius-4 body remains unchanged; the checklist is
still **11/20 (55%)**. Continue tracing complete character dimensions and
collision consumers before integrating player shapes or object response.

## Reproducible center-write fragment check

Added `scripts/verify_character_collision_centers.py`. It checks the local
reference DOL SHA-1, requires Unicorn 2.1.4, and executes the bounded final
center-write fragments for power, flight and speed with authored positions and
already-rotated offsets. All **243 checks passed**: 81 per path. The JSON report
is written under ignored `build/character-collision-centers/`.

This verifier does not execute the rotation routine, action-dependent
dimension selection, complete class updates, host gameplay, rendering or the
whole game. It makes the earlier local center-write result reproducible; it
does not close Gate 12 or alter the **11/20 (55%)** checklist. Continue with
the original rotation output and complete character-shape/action trace.

## Stage probe callback audit (static, reproducible)

`scripts/audit_stage_probe_callbacks.py` checks the local DOL SHA-1 and reads
two scalars: `lbl_8042E254 = 0.0` and `lbl_8042E278 = 0.25`. It finds both
pointer loads of `fn_800E59D0` (`0x800E3594`, `0x800E4808`) and of
`fn_800E57CC` (`0x800E356C`, `0x800E47E4`). Each is followed within three
instructions by a call to `0x80054900`, `OCTREE::DetectMovingSphereCollisionWithPolygons`.

So these are polygon-acceptance callbacks of a **moving-sphere sweep**, in two
paired call sites. `fn_800E59D0` accepts a polygon when the tested point is not
behind its plane (dot product at least 0.0, with a 0.25 squared-distance
bypass). It is not a slope threshold. Nothing here supports an earlier draft's
"+Y 250-unit floor query" or `-0.087155` figure, which are withdrawn.

Not established: what the sweep radius, direction and point (`lbl_803E7068`)
are at each call, or how the two callbacks map to floor, wall or ceiling
handling. No host collision rule changed; the report is local under ignored
`build/stage-probe-callbacks/`. Next: trace the setup of `lbl_803E7068` and the
sweep arguments before touching host support selection.

### Sweep argument trace (static, hand-decoded)

`scripts/ppc_dol_disasm.py DOL START END` lists a DOL range (SHA-1 checked,
limited opcode set) and was used for `0x800E3090-0x800E3680`. The first call
site (`0x800E359C`) lies inside the unmatched `fn_800E2D84` (`0x800E2D84`,
size `0x14C4`); the second (`0x800E4810`) inside `fn_800E4248`. Both use a
player-like object in `r31`. Observed argument setup at the first site:

| Call argument | Observed value |
| --- | --- |
| `r3` | global `lbl_8042C150` (the octree) |
| `r4` | stack vector at `sp+152`; copied into `lbl_803E7074` |
| `f1` | radius from `f31` |
| `r5` | stack displacement at `sp+104`; its normalized form is stored in `lbl_803E705C` |
| `r6` | result block at `sp+16` |
| `r7` | `fn_800E55EC` when halfword `+0x6F0` equals 29, otherwise `fn_800E57CC` or `fn_800E59D0`, chosen by a bit test of halfword `+0x6F6` |

The displacement is a normalized sweep vector scaled by `f27`, with a pooled
fallback vector for near-zero length. `lbl_803E7068`, the point the callbacks
test, is written at `0x800E3130-0x800E3150` as object floats at `+0x708..0x710`
plus a computed offset. So the facing test is evaluated at the object's own
position, and `lbl_803E705C`/`lbl_803E7074` supply the sweep direction and start
for the `fn_800E55EC` variant. This is consistent with a **body/wall sweep**
for a player-class object, which would contradict treating these callbacks as
a stage floor probe. Not established: the meaning of `+0x6F0`/`+0x6F6`, which
action or character uses each variant, the origin of `f27`/`f31`, and any
floor or ceiling query. The `lbl_803E7068` writers at `0x800E45B8`, `0x800E5674`,
`0x800E5900` and `0x800E5A4C` are not yet traced. No host rule changed; Gate 12
stays 11/20.

### Selector fields and sweep-point writers (static)

Scanning every halfword load/store in the DOL text with displacement `0x6F0`
or `0x6F6` finds hundreds of sites across the player action handlers
(`0x8003xxxx-0x8009xxxx`), so both are widely shared player-object fields, not
fields private to the collision update. Small setter stubs such as
`0x80043B18-0x80043B30` set `+0x6F6 |= 0x1000` and then store a literal (for
example 61, 59, 58) into `+0x6F4`, after first skipping when `+0x6F4` already
equals 63 and bit `0x1000` is set. Reading this as a "pending action request"
is a **hypothesis**, not source-backed naming.

Decoded selectors in the first call site (rotate-and-mask immediates decoded
by hand):

- `+0x6F0 == 29` selects `fn_800E55EC`.
- Otherwise `(+0x6F6 & 3) == 0` selects `fn_800E59D0`; a nonzero value selects
  `fn_800E57CC`.
- `+0x6F6 & 0x2000` chooses how the displacement is built before the sweep:
  clear normalizes the scaled direction when long enough; set uses the raw
  components scaled by `f27`.

`lbl_803E7068` is stored only at `0x800E3130-0x800E3150` and
`0x800E45B8-0x800E45D8`, in the two enclosing functions. Both write object
floats `+0x708/+0x70C/+0x710` plus a computed offset. The other references
(`0x800E5674`, `0x800E5900` and `0x800E5A4C`, inside the callbacks) are reads
passed to the point-transform helper `0x800D6F0C`. So no other code redefines
the tested point.

Still open: what actions 29 and the `+0x6F6` low bits denote, the source of
`f27`/`f31`, the second site's displacement construction, and what
`0x800D6F0C` computes. Floor and ceiling roles are not established. No host
rule changed; Gate 12 remains 11/20.

### Helper, constants and scale origin (static)

- The small-data bases set at `0x800054F0-0x800054FC` are `r2 = 0x80434FA0` and
  `r13 = 0x80432D60`. Reading the constants used near the sweep:
  `r2-27984 = 1.0`, `r2-27980 = 0.0`, `r2-27972 = 0.5`, `r2-27968 = 0.01`.
  The pooled fallback sweep vector at `0x80239984` is `(0, 1, 0)`.
- `0x800D6F0C` is the symbol `DistanceP2PL(point, plane, foot)`: it projects a
  point onto the plane defined by a unit-length normal and a vertex. This agrees
  with the pinned `fn_800E59D0` source. It is not an unknown transform.
- In `fn_800E2D84` the first float argument is saved in `f31` after the
  register-save prologue, so the sweep radius is the caller's first float
  argument rather than a constant. The caller has not been traced.
- `f27` starts at `0.0`, is then rewritten from a dot product of the object's own
  vectors at `+0x80C..+0x814` (when `+0x6F6 & 0x2000` is set) or from a stack
  vector component, is re-derived near `0x800E32B0-0x800E32CC` and
  `0x800E3328-0x800E3348`, and is clamped to at most `1.0`. It scales the sweep
  displacement, so the displacement is a derived, per-update quantity, not a
  fixed constant. Other-object positions at `+0x5F0..+0x5F8` through pointers at
  `+0x134/+0x138` also enter the vectors, so the update appears to involve
  companion or target objects. That reading is a hypothesis.

Still open: the callers that supply the radius, the exact meaning of the
`f27` formula, `0x80195790`/`0x8019947C` (matrix helpers) and the second function
`fn_800E4248`. The listing used here is local under ignored
`build/stage-probe-callbacks/`. No host rule changed; Gate 12 remains 11/20.

### Callers of the sweep functions (static)

Both `fn_800E2D84` and `fn_800E4248` have exactly one direct caller,
`fn_800E299C` (`0x800E299C`, size `0x3E8`), at `0x800E2D00` and `0x800E2CF0`.
No function-pointer loads of either were found. The caller picks `fn_800E4248`
when a word at `+0x140` of the object reached through `+0x9B8` equals 3, and
`fn_800E2D84` otherwise.

`fn_800E299C` passes the sweep radius in `f1` as
`5.0 + 0.5 * length(v)`, where `v` is a stack vector with its Y component
zeroed and `length` is `fn_801991B4`; the constants are read from the pooled
values at `r2-27976` and `r2-27972`. It repeats the sweep call and stops after
at most two passes, or earlier when the squared change in the object's
`+0x708/+0x70C/+0x710` position falls to `0.01` or below. It returns at once
if the global octree pointer is null, or if a status call (`fn_80018EA8`)
succeeds and `+0x6F6` has bits `0x3` set, and it dispatches through a jump table
on `+0x6F0 - 18` for values 18 to 51.

`fn_800E299C` has five direct callers, all inside character action code:
`0x80070954` in `fn_80070240`, `0x80079D6C`, `0x80079E1C` and `0x80079ED4` in
`fn_80079C6C`, and `0x80087380` in `fn_80087030`. These sit beside the power
(`0x8006FA58`), flight (`0x8007A338`) and speed (`0x80086868`) fragments already
verified by `verify_character_collision_centers.py`, so the three call groups
probably belong to those three character classes. The 30 November checkpoint already records `fn_80087030` and `fn_80070240` as
class-table entries for the speed and power constructors, which confirms those two
groups. `fn_80079C6C` as the flight class is by address proximity only.

Net finding: these routines are a per-class iterative body push-out of the
player's own position (a sub-stepped sphere sweep whose radius grows with the
step length), not a stage floor probe. Still open: the radius's role relative
to the shape dimensions, what the jump table does for each action, and the
`0x80195790`/`0x8019947C` helpers. No host rule changed; Gate 12 remains 11/20.

### Jump-table decode of `fn_800E299C` (static)

The table is at `0x80255920` (34 words, for `+0x6F0` values 18 to 51), not
the float pool I first misread. It has only two distinct targets:

- `0x800E2A34`, which is `b 0x800E2D44`, the function epilogue: the sweep is
  **skipped** for actions 18, 26, 27, 28, 31, 33, 40, 42, 43, 44, 45 and 51.
- `0x800E2A38`, the normal path: the setup and sweep run for actions 19-25,
  29, 30, 32, 34-39, 41 and 46-50.

Values outside 18 to 51 also take the normal path (`bc` at `0x800E2A18` falls
to `0x800E2A38`). So `fn_800E299C` is a skip-list, not a per-action
dispatcher: twelve action IDs bypass the body sweep, everything else runs it.
Action 29 is among those that run and also selects `fn_800E55EC` inside the
sweep. The normal path first loads a pooled three-float vector, rotates it
through the object's `+0x644` and `+0x64C` angle fields with `0x80195790`, and
reads the object's `+0x9B8` link, all before the sweep. What the twelve skipped
actions are is **not** established; no action names were decoded. No host rule
changed and Gate 12 remains 11/20.

### Attempt to identify the twelve sweep-skipped modes (partial)

`+0x6F0` is a player **mode** (the pinned source calls `+0x6F4` the "motion" and
`+0x6F6` the state flags). A scan of the DOL for a literal loaded into a
register and stored to `+0x6F0` within eight instructions finds setters for only
four of the twelve skipped modes:

| Mode | Setter found | Evidence level |
| --- | --- | --- |
| 43 (`0x2B`) | `fn_80043BA4` | Pinned source comment: "idle mode 0x2B". It clears action flags and counters, so idle is skipped by the sweep. |
| 27 (`0x1B`) | `fn_80044844`, `fn_80089524` | `fn_80044844` zeroes the `+0x639..+0x640` counters and calls `fn_8008A2D4`; role unnamed. |
| 26 (`0x1A`) | `fn_800898F8` | Role unnamed; in the same region as the speed class. |
| 18, 28, 31, 33, 40, 42, 44, 45, 51 | none found by this scan | Set through other paths, or by registers loaded further away. |

(The mode values for 26 and 27 also appear as `0x6F4` motion stores elsewhere;
those are a different field and are not counted.) So only idle is named by
source. The others remain unidentified, and the idea that the skipped set means
"states that must not push the body out" is not supported yet. A fuller pass
needs the per-class mode tables read by the action dispatch tables.

No host rule changed; Gate 12 remains 11/20.
