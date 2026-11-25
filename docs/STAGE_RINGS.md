# Stationary ring pickups in the terrain diagnostic

Controlled terrain sessions recognize stationary SET object 3 and create native
ring tasks under TL_05. All three team members can collect rings. A pickup
removes its diagnostic geometry immediately and increments the visible team
counter, capped at 999. Partial collection survives range unloading. The final
pickup ends its placement on the next Exec and retires through the task tree.
This is partial work toward delivery gate 13; the checklist is now 11/20 (55%).

## Source boundary

Contributor-written reconstruction is pinned at
`Jovinull/sonicheroes@2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`. Normalized source
hashes are in `upstream.lock.json`; attribution and its MIT license remain in
`NOTICE.md` and `UPSTREAM_LICENSE.txt`.

| Source | Observation used |
| --- | --- |
| `src/rel/ring_register.cpp` | Object 3, four fields described by `ssff`. |
| `src/rel/ring_object_edit.cpp` | Kind 0..4, count 0..127, nonnegative length/radius bounded by `ringObjectBound1`. |
| `src/rel/ring_object_storage.cpp`, `ring_object_reset.cpp` | Four collected-bit words belong to placement work; reset clears 16 bytes. |
| `src/rel/scroll_ring_field_init.cpp`, `scroll_ring_touch.cpp` | Ring index chooses word `(index & 0x60) >> 5` and bit `index & 31`; taken rings have state 5 and are not awarded again. |
| `src/rel/ring_exec.cpp`, `ring_object_disp.cpp` | Alive count is evaluated before substance Exec; state 5 is hidden. |
| `src/game/gParam.cpp` | Team ring counter clamps to 0..999. |

Local revision-0 `stage01D.rel` observations supply missing constructor/position
details. Its SHA-1 is checked against pinned `config/G9SE8P/build.sha1`, and the
reference DOL must match `9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8`.
The constructor at `.text:0xB008` uses at least one substance, even for a zero
count. Kind 0 retains multiple coincident substances when count is greater
than one. Reset at `.text:0x95B4` computes these local positions before the
placement's Y, X and Z rotations and translation:

| Kind | Arrangement |
| --- | --- |
| 0 | Every substance is at the placement origin. |
| 1 | `(0, 0, length*t)`, with `t=i/(count-1)`, or zero for one ring. |
| 2 | `(radius*sin(a), 0, radius*cos(a))`, with `a=2*pi*i/count`. |
| 3 | `(radius*(cos(a)-1), 0, -radius*sin(a))`, with `a=length/radius*t`. |

The local bound is 1000. The host reads big-endian fields explicitly, rejects
invalid counts, missing payloads, nonfinite/out-of-range floats and zero-radius
arcs, and never edits the user's layout. Kind 4 is a separate moving/scattered
path. Nonzero communication IDs enter an activation wait in the original
constructor/Exec; they now wait for AllSet and skip pickups on the activation
frame. See [group activation](STAGE_SWITCHES.md).

An initial format comparison consulted the
[pinned HeroesPowerPlant editor](https://github.com/igorseabra4/HeroesPowerPlant/blob/f5ac4e418a142b41d81b6f28f87dc97c37ba2954/HeroesPowerPlant/LayoutEditor/SetObjects/ObjectClassesHeroes/List00/Object0003_Ring.cs).
No editor implementation was copied. Its circle origin and kind-0 count preview
differ from the local original routine, which this host follows.

## Host policies and lifetime

- Contact sweeps an eight-unit sphere centered four units above each member's
  resolved foot segment. Earliest contact wins, with role order breaking ties.
  This is an authored contact policy, not the original collision shape/order.
- Handoffs and void recovery publish stationary samples at the new positions;
  their relocation does not sweep through intervening rings. Missing samples
  cannot replay a pickup.
- Each placement owns 16 raw bytes for its bitmap. Geometry and parameter
  validation, storage budget preflight and pending allocation precede task
  publication. Failed native allocation releases pending storage and reservation
  without changing flags, prior bitmap or counter.
- Task unload keeps partial bits. Explicit reset-on-destroy, destruction mode 1,
  SetEnd and final context destruction release the work. A live task keeps its
  own collected state, so a SetEnd cannot invalidate a borrowed bitmap pointer.
- The last pickup disappears in its contact frame. On the following Exec an
  exhausted task performs SetEnd and requests deferred retirement. Work budgets,
  source association and communication-list rebuilding use the existing SET
  lifecycle. The counter is shared across this single-team session, including
  leader changes. Reopening the stage starts a fresh count.
- Spinning gold geometry and the pixel-font counter are authored diagnostics.
  The renderer bounds geometry at 4096 live rings. Original ring assets,
  sparkle/audio effects, ring loss, score awards, extra lives, team blast,
  moving rings and save/checkpoint restoration remain open.

## Verification and reproduction

`stage_ring_tests` exercises pickup/lifecycle checks including simultaneous contacts, high
speed crossings, long-segment numerical cancellation, tangency/near misses, count saturation, indices 31/32/63/64/126,
partial unload/re-entry, explicit reset, allocation retry and clean retirement.
`stage_ring_render` drives all four rosters through zero, partial and complete
collection. Object-omission readbacks prove remaining geometry; actual capture
pixels prove the label and displayed digits, including a depth-overlay regression.
A joint sequence collects the three rings, switches to the power leader and
breaks the diagnostic target on frame 87. The integration passed all 60 CTest
groups in Win32 Release, Debug and Release AddressSanitizer and x64 Release.
Sixteen original-character WARP captures are byte-identical between the two
Release architectures; the ring captures also passed on the RTX 5080.

The checkpoint 0.39 local original-layout audit executes 16,448 checks: all
281 placements and 1,085 substances collected exactly once across four Seaside
Hill selections. The two communication-ID-100 groups contain no switch records
and pass the original AllSet rule. Original character captures
exercise all twelve characters on authored terrain using these same controls.

`stage_ring_reference.py` runs the original bounded constructor parameter copy
and scalar Reset in Unicorn 2.1.4. Three RenderWare matrix APIs are modeled at
their call boundaries; paired-single callee saves are skipped alongside their
ordinary FP saves. It compares 72 synthetic groups/2,004 positions and the
281 original groups/1,085 positions. Largest observed coordinate differences
were 0.003956 and 0.003944 units respectively, within the fixed 0.02 tolerance.
This is a placement-formula check with modeled matrix calls, not console runtime
or rendering parity. Extracted instructions, layouts, reports and captures stay
local and ignored.

From a built checkout, replacing the build path with the chosen configuration:

```powershell
$bin = (Resolve-Path build/win32/Release).Path
& "$bin/stage_ring_tests.exe"
& "$bin/stage_ring_tests.exe" --write-layout build/s01_PB.bin 0
& "$bin/collision_tests.exe" --write-action-floor build/ring-floor.cl
& "$bin/HeroesPortHost.exe" --team-assets orig/G9SE8P/disc/files/playmodel `
  --stage-prefix build/s01 --stage-team 0 --team-ground build/ring-floor.cl `
  --team-camera follow --team-ring-demo --frames 76 --warp `
  --report build/rings.json --capture build/rings.bmp
```

The demo waits for elevated starts to land and then dashes through three rings.
Frames 49, 58 and 76 show counts 0, 2 and 3. Without `--team-ring-demo`, the
existing keyboard/XInput terrain controls collect through the same runtime.
Use the actual stage prefix and `collisions/s01.cl` for original placements.
`--original <prefix> <local-report.json>` audits the original layout; `--geometry
<local-report.json>` generates the synthetic matrix-comparison inputs. These
test-tool reports must stay in an ignored local directory.
