# Directional springs in the terrain diagnostic

The controlled terrain session recognizes SET object `0x0001`
and creates a native spring task under TL_05. Walking, falling or dashing through
its trigger launches the contacting member. A visible red cap and gold coil
rotate with the placement and deform after contact. Pitch and roll set the
launch direction. The character uses its existing airborne animation and
terrain collision to travel, stop at walls or ceilings and land. This is partial
work toward gates 12 and 13; neither gate is complete.

## Source boundary

Contributor-written source is pinned at
`Jovinull/sonicheroes@c1a87472d74ce6a82051d9340e4c4f1e32276c53`, with normalized
SHA-256 hashes in `upstream.lock.json`. Attribution remains in `NOTICE.md` and
`UPSTREAM_LICENSE.txt`. The reference checkout is unchanged.

| Source | Observation used |
| --- | --- |
| `src/rel/spring_assets.inc` | Shared registration ID 1; parameter types float, halfword, float. |
| `src/rel/spring_ctor.inc` | Placement/rotation copy; power at payload +0; no-control time at +4; independent player hit timers; group-controlled activation is separate. |
| `src/rel/spring_clamp.inc` | Editor power range -5..10; nonnegative signed-halfword no-control interval. |
| `src/rel/spring_object.inc` | Launch speed `5 + power`; hit timer 9; phase reset and amplitude 0.5. |
| `src/rel/spring_runtime.inc` | Range/must-kill ordering, phase +0x800, amplitude times 0.987, opposing axial/radial scale, Y/X/Z post-concatenated rotations, post-launch timer decrement. |
| `src/game/fn_800E0CC8.cpp` | Launch writes local velocity `(0, 5 + power, 0)` and no-control value, then transforms it using action angles; action yaw is `0x4000 - placement.y`. Original player dispatch has further guards and stage-specific behavior. |
| `src/game/fn_8003E9B4.cpp` | The player vector transform applies negative action yaw, then pitch and roll. Its initial Y rotation leaves the local launch vector unchanged. |

The host reads the big-endian power and signed-halfword interval explicitly.
It rejects missing settings, NaN/infinite power, power outside -5..10 and
negative intervals. It does not clamp or modify the layout. Group-controlled
springs wait hidden for AllSet, latch visible and may launch in that same Exec.
See [group activation](STAGE_SWITCHES.md). The guide-line field is not consumed.

The host uses RenderWare row-vector composition: rotate about Y, then X, then Z.
For the local +Y launch vector the first rotation has no effect. Pitch and roll
therefore set the axis; yaw rotates the spring's cross-section around it.
Integer angles wrap modulo 65,536 and cardinal rotations use exact sine/cosine
values. Tests compare arbitrary orientations and original-placement impulses
with the existing independent matrix bridge. This is a semantic adaptation of
the pinned reconstruction, not a verified original player action dispatcher.

The source's cooldown ordering is preserved: contact sets nine, then the same
Exec decrements it to eight. Repeated stationary contact is eligible again nine
simulation ticks after the previous hit. Deformation uses host `sin`, not a
claim of identical console trigonometric samples or retail runtime parity.

## Host policies

- Only controlled sessions with terrain opt into springs. Raw SET diagnostics
  and the existing generator comparison retain their previous factory scope.
- Each member's foot segment between consecutive resolved simulation positions
  is transformed into spring-local coordinates and intersected against an
  authored box: +/-8 units in X/Z, 0..8 along local Y. Inclusive endpoints and a
  continuous slab test prevent tunneling across this volume. A fixed 0.00001-unit
  face tolerance preserves contact after floating-point rotation. It does not
  scale with world position; a 0.0001-unit near miss stays outside. This is not
  the original collision shape.
- Handoffs and void recovery use the final position as both segment endpoints
  to avoid treating relocation as movement. Other contact segments approximate
  a tick's path by its endpoints; they do not reproduce every intermediate
  wall-slide segment. The spring itself is a trigger, not a solid platform.
- Task execution order resolves overlapping springs. Each member can receive
  at most one impulse per frame; members otherwise have independent timers.
  The fixed three-entry response buffer cannot grow with contact count.
- Contact cancels the current role action. The impulse sets vertical and planar
  velocity at the current feet; it does not teleport the member to the center.
  A regular spring (no per-flight gravity) flies straight along its axis while
  its no-control time lasts; gravity then changes Y speed while planar momentum
  persists. This straight phase is a host policy inferred from Seaside Hill:
  the paired side springs at (-1910, 457, -6401) and (-2052, 432, -6425) aim
  their straight paths at each other and at the y 480 ledge, which a gravity
  arc misses by about 60 units; the retail player spring motion is unread.
  The straight phase applies with or without solids present (`Team::FlightFall`).
  Cannon flights share it: a fired member flies straight along the barrel for
  the formation's no-control time, then falls under walking gravity.
  The complete diagonal foot segment finds its earliest one-sided walkable
  contact, including a narrow platform between frame endpoints. The body sweeps
  only as far as that floor contact. The flight slides along what it touches:
  a wall stops the planar impulse while the vertical speed continues, so a
  launch beside a face rises along it; a ceiling, or a move that makes no
  progress, ends the flight and walking gravity resumes. Landing clears spring
  momentum. Tri-springs (SET 0x0002) fall at `kTripleFlightGravity` (0.125).
  These are host policies.
- While any member has a nonzero spring interval, leader steering, switching,
  jumping and role actions are suppressed. A locked companion also pauses its
  planar following. Gravity still runs for flights with their own gravity
  (tri-springs, dash rings, jump panels), and held action/switch buttons require
  release before retriggering. After release, steering and companion following
  add their usual planar movement while the spring impulse continues. Handoffs
  leave spatial momentum with the launched member. Starting flight replaces
  spring momentum, and void recovery clears it. These are host-authored policies.
- The authored cap/base/coil share the stage camera and depth buffer. The report
  compares the final frame with springs omitted and with their deformation
  removed, isolating their pixel contribution. Original spring models, texture
  pulsing, sound, group activation and special formation reactions remain open.

## Ownership and frame order

`Session::Tick` moves the team, records the histories and one contact input,
runs the task tree, consumes the spring impulses and updates the camera. TL_00
consumes the input once and clears the previous responses; TL_05 spring tasks
publish the new responses. Missing input advances animation/cooldowns without
reusing an old contact. The report's `stage_springs` object contains cumulative
and per-member launch counts, control timers, planar velocities, spring-airborne
flags and the final live spring states, including angles and launch axes. Stage
coordinates retain enough decimal digits to round-trip a float, including at
Rose's distant start.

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
$out = Join-Path $PWD 'build/angled-spring-check'
New-Item -ItemType Directory -Path $out -Force | Out-Null
& "$bin/stage_spring_tests.exe"
& "$bin/stage_spring_tests.exe" --original orig/G9SE8P/disc/files/s01
& "$bin/stage_spring_tests.exe" --write-angled-layout "$out/s01_PB.bin" 0
& "$bin/collision_tests.exe" --write-action-floor "$out/floor.cl"
& "$bin/HeroesPortHost.exe" --team-assets orig/G9SE8P/disc/files/playmodel `
  --stage-prefix "$out/s01" --stage-team 0 --team-ground "$out/floor.cl" `
  --team-camera follow --team-spring-demo --warp --frames 58 `
  --report "$out/spring.json" --capture "$out/spring.bmp"
```

The authored layout places one spring fifteen units ahead of the chosen team's
start on the authored y=5 floor. `--write-angled-layout` uses pitch -8192;
`--write-side-layout` uses roll -8192. `--write-layout` retains the upright case.
The former two launch at 45 degrees forward (-Z) or sideways (+X), respectively.
`--team-spring-demo` waits for elevated starts to land, presses B at tick 50,
then steers forward during ticks 64..99 and
settles. It requires terrain, team assets and a bounded frame count. Without
the demo switch, normal keyboard/controller controls can approach the spring.
The example uses original character assets with authored terrain and spring
geometry. No original asset or generated image belongs in a commit.

`stage_spring_execution` covers parameter validation, orientation/matrix
comparisons, exact cooldown edges, rotated continuous contact/misses,
floating-point face boundaries, simultaneous contacts, deformation settling,
per-frame consumption, allocation rollback/retry, range retirement/reactivation,
must-kill, unsupported variants, control locks, ballistic motion, handoffs,
flight replacement, narrow-platform landing and wall/ceiling interruption.
`stage_spring_render` exercises all four rosters through the production stage
loop and D3D11 WARP, including upright/pitched/rolled rest/contact/rise/landing
frames, a low ceiling and an oblique launch into a wall.

The optional original-layout audit reads all four Seaside Hill team selections:
99 spring placements (including repeated shared base slots), all ungrouped.
It moves diagnostic history to those original positions and verifies native
activation, 99 contact launches with the selected slot's rotated power and
control interval, and clean shutdown. This is not an assertion that the team
navigated the original level to each spring.

Checkpoint 0.36 passed all 58 CTest groups in Win32 Release, Debug and Release
AddressSanitizer (`ASAN_OPTIONS=alloc_dealloc_mismatch=1`). The focused spring
executable passed 2,295 checks and the original-layout audit 5,912 in each build.
Sixty-four bounded original-character runs checked pitched and rolled launches
at frame 58 and settled teams at frame 180, across all four rosters in Release
WARP/RTX 5080, Debug WARP and ASan WARP. They verified visible characters,
rotated spring deformation, expected ballistic positions, three final ground
contacts, cleared momentum and clean task shutdown. Release captures for all
four rosters were visually inspected. Local reports and captures remain in
ignored `build/angled-spring-check/`.

An isolated Win32 source snapshot also built and passed eight focused runtime,
team and collision tests plus the spring render test, independently of the
concurrent x64 changes. Eight further 270-tick runs rechecked the existing
role-action sequence on original Seaside Hill collision in Release WARP and
RTX 5080. All final feet matched exhaustive ground queries. Those reports
remain local in `build/action-clip-probe/angled-terrain-*`.
