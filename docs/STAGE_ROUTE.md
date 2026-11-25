# Ground-route following in the terrain diagnostic

Grounded companions now check their next formation step before taking it.
If a wall, ceiling or missing foot support prevents the step, they can follow
recorded leader positions through a narrow passage and around corners. They
return to the usual quarter-gap formation correction when the whole route
back to their formation slot and the next actual step are walkable.

This is host-authored movement policy. The pinned `fn_800EE4D0.cpp` establishes
the quarter-gap correction, not this route algorithm or single-file behavior.
No original pathfinding, rescue policy or retail movement parity is claimed.
The source identity remains pinned in `upstream.lock.json`.

## Movement and work bounds

The team retains at most 512 grounded leader positions in a fixed ring.
A new position requires at least one unit of planar or vertical travel from
the previous entry. Standing still does not consume history. Handoffs, lost
input, a spring launch, held flight, an airborne leader and void recovery
discard the old route. Grounded recording can then start a new route.

When a companion needs a route, it chooses a nearby recorded position and
checks at most 32 successive anchors. Each candidate must have body clearance
and walkable support to its recorded height; a point on another floor cannot
be reached by walking underneath it. The furthest reachable candidate wins.
A route step is capped at three planar units per simulation tick and receives
its own validation, using the same subdivisions as actual movement.

Route targets trail the leader by at least ten and twenty recorded planar
units for the two formation slots. This creates single-file spacing in a
narrow passage. If insufficient history remains, the oldest retained position
is the fallback target. Route following does not teleport a member.

Predictions stop at 64 planar units and use the existing one-unit maximum
support-sample spacing and two-unit step window. At each sample they sweep
the four-unit body sphere horizontally and then vertically to the support.
The body sweep is continuous; support is sampled, so this does not establish
continuous support over holes smaller than the sample interval. It is also
not a navigation mesh or a global path search. A separated member can wait
when no anchor in the bounded search is reachable or old history has expired.

Running-jump takeoff requests still operate independently. Accepting a jump
bypasses grounded routing and uses the airborne sweeps described in
[companion jumps](STAGE_FOLLOW.md). Ground routing does not invent a jump,
drop, flight action or spring impulse to cross an unavailable route. Moving
platforms, dynamic blockers, arbitrary obstacle layouts and recovery to a
distant leader remain open.

Reports add `team_ground.following_route`, `route_ticks`, `route_wait_ticks`
and `route_points`. The three arrays use speed/power/flight role order.
`route_ticks` counts ticks spent attempting route following, including waits;
the wait counter counts attempts without a reachable candidate.

## Reproduction

The authored course has a narrow walled passage, two right-angle turns and a
walkway that rises 12.5 units. It contains no original geometry or SET objects.
Generate it around the selected roster's Seaside Hill locator:

```powershell
$bin = 'build/managed-win32/Release'
$course = 'build/route-check/manual-course'
$disc = 'orig/G9SE8P/disc/files'
& "$bin/stage_route_tests.exe" --write-course $course 0
& "$bin/HeroesPortHost.exe" --stage-prefix "$course/s01" --stage-team 0 --team-assets "$disc/playmodel" --team-ground "$course/course.cl" --team-route-demo --team-camera follow --warp --frames 284 --report build/route-check/manual.json --capture build/route-check/manual.bmp
```

Change both team numbers to 1, 2 or 3 for another roster. Omit `--warp` for
hardware rendering. The demo waits 50 ticks for elevated starts, travels
forward on ticks 50–96, right on 97–144, forward on 145–203, then settles.
The demo uses the same normalization and simulation path as live controls.
It requires terrain, team assets and a bounded frame count and cannot be
combined with another team demo or a selected live controller.

`tests/stage_route.ps1` captures all four rosters at frames 50, 90, 130, 180
and 284. It checks supported movement, single-file separation, route use,
final formation positions, character samples and clean shutdown. All three
members must contribute visible pixels at the open start and final formation.
During single file, Big can completely obscure Amy in the shared follow
view; intermediate checks permit individual occlusion but require at least
two visible members. Character-aware framing remains unfinished.

Without `-AssetsPath`, the script generates all model/animation inputs and
requires no original assets. Original-character captures and local evidence
remain ignored under `build/route-check/`.
