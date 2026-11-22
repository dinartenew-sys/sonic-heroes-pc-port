# Sonic Heroes Windows port progress

Updated 22 November 2026. Current tested checkpoint: **0.16**.

**Overall stage: working foundations and static previews. The port does not
boot into playable Sonic Heroes yet. Most gameplay integration is still ahead.**

The current build passes **34 automated test groups**. Those checks verify
specific components; they do not measure a percentage of the finished game.
There is no reliable overall completion percentage or finish date yet.

## What works now

| Area | Verified progress |
| --- | --- |
| Windows graphics | Native 32-bit Windows host and Direct3D 11 rendering; software and RTX 5080 rendering have been exercised. |
| Original files | Bounded archive extraction and readers for supported textures, static models, world geometry and object layouts. |
| Static level previews | Selected original Seaside Hill resources render together with textures and a movable preview camera. |
| Collision groundwork | Collision files decode and display; original segment/triangle arithmetic and point-to-cell lookup run on Windows. |
| Controllers | Real Windows controller reads and original stick/trigger normalization; optional preview controls pass automated camera/render tests. A hands-on navigation trial is still pending. |
| Object communication | The original communication-list rebuild runs and matches an independent comparison across seven Seaside layouts. It does not create or run game objects. |

These are tested building blocks. Static models are not animated playable
characters, and a level preview is not a running stage.

## What is left

| Remaining area | Current state and next requirement |
| --- | --- |
| Game runtime and task system | Next major step: run and manage game objects with Windows-compatible layout, memory, timing and lifecycle behavior. |
| Object loading and behavior | Communication lists are working; activation, central object creation, interactions and enemy behavior still need implementation and integration. |
| Playable teams | Player movement, formations, character animation and the gameplay camera are not integrated. |
| Gameplay collision | Data and selected queries work; full traversal, surface behavior and player/object collision response remain. |
| Game startup and stage flow | Menus, integrated stage loading, checkpoints, deaths, goals, results and progression are not running in this port. |
| Other game systems | Audio, saving, cutscenes and the rest of the original runtime need host implementations and integration. |
| Complete game coverage | All content, graphics/control options, performance, packaging and end-to-end compatibility testing remain after the first playable stage. |

Some central object-creation routines have not been found as completed source
in the pinned reconstruction. Other code assumes GameCube memory and C++ layout.
Those are substantial remaining tasks and make a whole-game estimate uncertain.

## Next milestones

1. Establish the native Windows task/object lifecycle and timing boundary.
2. Connect real object loading, behavior, animated characters and gameplay
   physics into a running scene.
3. Reach a first controllable stage, then verify checkpoints, completion and
   progression.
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
[the milestone history](docs/STATUS.md). Current controller-preview behavior
and testing are described in [controller previews](docs/CONTROLLER_PREVIEW.md).
