# Paused continuation checkpoint: 29 November 2026

**Historical snapshot at commit `6a0b6d5`.** Subsequent commits implemented
the surface draft. Read current PROGRESS.md and STAGE_SURFACES.md before using
the unfinished-work list below; do not reapply the old draft to current code.

Repository: private `dinartenew-sys/sonic-heroes-pc-port`.
Workspace: `C:\Users\dinar\SonicHeroesPCPort`.
Checkpoint branch: `codex/collision-surface-groundwork`.
Base commit: `d3494ae0e7dc0eae174684843c514975be6e5437`.

The user asked to save the current work to GitHub and continue in a new chat.
The development goal is paused. This is a work-in-progress save, not a release,
a verified surface implementation, or a completed gate. The last completed
feature checkpoint is 0.44; the fixed checklist remains **11/20 (55%)**.

## Goal to resume

Implement and verify the next unchecked delivery gate: **12, player/object
collision response and surface behavior**, tracked in
[issue #1](https://github.com/dinartenew-sys/sonic-heroes-pc-port/issues/1).
It includes moving platforms and relative carry, solid gameplay objects,
character-specific collision shapes, surface behavior and object/player
response. Validate applicable host execution and rendering in Win32 Release,
Debug, Release AddressSanitizer and x64 Release. Keep partial work unchecked.
Update PROGRESS.md at each saved checkpoint and publish reviewed source/docs
to the private repository. Do not reinterpret a narrow surface predicate test
as completion of this whole gate.

## Newly verified baseline

The old task-system handoff is already implemented in commits `41b5ece` and
`2831b9c`. Read-only audits found no additional lifecycle/service defect in that
scope. Existing checks cover exact-budget destruction, partially completed
restart, depth-256 teardown, failure cleanup, reentry and final clock faults.

On 29 November each of Win32 Release, Debug, Release ASan and x64 Release
rebuilt `task_runtime_tests`, `task_services_tests`, `HeroesTaskInspect` and
`HeroesPortHost` and passed these five CTest groups:

- `windows_task_services_execution`: real CRT allocation and QPC, zero failures.
- `native_task_runtime_execution`: 2,240 checks.
- `native_task_cli_execution`: 456 checks.
- `stage_host_integration`: 22 checks.
- `d3d11_headless_render`: WARP cube render/readback, 128x128, two frames,
  3,283 colored pixels and 3,879 changed pixels.

The ASan executable was verified as x86 with sanitizer and real host imports;
these runs emitted no sanitizer diagnostic. Evidence is local/ignored:
`build/task-recheck-20261129/summary.json`, per-configuration build/CTest logs,
and `asan-pe-evidence.txt`. These checks preceded the draft header edits.
They do not verify this draft or replace the full regression/render matrix.
The older 64/64 full-suite result in PROGRESS.md belongs to checkpoint 0.44.

## Saved draft and exact next edits

- `host/include/port/stage_surface.hpp` defines proposed `AcceptSupport`
  (`attribute & 0x8002` must be zero), `AcceptBody` (`attribute & 0x8000` must
  be zero), and raw `Surface {attribute, group, normal}` metadata. Normal is
  intended to be geometric, not the serialized stored normal.
- `host/include/port/stage_ground.hpp` includes that header and declares
  `Ground::Describe`. **Describe has no definition.** The interrupted patch
  also mistakenly put the second `surface` member on `Obstruction`; move it
  to `Support`. `Contact` already has a default-initialized member. No caller
  propagates or reports the new metadata yet; default values are not evidence.
- `upstream.lock.json` pins five additional public source files.
- `docs/STAGE_SURFACES.md` records the source evidence, limits and planned
  policy. It describes planned behavior, not executed behavior.
- No new ground/body tests, fixture options or render harness were saved.
  No `stage_ground.cpp`, `stage_body.cpp`, `stage_team.cpp`, `windows_host.cpp`
  or CMake runtime integration has been made for the surface plan.

First fix the draft header placement, implement `Ground::Describe` with
validated polygon IDs and a unit geometric normal, propagate selected support
metadata, and apply the two distinct masks in their intended query paths.
Keep raw attributes/groups unsigned and avoid inventing named materials.

Required tests: rejected upper floors must not hide lower valid support;
both support probe and swept support must filter; metadata must preserve high
attribute/group bits and use geometric winding despite an incorrect stored
normal; body walls/ceilings with `0x8000` must be skipped while `0x2` still
blocks; unrelated bits must not change response. Keep primitive geometry,
camera obstruction and target visibility queries unfiltered by this policy.
Exercise normal team movement, airborne clearing and support metadata in the
real host report, then render and inspect authored fixtures.

A proposed render harness would extend `tests/collision_tests.cpp` with a
room whose walls/ceiling carry `0x8000` and whose valid floor carries
`0x40000000`, group `0x8123`; a second fixture would overlay excluded floors
at y=15 (`0x2`) and y=25 (`0x8000`) over valid support at y=5. Compare with
the existing action demo at dash/flight/landing snapshots. Excluded geometry
is still rendered and can obscure characters, so validate visibility and
camera setup rather than weakening pixel checks. This is a plan only.

## Evidence boundaries

`fn_800574AC` rejects `0x8000` and `0x2` for a specific static stage probe
callback, used for floor and ceiling by `fn_800572EC`. The separate object
probe uses `fn_80056C50`, which accepts `0x2`; that bit is not globally
non-solid. `fn_800E55EC` and `fn_800E59D0` reject `0x8000`, but their exact
player/body callers remain unestablished. Adopting these masks in the host
continuous solvers is an explicit adaptation. There is no verified ice/friction
mapping or character collision-radius table in this audit. Effect radii and
hypothesized rail friction must not be substituted for player body evidence.

## Dynamic collision integration after this slice

`Session::Tick` currently moves the team before running SET tasks. Moving
solids need coherent previous/current transforms before team collision, with
stable support identities separate from immutable terrain polygon IDs.
Both `Team::MoveBody` and `Team::MoveAirborne` call the body solver directly;
support uses `MovePlanar` probes and `StepSpring`/`MoveAirborne` sweeps.
All need the same collision world and contact ordering. Stationary support
must be refreshed; moving walls must sweep relative motion against stationary
members. Preserve resolved slide-path segments and per-member support through
leader handoffs. Clear object support on jump, spring launch, removal and
void recovery. Session-owned geometry must outlive the team and tasks.

Renderer extensions belong near the existing `SetSprings`/`SetSwitches` and
`UploadDiagnostic` paths in `windows_host.cpp`, with per-layer omitted-render
pixel checks. Do not use the once-only breakable-target buffer for moving
geometry. Source/design work remains before claiming moving-platform support.

## Local setup and boundaries

Read AGENTS.md first. Keep `upstream/` read-only; keep original assets,
captures, extracted data, SDKs and build outputs ignored. Do not touch the
co-op workspace or installed game. Source pins use UTF-8 with CRLF normalized
to LF. No playable-game or retail-parity claim is justified.

Existing build directories: `build/managed-win32` (Release/Debug),
`build/milestone-asan-check` (Release ASan), `build/x64` (Release).
VS CMake is at
`C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe`.
`scripts/build-windows.ps1` discovers it and runs build plus CTest.
Use the existing ASan cache flags for the isolated sanitizer build.
All checkpoint helper agents/build processes were stopped before saving.

Two pre-existing untracked files are deliberately outside this checkpoint:
`.codex/agents/claude-ds.toml` and `host/include/port/set_collision.hpp`.
The latter is an ID-80 inventory declaration with unknown collision semantics,
not an implemented object collision system. Preserve both local files.
The separate unverified stage-route branch/PR #10 also remains separate.

## Suggested new-chat prompt

Continue the paused SonicHeroesPCPort goal from branch
`codex/collision-surface-groundwork`. Read AGENTS.md, PROGRESS.md and
docs/CHECKPOINT_2026-11-29.md first; inspect status/diff before editing.
Finish and verify the unfinished surface-filter integration, then continue
toward all of gate 12. Keep the 11/20 bar unchanged until the entire gate is
integrated and verified. Preserve unrelated local files, keep upstream and
the co-op project untouched, and publish reviewed source/docs to the private
repository with exact execution/render evidence and limitations.
