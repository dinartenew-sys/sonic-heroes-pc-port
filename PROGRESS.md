# Sonic Heroes Windows port progress

Updated 23 November 2026. Current tested checkpoint: **0.22**.

**Overall stage: working foundations and static previews. The port does not
boot into playable Sonic Heroes yet. Most gameplay integration is still ahead.**

**Verified delivery gates: 8 of 20 — 40%**

`████████░░░░░░░░░░░░ 40%`

**Gate 9 in progress.** The Windows stage session now selects an action-stage
prefix and team, loads the base and team SET records, records the stage-owned
leader history, advances the native task tree, renders through D3D11 WARP and
checks object retirement and teardown. The authored generator creates the two
supported diagnostic object classes during the stage frame loop. This remains a
native diagnostic stage session, not a playable game.

The bar counts completed gates in the checklist below. Each gate counts once,
although their size and difficulty vary greatly. It is a checklist percentage;
the port is still at the foundations stage and does not boot into gameplay.

Win32 Release, Debug and Release AddressSanitizer each pass **43 automated test
groups**. These include 134 generator checks, 2,211 task lifecycle checks, 456
end-to-end task diagnostic checks and the stage-host integration checks. Test
counts are evidence for individual gates. A whole-game effort estimate or
finish date is not reliable yet.

The 23 November verification reran all 43 groups in each configuration. Direct
task-runtime runs again passed 2,211 checks with zero failures. The production
task diagnostic completed its 32-cycle run with 29 real native allocations and
29 matching frees, zero outstanding storage and real Windows QPC samples. The
hard-cap-256 teardown, allocation rollback, stale handles, nested depth/work
limits and protected diagnostic output checks remain covered. This recheck does
not add a delivery gate.

The latest rerun rebuilt the x86 Release AddressSanitizer tree and passed all 43
groups with `ASAN_OPTIONS=alloc_dealloc_mismatch=1`; the sanitizer runtime loaded
without diagnostics. Gate 9 remains unchecked because the host still has no
verified animation decoder, skin influence/bind-matrix contract or deformation
render path.

The same checkpoint traced the Gate 9 inputs against the pinned reconstruction.
The RenderWare animation decoder body remains unreconstructed, and the current
host model and renderer carry no skin influences, bind matrices or animation
pose. The available ANM and skin observations therefore remain design evidence
only. Gate 9 stays unchecked until a bounded parser, deformation contract and
stage render path are integrated and verified.

## What works now

| Area | Verified progress |
| --- | --- |
| Windows graphics | Native 32-bit Windows host and Direct3D 11 rendering; software and RTX 5080 rendering have been exercised. |
| Original files | Bounded archive extraction and readers for supported textures, static models, world geometry and object layouts. |
| Static level previews | Selected original Seaside Hill resources render together with textures and a movable preview camera. |
| Collision groundwork | Collision files decode and display; original segment/triangle arithmetic and point-to-cell lookup run on Windows. |
| Controllers | Real Windows controller reads and original stick/trigger normalization; optional preview controls pass automated camera/render tests. A hands-on navigation trial is still pending. |
| Object communication | The original communication-list rebuild runs and matches an independent comparison across seven Seaside layouts. It now also joins the explicit Sample2 lifecycle diagnostic. |
| Task lifecycle | Native task creation, five callback passes, flags, deferred deletion and cleanup run with real Windows memory and timing services. Authored task tests pass in Release, Debug and AddressSanitizer builds; player/enemy classes and the action loop remain separate work. |
| First object behavior | The generator creates System1 and Sample2 through the native task system. Both run in their creation frame and can request deferred deletion. Moving leaders, leaving range, restoring inactive slots and allocation retry have regression tests. |
| Stage object loading | A stage prefix, team index and mode select the SET files. The loader preserves file order, compacts eligible slots and copies each referenced settings payload. Across 60 stage prefixes, 151 selections matched the original import loop. |
| Stage task frame loop | A native 32-bit Windows stage session owns the leader history, advances task execution, activates the authored generator, renders with D3D11 WARP and validates bounded shutdown. The integration test covers two- and five-frame runs, deferred retirement and protected output paths. |

These are tested building blocks. Static models are not animated playable
characters, and a level preview is not a running stage.

## What is left

| Remaining area | Current state and next requirement |
| --- | --- |
| Game runtime integration | The task foundation and first Sample2 object work; player/enemy classes and the action loop still need integration. |
| Object loading and behavior | The stage session now owns leader history, advances the task tree and verifies authored-object retirement. Other requested object classes and gameplay behavior still need implementation. |
| Playable teams | Player movement, formations, character animation and the gameplay camera are not integrated. |
| Gameplay collision | Data and selected queries work; full traversal, surface behavior and player/object collision response remain. |
| Game startup and stage flow | Menus, integrated stage loading, checkpoints, deaths, goals, results and progression are not running in this port. |
| Other game systems | Audio, saving, cutscenes and the rest of the original runtime need host implementations and integration. |
| Complete game coverage | All content, graphics/control options, performance, packaging and end-to-end compatibility testing remain after the first playable stage. |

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
- [ ] 9. Animated and skinned characters.
- [ ] 10. Playable teams, formations and movement.
- [ ] 11. Gameplay camera.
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

1. Integrate animated characters and gameplay physics into the verified stage
   frame loop.
2. Reach a first controllable stage, then verify checkpoints, completion and
   progression.
3. Expand to the remaining game content and complete compatibility and release
   testing.

The next checkpoint is complete only when its stated behavior has been tested.
This page will be updated with each saved checkpoint, including what newly
works and what remains unverified.

## Project boundaries

This page tracks the **separate native Windows port**. The existing story co-op
mod is a different project; its working gameplay is not counted as port progress.
Original game files and generated captures remain local.

For detailed technical evidence and earlier milestones, see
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
