# Upright springs in the terrain diagnostic

The controlled terrain session recognizes upright, ungrouped SET object `0x0001`
and creates a native spring task under TL_05. Walking, falling or dashing through
its trigger launches the contacting member. A visible red cap and gold coil
deform after contact. The character uses its existing airborne animation and
terrain collision to rise, hit ceilings and land. This is partial work toward
gates 12 and 13; neither gate is complete.

## Source boundary

Contributor-written source is pinned at
`Jovinull/sonicheroes@2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`, with normalized
SHA-256 hashes in `upstream.lock.json`. Attribution remains in `NOTICE.md` and
`UPSTREAM_LICENSE.txt`. The reference checkout is unchanged.

| Source | Observation used |
| --- | --- |
| `src/rel/spring_assets.inc` | Shared registration ID 1; parameter types float, halfword, float. |
| `src/rel/spring_ctor.inc` | Placement/rotation copy; power at payload +0; no-control time at +4; independent player hit timers; group-controlled activation is separate. |
| `src/rel/spring_clamp.inc` | Editor power range -5..10; nonnegative signed-halfword no-control interval. |
| `src/rel/spring_object.inc` | Launch speed `5 + power`; hit timer 9; phase reset and amplitude 0.5. |
| `src/rel/spring_runtime.inc` | Range/must-kill ordering, phase +0x800, amplitude times 0.987, opposing axial/radial scale, post-launch timer decrement. |
| `src/game/fn_800E0CC8.cpp` | Launch writes a velocity and no-control value; original player action dispatch has further guards and stage-specific behavior. |

The host reads the big-endian power and signed-halfword interval explicitly.
It rejects missing settings, NaN/infinite power, power outside -5..10 and
negative intervals. It does not clamp or modify the layout. Unsupported angled
or grouped springs retain the existing unsupported-factory path, even when
their object ID matches. The guide-line field is not consumed.

The source's cooldown ordering is preserved: contact sets nine, then the same
Exec decrements it to eight. Repeated stationary contact is eligible again nine
simulation ticks after the previous hit. Deformation uses host `sin`, not a
claim of identical console trigonometric samples or retail runtime parity.

## Host policies

- Only controlled sessions with terrain opt into springs. Raw SET diagnostics
  and the existing generator comparison retain their previous factory scope.
- Each member's foot segment between consecutive resolved simulation positions
  is intersected against an authored box: +/-8 units in X/Z, 0..8 above the SET
  placement. Inclusive endpoints and a continuous slab test prevent tunneling
  across this volume. This is not the original collision shape.
- Handoffs and void recovery use the final position as both segment endpoints
  to avoid treating relocation as movement. Other contact segments approximate
  a tick's path by its endpoints; they do not reproduce every intermediate
  wall-slide segment. The spring itself is a trigger, not a solid platform.
- Task execution order resolves overlapping springs. Each member can receive
  at most one impulse per frame; members otherwise have independent timers.
  The fixed three-entry response buffer cannot grow with contact count.
- Contact cancels the current role action. The impulse sets vertical speed at
  the current feet; gravity and the existing terrain body sweep run on the next
  tick. Upright springs do not teleport the character to the spring center.
- While any member has a nonzero spring interval, leader steering, switching,
  jumping and role actions are suppressed. A locked companion also pauses its
  planar following. Gravity still runs, and held action/switch buttons require
  release before retriggering. This team-wide input policy is host-authored.
- The authored cap/base/coil share the stage camera and depth buffer. The report
  compares the final frame with springs omitted and with their deformation
  removed, isolating their pixel contribution. Original spring models, texture
  pulsing, sound, angled launches, group activation and special formation
  reactions remain open.

## Ownership and frame order

`Session::Tick` moves the team, records the histories and one contact input,
runs the task tree, consumes the spring impulses and updates the camera. TL_00
consumes the input once and clears the previous responses; TL_05 spring tasks
publish the new responses. Missing input advances animation/cooldowns without
reusing an old contact. The report's `stage_springs` object contains cumulative
and per-member launch counts, control timers and the final live spring states.

Factories validate settings before reserving a binding. The existing pending,
committed and released binding protocol owns the spring task, so failed
allocation leaves no live lease or launch effect. Out-of-range and must-kill
retirement precede interaction. Range reentry gets a fresh task generation.
Shutdown verifies all leases, reservations and native task allocations are
released. Reports retain the final pre-shutdown scene for inspection.

## Reproduction

From the repository root, using a built Win32 configuration:

```powershell
$bin = Join-Path $PWD 'build/managed-win32/Release'
$out = Join-Path $PWD 'build/spring-check'
New-Item -ItemType Directory -Path $out -Force | Out-Null
& "$bin/stage_spring_tests.exe"
& "$bin/stage_spring_tests.exe" --original orig/G9SE8P/disc/files/s01
& "$bin/stage_spring_tests.exe" --write-layout "$out/s01_PB.bin" 0
& "$bin/collision_tests.exe" --write-action-floor "$out/floor.cl"
& "$bin/HeroesPortHost.exe" --team-assets orig/G9SE8P/disc/files/playmodel `
  --stage-prefix "$out/s01" --stage-team 0 --team-ground "$out/floor.cl" `
  --team-camera follow --team-spring-demo --warp --frames 58 `
  --report "$out/spring.json" --capture "$out/spring.bmp"
```

The authored layout places one spring fifteen units ahead of the chosen team's
start on the authored y=5 floor. `--team-spring-demo` waits for elevated starts
to land, presses B at tick 50, then steers forward during ticks 64..99 and
settles. It requires terrain, team assets and a bounded frame count. Without
the demo switch, normal keyboard/controller controls can approach the spring.
The example uses original character assets with authored terrain and spring
geometry. No original asset or generated image belongs in a commit.

`stage_spring_execution` covers parameter validation, exact cooldown edges,
continuous contact/misses, simultaneous contacts, deformation settling,
per-frame consumption, allocation rollback/retry, range retirement/reactivation,
must-kill, unsupported variants, control locks, landing and ceiling interruption.
`stage_spring_render` exercises all four rosters through the production stage
loop and D3D11 WARP, including rest/contact/rise/landing frames and a low ceiling.

The optional original-layout audit reads all four Seaside Hill team selections:
99 spring placements (including repeated shared base slots), of which nine are
upright and ungrouped. It moves diagnostic history to those original positions
and verifies native activation, nine contact launches and clean shutdown. This
is not an assertion that the team navigated the original level to each spring.

Checkpoint 0.35 passed all 58 CTest groups in Win32 Release, Debug and Release
AddressSanitizer (`ASAN_OPTIONS=alloc_dealloc_mismatch=1`). The focused spring
executable passed 1,474 checks and the original-layout audit 4,454 in each build.
Thirty-two bounded original-character runs checked rising and landed frames
for all four rosters in Release WARP/RTX 5080, Debug WARP and ASan WARP. Eight
further 270-tick runs rechecked the existing role-action sequence on original
Seaside Hill collision in Release WARP and RTX 5080; all final feet matched
exhaustive ground queries. Local reports and captures remain in ignored
`build/spring-check/` and `build/action-clip-probe/`.
