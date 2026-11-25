# Companion traversal in the terrain diagnostic

Running jumps now leave a takeoff request for each supported companion. The
companion keeps following its formation slot and jumps when its next stride
reaches the leader's takeoff plane. It does not wait until the leader lands or
move the takeoff point along with the leader. A standing jump lifts both
supported companions immediately. Already airborne members keep their current
motion. Each member uses its own original forward-jump body clip when present;
a midair handoff preserves an already active clip's age.

This is Windows-host policy. The pinned reconstruction's leader-relative
quarter-gap correction remains in use, but it does not establish a verified
original general jump-follow dispatch. These takeoff rules, formation spacing,
body sphere and jump trajectory are authored diagnostic behavior. They do not
establish retail team movement parity.

## Takeoff rules

Space or controller A is still an edge-triggered leader jump. The jump starts
while the current foot support is valid, before that tick's horizontal travel
can leave the platform. The controlled jump counter remains separate from the
new automatic companion counters.

| Condition | Behavior |
| --- | --- |
| Running leader jump | Save one request per grounded, non-spring companion for at most 90 simulation ticks. |
| Approaching takeoff | Require forward travel whose next endpoint reaches within one unit of the saved plane. |
| Spatial bounds | Require feet within 24 units laterally and four vertically of takeoff, and no more than eight units beyond the plane. |
| Standing leader jump | Lift supported companions on the same tick. |
| Held A | Cannot start another leader or companion jump after landing. |
| Handoff, lost input, held-flight start, any spring launch or void recovery | Clear outstanding requests. |
| Another accepted leader jump | Replace the old requests with the new takeoff. |

An automatic jump uses the same authored 3.5-unit initial vertical speed and
0.25-unit gravity per 60 Hz tick as the leader. A request is consumed once.
There is no path search, automatic gap detection, obstacle avoidance or rescue
teleport to the leader. Turning away, stopping short, slow travel, a blocked
companion or a different platform height may leave a request unconsumed until
it expires. Those cases require broader formation work beyond this diagnostic.

Reports add `team_ground.companion_jumps` and
`team_ground.pending_companion_jump`, each in speed/power/flight role order.
`team_ground.jumps` counts controlled jumps; `landings` counts all members,
including the initial elevated Chaotix drop.

## Airborne support and collision

Ordinary airborne steering and vertical travel now form one swept motion.
The body solver returns its actual straight contact/slide/correction portions,
bounded by the existing eight-iteration limit. Feet check each portion in
order against one-sided walkable triangles. The first support ends the tick
at the contact, discarding unused motion and later body contacts. A sloped
landing can therefore shorten horizontal travel by part of one stride.

This catches a thin platform between frame endpoints. It also avoids a false
landing on a platform intersected only by the straight shortcut from the start
to the final wall-slide endpoint. Wall sliding preserves gravity; ceiling
contact stops the rise while free horizontal travel can continue. Springs
retain their stop-on-impact response and now combine any permitted steering
with their ballistic segment. See [body collision](STAGE_BODY.md).

## Reproduction

The authored course has three broad platforms, two 18-unit gaps and a final
turn. Generate it relative to each roster's Seaside Hill locator:

```powershell
$bin = 'build/managed-win32/Release'
$course = 'build/follow-check/manual-course'
$disc = 'orig/G9SE8P/disc/files'
& "$bin/stage_follow_tests.exe" --write-course $course 0
& "$bin/HeroesPortHost.exe" --stage-prefix "$course/s01" --stage-team 0 --team-assets "$disc/playmodel" --team-ground "$course/course.cl" --team-follow-demo --team-camera follow --warp --frames 205 --report build/follow-check/manual.json --capture build/follow-check/manual.bmp
```

Change both team numbers to 1, 2 or 3 for another roster. Omit `--warp` for
hardware rendering. The demo waits 50 ticks, moves forward on ticks 50–141,
jumps on ticks 56 and 98, turns right on ticks 142–162, then settles. Tick
numbers are zero-based; reports count completed frames. The demo requires
terrain, team assets and a bounded frame count. It cannot be combined with
another team demo or a selected live controller.

`tests/stage_follow.ps1` drives four rosters and captures frames 56, 57, 68,
97, 110 and 205. The observations cover pre-jump support, delayed companion
takeoff, both airborne phases, first landing and final turned formation. It
checks each member's GPU contribution, animation selection, simulation samples,
contacts, counters and clean stage shutdown. Without `-AssetsPath`, all model
and animation bytes are generated fixtures and no original content is needed.

To use original terrain, supply `-TerrainPath` and `-QueryTool`. This mode
keeps the empty generated SET layer, uses the same bounded input sequence,
and compares 36 supported feet at three checkpoints with exhaustive queries
of every original collision polygon. It tests terrain movement with objects
disabled, not a full stage playthrough. The direct native check is:

```powershell
& "$bin/stage_follow_tests.exe" --check-real "$disc/collisions/s01.cl"
```

## Verification scope

Checkpoint 0.42 passed all 64 CTest groups in Win32 Release, Debug and Release
AddressSanitizer and x64 Release. The direct suite passes 7,678 checks per
build; the original Seaside Hill route passes 896. The ASan runs enable
`alloc_dealloc_mismatch=1`. The handoff change in checkpoint 0.42 keeps each
member's position, support and momentum; the traversal demos do not switch
leaders, so they exercise the same movement policy.

All twelve original characters completed both routes on WARP in all four
builds and on the RTX 5080 in Win32 Release: 240 bounded runs. Each original
terrain set passed 36 exhaustive foot queries against all 15,048 triangles.
All 48 Win32/x64 WARP capture pairs are byte-identical. The minimum visible
contribution of any member was 190 pixels on the course and 338 on the original
terrain route. All runs shut down cleanly without void recovery or a body work
limit. Logs, reports, source identities and capture comparisons remain ignored
in `build/follow-check/CHECKPOINT.json` and its surrounding directory.

The native suite covers all three leader roles through both gaps and the turn,
in four cardinal orientations at two world origins. It also covers cancellation
and expiry, held and rearmed jumps, mixed airborne starts, void recovery, a
jump at the platform edge, thin support, wall/ceiling slides and ordering of
floor versus body contacts. The existing handoff/animation test now checks
both companions' first jump and preserves clip age during an airborne handoff.

Three added gate-10 fixtures extend the traversal policy beyond the flat
two-gap course:

- A varied-heights course (start deck at Y=0, a raised middle deck, a lowered
  final deck) in all four orientations and both origins. Two controlled jumps
  and one delayed companion takeoff per gap carry the whole team to the new
  height; no member recovers from the void or exhausts the body solver.
- A blocked corridor: a wall face closes the straight lane on a continuous
  floor, leaving a right-hand opening. Every member detours around the face
  on the floor without a jump or tunneling through the block.
- A supported ledge: one forward jump from the main floor onto a raised ledge
  across a gap. The whole team clears the rise and lands at the new height
  with no fallback recovery.

The `--write-varied-course` option serializes the varied-heights course as
`varied.cl` beside `course.cl` in the same directory, with the same empty
`SET` layout. It is a host-authored fixture; no original collision bytes are
copied. All fixtures use authored collision geometry. Original-terrain runs
cover only a short Seaside Hill start route per roster; original SET objects
are disabled for those runs. Per-character action dispatch is part of the
checked gate-10 foundation in checkpoint 0.44; traversal around arbitrary
obstacles remains open for later gates. Current verified build and rendering
totals are in [PROGRESS.md](../PROGRESS.md).
Original assets, reports and captures remain local in ignored output paths.
