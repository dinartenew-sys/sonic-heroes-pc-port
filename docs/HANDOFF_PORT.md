# Active Windows port work

Follow the current AGENTS.md and session instructions for model routing. Historical
delegation policies below do not authorize agents in a new session. Push only
verified source/progress to the private repository.

The user requested a clear progress status before further feature work.
`../PROGRESS.md` is the plain-language overview linked prominently from README.
Update it with every saved checkpoint: current stage, verified capability,
remaining systems and next milestone. Keep overall completion qualitative until
a defensible full-game denominator exists; passing tests and numbered component
milestones are not a whole-game percentage. Do not count co-op mod progress here.
The user also requested a visible bar/percentage. PROGRESS.md now counts a fixed
20-gate delivery checklist: 11 checked gates give 55% at checkpoint 0.44. This
is a gate-count percentage, with unequal effort per gate, and is labelled that
way beside the bar. Update count, percent and 20-segment bar together only when
a complete gate is integrated and verified; partial work does not move the bar.

Workspace: `C:\Users\dinar\SonicHeroesPCPort`.
Co-op workspace: `C:\Users\dinar\HeroesStoryCoop`, managed separately; do not edit it.
Private remote: `dinartenew-sys/sonic-heroes-pc-port`. Current branch:
`codex/collision-surface-groundwork`. The source checkpoint `f8b2e22` implements
the surface slice on top of diagnostic mesh instancing (`45aca58`).

Original RVZ/extraction are ignored under `orig/G9SE8P/`; they passed the known
whole-disc hash and all eighteen configured input hashes. Upstream stays clean,
read-only and pinned in `upstream.lock.json`. Never commit assets, expanded
resources, model dumps, captured images or tool binaries.

## Resume from this checkpoint

The latest research handoff is [CHECKPOINT_2026-11-30.md](CHECKPOINT_2026-11-30.md).
It records parameter initialization, bounded original PPC overlap checks and
unfinished center-update tracing. Use its next steps in preference to the older
initialization questions below. No host shape integration is claimed.

Check out the latest published head of `codex/collision-surface-groundwork`.
Read `PROGRESS.md` and `docs/STAGE_SOLIDS.md` before selecting the next slice.
Gate 12 is incomplete; keep the checklist at 11/20 (55%). Continue obstructed
carry and support-transition qualification, then the remaining collision work.
A separate local `CMakeLists.txt` sanitizer-flags edit was excluded from this
checkpoint and must be reviewed independently. Original assets and local test
evidence remain ignored and are not supplied by the GitHub checkpoint.

Character-shape work has a pinned [source audit](COLLISION_SHAPES.md). Trace
player initialization and primitive dispatch before choosing dimensions; the
generic record layout and bounding-range formulas do not provide that mapping.
The local executable trace now links twelve constructors through `fn_8009D9D0`
to three shared shape arrays. Texture references now resolve roster selectors;
shared class-name pointers do not identify individual characters. All twelve
constructors call the first-record dimension reset at `fn_8003FBD8`. Next trace
the writers of player floats `+0x898`/`+0x8A8`, form-9 consumers and later action
mutations. Do not equate original selectors to the host enum.

## Current work

The next gate-12 slice has started: [STAGE_SOLIDS.md](STAGE_SOLIDS.md) describes
the initial Session/Team translating-box integration and its tested limits.
The host now renders authored boxes and runs all-roster travel/jump/removal
fixtures. Next qualify blocked carry, terrain transitions and crushing policy.
The fixtures use authored triangle models, not original gameplay objects.
The latest mixed-path fix preserves support under a slope-blocking ceiling.
Both terrain-only and mixed-path Seaside route checks pass; the mixed test uses
a distant box to select the path, not original moving objects. Impossible lift
gaps still need a complete crush/recovery policy.
Final-pose overlap is now distinct from the contact-work limit. A bounded
one-body-radius local correction can recover a reopened gap; unresolved
penetration stays explicit in member reports and clears false support.
Crush damage/death and general stage recovery are still pending.
Mixed-world spring impacts now discard remaining launch momentum at contact
while retaining subsequent object pushes. Tests also cover mid-frame spring
landing on a moving deck without replaying its full translation.
Platform carry now transfers to terrain at the swept foot contact, including
descending lifts and horizontal carry into rising ramps. A later wall push
still resolves over the rest of that frame.

**Resumed after the 29 November pause.** The surface filters and metadata are
implemented; see [STAGE_SURFACES.md](STAGE_SURFACES.md) and the latest checks in
PROGRESS.md. [CHECKPOINT_2026-11-29.md](CHECKPOINT_2026-11-29.md) is a historical
draft snapshot, not the current to-do list. Gate 12 remains open for dynamic
object collision, moving platforms, character shapes and material behavior.

Checkpoint 0.44 checked delivery gate 10: playable teams, formations and
movement. The four story rosters dispatch all twelve characters to their own
leader actions, handoffs preserve member positions and run a six-tick
formation transition, and the follow camera blends its focus through a
handoff. Gate 10 and the gameplay camera are verified across Win32 Release,
Debug, Release AddressSanitizer and x64 Release. See the latest entry in
[STATUS.md](STATUS.md) and the controls in [STAGE_TEAM.md](STAGE_TEAM.md).
The [fixed checklist](../PROGRESS.md) has 11 of 20 gates verified. Next,
implement gate 12's collision response and surface behavior.

## Historical model routing (superseded)

DeepSeek (`claude-ds`) takes well-defined, repetitive, build-heavy or
test-verifiable work: codebase scouting, bulk porting once a pattern exists,
host-side plumbing, automated tests, build-fix loops, screenshot checks and
docs. Missing engine routines, GameCube-to-PC ABI/memory layout, core collision
response design and elusive cross-system bugs go to Kimi/Opus/Astra.

Two-try rule: if DeepSeek fails to fix the same bug twice, or starts making
random edits outside the problem scope, stop; summarize what failed in
`PROGRESS.md` and escalate the root cause to `claude-kimi`.

## Work in progress

Stage-route following is preserved on
[`wip/stage-route-20261125`](https://github.com/dinartenew-sys/sonic-heroes-pc-port/pull/10)
(PR #10), unverified against current `main` and conflicting with the gate-10
handoff/transition/dispatch changes. Porting and validation are intentionally
left to a stronger model; the file/function-level steps are in the
[precise porting checklist](https://github.com/dinartenew-sys/sonic-heroes-pc-port/pull/10#issuecomment-7173011221).

## Historical notes

Checkpoint 0.18 integrated native SET binding and reconstructed Sample2
behavior with parser -> explicit factory -> native Exec -> deferred kill ->
unbind/work cleanup -> original communication. Shared State outlives facade/task
order safely; pending construction/publication changes no source flags/work.
SetEnd clears membership/association and frees work without killing the task or
releasing its exclusive lease. Its allocating communication result may fail after
commit and reports dirty recovery. Source guard/mode/range/history details are
recorded in SET_RUNTIME_ADAPTATION.md; no automatic mapping is inferred.

Full Release regression: 39/39 groups. Both new groups pass Debug and integrated
Win32 Release ASAN (allocation mismatch enabled). Runtime suite: Release/ASAN
3,357; Debug 3,264. CLI: 1,135 per configuration, also WinPS5.1 Release/Debug.
Debug excludes artificial global-new sweeps due the MSVC noexcept iterator-proxy
boundary; native allocation/capacity/depth/parent failures still execute. Actual
post-ctor Publish refusal and committed End/rebuild failure/recovery execute in
Release/ASAN. Fixed constructor exception/revision-generation exhaustion remain
source-reviewed rather than executed. See SET_RUNTIME_VERIFICATION_NOTES.md.

A controlled original s01_P1.bin slot 499 explicit Sample2 run passes 32 ticks in
Release/Debug, 13 native task allocations/frees and communication counts 513 -> 512.
Do not call that recovered original serialized behavior: factory and player
history were deliberately chosen host inputs. Reports stay ignored under
build/set-runtime-validation/. All 39 manifest entries (26upstream) rehashed;
upstream stays clean. Progress is still 7/20=35%, gate 8 unchecked.

The planned investigation at 0.18 was to recover fn_80058FDC's central factory/record semantics
from complete available callers and the local verified USA DOL. Its missing
source must not become an invented stage policy. Keep proprietary disassembly
local ignored; publish only authored reconstruction/evidence. A bounded audit
is underway in a helper. Continue toward automatic running-stage generation,
then player/animation/camera/physics integration.

Previous checkpoint 0.17 integrates native task lifecycle, real aligned CRT
storage and real Windows QPC. Full Release CTest 37/37 pass; the three task
service/runtime/CLI groups also pass Debug and isolated Win32 AddressSanitizer.
Native task tests: 2,211 checks per configuration; CLI: 456. The direct bounded
production diagnostic uses 29 native task allocations/frees with zero remaining
storage and actual five-pass callback/deletion/reset/epoch traces. It executes
authored task subclasses, not original gameplay classes or stage boot.

Final review fixes keep destruction guarded through external Free and clear
Root/Main identities after destruction but before a post-free service query.
Regressions run hooks after actual CRT free, checking Busy lifecycle operations
and safe handle queries. Ending Sample hooks cannot hide new work-budget faults
or return stale counters. ASAN reports no diagnostic on all three bounded groups.
Evidence remains ignored in local/task-runtime-asan-*.txt/.log and
build/task-runtime-asan/. This does not prove full-process leak freedom or retail
parity. The adaptation ledger distinguishes every native/safety change.

Upstream HEAD/clean state plus all 38 audited raw+normalized source hashes were
reverified. The root progress page now has gate7 checked, 7/20 and a seven-filled
20-segment bar (35%). Keep gate 8 unchecked until actual running-stage activation
is integrated; a host explicit sample factory alone is partial work. Next source
slice: native TObjSetObj binding and the available TObjSample2 behavior/factory,
with explicit host activation, failure-atomic binding, checked range inputs and
ordinary destruction versus SetEnd semantics. The missing automatic generator
bodies must not become success stubs or invented serialized mappings.

Previous checkpoint 0.16 adds opt-in controller navigation to interactive
model/world/scene/collision previews. `--controller 0..3` is default-off, unique
and rejected for cube/texture/headless modes. Polling occurs only while the
preview is foreground/non-minimized; raw mapped status is normalized once.
Main stick pans, substick orbits, triggers zoom, A-edge toggles rotation and
B-edge resets stationary. The pure helper validates finite time/camera and
normalized component ranges, bounds motion, and clears edge history on focus
loss/disconnect/invalid input. First held actions after reactivation are suppressed.

Confirmed 22 November 2026: all 34 Win32 Release CTest groups pass. The new
107 helper checks, 27 host-option checks and controller-camera GPU check also
pass in Debug, with its collision fixture dependency. The headless mode is
`--controller-camera-self-test --collision <authored-fixture>` and never polls
hardware. Authored raw snapshots pass through mapping/original normalization,
then the same application adapter and render calls as interactive previews.
Both configurations report three frames, 17,892 colored and 18,493 changed
pixels, expected camera values, neutral inactive/disconnected state and
byte-exact baseline restoration after B reset. Reports/captures are separate
`build/managed-win32/controller-camera-Release-self-test.*` and Debug equivalents.

This establishes the authored code/render join and hidden neutral gating,
not a physical controller/focus-event/wireless trial or original gameplay
controls. See CONTROLLER_PREVIEW.md. A read-only task/runtime audit is underway
separately; do not conflate the scheduler's TMainTask with the similarly named
mode-switch view in main/main.cpp. Native GameCube vptr placement, allocation
signatures, absolute clock reads and mutation/lifetime semantics need an
explicit host port boundary before executing that larger unit.

Milestone 0.15 executes the complete unchanged SET communication-list
kernel with caller-explicit condition flags and communication IDs. The genuine
native 2,048-entry array and 256-head/tail generator satisfy checked Win32 ABI
offsets. A mutex covers reset, original call, bounded pointer validation and
value snapshot copying. Every call starts with fresh native records; no native
pointer or stale link becomes public state. Membership uses condition bit zero,
not serialized list/type presence or a newly invented activation policy.

Confirmed 22 November 2026: all 31 Win32 Release CTest groups pass. Kernel 4,864
checks and CLI 34 checks also pass in Debug; the kernel includes 512 concurrent
queries. Complete original function/array symbols remain in Debug NOREF maps.
Actual Release and Debug independent comparisons each pass 1,792 queries across
all 256 IDs and all seven Seaside SET variants: 3,102 eligible records, 83
nonempty lists, zero discrepancies. Reports and full chains remain ignored in
`build/set-communication-validation[-debug]/`. Sixteen retained end-to-end output
guard checks also pass before any diagnostic writes, preserving inputs.

The CLI requires `--mode serialized-condition-replay`; it interprets the BE word
at raw slot offset 0x18 and byte0x2a for all 2,048 slots, including zero list/type
IDs. An authored inactive-payload fixture proves this distinction. This does not
execute activation, missing SET factories, object behavior or enemy systems.
See SET_COMMUNICATION.md and SET_COMMUNICATION_REFERENCE.md. The later
0.16 preview controls remain a separate host feature, not original player controls.

Milestone 0.14 reads genuine Windows SDK XInput 1.4 snapshots, maps
named buttons and scaled axes under an explicit host policy, then executes the
unchanged reconstructed `PADClamp`. All 29 Win32 Release CTest groups pass;
Release and Debug pass 134,662 normalization checks, 393,242 mapping checks and
76 CLI checks. `HeroesInputInspect` writes raw/mapped/normalized four-slot JSON
reports with native status codes. A three-sample root live run observed two
connected and ten disconnected slot readings, zero other errors, under ignored
`build/input-validation/live-release.json`. No deliberate physical input trial
or transport test occurred. These are diagnostics, not game/preview controls.

The normalizer includes the entire pinned `.c` text as C++ with C linkage,
local typed copies and a scoped warning accommodation for the unused circular
helper. The emitted original helpers link completely with genuine CRT services;
the circular/sqrt path is not emitted or supported. Windows mappings remain
authored: signed axes /256 toward zero, no Y inversion or extra dead zone,
raw triggers, named face/Start/D-pad, shoulders to L/R and Back to Z. Failures
clear stale controls while preserving their native Windows status separately.
See INPUT_NORMALIZATION.md and WINDOWS_INPUT.md for exact contracts and limits.

NEXT_RUNTIME_READINESS.md and NEXT_RUNTIME_SOURCES.json preserve the source
audit for the runtime boundaries. The 0.15 SET communication kernel
uses explicit caller condition flags/communication IDs; do not invent activation
from serialized list/type IDs or claim the missing factories are implemented.

Git's filesystem-monitor/untracked caches hid freshly copied source files in
this environment. For authoritative status use `git -c core.fsmonitor=false
-c core.untrackedCache=false status --short --untracked-files=all`, then stage
explicit reviewed paths. CMake now bypasses those caches when verifying the
upstream clean tree. Grant scopes may expire between turns; revalidate folder
access before assuming a Git worktree error is repository damage.

Milestone 0.13 integrates the unchanged reconstructed `octree.cpp`
constructor/destructor and X/Z point-to-leaf/center methods. Read serialized
bytes through `collision_tree::ReadMemory`/`ReadFile`; callers cannot bypass
graph and numeric validation with a mutated Resource. Native arrays and external
references have owned stable storage; the original destructor runs before those
arrays are freed. Throwing real allocators plus a three-entry construction
ledger prevent partially initialized original ownership on allocation failure.

Confirmed 21 November 2026: all 26 Win32 Release CTest groups pass, including 87
tree and 37 tree CLI checks. Those new checks also pass in Debug. The production
Debug `/OPT:NOREF` map retains the complete original object and zero test-hook
symbols; fault injection is confined to a separate test variant. Actual Release
and Debug independent comparisons each pass 16,986 point queries, covering all
16,785 serialized leaves across the three Seaside collision files. Main s01.cl
has 16,777 leaves and uses 67 bounded batches. Boundary/outside/Y cases supplement
one interior point per leaf. Node metadata, reference IDs and center float32
values agree exactly under the documented zero-sign convention.
Ten separate authored end-to-end output-safety checks also pass; aggregate,
per-input aggregate and case-only aliases fail before any batch output, with
input hashes unchanged. Every planned oracle output is preflighted before the
first write. Actual comparisons were rerun after the guard correction.

Run `tests/reference_collision_tree_oracle.py` through `scripts/invoke-python.ps1`
with `--cli build/managed-win32/Release/HeroesCollisionTreeQuery.exe`,
`--output-dir build/collision-tree-validation` and `--all-leaves`. Use the Debug
executable and a separate output directory for Debug. Reports contain original
centers/reference IDs and remain ignored. See COLLISION_TREE_READINESS.md and
COLLISION_TREE_REFERENCE.md for exact policies and remaining limits.

Milestone 0.12 executes the unchanged reconstructed `clDetectLS2T`
and `clDetectLSY2T` primitives from the complete pinned `calc_colli.cpp` unit.
The checked bridge supplies local native scratch and real typed adapters for
the unit's two external math dependencies. Those adapters are unexercised by
the exposed segment helpers. Debug `/OPT:NOREF` linkage resolves the complete
object; unexposed sphere paths and the original table square root are not
supported collision features.

The integrated exhaustive host policy tests every stored polygon once,
including polygons absent from the tree's reference union. It selects the
smallest dominant-axis fraction recovered from the rounded original contact;
exact ties choose the lowest polygon index. It validates complete consumed
geometry before the first primitive call and retains raw polygon metadata.
This policy does not execute original traversal, caller surface predicates,
moving collision or player response. `HeroesCollisionQuery` adds bounded,
versioned UTF-8 batches and protected local JSON report replacement.

Confirmed on 21 November 2026: all 24 Win32 Release CTest groups pass, including
1,504 primitive checks, 511 host-policy checks and 24 CLI checks. An app update
left a cached PowerShell executable path invalid; CMake now discards a missing
cached path and searches again. The successful full rerun followed that fix.
Actual Release and Debug batch comparisons each pass 70 cases with zero
discrepancies: 22 for `s01_wt.cl`, 22 for `s01_xx.cl` and 26 for `s01.cl`.
The totals are 48 normal-crossing hits, 18 clear misses and four additional
main-resource rays with two analytic hits apiece. Their nearest polygons are
distinct within each generated hit set. Both local summaries remain under
ignored `build/collision-query-validation[-debug]/`.

The independent oracle quarantines both sides of its determinant-cutoff
uncertainty band. Its authored float32-rounding counterexample is ambiguous,
not a verified hit or clear miss. The correction leaves actual case generation
and contact/fraction tolerances unchanged. See COLLISION_MATH.md,
COLLISION_QUERY.md and COLLISION_QUERY_REFERENCE.md for contracts and evidence.

At milestone 0.6, math, resource, texture, static-model, authored-scene and
archive components execute on Windows. A fresh staged-source export at
`local/checkpoint-0.6/` passed ten CTest groups. Actual archive comparison
reports under `build/archive-validation/` cover 198 entries with no differences.
See STATUS.md for earlier actual GPU evidence and scope limits.

Earlier milestone 0.7 completed the portable non-native world reader and
`--world`, `--world-textures`, `--world-self-test` modes. The managed build at
that milestone passed twelve groups and 42 world checks. Actual source-data/GPU validation
was rerun on 18 November 2026. The selected candidate is
`build/world-validation/s01-ons-10.bsp` (s01.one entry55), with
`orig/G9SE8P/disc/files/textures/s01.txd`. It has 1,292 vertices/triangles,
eleven leaves and ten planes. Nine leaves are empty. Triangle records differ
from DFF: material/a/b/c as four u16s. Native RG1 resources use the separate
path added in milestone 0.9 below.

Use `scripts/build-windows.ps1 -BuildDirectory <root>/build/managed-win32` for
the current environment. It defaults to one worker and disables node reuse.
The original parallel build was stopped after an independent one-worker build
passed. No restart was inferred merely from an observation timeout.

Python in C:\Python315 is incomplete here. `scripts/get-python.ps1` provisions
and verifies official embedded Python3.15.2 locally; `invoke-python.ps1` supplies
the trusted script import directory. Reference validation wrappers use it.
Session write/network access for the port folder was granted through the client;
child agents may still need to stage source files beneath Documents\Codex for
root to copy. Do not request the same permission again unnecessarily.

Milestone 0.8 integrated the sparse SET reader, inspector, 36 authored checks
and independent Python oracle. All thirteen groups pass. All seven Seaside
variants match every active field and round-trip all 135,168 bytes each.
`scripts/validate-set.ps1 -BuildDirectory build/managed-win32` reproduces the
comparisons. No original object behavior or runtime selection is implemented.

Milestone 0.9 integrates native worlds with explicit inspector/host `--native`
selection. All fifteen CTest groups pass, including 202 native checks and a
native GPU fixture. Actual inspector dumps for all63 Seaside RG1s match the
unchanged constrained external NativeDataGC constructor on 84,076 oriented
triangles and exact attribute bits/material IDs. Local reports belong under
`build/native-world-validation/`. Minimal and larger resources pass WARP;
the minimal resource also completed120 RTX5080frames. The host draws both sides
and does not implement original effects/visibility/collision/gameplay.

Milestone0.10 integrates version2 resource scenes plus shared immutable CPU/GPU
RGBA payloads. All18CTest groups pass,73checks per generated scene fixture,
22imagepool checks. The default54-resource Seaside overview (52native/2portable)
has85,112vertices/84,086triangles; WARP confirms23resource contributions and
42unique textureuploads/9,011,456bytes for433bindings. RTX5080 ran120frames and
capture was inspected. Eleven DN resources are omitted by explicit preview
selection because their overlapping sky shells hide the level from the host
orbit camera. They contain other geometry too; do not claim original visibility.
All65resources load within9,797,888unique bytes, but the complete collection's
contribution test fails as expected from the shells. Failed local reports kept.

`scripts/validate-world-scene.ps1 -BuildDirectory build/managed-win32 -Hardware`
reproduces the selected view. Native0.9 is saved as `b225aec`. The pool changes the meaning
of verified upload bytes to unique payloads, described in IMAGE_POOL.md.

Milestone 0.11 adds the bounded collision reader, inspector and diagnostic
preview. Full integrated build passed 21 groups with 363 collision checks, then
16 isolated alignment/order cases brought the targeted suite to 379 passing.
Eleven host option checks passed, including hard-link input aliases and absent
case-only outputs. All three original collision files match an independent
Python reader on every field and byte. Main counts: 8,313 positions, 15,048
polygons, 22,369 nodes, 83,457 references; tree union15,046. All stored polygons
are previewed. All three pass WARP and RTX5080 120-frame runs. Main capture
inspected. `scripts/validate-collision.ps1 -BuildDirectory build/managed-win32
-Hardware` reproduces the actual-data checks. Raw bytes/dumps stay ignored.

Next: connect native SET binding and original object behavior to the verified
task foundation, then continue broader runtime/object and player integration.
Native tree point lookup does not imply original line/sphere traversal support.
Do not infer that support from the primitive or exhaustive host query either.
The source readiness audit identifies an uninitialized-Y store in
`GetNextNeighborNode` and compiler-specific section attributes; preserve those
findings when defining the next boundary. Static diagnostics implement no physics.
The earlier SET-object mapping audit remains unfinished. Worker quota errors
were temporary: fresh collision agents made verified progress on this resume.

The user fixed terminal GitHub login and pushed the earlier saved checkpoints.
The publication base for 0.16 was verified at `00491ba` (milestone 0.15).
Confirm the latest remote head before publishing another checkpoint. The user also
granted the connected GitHub app private repository
access. Read/write was verified by posting the existing README blob and obtaining
the identical SHA; no branch/file changed in that test. Native `gh` still cannot
retrieve its stored Windows token, so use connected GitHub APIs for publishing.
Root has project/Git metadata write access; children stage source under Documents.
The checkpoint helper preserves exact staged blob/tree bytes, checks remote
commit metadata against its SHA, and adopts the published commit locally without
resetting source files. See GITHUB_CHECKPOINTS.md for the publishing procedure.

The stage audit and independent reference agent also identified source SET
records and resource variants. Preserve hypotheses about runtime selection;
do not present an authored layout or world subset as the original stage boot.
