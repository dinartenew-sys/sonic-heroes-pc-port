# Documentation index

Current verified status, gate count and next milestone:
[PROGRESS.md](../PROGRESS.md).
Checkpoint history and evidence: [STATUS.md](STATUS.md).
Agent handoff and current work: [HANDOFF_PORT.md](HANDOFF_PORT.md).

These documents describe implemented Windows diagnostics and their limits.
They do not establish a playable game or retail parity. Stage-route following
is not in this tree; it is preserved unverified on `wip/stage-route-20261125`
(PR #10) for porting by a stronger model.

## Status and workflow

- [STATUS.md](STATUS.md) — checkpoint history and evidence.
- [HANDOFF_PORT.md](HANDOFF_PORT.md) — current work, workspace boundaries and agent handoff.
- [GITHUB_CHECKPOINTS.md](GITHUB_CHECKPOINTS.md) — connector checkpoint workflow.

## Porting and platform

- [PORTABILITY_AUDIT.md](PORTABILITY_AUDIT.md) — platform/ABI boundaries.
- [MATRIX_PORT.md](MATRIX_PORT.md) — reconstructed matrix unit on Windows.
- [WINDOWS_HOST.md](WINDOWS_HOST.md) — host architecture and diagnostics.
- [WINDOWS_INPUT.md](WINDOWS_INPUT.md) — Windows input mapping.
- [INPUT_NORMALIZATION.md](INPUT_NORMALIZATION.md) — original PADClamp normalization.
- [CONTROLLER_PREVIEW.md](CONTROLLER_PREVIEW.md) — controller-driven previews.
- [DGVOODOO_HANDOFF.md](DGVOODOO_HANDOFF.md) — separation from the dgVoodoo2 co-op route.
- [NEXT_RUNTIME_READINESS.md](NEXT_RUNTIME_READINESS.md) — next runtime component audit.
- [RESOURCE_STREAM.md](RESOURCE_STREAM.md) — bounded resource streams.
- [REFERENCE_VALIDATION.md](REFERENCE_VALIDATION.md) — local reference input validation.

## Formats and previews

- [ARCHIVE_FORMAT.md](ARCHIVE_FORMAT.md) — ONE/PRS archives.
- [TEXTURE_FORMAT.md](TEXTURE_FORMAT.md) and [TEXTURE_REFERENCE.md](TEXTURE_REFERENCE.md) — TXD decoding and comparison.
- [MODEL_FORMAT.md](MODEL_FORMAT.md) and [MODEL_REFERENCE.md](MODEL_REFERENCE.md) — DFF models and comparison.
- [WORLD_FORMAT.md](WORLD_FORMAT.md) and [WORLD_REFERENCE.md](WORLD_REFERENCE.md) — portable world subset and comparison.
- [NATIVE_WORLD_FORMAT.md](NATIVE_WORLD_FORMAT.md), [NATIVE_WORLD_REFERENCE.md](NATIVE_WORLD_REFERENCE.md), [NATIVE_WORLD_EXTERNAL_ORACLE.md](NATIVE_WORLD_EXTERNAL_ORACLE.md) and [NATIVE_WORLD_READINESS.md](NATIVE_WORLD_READINESS.md) — native RG1 worlds.
- [SCENES.md](SCENES.md) — multiobject preview scenes.
- [IMAGE_POOL.md](IMAGE_POOL.md) — shared texture uploads.
- [CHARACTER_ANIMATION.md](CHARACTER_ANIMATION.md) — character model and animation playback.

## Collision

- [COLLISION_FORMAT.md](COLLISION_FORMAT.md) — `.cl` format and preview.
- [COLLISION_MATH.md](COLLISION_MATH.md) — reconstructed primitive arithmetic.
- [COLLISION_QUERY.md](COLLISION_QUERY.md) — host query policy.
- [COLLISION_PREVIEW.md](COLLISION_PREVIEW.md) — static collision preview.
- [COLLISION_READINESS.md](COLLISION_READINESS.md), [COLLISION_QUERY_READINESS.md](COLLISION_QUERY_READINESS.md) and [COLLISION_TREE_READINESS.md](COLLISION_TREE_READINESS.md) — source/portability boundaries.
- [COLLISION_REFERENCE.md](COLLISION_REFERENCE.md), [COLLISION_QUERY_REFERENCE.md](COLLISION_QUERY_REFERENCE.md) and [COLLISION_TREE_REFERENCE.md](COLLISION_TREE_REFERENCE.md) — independent comparisons.

## SET and task runtime

- [SET_LAYOUT.md](SET_LAYOUT.md) and [SET_REFERENCE.md](SET_REFERENCE.md) — SET layout and comparison.
- [SET_COMMUNICATION.md](SET_COMMUNICATION.md) and [SET_COMMUNICATION_REFERENCE.md](SET_COMMUNICATION_REFERENCE.md) — communication-list rebuild.
- [SET_RUNTIME_ADAPTATION.md](SET_RUNTIME_ADAPTATION.md), [SET_RUNTIME_DIAGNOSTIC.md](SET_RUNTIME_DIAGNOSTIC.md), [SET_RUNTIME_TEST_PLAN.md](SET_RUNTIME_TEST_PLAN.md) and [SET_RUNTIME_VERIFICATION_NOTES.md](SET_RUNTIME_VERIFICATION_NOTES.md) — native SET runtime.
- [STAGE_SET_LOADING.md](STAGE_SET_LOADING.md) — stage layout selection.
- [STAGE_GENERATOR.md](STAGE_GENERATOR.md) — stage object generator.
- [TASK_SERVICES.md](TASK_SERVICES.md), [TASK_RUNTIME_ADAPTATION.md](TASK_RUNTIME_ADAPTATION.md), [TASK_RUNTIME_TESTS.md](TASK_RUNTIME_TESTS.md), [TASK_RUNTIME_READINESS.md](TASK_RUNTIME_READINESS.md) and [TASK_DIAGNOSTIC.md](TASK_DIAGNOSTIC.md) — native task lifecycle and diagnostics.

## Stage and gameplay diagnostics

- [STAGE_TEAM.md](STAGE_TEAM.md) — team controls, formations, handoffs and role actions.
- [STAGE_FOLLOW.md](STAGE_FOLLOW.md) — companion traversal and jump following.
- [STAGE_BODY.md](STAGE_BODY.md) — body sweep, walls and ceilings.
- [STAGE_SURFACES.md](STAGE_SURFACES.md) — static support/body attribute filters, contact metadata and rendered fixtures.
- [STAGE_SPRINGS.md](STAGE_SPRINGS.md) — directional spring launches.
- [STAGE_RINGS.md](STAGE_RINGS.md) — stationary ring pickups.
- [STAGE_SWITCHES.md](STAGE_SWITCHES.md) — switch plates and group activation.
- [STAGE_ASSET_AUDIT.md](STAGE_ASSET_AUDIT.md) — Seaside Hill resource audit.
- [CAMERA_SLOT_ADAPTATION.md](CAMERA_SLOT_ADAPTATION.md) — camera-slot math and follow-rig limits.

See the [project README](../README.md) for build commands and the
[gate backlog](https://github.com/dinartenew-sys/sonic-heroes-pc-port/issues)
for remaining work.
