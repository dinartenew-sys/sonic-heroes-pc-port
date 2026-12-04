# 29 November 2026: verified static surface slice, gate 12 still open

Source checkpoint `f8b2e22` implements the static support/body masks and selected
support metadata described in [STAGE_SURFACES.md](STAGE_SURFACES.md). It includes
the diagnostic mesh instancing from `45aca58`. Win32 Release, Debug, Release
AddressSanitizer and x64 Release each rebuilt and passed 65/65 CTest groups,
including 748 ground checks, 195 body checks and 28 new WARP surface scenarios
per build. Each also passed 896 original Seaside Hill traversal checks.

All 28 Win32/x64 Release capture pairs are byte-identical. Visual inspection of
the ceiling-crossing capture confirms three authored fixture models above the
still-rendered excluded ceiling. The original tall test wall initially hid
members from the camera; the final solid/excluded fixture pair uses the same
low wall, retaining dash contact and permitting an unobstructed flight view.
The final four-configuration runs supersede those earlier failed fixture runs.
No sanitizer diagnostic occurred. Logs, reports and capture comparisons remain
ignored under `build/surface-verification-current/` and the configuration's
`surface-check-*` directories.

This is host collision selection and metadata, not original material physics,
character-specific collision shapes or retail parity. Moving platforms,
dynamic solid objects and broader surface behavior remain open. Gate 12 stays
unchecked; the fixed checklist remains 11/20 (55%).

# Checkpoint 0.44: gate 10 checked — playable teams, formations and movement

An explicit roster table now dispatches all twelve story characters to their
own leader action and reports the acting character. X/Y handoffs start a
six-tick formation transition: the five ticks after the handoff refuse another
leader request, matching `fn_80091830`'s mid-transition early return; the
duration is a host choice. Movement, jumps and actions continue during the
window. Position-preserving handoffs, the follow-focus blend, the three
formation families, flight spread, follower re-slotting and terrain movement
supply the rest of the gate.

Win32 Release, Debug, Release AddressSanitizer and x64 Release each pass all
64 CTest groups, including 1,023 team movement/action checks, 62 stage-camera
checks, 7,678 companion-traversal checks and 896 original-terrain route
checks. All four rosters completed the movement and action demos with original
characters and the Seaside Hill collision mesh: 32 WARP runs across the four
configurations and 8 RTX 5080 runs. All twelve characters acted through their
own clips, every final foot was grounded on the original terrain sampler,
every action target broke on frame 87, and all eight Win32/x64 WARP capture
pairs are byte-identical.

Gate 10 is checked against its fixed wording, playable teams, formations and
movement. Character-specific combat semantics, enemy reactions and the
original formation-gate objects remain under gates 13, 14 and 19 and are not
claimed here. The checked count is 11 of 20 and the progress bar 55%.

# Checkpoint 0.43: follow focus blends through leadership handoffs

The opt-in follow camera no longer snaps its focus to the new member on a
handoff. It eases from the previous member to the new leader over four host
ticks (0.25 per tick), restarts from the current focus on repeated handoffs,
and ends when the factor reaches one or the target is within one unit.
`fn_8009AFF0` supplies the blend structure; the step and duration are host
choices. Reports add `team_camera.focus`.

Win32 Release, Debug, Release AddressSanitizer and x64 Release each pass all
64 CTest groups, including 62 stage-camera checks, 965 team movement/action
checks, 7,678 companion-traversal checks and 896 original-terrain route
checks. All four rosters completed the movement and action demos with original
characters and the Seaside Hill collision mesh: 32 WARP runs across the four
configurations and 8 RTX 5080 runs. Every member contributed visible pixels,
every member ended grounded, every action target broke on frame 87, and all
eight Win32/x64 WARP capture pairs are byte-identical.

The blend is host-authored camera policy; the original stage camera resource
remains undecoded. Character-specific ability dispatch remains open, so Gate
10 stays unchecked and the fixed progress bar remains 10/20 (50%). This is a
diagnostic component checkpoint, not retail parity. [Camera
behavior](STAGE_TEAM.md).

# Checkpoint 0.42: leadership handoffs keep every member in place

X and Y now change only the team's leader index. The new leader keeps its own
world position, floor contact, vertical speed and spring momentum, and becomes
the formation origin; the other two members converge to their new slots through
the ordinary quarter-gap correction. The reconstructed leader-selection
routines (`fn_80092AFC` and `fn_800929E0`) change member indices only, so this
replaces the earlier host-only position exchange with the source-observed
index-only change. The diagnostic strike target now follows the power member's
formation slot on the scripted speed-dash line, so the action demo still
breaks it at frame 87.

Win32 Release, Debug, Release AddressSanitizer and x64 Release each pass all
64 CTest groups, including 965 team movement/action checks, 7,678
companion-traversal checks, 896 original-terrain route checks and 2,297 spring
checks. All four rosters completed the movement and action demos with original
characters and the Seaside Hill collision mesh: 32 WARP runs across the four
configurations and 8 RTX 5080 runs. Every member ended grounded on the
original terrain sampler's 15,048 triangles, every member contributed visible
pixels, every action target broke on frame 87, and all eight Win32/x64 WARP
capture pairs are byte-identical.

The handoff and follower motion are host-authored policy. Character-specific
ability dispatch remains open, the queued formation form values are not yet
driven by the original state machine, and enemy reactions belong to Gate 14.
Gate 10 stays unchecked and the fixed progress bar remains 10/20 (50%). This
is a diagnostic component checkpoint, not retail parity or a complete
playable stage. [Behavior and limits](STAGE_TEAM.md).

# Checkpoint 0.41: varied-heights, blocked-corridor and ledge traversal fixtures

The terrain diagnostic's direct companion-traversal suite gains three authored
gate-10 fixtures. A varied-heights course puts its three decks at three levels
and is driven in all four orientations and two world origins, with two
controlled jumps and one delayed companion takeoff per gap. A blocked corridor
closes the straight lane with a wall face on a continuous floor and requires
every member to detour around the face without a jump or tunneling through it.
A supported ledge lifts the whole team one level on a single forward jump
across a gap. A `--write-varied-course` option serializes the varied-heights
course as `varied.cl` with the same empty `SET` layout as the two-gap course.

Win32 Release, Debug and Release AddressSanitizer and x64 Release each pass all
64 CTest groups, including 7,678 direct companion-traversal checks and 896
original-terrain route checks. The ASan runs enable
`alloc_dealloc_mismatch=1`.

These fixtures use authored collision geometry; the routes still need no void
recovery or body-solver limit. Character-specific abilities, fuller formation
transitions and enemy reactions remain open, so Gate 10 stays unchecked and
the fixed progress bar remains 10/20 (50%). This is a diagnostic component
checkpoint, not retail parity or a complete playable stage. [Behavior and
reproduction](STAGE_FOLLOW.md).

# Checkpoint 0.40: companion jumps and swept airborne landings

The terrain diagnostic saves the leader's running takeoff for each supported
companion, then launches that member when its stride reaches the takeoff plane.
Standing jumps lift supported companions immediately. Requests expire and clear
on handoff, lost input, flight, spring launch and recovery. Jump initiation
precedes horizontal travel off the supporting platform.

Ordinary airborne steering and vertical motion now share the body sweep.
The solver exposes its bounded contact/slide portions so feet can stop at the
first actual support, including thin platforms between endpoints. A wall-slide
shortcut cannot create a false landing, and body contacts beyond a landing do
not affect state. Ceiling impacts stop rise while wall sliding preserves gravity.
Existing spring, action, switch, ring and lifecycle suites still pass.

Win32 Release, Debug, Release AddressSanitizer and x64 Release each pass all
64 CTest groups, including 3,666 focused companion-traversal checks. A separate
896-check route per build covers all four original Seaside Hill starts and
compares supported feet with exhaustive queries of all 15,048 polygons.
ASan runs enable allocation-mismatch checking.

The Windows host rendered all twelve original characters across two generated
gaps and on a short original-terrain route in all four WARP configurations and
on the RTX 5080: 240 bounded runs. Each original-terrain set passed 36 exhaustive
foot queries. All 48 Win32/x64 WARP capture pairs are byte-identical; each member
contributed visible pixels. Every run shut down cleanly, with zero void
recoveries and no body-solver limit. Evidence is local in `build/follow-check/`.

The jump-follow policy is host-authored. The original general dispatch is
unverified; the original-terrain routes use an empty SET layer. Arbitrary
obstacle traversal, fuller formation transitions and character-specific
abilities remain open. Gate 10 remains unchecked and the fixed progress bar
stays at 10/20 (50%). This is a diagnostic component checkpoint, not retail
parity or a complete playable stage. [Behavior and reproduction](STAGE_FOLLOW.md).

# Checkpoint 0.39: team-operated switches and group activation

Native SET ID 5 tasks now preserve alternate/touch/once/interlock state and
publish it in task order. Group queries recognize switch IDs 5, 6, 7 and 0x1104,
including retained work for unloaded records. Reference switches, grouped rings
and grouped springs wait hidden for the appropriate query. Springs can launch
on activation; ring contacts begin on the next Exec. All three members use
swept diagnostic foot contacts, and authored plates visibly show switch state.

Win32 Release, Debug, Release ASan and x64 Release passed all 62 CTest groups.
Focused checks cover 497 switch/group cases, 669 ring cases and 2,297 spring
cases. Per configuration, 16,656 checks exercise 336 original switch placements
in isolation; 16,448 checks collect 1,085 rings in all 281 Seaside placements.
The two ID-100 ring groups pass AllSet because their eligible records contain
no switches. The local scalar comparison matches 288 native switch vectors
against original code with modeled collision/draw services, plus 73 original
group-query cases. The ring comparison also passes all 1,085 original positions.

All twelve original characters completed the new visible-switch, unlock,
pickup and spring-launch sequence on WARP and RTX 5080. Twenty Release WARP
captures are byte-identical between Win32 and x64. Debug required a clean
rebuild after a corrupt intermediate archive. Evidence remains ignored under
`build/switch-check/`; original data and captures are not committed.

This is partial coordination/movement evidence for gate 10 and interactive
object work for gate 13. Neither gate is complete; the fixed checklist remains
10/20 (50%). The next unchecked gate is 10: fuller companion traversal,
formations and character-specific controls still need integration and checks.
Original switch presentation, sound, moving-parent attachment and the complete
gameplay collision/ability dispatch are not supplied by this diagnostic.
See [the exact component boundaries](STAGE_SWITCHES.md).

# Checkpoint 0.36: directional spring launches

Ungrouped SET springs now accept their original pitch, yaw and roll. Their
trigger and authored cap/coil geometry share the source-derived Y/X/Z
orientation. Contact transforms the local launch velocity along that axis;
planar momentum persists while gravity acts. A complete diagonal foot sweep
catches narrow platforms between frame endpoints, and the body sweep stops
the impulse at walls or ceilings. Handoffs carry momentum with the world
anchor, flight replaces it, and landing or void recovery clears it.

The rotated trigger uses a fixed 0.00001-unit face tolerance to retain inclusive
contact despite floating-point rotation. Tests retain 0.0001-unit near misses.
Stage reports now preserve enough decimal digits to round-trip float positions,
so Rose's distant placement does not hide small trajectory differences.
The source identities and host collision/control policies are documented in
[STAGE_SPRINGS.md](STAGE_SPRINGS.md). Group activation, original spring graphics
and sound, dynamic collision and other interactive objects remain open.
The fixed delivery checklist stays at 10/20 (50%).

Win32 Release, Debug and Release AddressSanitizer passed all 58 CTest groups.
The focused spring executable passed 2,295 checks per build; the optional
original-layout audit passed 5,912. All 99 ungrouped placements across the four
Seaside Hill selections activated and emitted their own rotated power and
control interval. Shared base slots are counted per selection. Diagnostic
contact inputs do not establish navigation through the original level.

Sixty-four original-character runs checked pitched and sideways launches at
frame 58 and settled teams at frame 180: four rosters in Release WARP and
RTX 5080, Debug WARP and ASan WARP. Each report verified visible characters,
expected motion and clean shutdown. The rising frames also verified visible
spring deformation; every final formation had three supported members, cleared
spring momentum and zero body-limit events or void recoveries. Release captures
for all four rosters were visually inspected. All generated evidence remains
local under ignored `build/angled-spring-check/`.

A clean Win32 source snapshot excluding the concurrent x64 work built and
passed eight focused runtime/team/collision tests plus the spring render test.
Eight further 270-tick action runs used original Seaside Hill collision for
all four rosters in Release WARP and RTX 5080. All final foot contacts agreed
with exhaustive queries over 15,048 triangles; reports remain local under
`build/action-clip-probe/angled-terrain-*`.

# Checkpoint 0.35: upright spring interactions

The running terrain session now opts into upright, ungrouped SET springs
(`0x0001`). Their native task creation, per-member contact, source-derived
launch speed and cooldown, visible deformation and bounded shutdown are
integrated with the existing team, animation, camera and body-collision paths.
A spring interrupts dash/strike/flight, applies its temporary control lock and
lets the existing terrain solver handle ceiling impact and landing.

The host contact box, spring geometry and team-wide input lock are authored
policies. Angled launches, group activation, original spring models, sound and
the rest of interactive stage objects remain open. Gates 12 and 13 stay
unchecked and the fixed checklist remains 10/20 (50%). See
[STAGE_SPRINGS.md](STAGE_SPRINGS.md) for source attribution and reproduction.

Win32 Release, Debug and Release AddressSanitizer passed all 58 CTest groups,
including 1,474 spring checks and the four-roster D3D11 stage regression.
The optional original-layout audit passed 4,454 checks per build: 99 spring
placements across four Seaside Hill selections, with nine upright ungrouped
activations and nine contact launches. Shared base placements are counted in
each selection. Diagnostic position inputs exercise their native tasks; this
does not claim navigation through the original level to those objects.

Thirty-two additional bounded runs used original character assets on authored
terrain and spring placements: four rosters at frames 58 and 150 in Release
WARP, Release RTX 5080, Debug WARP and Release ASan WARP. Each run verified
visible character contributions and clean shutdown. At frame 58 the leader had
one launch, speed 4.5, height 35.75 and six locked ticks remaining, with visible
spring deformation. By frame 150, all three members had contacted the spring
once and landed with zero body-limit events or void recoveries. Captures were
visually inspected and remain in ignored `build/spring-check/`.

Eight further 270-tick runs rechecked the existing role-action sequence on
original Seaside Hill collision for all four rosters, on Release WARP and
RTX 5080. Final foot contacts matched exhaustive collision queries. Reports
remain local under `build/action-clip-probe/spring-terrain-*`.

# Checkpoint 0.34: static terrain body collision

The stage team now uses a host-authored sphere sweep for walls and ceilings,
with continuous face, edge and vertex contact and bounded overlap correction.
Planar movement slides along blockers. A wall cancels a dash, a head impact
zeroes rising speed and ends flight, and a low ceiling over a slope preserves
the last supported position. Point feet retain their original one-sided
support queries. The common radius-four sphere is diagnostic host policy;
original player collision shapes and surface behavior remain unverified.

Release, Debug and Release AddressSanitizer passed all 56 CTest groups, including
177 sphere-sweep and 890 team-state checks. The end-to-end D3D11 room regression
stops a dash at its wall, interrupts flight at its ceiling, and verifies three
landings, budget recharge and clean task shutdown. The local Seaside Hill
geometry passed 19,070 individual face sweeps in each build. Forty bounded
original-asset runs rechecked all four rosters on WARP and the RTX 5080; final
foot positions matched independent exhaustive collision queries.

Two earlier sanitizer runs timed out in the existing input diagnostic CLI;
an isolated recheck passed. Its test harness now retains and disposes the
process handle and includes the arguments and stderr in a timeout failure.
The subsequent complete sanitizer run passed 56/56 with
`ASAN_OPTIONS=alloc_dealloc_mismatch=1`. Input mapping code did not change.

Gate 12 remains open for dynamic/object collision, surface responses and fuller
player shapes. The fixed checklist stays at 10/20 (50%). See
[the body collision contract](STAGE_BODY.md) for source boundaries, reproduction
and remaining limits.

# Checkpoint 0.33: host role actions in the stage loop

The terrain diagnostic accepts B through the existing normalized keyboard or
XInput path. The speed leader dashes for 18 ticks with a fixed heading. The
power leader performs a rooted 30-tick strike with an eight-tick contact
window. The flight leader can lift both companions for 90 ticks between full
team landings. Flight spreads the companions to keep the small flyer visible
beside large power members. Releasing flight, switching leaders or losing
input ends the action without discarding airborne momentum. These are authored
host policies, not recovered retail ability dispatch. No damage consumer is
connected to the strike window yet.

The loader validates 24 optional original action/flight body clips against the
twelve character skeletons. Timed actions play one clip cycle; flight loops.
Idle/run-only and mixed archives retain their independent fallbacks. Missing
optional clips do not change simulation; malformed, duplicate and wrong-rig
entries fail explicitly. Bounded GPU captures now record the final reported
frame, and the render regression compares action and fallback captures at the
same world positions.

Win32 Release, Debug and Release AddressSanitizer passed all 55 CTest groups,
including 582 team movement/action checks and the new all-roster action stage
test. AddressSanitizer used `alloc_dealloc_mismatch=1`. Local Seaside Hill runs
covered dash, strike, flight and landing on WARP and the RTX 5080 in Release.
Debug and AddressSanitizer also completed the 270-tick action sequence for all
four rosters: 40 bounded original-asset runs in total. Every full run recorded
18 dash, 30 strike and 90 flight ticks, two handoffs, a recharged flight budget,
three grounded members, zero void recoveries and clean stage shutdown. All
final feet matched exhaustive queries across 15,048 original triangles.

Gate 10 remains open and the fixed delivery checklist remains 10/20 (50%).
Character-specific abilities, action targets and damage, full body collision
and game startup still require integration. See [role controls](STAGE_TEAM.md#role-actions).

# Verification checkpoint 0.32: task gate after stage-camera integration

Recorded 23 November 2026. The integrated lifecycle, memory and timing gate
was rerun after the stage follow-camera changes. Managed Win32 Release and
Debug, plus the isolated x86 Release AddressSanitizer build, each passed all
54 CTest groups. The direct task-runtime tests passed 2,240 checks in all
three current build trees with zero failures. The Windows service test passed
its 20 elapsed-time vectors, ten rejection vectors, 32 aligned CRT allocation
cases, 12
prevalidated rejection cases and real QPC sampling.

The production diagnostic CLI passed 456 checks in all three configurations.
Its default, one-cycle and 32-cycle runs each balanced 29 native task
allocations with 29 frees and zero outstanding task storage. The teardown
checks include the supported depth-256 chain, atomic rejection beyond the
depth cap, destruction-budget preflight, bounded traversal, nested depth and
work limits, allocation rollback and stale handles. This is a verification
checkpoint only. The delivery checklist remains 10/20, and role-specific
speed, flight and power actions remain open.

# Checkpoint 0.31: story teams with a stage follow camera

The opt-in follow camera binds the reconstructed camera-slot update to the
active leader after each completed stage tick. The host uses one stage-space
left-handed view for all animated characters and collision terrain. Its
authored rig follows the team heading, turns through handoffs, and reports its
stage-space eye, look point and update count.

The camera checks cover heading wrap, leader handoff, falling and landing,
finite-state rejection, camera-slot smoothing and a blocked sight line. A
bounded collision query returns the nearest wall or ceiling triangle. The
camera moves two stage units before the blocker and recovers at four units per
tick after clearing. Rose's original Seaside Hill start and a synthetic wall
both retain visible terrain and all three characters. Release, Debug and
AddressSanitizer passed all 54 CTest groups. The Release WARP and RTX 5080
120-frame runs for all four teams passed with clean shutdown, three visible
members and a nonzero frozen-camera comparison. The checklist is now 10/20.
Role-specific actions, stage-authored camera resources and broader collision
responses remain open.

# Checkpoint 0.30: four story teams on Seaside Hill

The Win32 stage host selects the three character archives, start locator and
SET layer for each story team. All twelve characters rendered their original
idle, movement and jump clips. Omega's 44 rigid mesh parts follow its 58-bone
skeleton. Team Chaotix started at its elevated locator, landed after 42 ticks,
then completed a jump under the same controls as the other teams.

Release, Debug and Release AddressSanitizer each passed all 53 CTest groups,
including 422 formation and movement checks. All four rosters completed a
120-frame original-asset run on WARP in each build and on the RTX 5080 in
Release. All sixteen runs finished with two leader changes, three visible
characters, clean shutdown and zero void recoveries. The final polygon and
height of every foot matched a separate exhaustive query across 15,048 stage
triangles. The checklist holds at 9/20. Role-specific actions, stage cameras
and broader collision responses remain open. [Controls and start behavior](STAGE_TEAM.md)

# Checkpoint 0.29 — airborne character animations

The three members of Team Sonic use their original forward-jump animations
while airborne. The stage samples the last pose until contact and resumes
locomotion after landing. Legacy archives containing only idle and running
clips still work, including a roster missing just one member's jump clip.

The 120-frame original Seaside Hill run completed two jumps and two landings.
Sonic, Knuckles and Tails used their jump clips for 18, 26 and 8 ticks,
respectively. Each final foot contact matched an exhaustive query of the stage
mesh. The 120-frame run also passed on the RTX 5080. Win32 Release, Debug and Release AddressSanitizer each passed 53 CTest
groups. The delivery checklist remains at 9/20.

# Checkpoint 0.28 — terrain contact and jumping

Team Sonic moves over Seaside Hill's collision mesh in the Win32 stage loop.
All three builds passed 53 CTest groups, including 698 ground and 277 team
checks. The WARP run using the local game assets draws all three characters
and terrain, switches leaders in midair and finishes with one landing and zero
void recoveries. All three final contacts agree with exhaustive segment queries.
The synthetic slope regression covers climbing and descending a 56-degree
incline, including both followers turning around. See [controls and evidence](STAGE_TEAM.md).
Gates 10 and 12 remain open at 9/20 verified gates.

# Checkpoint 0.27: three-member Team Sonic stage controls

Team Sonic now loads all three members from the local player archives and
advances movement, formation, character animations and SET tasks at 60 Hz.
The authored WARP test covers 1, 30 and 90 frames, handoffs and three visible
members. All 52 CTest groups passed in Win32 Release, Debug and Release
AddressSanitizer. The original three-member 90-tick run also passed in each
build. Gate 10 remains in progress at 9/20 gates. See
[Team Sonic movement](STAGE_TEAM.md) for controls, source boundaries and results.

# Checkpoint 0.26: animated and skinned characters

The Win32 D3D11 host samples type-1 ANM tracks, resolves HAnim frame IDs and
deforms standard DFF skins every frame. The authored two-bone test checks a
moving pivot, a mixed-weight vertex and a rigid accessory. In a stage run the
same renderer advances alongside the native SET task loop. Each original Team
Sonic member completed a separate textured, 31-frame Seaside Hill run in
Release, Debug and Release AddressSanitizer. All three configurations passed
49 CTest groups. The fixed checklist advances to 9/20 (45%).

Input, scope, source identities and readback results are recorded in
[character animation](CHARACTER_ANIMATION.md). Playable team control is next.

# Checkpoint 0.25: camera-slot math groundwork

Recorded 23 November 2026. Added a host value-state adaptation of the
reconstructed `cameraSlotUpdate` routine. The caller provides camera, slot,
anchor, focus and output values directly. Focused tests cover one-tenth
parameter smoothing, anchor-relative eye placement, transition blending, the
near/far look branch, distance threshold, slot timer bounds, focus smoothing,
signed status bytes, restored camera position and atomic rejection of invalid
numeric state.

The upstream lock records the normalized SHA-256 of the update and the separate
slot creation source at `c1a87472d74ce6a82051d9340e4c4f1e32276c53`. The host
uses standard square root arithmetic. RenderWare bit-level equivalence, slot
creation and stage/player ownership remain open. Gameplay-camera Gate 11 stays
unchecked and the delivery checklist remains 8/20.

The managed Win32 Release and Debug builds and isolated x86 Release
AddressSanitizer build each passed all 44 CTest groups. The sanitizer run used
`ASAN_OPTIONS=alloc_dealloc_mismatch=1` and emitted no diagnostics. The focused
camera-slot test passed 22 checks in each configuration, including focus-blend
rounding and rejection of a squared-distance overflow before publishing state.

The task lifecycle suite passed 2,240 checks per configuration. The new
regressions cover an exact eight-unit budget for deleting a three-node subtree
and a seven-unit restart budget that retires one child before the next subtree
exceeds the remaining budget. Shutdown releases the survivors exactly once.
The end-to-end CLI passed 456 checks per configuration, balancing 29 allocations
with 29 frees in each default, one-cycle and 32-cycle run. The service tests
exercised real aligned CRT storage and Windows performance-counter sampling.

# Verification checkpoint 0.24: rebuilt task gate

Recorded 23 November 2026. The managed Win32 Release and Debug configurations
and the isolated x86 Release AddressSanitizer configuration were rebuilt from
the current source. Each passed all 43 CTest groups. The sanitizer run used
`ASAN_OPTIONS=alloc_dealloc_mismatch=1` and emitted no diagnostics.

Direct task-runtime tests passed 2,211 checks in each configuration. Windows
service tests passed 20 elapsed-time success vectors, ten rejection vectors,
32 aligned CRT allocation/read/write/free cases, 12 prevalidated rejection
cases and real Windows QPC sampling. The end-to-end task diagnostic CLI passed
456 checks in each configuration, including default, one-cycle and 32-cycle
runs with 29 native task allocations, 29 matching frees and zero outstanding
task storage. Teardown coverage includes the depth-256 limit, destruction-work
preflight, bounded traversal, allocation rollback, nested depth/work limits and
stale handles.

This is a verification checkpoint, so the delivery checklist remains 8/20 and
Gate 9 remains open. The pinned animation decoder body is absent, available
source does not establish the serialized ANM key-frame layout, and the host
model/renderer remain static-only with skin plugin `0x116` rejected.

# Verification checkpoint 0.22: task diagnostic and Gate 9 input audit

Recorded 23 November 2026. Release, Debug and the isolated Release
AddressSanitizer Win32 builds each passed all 43 CTest groups. The direct task
runtime and service checks passed, and the production task diagnostic passed
its default, one-cycle and 32-cycle CLI harness with 456 checks, 29 native
task allocations, 29 matching frees, zero outstanding storage and real QPC
samples. Existing teardown coverage still includes the 256-depth cap,
destruction-budget preflight, nested depth/work limits, allocation rollback and
stale handles.

The Gate 9 source audit found that the pinned reconstruction leaves the
`fn_8020C398` animation decoder body unreconstructed. The documented 0x18-byte
animation header and type-0x15 0x1C-byte key-frame registration establish
allocation and callback contracts, but not the individual ANM record fields.
The host model and renderer also remain static-only and reject skin plugin
0x116. No animated/skinned parser or deformation path is integrated by this
checkpoint, so the delivery checklist remains 8/20 and Gate 9 remains open.

# Verification checkpoint 0.23: full task gate rerun

Recorded 23 November 2026. The managed Win32 Release and Debug builds each
passed all 43 CTest groups. The rebuilt x86 Release AddressSanitizer build also
passed all 43 groups with `ASAN_OPTIONS=alloc_dealloc_mismatch=1`; its targets
load `clang_rt.asan_dynamic-i386.dll` and emitted no sanitizer diagnostics.
The focused task checks still pass 2,211 runtime checks, the Windows service
vectors, and the 456-check diagnostic CLI with 29 native allocations, 29
matching frees and zero outstanding storage. Teardown limits, destruction
preflight, stale handles and protected report paths remain covered. This is a
verification rerun only, so Gate 9 remains open and the checklist stays at
8/20.

# Verification checkpoint 0.21: task lifecycle gate recheck

Recorded 23 November 2026. The full 43-group Win32 suite passed again in
Release, Debug and the isolated Release AddressSanitizer build. Direct native
task-runtime runs passed 2,211 checks with zero failures in all three
configurations. The real service test passed its aligned CRT allocation,
conversion and Windows QPC checks. The production task diagnostic passed its
default, one-cycle and 32-cycle runs with 456 CLI checks, 29 native task
allocations, 29 matching frees, zero outstanding storage and balanced teardown.
The runtime tests cover the configured depth range through the hard cap of 256,
atomic rejection past that cap, destruction-budget preflight, nested legacy
depth/work limits, allocation rollback and stale handles. No delivery gate is
advanced by this verification-only checkpoint. Gate 9 remains open for actual
animated and skinned character integration.

# Current milestone 0.20: stage-owned task frame loop

Recorded 22 November 2026. The Win32 stage session selects an action-stage
prefix and team, imports the base and team SET records, records stage-owned
leader history, advances the native task tree and renders through D3D11 WARP.
Its shared SET generator creates System1 and Sample2 tasks in the stage frame
loop, then checks object retirement and bounded shutdown. Five-frame s13
reference trials matched 8 requests with one leader and 89 with two leaders.
Both created System1 on frame three. All 824 imported slots matched on final
conditions. The reference harness executed three original registrars in each
of the 13 shared stage modules.

All 43 CTest groups passed in Win32 Release, Debug and Release AddressSanitizer.
The stage import and generator CLI also passed 82 checks in Windows PowerShell
5.1. The stage-host integration covers two- and five-frame runs, bounded object
retirement, rendered output and clean task teardown. Gate 8 is verified. Gate 9
remains in progress for animated and skinned character integration. See
[stage object generation](STAGE_GENERATOR.md).

## Milestone 0.19: stage SET selection and import

Recorded 22 November 2026. The Win32 SET runtime selects stage layout files,
compacts eligible records, copies referenced settings and supplies the resulting
slots to the existing communication and explicit Sample2 paths. Across 60 stage
prefixes, all 151 tested selections matched the original PowerPC selection and
import loops for 85,426 record observations and 81,103 settings copies.

All 40 test groups passed Win32 Release, Debug and Release AddressSanitizer.
Gate 8 remains open pending automatic activation, factory dispatch and running
stage integration. See [stage SET loading](STAGE_SET_LOADING.md).

## Milestone 0.18: first SET-associated original object behavior

Recorded 22 November 2026. Native semantic adaptations of the complete available
TObjSetObj lifecycle/range component and TObjSample2 constructor/Exec/destructor
now connect the bounded SET reader, native task runtime and unchanged original
communication-list kernel. An explicit host factory selects one eligible slot;
no automatic serialized-class mapping or original stage activation is invented.
Sample2's source Disp is genuinely empty. Its Exec preserves range-before-kill,
literal OnEdit zero and Y-angle progression, then defers kill consumption to the
next task sweep. This console diagnostic is not a rendered/running game stage.

The owned 2,048-slot context preserves all serialized data, distinguishes a live
native slot lease from source association/membership flags, and retains state
until the facade and every task release it. Failure-atomic publication delays
source SetInit until native Spawn succeeds. Source ordinary destruction and
SetEnd preserve their distinct work/membership/communication effects; SetEnd can
commit cleanup before an allocating list snapshot fails, and reports that state
plus the dirty ID for recovery. Original work uses real scalar new/delete;
task storage and elapsed time use the existing genuine aligned CRT/QPC services.

All **39 integrated Win32 Release CTest groups pass**. The two new groups also
pass integrated Debug and instrumented Win32 Release AddressSanitizer. The
independent native suite passes **3,357 checks in Release/ASAN** and **3,264 in
Debug**; the CLI passes **1,135 checks** in each configuration. Reachable real
native allocation/node/depth/parent failures, actual post-constructor publication
allocation refusal and committed End/rebuild failure/recovery execute with exact
rollback/ownership checks. Global-new refusal sweeps run only in Release/ASAN:
MSVC Debug checked-iterator string moves have a noexcept proxy-allocation boundary
that terminates under that artificial refusal. Normal Debug lifecycle/native
allocation tests pass. The fixed Sample2 constructor exception path and revision/
generation exhaustion are not claimed executed. No sanitizer diagnostic occurred,
with allocation/deallocation mismatch checks enabled.

The CLI reads an authored sparse fixture with a zero-list/type eligible member,
centers an explicitly authored owned player history, runs default/one/1,024 Exec
ticks plus display passes, calls SetEnd, raises the source must-kill condition
and checks the next two sweeps. Actual observations show 13 task allocations,
13 frees, no remaining task/work ownership and correct communication membership.
Windows PowerShell 5.1 also passes the CLI harness in Release and Debug.

A separate actual-data diagnostic explicitly selected slot 499 from original
s01_P1.bin and ran 32 ticks in both main configurations. Each observed 13 task
allocations/frees and communication membership changing 513 to 512 after End.
That deliberate Sample2 selection is not the original class mapping for the slot
and does not establish stage gameplay. Its reports remain local under ignored
build/set-runtime-validation/. All 39 audit manifest entries, including 26
upstream raw/normalized files, were checked against the clean pinned reference.

See SET_RUNTIME_ADAPTATION.md, SET_RUNTIME_VERIFICATION_NOTES.md and
SET_RUNTIME_DIAGNOSTIC.md for exact scope. Gate 8 remains incomplete at this
checkpoint, so the fixed checklist is **7/20 (35%)**. Next: recover and verify
the central object creation/activation contract from available callers and the
local verified reference, then integrate running-stage generation. Upstream,
original assets and the separate co-op workspace remain unchanged.

# Earlier milestone 0.17: native task lifecycle with real Windows services

Recorded 22 November 2026. The complete reconstructed Task.cpp contract now has
an explicit native C++ semantic adaptation: eleven roots, intrusive sibling
ordering, five distinct callback passes, literal flag branches and root-mask
quirks, selected-root reset and deferred destruction. Real paired aligned CRT
allocation and Windows QPC replace the console ABI, heap and clock. This runs
authored diagnostic task classes; it does not execute original gameplay classes,
the action loop, automatic SET factories or a stage.

All **37 integrated Win32 Release CTest groups pass**. The three new groups
also pass in Debug and an isolated, genuinely instrumented Win32 Release
AddressSanitizer build. MSVC 19.44.35230.0/v143 and SDK 10.0.26100.0 compile
strictly. The native task suite passes **2,211 checks with zero failures** in
each of these configurations, including 32 literal flag cases, all five passes,
root/mask/reset order, callback visibility, failure-atomic construction, stale
handles, native multiple-inheritance storage and depth/work limits. The CLI
passes **456 checks** for default/one/32 cycles, actual traces, lifecycle,
timing and protected output paths. The platform suite tests exact conversion,
real CRT allocations and actual QPC queries. No sanitizer diagnostics occurred
in these bounded component runs; this is not whole-process or retail validation.

Final review fixed two related service-boundary lifetime gaps: cleanup now stays
guarded through the actual Free service, and Root/Main identities are cleared
after destruction before a post-free service hook can query them. Regression
hooks execute after the genuine CRT free and verify safe queries and rejected
lifecycle reentry through reset/shutdown. An end-sample mutation regression also
ensures a newly exhausted work budget cannot return stale success/counters.

`HeroesTaskInspect --report <local.json> [--cycles 1..32]` observes actual
callbacks, deferred kill, selective reset, retained roots, repeated shutdown,
reinitialization and stale-epoch rejection. Direct Release and Debug runs each
observe 29 native task allocations, 29 frees, zero invalid frees and zero
outstanding native task storage, with a real 10 MHz QPC. Allocation accounting
excludes standard-library/CRT/process storage. All outputs remain ignored.
Retained NOREF maps/imports resolve the actual Kernel32 counter and matching
Release/Debug CRT aligned allocation pair; the sanitizer PE imports confirm
x86 instrumentation.

Upstream HEAD and its forced-cache-bypass clean worktree were reverified; all
38 raw and normalized upstream audit hashes match. The audit's earlier restricted
Git observation is historical, resolved by this integration verification.
Contributor attribution and all deliberate semantic changes are recorded in
TASK_RUNTIME_ADAPTATION.md; independent tests in TASK_RUNTIME_TESTS.md and
production diagnostic in TASK_DIAGNOSTIC.md. Gate 7 is now verified: the fixed
checklist advances to **7/20 (35%)**, without implying 35% of total coding effort.
Next: connect explicit SET binding/factories and reconstructed object behavior
to this runtime. No original assets, co-op files or upstream sources changed.

# Earlier milestone 0.16: optional controller navigation in resource previews

Recorded 22 November 2026. Interactive model, world, scene and collision
previews accept one explicit `--controller 0..3` selection. Navigation is off by
default and polls only while the preview is foreground, non-minimized and in a
supported resource mode. Each active frame maps a fresh real XInput snapshot,
normalizes raw status once through the reconstructed PADClamp, and applies an
authored preview camera policy. Keyboard controls remain available.

Main-stick input pans, substick input orbits and trigger difference zooms. A
new press of A toggles rotation; B resets a stationary default view. Manual
movement pauses rotation, with reset taking priority. Focus loss, minimize,
disconnection and invalid input clear button history, suppressing stale held
actions when focus or connection returns. Time and camera bounds are explicit.
These are host camera controls, not original player or game-camera behavior.

All 34 integrated Win32 Release CTest groups pass. The new 107-check helper,
27-check option suite and headless controller-camera render test also pass in
Debug. Hidden option runs verify neutral gating for every selected slot; they
do not establish foreground hardware navigation. A separate headless test feeds
authored raw snapshots through the real mapping/normalizer and the same
application camera-transfer/draw functions used by interactive previews.

Both configurations render three WARP frames: baseline, controller-changed and
reset. They establish 17,892 non-background pixels and 18,493 changed pixels,
assert the expected camera values and inactive/disconnected neutrality, and
require reset readback to match baseline byte for byte. The test never polls a
physical controller. Config-specific reports and changed-view captures remain
ignored under `build/managed-win32/controller-camera-<config>-self-test.*`.

Source review and authored tests cover the code path and its rendered effect.
Physical controller navigation, actual focus-event delivery during such a trial,
wireless transport, original camera parity and gameplay remain unverified. See
CONTROLLER_PREVIEW.md. Next: audit a host-native task/lifecycle boundary from
the reconstructed source, resolving its GameCube ABI and platform assumptions
explicitly before broader runtime integration. Original assets and co-op stay
separate and unchanged.

# Earlier milestone 0.15: original SET communication-list rebuild

Recorded 22 November 2026. The complete unchanged reconstructed communication
kernel now runs over explicit caller-supplied condition flags and communication
IDs. A genuine owned 2,048-entry native C array and native generator satisfy the
source ABI. One mutex protects arena reset, original execution and a bounded,
validated snapshot; no native address escapes. Every call resets all native
records and returns value links ordered by slot, with `0xffff` empty endpoints.
Membership follows condition bit zero and the requested ID, independently of
serialized list/type presence. This is not activation or object spawning.

All 31 integrated Win32 Release CTest groups pass. The kernel passes 4,864 checks
in each configuration, including 2,411 sequential and 512 concurrent queries;
the CLI passes 34 checks in each. Tests cover every sole-member slot, every ID,
flag bits, complete/sparse chains, result/input lifetime and cross-call/thread
isolation. Debug `/OPT:NOREF` maps retain the complete original function and
real native array with genuine CRT services and no GameCube service substitutes.

`HeroesSetCommunication` requires explicit `--mode serialized-condition-replay`.
It reads the big-endian condition word at slot offset `0x18` and communication
byte `0x2a` from all 2,048 raw slots, including zero list/type entries. An authored
fixture proves those entries participate even with opaque inactive payloads.
The report labels this data interpretation separately from original activation.

Actual Release and Debug comparisons each pass all 256 IDs in seven Seaside
layouts: 1,792 queries, 3,102 eligible records and 83 nonempty lists, zero
discrepancies in IDs, order, head/tail or previous/next links. Expectations come
from an independent one-pass bucket partition, not the original per-ID scan.
Sixteen additional authored end-to-end checks prove all output aliases are
rejected before writes, with input bytes unchanged. Full value-chain reports
remain under ignored `build/set-communication-validation[-debug]/`.

The central loader/factories, activation policy, object models/behavior, enemy
systems and playable stage integration remain unfinished. See
SET_COMMUNICATION.md and SET_COMMUNICATION_REFERENCE.md. Next: connect the
verified input pipeline to optional host preview navigation while keeping the
remaining original runtime boundaries explicit. The co-op workspace and original
assets remain unchanged.

# Earlier milestone 0.14: Windows controller snapshots and original normalization

Recorded 22 November 2026. The port reads all four XInput user slots through the
installed Windows SDK's real XInput 1.4 service, then applies a separately named
host mapping and the unchanged reconstructed `PADClamp`. Raw Windows values,
mapped GameCube-style records and normalized records remain distinct. No rumble
or controller-state write is performed. The pipeline ends before the original
Peripheral/game-button/player conversion code.

The complete pinned `Padclamp.c` text compiles as C++ inside a scoped C-linkage
wrapper, with native copies of four 12-byte status records. Its octagonal
integer normalization and nonzero-error skip behavior execute unchanged. A
scoped C4244 accommodation covers narrowing in the unused circular helper;
that helper and its sqrt call are not emitted by the selected compiler. Both
configurations retain the emitted original helpers under `/OPT:NOREF`, with
genuine CRT dependencies and no substituted device/math services. Upstream's
Matching classification and remaining WIP source comment are recorded separately.

All 29 integrated Win32 Release CTest groups pass. Release and Debug each pass
134,662 normalization checks across 66,817 authored frames, 393,242 independent
mapping checks and 76 CLI checks. Coverage includes every signed-byte stick pair
for both clamp profiles, every signed-16 axis value, every button mask and trigger
pair, every nonzero signed-byte error, four-slot separation and input preservation.
The CLI verifies numeric/sample limits, failed-payload clearing, output aliases
and fresh reports through the real API; those checks need no connected device.

A separate three-sample live Release read observed all four slots disconnected
initially, then slot zero connected in the next two samples: two connected and
ten disconnected observations, zero other Windows errors. Reports remain in
ignored `build/input-validation/`. This proves real polling and pipeline
execution with a connected device, not deliberate button/stick movement,
wireless transport, original calibration or gameplay input parity.

The build's upstream clean-tree check now bypasses Git filesystem-monitor and
untracked caches; this environment's cached status hid newly copied source
files during integration. Source pin checks remain enforced and upstream is
unchanged. See INPUT_NORMALIZATION.md, WINDOWS_INPUT.md and
NEXT_RUNTIME_READINESS.md. Next: the original SET communication-list kernel over
explicit runtime state, keeping missing activation/factory behavior separate.

# Earlier milestone 0.13: original native collision tree point lookup

Recorded 21 November 2026. The bridge compiles the complete unchanged pinned
`octree.cpp` translation unit with real typed allocation services. Serialized
offsets become owned native tables only after the bounded parser and native
float-arithmetic preflight pass. A move-only implementation preserves table and
external-reference addresses until the original destructor releases its header
and flag buffers. A construction ledger handles allocation failures before
original ownership has been established.

The checked API executes the original constructor/destructor,
`GetNodeFromPosition` and `GetCenterPosition`. It preserves positive-side split
ties and outside-root routing. The source writes center X/Z only; the host
explicitly retains the query's Y. Original root-length masking is applied to the
native copy while serialized metadata remains available unchanged. Inline
reference words and external unsigned lists retain their distinct encodings.

The integrated Win32 Release build passes all 26 CTest groups, including 87
authored native-tree checks and 37 CLI checks. The new tests also pass in Debug.
The production Debug CLI links the complete original object with `/OPT:NOREF`
and no test-hook symbols. Fault injection and counters live in a separate
private test-library variant. Invalid geometry/depths, float overflow, three
allocation-failure positions, moves and backing-storage lifetimes are covered.

Independent half-open leaf regions and stepwise float32 arithmetic agree with
actual Release and Debug execution on 16,986 queries per configuration:
35 each for `s01_wt.cl` and `s01_xx.cl`, and 16,916 for `s01.cl`. All 16,785
serialized leaves are covered, including 16,777 in the main file. The main
comparison uses 67 batches of at most 256 points; split boundaries, adjacent
representable floats, outside points and Y preservation supplement interiors.
Node metadata/reference IDs and center float32 values have zero discrepancies.
Complete reports, point manifests and captures remain local and ignored.
Review corrected the oracle's aggregate/error output identity checks. All
planned outputs are now checked before writing; ten additional authored
end-to-end checks prove early alias rejection and unchanged input bytes. The
full actual-file comparisons were rerun successfully after that correction.

This executes the original X/Z cell lookup, not original line/sphere collision
traversal, neighbor selection, surface response or gameplay. The separate
`octreeColli.cpp` readiness issue remains unresolved. See
COLLISION_TREE_READINESS.md and COLLISION_TREE_REFERENCE.md. Next: establish a
useful runtime/object boundary from the reconstructed source before attempting
player integration; retain the existing exhaustive segment policy as a clearly
labelled diagnostic. Upstream and the co-op workspace remain unchanged.

# Earlier milestone 0.12: original collision primitives and host segment queries

Recorded 21 November 2026. The Win32 bridge compiles the complete unchanged,
hash-pinned `calc_colli.cpp` translation unit and exposes its reconstructed
`clDetectLS2T` and `clDetectLSY2T` segment/triangle helpers through checked native
scratch storage. Typed host math adapters resolve the full unit's two external
dependencies; the exposed helpers do not call them. Debug `/OPT:NOREF` linkage
also retains the complete object. The GameCube table square root and unexposed
sphere paths have not been validated as Windows collision features.

The new `collision_query::Segment` policy validates all consumed geometry,
tests every stored polygon once and selects the smallest fraction recovered
from the original rounded contact. Exact fraction ties retain the lowest table
index. Node membership, raw surface attributes and stored normals do not select
or filter surfaces. This is an authored exhaustive host policy, not original
tree traversal or a recovered caller policy.

`HeroesCollisionQuery` runs versioned UTF-8 manifests with at most 256 queries,
bounded input components and local JSON reports. Input/output aliases, existing
linked files and reparse paths are rejected; reports use a flushed temporary
file and replacement. The Win32 Release build passes all 24 CTest groups,
including 1,504 primitive checks, 511 host-policy checks and 24 CLI checks.
A cached PowerShell path invalidated by an app update was corrected before the
successful full rerun; configuration now searches again when that cached path
no longer exists.

The independent binary64 plane/barycentric oracle agrees with actual Release
and Debug CLI execution on 70 queries per configuration: 22 each for `s01_wt.cl`
and `s01_xx.cl`, and 26 for `s01.cl`. These comprise 48 normal-crossing hits on
distinct nearest polygons, 18 misses and four additional main-resource rays
with two analytic hits each. All discrete results, nearest polygon metadata,
complete polygon-test counts and declared contact/fraction tolerances agree.
The minimum accepted competing-surface fraction gap is about `0.00441118`.
Reports, manifests and original contact data remain local under ignored `build/`.

Review found that a binary64 determinant just below the source cutoff could
round above it in source float32 arithmetic. The oracle now quarantines both
sides of its declared cutoff uncertainty band, with an authored counterexample.
That example is an ambiguity check, not a verified hit or clear miss. The gate
change leaves the 70 selected actual-data cases unchanged; current comparisons
pass without widening their numerical tolerances.

Original tree traversal, caller surface predicates, moving collision, player
response and gameplay remain unfinished. Native tree lookup is the next
separate boundary; staged 0.13 work is not part of this checkpoint. GameCube
source rebuild, hardware numerics and retail query parity remain unverified.
See COLLISION_MATH.md, COLLISION_QUERY.md and COLLISION_QUERY_REFERENCE.md.
Upstream remains read-only, original assets stay ignored and the co-op workspace
is separate.

# Earlier milestone 0.11: collision serialization and static diagnostics

Recorded 18 November 2026. A bounded big-endian collision reader now preserves
the header, positions, polygons, adjacency, raw surface/group values, nodes,
packed/external polygon references and every original byte. It checks table
extents/alignment, index budgets, tree reachability and child parent/depth
consistency without casting serialized offsets to native pointers.

The integrated Win32 Release build passes all 21 CTest groups. The independently
authored collision suite initially passed 363 checks in that full run; sixteen
additional isolated alignment/ordering checks then brought it to 379 passing
checks in a targeted rebuild/run. Eleven host option checks include real
hard-link input/output aliases and a case-only output regression found during
review. The authored collision GPU fixture passes alongside existing textured
model/world/scene checks.

All three actual Seaside resources compare independently with zero differing
fields, semantic reconstructed bytes or retained raw bytes. The main file has
8,313 positions, 15,048 polygons, 22,369 nodes and 83,457 reference occurrences;
15,046 distinct polygons are tree-referenced. The reader retains all polygons,
and header depth 13 remains separate from actual deepest node 10. JSON zero signs
can differ semantically; every original sign bit remains exact in raw storage.

All three resources pass WARP diagnostic drawing and 120-frame RTX 5080 runs.
Visible/changed-view pixels are 6,245/6,087 for s01_wt, 6,369/6,229 for s01_xx,
and 880/1,410 for s01. The main capture was inspected. One white material's four
uploaded bytes are read back exactly. Authored colors identify raw attribute/
group combinations and implement no surface response.

This is serialization plus static collision geometry display. Original query
traversal, response predicates, moving geometry, player physics and gameplay
remain unfinished. The next boundary is actual collision math/query execution,
with source limitations audited before binding it to the host. See
COLLISION_FORMAT.md, COLLISION_REFERENCE.md and COLLISION_PREVIEW.md.

GitHub's connected app now has verified private repository read/write access.
Native PowerShell token retrieval remains unavailable in the restricted shell;
the connected API supplies an independent publishing route. Original buffers,
full dumps and captures stay local and ignored; co-op and upstream remain clean.

# Earlier milestone 0.10: combined static Seaside resource preview

Recorded 18 November 2026. Authored version2 manifests can combine explicitly
selected standard DFF, portable world and native GX world resources. Version1
model scenes remain supported. One host camera/depth buffer preserves relative
source positions before authored transforms. Original SET object behavior and
stage visibility are not implemented.

All eighteen Win32 Release CTest groups pass, including extended 73-check scene
fixtures, 22 image-pool checks, and mixed native/portable GPU contribution checks.
The selected Seaside collection combines 54 resources: 52 native and two portable,
85,112 vertices and 84,086 triangles. WARP establishes texture/view contribution
and 23 visible resource contributions. It verifies 9,011,456 unique uploaded bytes:
42 immutable payloads shared by 433 material bindings. The RTX 5080 completes 120
frames, with the actual overview capture inspected.

The unshared collection exceeded the old 128 MiB assigned-image limit. CPU and
GPU payload sharing fixes that without raising the unique-byte budget; per-
material names/samplers remain separate. All 65 textured resources can load using
45 payloads/9,797,888 bytes, but their overlapping sky shells obscure the outside
preview camera and fail resource-contribution checks. The default 54-resource
view explicitly omits the eleven DN resources carrying those shells, including
their other geometry. This is an authored overview selection, not verified
original resource/culling selection. Failed evidence is retained locally.

See SCENES.md and IMAGE_POOL.md. Collision readiness is documented separately;
no collision reader or runtime response is implemented yet. Background worker
usage limits interrupted further delegated work; the current checkpoint was
finished directly. Original assets, captures and tools stay local and ignored.
GitHub upload remains pending the earlier authentication failure.

# Earlier milestone 0.9: native GameCube world geometry

Recorded 18 November 2026. The separate bounded native reader expands indexed
GameCube POS/CLR0/TEX0 attributes and supported VAT-0 triangles, strips and fans
into static host geometry. It validates native wrapper lengths, typed world
trees, descriptor strides, separate U8/U16 indices, display-list windows and
aggregate budgets. The standard world reader still rejects native families;
the inspector and host require explicit `--native` selection.

All fifteen Win32 Release CTest groups pass, including 202 authored native
checks and a synthetic native-world GPU test. All 63 original Seaside RG1s
decode: 84,124 expanded vertices, 84,076 emitted triangles, 133 populated
leaves and 24,914 draw commands. An unchanged, hash-pinned RenderWareFile
`NativeDataGC` constructor, behind a strict compatibility preflight and authored
strip adapter, agrees on every oriented position/UV/RGBA/material triangle in
the actual inspector dumps. This is constrained external native-data conversion
evidence, not an independent world-container/material-plugin or renderer oracle.

Declared world triangles sum to 84,095, nineteen more than the optimized lists
emit after dropping 5,197 repeated-position candidates. Seven resources differ;
the external conversion agrees with the emitted geometry. The cause of the
metadata difference remains unasserted and the reader does not invent faces.

The smallest selected resource (`S01_AFNS_07.RG1`, 12 expanded vertices/eight
triangles) passes WARP geometry/view/texture checks and a 120-frame RTX 5080
run. Its two referenced textures verify 786,432 uploaded bytes. A larger resource
(`S01_ON_09.RG1`, 9,845 expanded vertices/7,201 triangles) also passes WARP;
7,536,640 uploaded texture bytes agree. Captures show static resource geometry,
not an original gameplay camera. The preview deliberately draws both sides.

Original buffers, full dumps, external source caches/tools and captures remain
local and ignored. Native normals, packed attributes, additional UVs/VATs,
matrix indices, GX material effects, original visibility/culling, collision,
animation and gameplay remain outside this milestone. See NATIVE_WORLD_FORMAT.md
and NATIVE_WORLD_REFERENCE.md. Next: combine the resource geometry in a shared
static preview while preserving its original relative coordinates.

# Earlier milestone 0.8: original sparse SET placements

Recorded 18 November 2026. A bounded GameCube SET reader now preserves all 2,048
48-byte slots, active object fields, integer rotations, four opaque groups and
complete misc records. Sparse inactive slots do not terminate scanning. The
reader checks finite active positions, referenced-record bounds and allocation
budgets, and returns no partial layout on failure.

The integrated Win32 Release build passes all thirteen CTest groups, including
36 authored SET checks. `HeroesSetInspect` exports a summary and an explicitly
requested local full dump. A separately authored Python reader compared all
seven original Seaside layouts: P1=564, P2=574, P3=479, P4=492, P5=494, PB=13,
DB=486 active records. Every layout retains 1,024 misc records. All active fields
agree and every original byte round-trips exactly; both discrepancy counts are
zero. Inputs, full dumps and reports stay ignored under `orig/` and `build/`.

This establishes serialization and preservation, not original variant selection,
angle transforms, model assignment, object factories, collision or gameplay.
See SET_LAYOUT.md and SET_REFERENCE.md. Native world conversion remains next.

The 0.7 checkpoint is saved locally as `3d9b0f5`. Remote upload is pending:
GitHub CLI reports invalid credentials and the connected app returned 404 for
this private repository. Local tested checkpoints continue without changing
authentication or the co-op workspace.

# Earlier milestone 0.7: portable Seaside Hill world resource

Revalidated 18 November 2026 in the current managed environment. The new standard
RWWorld reader preserves portable leaf positions, prelight colors, UVs, triangle
order and material references. It validates typed plane/leaf traversal, empty
leaves, material windows and counts before returning static preview geometry.
All native-family flags are rejected, including pre-instanced and reserved native
layouts; the three additional regressions bring the world suite to 42 checks.

The fresh Win32 Release build under `build/managed-win32/` passes all twelve
CTest groups. A one-worker, no-node-reuse build avoids the stalled parallel
build path observed in this environment. No existing build artifacts or original
files were removed. Reference scripts now use an official checksum-pinned Python
3.15.2 embedded runtime in ignored `local/tools/`, leaving system Python alone.

Actual `s01.one` entry55 (`S01_ONS_10.BSP`) passes a separate authored Python
reader with float32-preserving vertex checks and oriented triangle/material
comparison: 1,292 vertices, 1,292 triangles, eleven leaves (nine empty), ten
planes and eleven material entries. There are zero discrepancies. Ten unique
texture names resolve in `textures/s01.txd`; 3,014,656 uploaded RGBA bytes match
their decoded source. WARP drawing shows 2,480 visible, 4,229 changed-view and
2,472 texture-effect pixels. The RTX 5080 completed a bounded 120-frame window
run; its capture shows textured island/track resource geometry.

This is a static subset, not the complete visible level or stage boot. The
native RG1 resources, original visibility selection, original lighting, material
plugins, collision, player/enemy behavior and gameplay remain unimplemented.
Inverse-origin and nonzero material-window semantics remain limited as described
in WORLD_FORMAT.md. Original buffers, dumps and captures remain local and ignored.

Next: native GX world data and original sparse SET placements. See
WORLD_FORMAT.md, WORLD_REFERENCE.md and STAGE_ASSET_AUDIT.md.

# Earlier milestone 0.6: compressed archive resources

Recorded 16 November 2026. A bounded ONE index and Expand2/PRS reader now exposes
real stage and character resource bytes without invoking the retail loader.
The reconstructed chunk reader executes at archive boundaries; decompression is
new checked host code replacing the original unchecked pointer arithmetic.

- All 40 authored archive checks passed, including overlapping references,
  operand truncation, backward/output bounds, end markers and archive padding.
- A fresh exported source snapshot built and passed all ten CTest groups.
  It uses the clean pinned reference checkout and authored default fixtures;
  no original asset is needed by those tests. The separate snapshot avoids
  mixing in the next world's in-progress renderer changes.
- Actual port extraction agrees byte for byte with the separately compiled,
  unchanged MIT Solybum/PRS decoder for all 198 selected entries: 76 in
  `s01.one`, 112 in `s01obj.one`, and 10 in `playmodel/so_dff.one`.
- A textured non-native world resource from Seaside Hill is now available for
  the next reader: `S01_ONS_10.BSP`, entry 55, 54,461 expanded bytes. The resource
  audit found native RG1 worlds alongside portable BSP worlds; these remain
  distinct implementation boundaries.

Original inputs, expanded buffers, external tool sources/binaries and raw
reports stay local and ignored. Source hashes pin the reconstruction's ONE and
Expand2 evidence. No full game loader, native GX world pipeline, skinning or
gameplay is claimed. See ARCHIVE_FORMAT.md and STAGE_ASSET_AUDIT.md.

Next: display the portable textured world subset, then investigate original
placement and native stage resources.

# Earlier milestone 0.5: multiobject scenes

Recorded 16 November 2026. Authored preview scenes now combine several real
objects in their original relative model coordinates, apply per-instance
scale/rotation/translation, and use one camera and depth buffer.

The scene parser passed 33 authored checks. The integrated Win32 Release build
passes all nine CTest groups, including a generated two-object GPU fixture.
The actual-data preview combines three Base/Handle/Top assemblies: nine scene
entries, 894 vertices, 954 triangles and fifteen material ranges. All nine
entries contribute visible pixels in omission tests across two views. GPU
checks also establish rotation and real-texture contribution and verify
540,672 uploaded texture bytes. The RTX 5080 completed 120 window frames; its
capture was visually inspected.

Keyboard orbit/pan/zoom/reset/spin controls are implemented; manual keyboard
interaction remains unverified. The scene is an authored layout, not original
SET placement or a playable stage. See SCENES.md and WINDOWS_HOST.md.

Next work is the compressed ONE archives and actual stage/object resource paths.
Original assets, scene captures and raw evidence stay local. The co-op workspace
and upstream reference remain unchanged.

# Earlier milestone 0.4: textured static game models

Recorded 16 November 2026. The Windows host now renders actual standard DFF
static models with their referenced GameCube textures. It still does not boot
the game or load a stage.

- New bounded host code reads clumps, frame hierarchies, one-morph non-native
  geometry, UV/prelight arrays, packed triangles, material reuse and atomics.
  Frame-world transforms are applied before rendering. The already pinned
  reconstructed chunk-reader units execute at structural boundaries; a full
  original RenderWare loader is not executed or represented as complete.
- The DX11 path draws indexed geometry with perspective/depth, material and
  vertex color, named texture bindings and base-level sampler addressing.
  Every uploaded material texture is read back and compared with decoded RGBA.
- Win32 Release /W4 /WX build and all seven CTest tests pass: 54 maths checks,
  25 resource checks, 31 texture checks, 36 model checks and three GPU tests.
  Authored DFF/TXD fixtures keep the default build independent of game assets.

## Actual model results

An independently authored Python parser checks the source data using conventions
corroborated by pinned public librw source. It compares counts, bounds, every
flattened position/UV/prelight color, material metadata and oriented triangle
corners. This is independent code, not execution of another engine loader.

| Actual model | Geometry/materials | Independent data result | DX11 WARP result | Hardware window |
| --- | --- | --- | --- | --- |
| `obj09_PropellerLeafBase.dff` | 54 vertices, 48 triangles, 1 material | 0 discrepancies | 10,027 visible, 11,033 rotation-changed and 10,027 texture-effect pixels | RTX 5080, 120 frames |
| `obj09_PropellerLeafTop.dff` | 177 vertices, 210 triangles, 2 materials | 0 discrepancies | 7,023 visible, 7,993 rotation-changed and 7,023 texture-effect pixels | RTX 5080, 120 frames |
| `rain_ita.dff` | 25 vertices, 32 triangles, 4 translated frames | 0 discrepancies | Not run | Not run |

Base resolves `d_propa6`; Top resolves `d_propc1` and `d_propb6` from
`textures/stg09.txd`. The GPU checks verified 16,384 and 81,920 uploaded texture
bytes respectively. The draw test compares two orientations and the same model
with real textures versus forced-white bindings, so a cleared target or untextured
draw cannot pass. Both hardware captures were visually inspected. The additional
rain model data check exercises a nonidentity frame hierarchy.

Original assets, full model dumps, raw reports and captures remain local under
ignored `orig/` and `build/model-validation/`. The upstream reference checkout
and co-op workspace were not edited. Repository progress contains source and durable
findings, not assets or raw model dumps.

This is a static unlit model preview. Native GX geometry, skinning, animation,
multiple UV sets/morph targets and clump cameras/lights are unsupported. Original
material plugins, scene lighting, alpha sorting, collision and gameplay are not
implemented. The original GameCube source build and console framebuffer parity
remain unverified.

Next: investigate scene/archive object placement and load several actual objects
into one scene, then address the remaining platform/gameplay dependencies.
See `MODEL_FORMAT.md`, `MODEL_REFERENCE.md` and `WINDOWS_HOST.md`.

# Earlier milestone 0.3: actual texture conversion and DX11 display

Recorded 16 November 2026. The port now displays selected textures from the
verified GameCube reference. It still does not boot menus or run a stage.

- New bounded host code reads native texture payloads using the three unchanged
  reconstructed chunk-reader units at container boundaries. The original full
  GameCube texture loader is reference evidence, not an executed engine path.
- Supported base-level codecs: I4, I8, IA4, IA8, RGB565, RGB5A3, RGBA8, C4,
  C8 and CMPR. C4/C8 palettes support IA8, RGB565 and RGB5A3. Full serialized
  mip-chain bounds are validated; only the base level is decoded/displayed.
- A texture-preview mode uploads RGBA to D3D11 and draws a point-sampled quad
  with aspect preservation and a checkerboard alpha background. Cube mode remains.
- Win32 Release /W4 /WX build and all five CTest tests pass: 54 maths checks,
  25 resource checks, 31 texture checks, the original DX11 cube test and a new
  asset-free GPU texture test with authored opaque/partial/transparent pixels.

## Actual reference results

The independent oracle compiles Dolphin's unchanged generic decoder and original
helper headers at commit `d5a4f48d9b852d26db045831009759e79e508034` in ignored
local storage. Its implementation is not linked into the port.

| Selected actual texture | Format | Independent RGBA differences | WARP composite mismatches | Hardware window |
| --- | --- | --- | --- | --- |
| `startLoad.txd`, index 0, `loadone`, 64x64 | C8 / RGB565 palette | 0 of 16,384 bytes | 0 of 4,096 pixels | RTX 5080, 120 frames |
| `event0002.txd`, index 0, `walky_talky_t2`, 128x128 | CMPR | 0 of 65,536 bytes | 0 of 16,384 pixels | Not run |
| `playmodel/be.txd`, index 0, `bee_t64_2`, 64x64 | RGB5A3 | 0 of 16,384 bytes | 0 of 4,096 pixels | RTX 5080, 120 frames |

Uploaded source RGBA is read back and compared exactly. Composite RGB tolerates
one UNORM rounding step; output alpha must equal 255. The actual bee texture
contains 2,940 zero-alpha and 134 partial-alpha pixels. RGB under zero alpha is
included in the independent comparison. Both hardware captures were visually
inspected, showing the loading rings and the bee texture over the background.

Raw input/output hashes, reports, RGBA buffers and captures remain ignored under
`build/texture-validation/`. Public GPL oracle source/binary stays in ignored
`local/texture-oracle/`. The upstream reference checkout and co-op workspace
were not edited.

This validates selected base-level pixels against an independent CPU decoder and
their DX11 upload/display. It does not establish original-game filtering,
materials, gamma, animation, camera or final console framebuffer equivalence.
Menu/gameplay dependencies, model geometry, input, audio and saving remain.

Next: load one model's geometry and material references, attach its decoded
texture and render the first static game object. See `TEXTURE_FORMAT.md`,
`TEXTURE_REFERENCE.md` and `WINDOWS_HOST.md` for exact implementation boundaries.

# Earlier milestone 0.2: verified references and resource headers

Recorded 16 November 2026, after the user supplied the North American GameCube
revision 0 RVZ. The host still does not boot menus or run a stage.

- **Reference inputs verified:** `G9SE8P`, revision 0. The actual decompressed
  disc matches the known SHA-1
  `dd752c8aa64f2f043c32be0f0bd5b8617357bfe6` and dtk's bundled Redump entry.
  The extracted main executable and seventeen configured modules pass all
  eighteen expected input hashes from the clean pinned reconstruction.
- **Resource code executes on Windows:** three unchanged reconstructed
  RenderWare chunk units run through explicit bounded Windows read/skip,
  error and little-endian adapters. Unknown payload schemas stay unknown.
- **Actual resource inspection:** all 236 standalone streams (213 texture
  dictionaries, 23 models) pass top-level header and payload-bound checks.
  The payloads are not decoded or displayed.
- **Validation:** Win32 Release /W4 /WX build passes; 54 matrix checks, 25 resource
  checks and actual headless DX11 rendering pass (3/3 CTest tests). Import reuse
  and full resource inspection pass. Missing/corrupt originals, wrong-region
  headers, wrong/missing whole-disc hashes and protected report paths were
  independently rejected. The upstream checkout remains unchanged.
- **Repeatability:** public analysis tool checksum is pinned. Import requires
  the exact decompressed SHA-1 rather than trusting the tool's exit status.
  Extraction completion is tied to the image and file count. Game images,
  extracted files and raw evidence remain in ignored local directories.

The actual GameCube source build, objdiff and runtime comparison have not been
run. The original CodeWarrior toolchain is not configured. Passing input hashes
does not establish source reconstruction completeness or source-build matching.

Next: investigate ONE archives and one native texture/model payload, then
connect its decoded resource to the Windows renderer. Current renderer output
remains authored diagnostic geometry. The full menu/gameplay dependency map,
animation, input, audio and saving remain future work.

See `REFERENCE_VALIDATION.md` and `RESOURCE_STREAM.md` for exact commands and
scope. The following section preserves the earlier graphics milestone.

# Earlier milestone 0.1: Windows maths and DX11 host

Recorded 16 November 2026. This milestone executes a reconstructed game-code
component on Windows. It does not boot Sonic Heroes, display menus or load stages.

## Implemented

- Separate source/build workspace; no changes to the existing PC co-op project.
- Pinned public reconstruction at
  `c1a87472d74ce6a82051d9340e4c4f1e32276c53`, with commit, cleanliness and source
  hash checks. The upstream checkout remains unchanged.
- Original reconstructed `matrix.cpp` compiled unchanged with six explicitly
  identified host math adapters and safe host stack access.
- Native Win32/D3D11 diagnostic using that component, authored cube geometry,
  frame-limited operation, actual render captures and JSON reports.
- Repeatable Windows fetch/build/test scripts, attribution and porting notes.

## Observed validation

| Check | Observed result | Meaning |
| --- | --- | --- |
| Release build | MSVC 19.44.35230, Win32, Windows SDK 10.0.26100.0; warnings treated as errors | Current host sources compile and link. |
| Matrix execution | 54 checks, zero failures | Tested host contracts include transforms, composition, inverse, camera access, aliases, stack bounds and replacing an unwritten matrix. |
| CTest | 2/2 passed | Matrix execution and actual headless D3D11 rendering/readback passed. |
| WARP rendering | Microsoft Basic Render Driver, feature level 11.0, 128x128, two frames; 3,283 colored pixels and 3,879 changed pixels | Synthetic transformed geometry is drawn and changes with rotation. |
| Hardware window/swap chain | NVIDIA GeForce RTX 5080, feature level 11.0, 960x640, 120 frames, exit code 0 | The native hardware path creates a window and renders. First-frame GPU readback was visually inspected. This was a bounded hidden-window run, not a performance benchmark. |
| Fresh reference setup | Newly cloned reference checked out and all pinned file hashes passed | Fetch works even when the remote HEAD already equals the pin. |
| Reference integrity | Clean checkout at the pin after validation | Host work did not modify the public reconstruction. |

Raw logs, adapter reports and BMP captures remain in ignored `build/win32/`;
the setup regression checkout remains in ignored `local/fetch-regression/`.
Hardware mode does not calculate the headless test's pixel counters, so its
zero counter fields do not assert an empty render.

## Limits

At milestone 0.1 the user had supplied only the Windows PC game; GameCube inputs
arrived afterward (see current milestone above). A matching console source
build and retail runtime comparison remain unavailable. Host math has not
established console floating-point or flag parity.

No game assets, game executable or proprietary SDK is included. PC and
GameCube assets have not been proven interchangeable. Menus, gameplay,
animation, audio, input, saving, stage modules and a RenderWare/GX resource
bridge are not implemented. Interactive resize/minimize behavior has not been
manually verified.

## Next work

1. The input strategy now uses the verified local GameCube reference. Investigate
   actual archive/resource payloads after the completed header inspection.
2. Record remaining boot/module dependencies and select the next reconstructed
   unit with a meaningful Windows execution path.
3. Add explicit Windows timing, file and input services and renderer resource
   boundaries as those dependencies require them.
4. Attempt one real scene only when its formats and runtime dependencies are
   understood. Menu/stage boot is a later milestone, not an existing feature.

## Co-op coordination

The user-requested dgVoodoo2 note was queued in Claude's existing
"Sonic Heroes (CO-OP MODE)" chat. The UI confirmed one queued message;
processing or acknowledgment of that message was not observed. Claude's chat
already showed dgVoodoo2 work underway in the separate co-op test copy.
See `DGVOODOO_HANDOFF.md` for the persisted handoff.
