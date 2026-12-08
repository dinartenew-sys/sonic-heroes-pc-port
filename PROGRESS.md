# Sonic Heroes Windows port progress

Updated 8 December 2026. This page is the plain-language status. The full dated
history is in [the detailed progress log](docs/PROGRESS_LOG.md) and in git.

**11 of 20 delivery gates verified (55%)**

`███████████░░░░░░░░░ 55%`

The bar counts checked gates; it is not a share of the work done. Gates are not
equal in size: gates 1-11 are foundations, gates 12-20 include enemies, menus,
audio, saving, cutscenes and acceptance. The last completed gate is gate 11
(gameplay camera); the feature checkpoint remains **0.44**.

## Current priority: Seaside Hill playable to the goal

Decided 5 December: the next milestone is one stage, Seaside Hill with Team
Sonic, playable from the start to the goal ring. This comes before the remaining
exact-collision work. Simplifications are allowed if each one is labelled. The
milestone touches gates 12, 13, 14 and 16 but checks none of them on its own;
the 20-gate checklist and its denominator are unchanged.

Seaside Hill's Team Sonic layout (`_PB`, `_DB`, `_P1`; local inventory from
`scripts/inventory_stage_objects.py`) has 1063 placements of 37 object types.
Already running: springs (33), stationary rings (84) and, since 5 December,
the collision engine as the default stage path (team members push each other;
`--no-ccl-engine` turns it off). Needed for the goal, in order:
1. Done: the collision engine as the default stage path (ADR-0001 phase 3).
2. Done: goal ring (object 0x1B) as a SET task, stage start at the original
   start locator, and a host clear state (input frozen, rings recorded). The
   original results screen is not running.
3. Done: checkpoint posts (object 0x0E), death on the stage's death surfaces
   (`s01_xx.cl`, opt-in `--team-death`) or by falling into the void, and
   restart at the latest post or the start with the ring count reset. No death
   animation, lives or fade.
4. **In progress:** the objects the route depends on. Done: jump panels
   (object 0x0F, 11 placements) as a SET task that launches a member through
   the spring launch path; cannons (object 0x10, 4 placements) that catch the
   team, aim the barrel and fire each member straight along it for the
   formation's no-control time, then under walking gravity (host policy, as
   for springs; the player's cannon flight code is unread); item balloons
   (object 0x19, 15 placements) that burst on touch, bounce the member up and
   add ring items to the count (other items are recorded only); form gates
   (object 0x26, 6 placements) that make the matching member leader when the
   leader passes through; breakable walls (`s01_koware`, object 0x104, 39
   placements) that break when the leader's speed dash or power strike reaches
   them; dash panels (object 0x0B, 66 placements) that send
   a member along the ground at the panel speed for its no-control time;
   dash rings (object 0x0C, 23 placements) that launch a member straight
   through the ring for its no-control time, then drop its drift and let it
   fall (host policy); item boxes (object 0x18, 26 placements) that
   open on touch and add ring items to the count (other items are recorded
   only); signals (object 0x25, 22 placements) that bob in place; collision
   volumes
   (object 0x50, 28 placements) that add their record to the collision
   engine each frame (4 pitched or rolled volumes are not modelled). Walls,
   solid item boxes and signals are solid: unrotated walls and boxes through
   the collision engine, rotated walls and signals through a labelled host
   push-out approximation (the engine has no turned or tilted boxes yet).
   Moving ruins (object 0x105, 55 placements) rise to their placement once
   a trigger (object 0x108, 12 placements) of their group is touched, or
   sink to it when placed below their start height (source state 4), and
   then stand as solids (no sway; a ruin whose group has no trigger never
   stands, as in the source).
5. **In progress:** enemies on the route. Done: Egg Pawns (object 0x1510,
   47 placements) and searchers (object 0x1500, 21 placements) as SET
   tasks that the leader's speed dash or power strike defeats on contact,
   adding the source score (pawn 200 or 400, searcher 100 or 200). Any
   other touch hurts the team (host policy): it loses every ring, the
   member is knocked back and the team is protected for 120 frames; with
   no rings the touch is a death. Enemies do not move, attack or take
   several hits; the hit sphere, knock-back and protection are host
   choices, and lost rings are not scattered.
6. **In progress:** the route check. A host route probe
   (`HeroesRouteProbe`, a diagnostic, not the authored route) steers the
   team at each checkpoint post in turn through breadcrumbs (route objects
   on the cheapest chain between posts) and jumps, attacks walls or flies
   with Tails when stalled. The team now gets from the start through post 0
   to post 1 (x -4509, z -6922) with no deaths. That needed host speed
   carry, slope launches and ramp runs, one-sided walls, the triple spring
   (object 0x0002), spring flights that slide along walls and fly straight
   during their no-control time, followers set down beside the leader after
   a flight or a death-surface crossing, dash attacks that count when a wall
   ends them, and jump panel arcs that last their jump time (labelled host
   policies). Beyond post 1, the cannon at z -10940 throws the team over
   the water; the rising ruins carry it over the second gap, a dash ring
   over the quarter pipe, and the shore loop leads east to x -1715. Tails
   then flies onto a ruin pillar and on to the jump panels (host flight
   stride 2.0 a tick, a host choice), which throw the team to post 2
   (x -130, z -16150). From post 2, wall springs and a spring feed two dash
   rings onto the ledge; the team drops past the sinking ruins to the lower
   path, and Tails leads into the cannon at z -17967 (the only aim towards
   the ring line), flies from under an overhang to the ring line, and dash
   rings carry the team to post 3 (x 900, z -20605). Host choices on the way:
   a 180-tick flight budget, a ceiling that ends a launch's control lock, and
   dash ring flights that drop their drift when control returns. From the
   start to post 3: no deaths. **Next:** from post 3 to the goal ring.
Decoration and sound-only types (lights, lens flare, seagulls, waves, hint
rings) come last. 17 of the 37 types (springs among them) have no register
record in the reconstruction's stage modules, so their classes must be found
first.

## Gate 12 (collision response and surface behavior)

Gate 12 stays unchecked until all of it is integrated and verified. Results are
synthetic, against the real `main.dol` code in a Gekko interpreter; not retail
parity.

Done: shape tests, pair responses, hit damage, rotated partners, moving
platforms, surface materials and SET object ownership; an opt-in pair engine
(`port::ccl_engine`) for the six pair loops of `fn_800215A8` with most handlers
modelled; a shadow adapter and per-frame write-back with real player ids, on
by default in stage sessions with terrain (ADR-0001 phases 1-3). With real ids, 2564 random, authored-record, team and
damage scenes replay through the interpreter with 0 mismatches. Details are in
[the progress log](docs/PROGRESS_LOG.md).

Deferred behind the Seaside Hill milestone: kind-1 records against team bodies,
3 skipped golden scenes and float ties, water, tilted records, per-character
shapes, the open team-mode triggers (notes in `docs/COLLISION_SHAPES.md`) and
retail parity.

## Latest verified checks

- 8 December (post 2 to post 3): full CTest 94/94 in each of Win32 Release,
  Win32 Debug, Win32 Release AddressSanitizer and x64 Release, with new
  synthetic checks for sinking ruins and dash ring drift. The route probe on
  original Seaside Hill files reaches post 0 (2518 frames), post 1 (5285),
  post 2 (8096) and post 3 (4081) with no deaths or hurts. The 600-frame
  host stage run is unchanged.
- 6 December (ruin pillar gap): full CTest 94/94 in each of Win32 Release,
  Win32 Debug, Win32 Release AddressSanitizer and x64 Release, with a new
  synthetic flight stride check. The route probe on original Seaside Hill
  files reaches post 0 (2530 frames), post 1 (5215) and post 2 (8623) with
  no deaths or hurts. The 600-frame host stage run is unchanged.
- 5 December (moving ruins): full CTest 94/94 in each of Win32 Release,
  Win32 Debug, Win32 Release AddressSanitizer and x64 Release. The ruin
  test passes 265 synthetic checks (rise rule, boxes, trigger, SET task).
  The route probe on original Seaside Hill files reaches post 0 (2539
  frames) and post 1 (5573 frames) with no deaths or hurts; from post 1 it
  gets to x -1715, z -16156 (frame 8200) with no deaths. The 600-frame host
  stage run is unchanged.
- 5 December (cannon crossing): full CTest 93/93 in each of Win32
  Release, Win32 Debug, Win32 Release AddressSanitizer and x64 Release. The
  route probe on original Seaside Hill files still reaches post 0 (2527
  frames) and post 1 (5219 frames) with no deaths; from post 1 the cannon
  throws the team to the far shore (landing at z -11830, frame 1030) and the
  first death is at the next gap (z -12780). The 600-frame host stage run
  is unchanged. New synthetic checks: straight cannon flight then walking
  gravity, and straight spring flight with solids present. Earlier: wall
  normal, breadcrumb chain and objects, carried landing, rescue, attack flag.

- 5 December (enemy damage): full CTest 92/92 in each of Win32 Release,
  Win32 Debug, Win32 Release AddressSanitizer and x64 Release. The enemy
  test passes 112 synthetic checks; a synthetic session loses ten rings to
  a pawn, is knocked back and protected, and dies to a pawn with no rings
  (8 new session checks). No enemy is in range of the Seaside Hill start.
- 5 December (enemies): full CTest 92/92 in each of Win32 Release, Win32
  Debug, Win32 Release AddressSanitizer and x64 Release. The enemy test
  passes 109 synthetic checks (settings clamps, scores, attack defeat,
  touch count, SET task for both ids). No enemy is in range of the Seaside
  Hill start, so no defeat on original terrain has been exercised.
- 5 December (solid walls, boxes and signals): full CTest 91/91 in each of
  Win32 Release, Win32 Debug, Win32 Release AddressSanitizer and x64
  Release. The solids test passes 28 synthetic checks (records, push-out
  from turned boxes and capsules, a wall still breaking after the push). No
  wall, box or signal is in range of the Seaside Hill start.
- 5 December (collision volumes): full CTest 90/90 in each of Win32
  Release, Win32 Debug, Win32 Release AddressSanitizer and x64 Release. The
  volume test passes 77 synthetic checks (settings, template choice, engine
  record, push-out, SET task). No Seaside Hill volume is in range of the
  start, so no contact on original terrain has been exercised.
- 5 December (signals): full CTest 89/89 in each of Win32 Release, Win32
  Debug, Win32 Release AddressSanitizer and x64 Release. The signal test
  passes 84 synthetic checks (kind, bob, capsule placement, SET task). No
  Seaside Hill signal is in range of the start.
- 5 December (item boxes): full CTest 88/88 in each of Win32 Release,
  Win32 Debug, Win32 Release AddressSanitizer and x64 Release. The item box
  test passes 112 synthetic checks (item clamp, sphere contact, opening, ring
  credit, SET task). No Seaside Hill box is in range of the start, so no
  opening on original terrain has been exercised.
- 5 December (dash rings): full CTest 87/87 in each of Win32 Release,
  Win32 Debug, Win32 Release AddressSanitizer and x64 Release. The dash ring
  test passes 84 synthetic checks (settings clamp, cylinder trigger, launch
  direction and pitch, wait, team ring launch, SET task). All 23 Seaside Hill
  rings decode; none is in range of the start, so no launch on original
  terrain has been exercised.
- 5 December (dash panels): full CTest 86/86 in each of Win32 Release,
  Win32 Debug, Win32 Release AddressSanitizer and x64 Release. The dash panel
  test passes 87 synthetic checks (settings clamp, box, dash direction, wait,
  team ground dash, SET task). All 66 Seaside Hill panels decode; the real
  stage run creates the two nearest (z 1980), but no scripted run reaches
  them, so no dash on original terrain has been exercised.
- 5 December (breakable walls): full CTest 85/85 in each of Win32 Release,
  Win32 Debug, Win32 Release AddressSanitizer and x64 Release. The wall test
  passes 343 synthetic checks (swept attack contact on the rotated box,
  earliest contact, 80-frame end timer, SET task, score, placement end). No
  wall is in range of the idle Seaside Hill start, so no break on original
  terrain has been exercised.
- 5 December (form gates): full CTest 84/84 in each of Win32 Release,
  Win32 Debug, Win32 Release AddressSanitizer and x64 Release. The form gate
  test passes 93 synthetic checks (settings, kind-to-member map, swept trigger
  box, re-arming, SET task, team leader change). The Seaside Hill run reports
  no gate in range of the idle start, so no pass on original terrain has been
  exercised.
- 5 December (item balloons): full CTest 83/83 in each of Win32 Release,
  Win32 Debug, Win32 Release AddressSanitizer and x64 Release. The balloon test
  passes 92 synthetic checks (settings, item table, swept contact, burst, ring
  credit, bounce, placement end). All 15 Seaside Hill balloons decode; none is
  near the start, so no burst on original terrain has been exercised.
- 5 December (cannons): full CTest 82/82 in each of Win32 Release,
  Win32 Debug, Win32 Release AddressSanitizer and x64 Release. The cannon test
  passes 230 synthetic checks (settings, barrel aim, catch, fire order, SET
  task, team hold and cannonball flight). All four Seaside Hill cannons are far
  from the start, so no cannon on original terrain has been exercised.
- 5 December (jump panels): full CTest 81/81 in each of Win32 Release,
  Win32 Debug, Win32 Release AddressSanitizer and x64 Release. The jump panel
  test passes 75 synthetic checks (box, launch direction, 4-frame wait, SET
  task). All 11 Seaside Hill panel settings fit the model's limits; none is in
  range at the start, so no launch on original terrain has been exercised.
- 5 December (checkpoints, death and restart): full CTest 80/80 in each of
  Win32 Release, Win32 Debug, Win32 Release AddressSanitizer and x64 Release.
  Checkpoint test 107 synthetic checks; a synthetic session passes a post, dies
  on a death wall and restarts at the post (9 checks). Seaside Hill loads its 48
  death polygons; no death or post pass on original terrain has been exercised.
- 5 December (goal ring and clear state): full CTest 79/79 in each of Win32
  Release, Win32 Debug, Win32 Release AddressSanitizer and x64 Release. The new
  goal test passes 118 synthetic checks; the asset-backed stage-team run
  (Seaside Hill files, local only) passes 23 checks. Nobody has yet travelled
  from the Seaside Hill start to its goal ring in the port.
- 5 December (engine on by default): full CTest 78/78 in the same four
  configurations; the role-action render test asserts the engine ran every
  frame.
- 5 December (authored records and damage): the shadow/write-back test passes
  45 synthetic checks; the real-id interpreter replay of 2564 scenes shows 0
  mismatches (id-0 replay: 26 position differences from its history stand-in).
- 4 December: `upstream/` re-pinned to `c1a87472d74ce6a82051d9340e4c4f1e32276c53`
  (Jovinull/sonicheroes PR #694); `fetch-upstream.ps1` and `verify-reference.ps1`
  pass (102 hashes, 18/18 reference inputs). Only `config/G9SE8P/symbols.txt`
  changed among the pinned files.
## What works now

| Area | Verified progress |
| --- | --- |
| Windows graphics | Native 32-bit Windows host and Direct3D 11 rendering; software and RTX 5080 rendering have been exercised. |
| Original files | Bounded archive extraction and readers for supported textures, static models, world geometry and object layouts. |
| Static level previews | Selected original Seaside Hill resources render together with textures and a movable preview camera. |
| Animated characters | The stage host renders all twelve original story characters with their idle, movement and jump clips. Omega animates through 44 rigid mesh parts attached to its skeleton. |
| Story team movement | Keyboard or XInput controls one leader at a time. Handoffs keep every member's position, support and momentum and start a six-tick formation transition; companions jump near the leader's takeoff point and land along the actual swept path. All four rosters crossed an authored two-gap course, completed a short original-terrain route and ran movement and action demos with animation and rendering checks. Formation changes work in midair. |
| Role-action groundwork | B starts a speed dash, timed power strike or limited flight. An explicit roster table dispatches all twelve characters to their own action clips, with per-member fallback for missing optional clips. The power strike can break one host-authored target. Enemy damage and original ability semantics remain open. |
| Collision groundwork | Original foot queries place each member on its floor. A host sphere sweep handles static wall sliding and ceiling stops, including dash and flight interruption. |
| Controllers | Real Windows controller reads and original stick/trigger normalization; optional preview controls pass automated camera/render tests. A hands-on navigation trial is still pending. |
| Object communication | The original communication-list rebuild runs and matches an independent comparison across seven Seaside layouts. It now also joins the explicit Sample2 lifecycle diagnostic. |
| Task lifecycle | Native task creation, five callback passes, flags, deferred deletion and cleanup run with real Windows memory and timing services. Authored task tests pass in Release, Debug and AddressSanitizer builds; player/enemy classes and the action loop remain separate work. |
| First object behavior | The generator creates System1 and Sample2 through the native task system. Both run in their creation frame and can request deferred deletion. Moving leaders, leaving range, restoring inactive slots and allocation retry have regression tests. |
| Spring interactions | Springs wait for their group when present, activate at any orientation, launch individual members along their axis and visibly deform. Source power/cooldown values join host contact and control policies; ballistic travel, narrow-platform landings, wall/ceiling stops and task cleanup are tested. |
| Ring pickups | Stationary rings wait for their group when present, use their serialized arrangements, disappear on collection and update a visible team count capped at 999. Collection bits survive range unloading; exhausted tasks retire and free their work. |
| Switch interactions | All three members can operate alternate, touch, once and interlock plates. Ordered group queries include unloaded placement work; references and grouped ring/spring activation are tested. Contact and graphics are authored. |
| Stage object loading | A stage prefix, team index and mode select the SET files. The loader preserves file order, compacts eligible slots and copies each referenced settings payload. Across 60 stage prefixes, 151 selections matched the original import loop. |
| Stage task frame loop | A native 32-bit Windows stage session owns the leader history, advances task execution, activates the authored generator, renders with D3D11 WARP and validates bounded shutdown. The integration test covers two- and five-frame runs, deferred retirement and protected output paths. |
| Camera integration | The opt-in follow mode binds camera-slot smoothing to the active leader and renders characters and collision terrain through one stage-space view. Stage-authored camera resources remain open. |

## What is left

| Remaining area | Current state and next requirement |
| --- | --- |
| Game runtime integration | The task foundation and first Sample2 object work; player/enemy classes and the action loop still need integration. |
| Object loading and behavior | The stage session runs switches, grouped directional springs and stationary ring pickups. Moving rings/parents, original graphics/sound and other interactive object classes remain unfinished. |
| Playable teams and camera | Gate 10 checked: four rosters, three formation families, position-preserving handoffs with a six-tick transition, a focus-blended follow camera, per-character action dispatch and terrain movement are verified. Host form gates set the leader on Seaside Hill; character-specific combat, enemy reactions and the original form gate collision and effects remain under gates 13, 14 and 19. |
| Gameplay collision | Feet support slopes and swept landings; a common sphere handles terrain and authored translating solids. Platform carry, spring impacts, surface masks and bounded local overlap recovery are tested. Rotating solids, character-specific shapes, material responses and crush damage remain open. |
| Game startup and stage flow | Stage sessions start at the original start locator; checkpoint posts record a restart point; a death restarts the team there; touching the goal ring sets a host clear state. Menus, lives, the original death and results sequences and progression are not running. |
| Other game systems | Audio, saving, cutscenes and the rest of the original runtime need host implementations and integration. |
| Complete game coverage | All content, graphics/control options, performance, packaging and end-to-end compatibility testing remain after the first playable stage. |

The remaining gates are tracked as GitHub issues
[#1-#9](https://github.com/dinartenew-sys/sonic-heroes-pc-port/issues);
#1 (gate 12) is pinned as the next work item.

Some central object-creation routines have not been found as completed source
in the pinned reconstruction. Other code assumes GameCube memory and C++ layout.
Those are substantial remaining tasks and make a whole-game estimate uncertain.

## Delivery gate checklist

Only integrated, verified gates are checked. Partial work stays unchecked.

- [x] 1. Windows build and DX11 diagnostic rendering.
- [x] 2. Archive extraction and supported static-asset readers.
- [x] 3. Textured static level previews.
- [x] 4. Collision files, primitive queries and cell lookup.
- [x] 5. Controller reads, normalization and automated preview-control tests.
- [x] 6. Original object communication-list rebuilding.
- [x] 7. Native task lifecycle, allocation and timing boundary.
- [x] 8. Object activation and creation in running stages.
- [x] 9. Animated and skinned characters.
- [x] 10. Playable teams, formations and movement.
- [x] 11. Gameplay camera.
- [ ] 12. Player/object collision response and surface behavior.
- [ ] 13. Interactive stage objects and gimmicks.
- [ ] 14. Enemies and combat.
- [ ] 15. Game startup, menus and stage entry.
- [ ] 16. Checkpoints, deaths, goals, results and stage progression.
- [ ] 17. Audio integration.
- [ ] 18. Saving and loading game progress.
- [ ] 19. Remaining game content and cutscenes integrated.
- [ ] 20. Settings, performance, packaging and full-game compatibility acceptance.

The checklist is a fixed roadmap, not an effort-weighted estimate. A checkpoint
may improve an unfinished gate without increasing the percentage. Scope changes
must be explained rather than silently changing the denominator.

## Next milestones

1. Seaside Hill playable to the goal with Team Sonic (list above).
2. Then finish the deferred gate 12 items and widen objects and enemies to
   other stages (gates 12-14).
3. Original ability semantics, then game startup, checkpoints, completion
   and progression.
4. Expand to the remaining game content and complete compatibility and release
   testing.

The next checkpoint is complete only when its stated behavior has been tested.
This page will be updated with each saved checkpoint, including what newly
works and what remains unverified.

## Project boundaries

This page tracks the **separate native Windows port**. The existing story co-op
mod is a different project; its working gameplay is not counted as port progress.
Original game files and generated captures remain local.

For detailed technical evidence and earlier milestones, see
[the detailed progress log](docs/PROGRESS_LOG.md) and
[the milestone history](docs/STATUS.md). Current controller-preview behavior
and testing are described in [controller previews](docs/CONTROLLER_PREVIEW.md).
The new foundation and its limits are documented in
[the task adaptation](docs/TASK_RUNTIME_ADAPTATION.md) and
[the executable diagnostic](docs/TASK_DIAGNOSTIC.md).

The first SET-associated object path and its execution limits are documented in
[object integration](docs/SET_RUNTIME_ADAPTATION.md) and
[its executable diagnostic](docs/SET_RUNTIME_DIAGNOSTIC.md).

The stage file selection and record comparison are documented in
[stage SET loading](docs/STAGE_SET_LOADING.md). For the automatic activation
checks and their reproduction commands, see [stage object generation](docs/STAGE_GENERATOR.md).
The source-backed camera math and its host-only limits are recorded in
[camera-slot adaptation](docs/CAMERA_SLOT_ADAPTATION.md).
