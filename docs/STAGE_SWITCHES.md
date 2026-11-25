# Team contacts and SET switch activation

Controlled terrain sessions now create native SET ID 5 switches. Any of the
three team members can press their oriented contact plates. Alternate, touch,
once and interlock settings update persistent placement work, which controls
grouped rings and springs. Plates turn from red to amber or green and depress
when active. This is an authored Windows diagnostic around source-backed state
rules, not the original collision, model, effect or sound implementation.

This checkpoint supplies a three-member contact/coordination test that
supported the gate-10 foundation, now checked at checkpoint 0.44, and partial
interactive-object work for gate 13. The checklist is 11/20 (55%). Next work
targets gate 12 collision response and surface behavior, then gate 13 objects.
Combat, moving-object collision and original object coverage remain
dependencies, not implied achievements.

## Source and representation

The reference is `Jovinull/sonicheroes` commit
`2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`, MIT, copyright 2026 Jovinull.
`upstream.lock.json` pins normalized hashes for `obj_group_query.cpp`,
`switch_update.cpp`, `switch_ctor.cpp`, `switch_object.cpp` and
`switch_assets.cpp`. Existing spring/ring sources and stage01D symbol hashes
remain pinned. `upstream/` is unchanged.

The four switch settings are bytes: type 0..3, reference mode 0..1, reference
group ID, and sound flag 0..1. Invalid settings fail before task reservation.
Work is 20 owned raw bytes, with a native signed 32-bit state at offset 16;
access uses `memcpy`. It contains no serialized pointer or typed overlay.
The unused marker/position bytes start at zero. Work is allocated before
spawning, committed only on success, and preserved across normal unload.
Reset-on-destroy, destruction mode 1, SetEnd and final context cleanup free it.
A live SetEnd retains the ownership lease safely even after work is gone.

| Type | State update |
| --- | --- |
| 0 alternate | A new press toggles 0 and 2; holding does not toggle again. |
| 1 touch | 2 while contacted, otherwise 0. |
| 2 once | A press sets 2; release does not clear it. |
| 3 interlock | Contact selects 1, release 0; AllActive over the previously published group overrides that with 2. |

Interlocks publish after querying, in native task order. Their query includes
their own previous work. Three fresh simultaneous contacts first publish 1;
the following update can complete the group. Once every member publishes 2,
the group sustains completion after release. The host does not replace this
with a simultaneous contact aggregate. Source collision kinds 1/0x13 skip the
update entirely; this rule is covered by scalar tests, while the authored
player-foot contact path does not produce those collision classes.

Group membership is the same ascending eligible-record selection as the
existing original communication-list kernel: condition bit 1 and matching
communication ID. Queries do not allocate or depend on a live task pointer.
Kinds 5, 6, 7 and 0x1104 are switches for the query; only ID 5 has a factory.
Unsupported switch kinds without work therefore keep a group unsatisfied.

| Query | Switch requirement | Empty group |
| --- | --- | --- |
| AllSet | Work exists, state equals 2. | false |
| AllActive | Work exists, signed state is nonzero. | false |
| NoneActive | No work or state equals 0. | true |

Other IDs are ignored. A **nonempty group containing no switches** passes all
three queries. Unloaded switch work still participates; ineligible records do
not. Truncated raw work fails safely instead of reading outside its allocation.

## Activation and contact boundaries

Grouped springs wait hidden for AllSet, latch visible, and can launch on that
same Exec. Grouped rings latch visible but skip substance Exec on that frame,
so the earliest collection is the following Exec. Range/must-kill checks run
first. Recreated tasks recheck their groups; ring bitmaps retain prior pickups.

A reference-mode switch waits on **AllActive of settings byte 2**, rather than
its own group. It becomes visible once and skips contact on the activation
frame. This outer control flow was inspected locally in revision-0 stage01D
`.text:0x3C98..0x3E40`; the complete outer routine is not ported or claimed to
be compared by the scalar oracle. Source object-0x24 moving-parent markers,
panel motion from collision direction, editor behavior, sounds, palettes and
render callbacks remain unimplemented.

The authored plate uses the existing Y/X/Z orientation and a swept foot box
of X/Z +/-8, Y 0..4, with a fixed 0.00001 local-unit face tolerance. A single
contact from any member presses it. Missing samples release touch switches.
All samples are validated before mutation. Handoffs and void recovery publish
stationary endpoints; their relocation does not sweep through plates. As with
rings/springs, endpoints approximate the tick's resolved route and do not
reproduce every intermediate wall-slide segment. Plates are triggers, not
solid platforms. These limitations remain relevant to gates 10 and 12.

## Validation and reproduction

The focused native tests cover transition edges, all three member contacts,
three-switch interlocks, ordered publication, hidden/reference activation,
ring-versus-spring activation frames, non-switch/empty/missing-work groups,
unload/re-entry, reset, stale handles, live SetEnd, allocation failure and work
budgets. `stage_switch_render` drives all four rosters using normalized input,
checks locked geometry is absent, verifies unlocked geometry by omission
readbacks and plate color in captures, then collects a ring and launches from
the unlocked spring. It requires clean shutdown.

The local audit covers 336 original switch placements: 15 alternate, 3 touch,
202 once and 116 interlock, totaling 16,656 checks per run. It isolates original
transforms/settings and substitutes lifecycle flags; it is **not** a simulation
of those complete stage layouts. All current inputs use reference mode zero.
Seaside Hill's original ring audit now covers all 281 placements/1,085 substances,
including its two communication-ID-100 groups without switch records.

`stage_switch_reference.py` compares 288 native state vectors against original
scalar `switchUpdate` in Unicorn 2.1.4 and checks 73 original group-query cases.
Collision answers, draw-mode storage and absent sound are modeled services;
original collision, presentation and console runtime parity remain unverified.
The shared loader checks the DOL SHA-1 and stage01D REL against the pinned
revision. Reports, original data and render captures remain local and ignored.
See `PROGRESS.md` for the latest configuration results and evidence directory.

```powershell
$bin = (Resolve-Path build/win32/Release).Path
& "$bin/stage_switch_tests.exe"
& "$bin/stage_switch_tests.exe" --write-layout build/s01_PB.bin 0
& "$bin/collision_tests.exe" --write-action-floor build/switch-floor.cl
& "$bin/HeroesPortHost.exe" --team-assets orig/G9SE8P/disc/files/playmodel `
  --stage-prefix build/s01 --stage-team 0 --team-ground build/switch-floor.cl `
  --team-camera follow --team-ring-demo --frames 70 --warp `
  --report build/switches.json --capture build/switches.bmp
```

Frames 49, 55, 59, 70 and 150 observe locked, activated, collected, launched and
later persistent states. Removing `--team-ring-demo` uses the existing keyboard
or XInput controls. `--original <local-disc-files>` audits original switches;
`--vectors <ignored-output.json>` writes scalar reference inputs. The renderer
reports `stage_switches` with per-placement type/state/contact/visibility and
transition counts. This component runs inside the terrain diagnostic, not a
playable complete game.
