# Translating solid query foundation

`stage_solids::World` is an authored host component with up to 64 translating
axis-aligned boxes. Session now owns the world and Team consumes its published
translations. It does not create original SET objects. Gate 12 remains unchecked.
Authored moving-solid rendering is available; broader response qualification
remains unfinished.

Each insertion gets a process-unique, nonzero, monotonically allocated identity.
Removed/reused slots and separate worlds cannot alias an old support identity.
Worlds cannot be copied or moved. There is one simulation owner; the registry
itself is not thread-safe. The atomic identity allocator only prevents identity
collisions across worlds, not concurrent access to one world.

`Publish` validates the whole bounded update batch before mutation. Invalid,
duplicate, stale and foreign identities reject the batch without advancing any
transform. Every admitted object has previous/current positions. Omitted
objects become stationary for that interval, preventing stale platform velocity.
Positions are finite within 100,000 units; positive half extents are bounded
between 0.1 and 1,024. Exhausted capacity or identity space fails explicitly.

`Support` intersects the foot segment with moving box tops in relative space,
including the footprint at the contact time. It rejects upward/tangent relative
travel and returns the earliest downward crossing and its local anchor.
`Anchor` maps that anchor to either transform endpoint; the caller still must
sweep any remaining carry displacement against the rest of the world.
`Sweep` tests the moving sphere against all box faces using the existing
authored sphere/triangle primitive and relative motion. It can detect a moving
wall striking a stationary sphere. A fully contained sphere gets a finite
outward penetration; no unbounded depenetration or response loop runs here.

Both queries accept a validated `[begin,end]` sub-frame interval (default
`[0,1]`). Returned fractions are local to that query and returned `time` is
absolute within the published frame. The box poses are interpolated at both
query endpoints before relative movement is formed. A zero-length time
interval freezes object motion while still testing the supplied body segment.
This allows future slide/landing response to query only the remaining frame,
without replaying an object's motion from time zero. Initial penetration is
evaluated at `begin`, not at the original frame pose.

The focused test executable checks identity/slot reuse, capacity, atomic failed
publication, stationary intervals, local anchors, upward/tangent rejection,
moving deck crossings, moving-wall contact, contained spheres and translated
queries at +/-90,000 units. It does not prove coupled response, crushing,
rotation, scale changes, object factories, or retail physics parity.

`Move` supplies a bounded relative sliding response against these boxes and
optional static terrain. It records up to eight path endpoints with absolute frame times, object
identities and normals. Inward movement is removed relative to the contacted
object's remaining translation, retaining moving-wall pushes. Penetrations use
a small outward separation. If the work limit is reached, `limited` is true
and remaining movement is discarded; this does not guarantee a nonpenetrating
answer for an impossible gap. The stage integrator must handle that condition
explicitly before using this as player movement. Terrain uses the same body
attribute mask and geometric walkability rule as the existing static solver.
Terrain and object hits compete for earliest contact during every iteration;
terrain has no carried velocity. Object identity zero denotes static terrain
or a free endpoint (distinguished by its zero normal).

The expanded 52-check suite passes in all four Windows configurations, covering
sliding, a moving wall pushing a stationary body, late-interval response,
ordered corner contacts and an impossible gap. Current logs are
`build/surface-verification-current/response-*-{build,test}.log`. That checkpoint
had no Session/Team call site or rendered moving-object behavior.

The combined terrain/object response expands verification to 56 checks per
configuration. Tests cover terrain-first and object-first ordering, retained
tangent motion, an object pushing toward an impassable static wall, and excluded
terrain. In the trapped case the work cap is reported without tunneling through
the static wall. Current logs are `build/surface-verification-current/mixed-*`.

On 30 November, all 46 focused checks passed in Win32 Release, Debug, Release
AddressSanitizer and x64 Release. Sub-frame tests compare full-frame versus
late-interval contact times, early misses, frozen geometry, initial overlaps
and rejection of reversed/out-of-range/nonfinite intervals even in an empty
world. Logs remain in `build/surface-verification-current/solids-interval-*`.

## Initial Session/Team integration (30 November)

Session owns the world before Team and publishes one validated transform batch
at the beginning of Tick. AddSolid and RemoveSolid manage authored boxes;
Solids exposes a read-only view. No original SET factory is inferred. Invalid
publication rejects the tick before player movement, history or task execution.

Team records either a static polygon or a solid identity/local foot anchor.
On frames containing solids, planar steering is accumulated before one timed
movement pass. Grounded strides retain short slope-following subdivisions,
partitioning platform time between them. Airborne support queries use the
resolved body path and select the earlier terrain or object crossing. Remaining
platform carry after landing is itself swept over the remaining interval.
Standing members revalidate support, and removal, jump and spring launch detach
it. Moving walls can hit idle members. Reports add `team_ground.solid` with
identity and local coordinates; original polygon attributes are not invented
for authored boxes. Empty worlds without saved solid support use the established
static movement path.

The Team suite now has 1,046 checks, including landing, horizontal/vertical
carry, stationary publication, jump/spring detachment, removal, mid-frame lift
catch, descending support, walking off a finite deck, wall pushes and steep
slope dash traversal. Seven Session checks cover transform ordering, atomic
invalid publication, omitted updates, removal and shutdown. The isolated solid
suite retains 56 checks. These focused suites passed Win32 Release, Debug,
Release AddressSanitizer and x64 Release. Evidence is local under
`build/surface-verification-current/team-solids-*`.

The complete Win32 Release build and 67/67 CTest groups also passed, including
existing render regressions. Moving platforms are not present in those captures;
the other three configurations ran the three focused physics/session groups,
not the full rendering suite for this checkpoint.

## Different-height support transitions (1 December)

A focused Team fixture places adjacent stationary boxes at top heights 0 and
1.5. The leader walks from the lower support to the higher one and back. Each
transition must select the new box identity, settle at its top height, and
avoid unresolved body overlap or a contact-limit hit. The support handoff
passes in Win32 Release, Win32 Debug, Win32 Release AddressSanitizer and x64
Release; the full Team suite reports 1,119 checks in each configuration.

The existing authored elevator/barrier host renderer was rerun in all four
configurations. It passed 16 D3D11 WARP captures per configuration (64 total).
Those captures validate the rendered moving-solid demo and its host execution;
they do not render the different-height transition fixture. This checkpoint
adds qualification coverage only. The boxes remain caller-published host
fixtures, and no original moving SET object, concurrent support motion,
rotating solid, character-specific shape, crush policy or retail parity is
claimed. Gate 12 remains unchecked.

## Host task-owned solid pose tracks (1 December)

`Session::TrackSolid` attaches one bounded, finite translation sequence to an
existing solid identity. A track stages its next pose through the host-only
pre-physics task pass. Session merges staged poses with caller updates and
publishes the batch before Team movement. The task cursor advances later in the
original Exec pass, so a rejected publication can retry the same pose on the
next tick. The added pass is separate from the original five task passes and
does not consume their lifecycle signals.

The Session regression covers a rider following a task-owned deck, an invalid
non-finite replacement, an atomic rejection when a caller update conflicts
with the staged track pose, retry of that same pose, completion, removal and
clean shutdown. The rendered elevator/barrier host demo now uses this path.
Win32 Release, Debug, Release AddressSanitizer and x64 Release each passed the
focused task-runtime, Team, Session and solid-render groups. The task-runtime
suite reports 2,263 checks and Team reports 1,119 in each configuration; the
Win32 Release Session log reports 13 checks, and its CTest group passed in all
four configurations. Each renderer run passed 16 D3D11 WARP captures, 64 total.
The full Win32 Release build and all 68 CTest groups passed.

These are host-authored translation sequences with bounded capacity, not
recovered SET constructors, callbacks or original task semantics. They do not
qualify a support handoff between two concurrently moving solids, rotation,
character-specific geometry, materials, crush/death response or retail parity.
Gate 12 remains unchecked.

## Authored host rendering

The host draws blue boxes from the same `World::Body::current` transforms and
half extents used for collision. The stage camera/origin is shared with terrain
and team models. An omitted-solid redraw measures the actual visible contribution;
removal clears geometry and the reported support identities. JSON reports include
`team_ground.solids` and `solid_visible_pixels` alongside the member-local anchors.

`--team-solid-demo` requires team assets, terrain and a bounded frame count, like
the other team demos. It places an authored platform below the starting formation
and a stationary barrier ahead of the leader. The deck lifts four units during
ticks 60-68, then travels sideways into the barrier during ticks 68-100. The
leader stops with platform support and reports wall contact. The team jumps at
tick 120; both boxes are removed at tick 180. These are diagnostic host
controls, not recovered SET object behavior.

`tests/stage_solids_render.ps1` uses authored triangle models for all four rosters.
It checks captures at frames 100, 135, 175 and 200: supported travel and barrier
contact, airborne jump, re-landing and removal with return to terrain. All three
models and both boxes must contribute visible pixels; support anchors must agree
with the rendered transform, and removal must leave zero box pixels. Captures
and generated fixtures stay in ignored build directories.

All 16 WARP runs passed in Win32 Release, Debug, Release AddressSanitizer and
x64 Release (64 runs total), along with the focused Team, solid and Session
suites. All 16 Win32/x64 Release capture pairs are byte-identical. Captures of
supported travel and the airborne jump were visually inspected: the blue box
and all three authored models are visible. Logs and the capture comparison
are under `build/surface-verification-current/solid-render-*`.
The full Win32 Release build passed 68/68 CTest groups. The other three
configurations ran the four focused physics, Session and solid-render groups.

## Blocked terrain steps and carry

A regression with a distant solid exposed a difference from the established
static path: walking up a slope into a ceiling could leave the feet below the
slope and lose support. The mixed path now records contacts from its vertical
support adjustment and tries a swept return to the last supported terrain
sample when the ceiling refuses the step. It accepts that return only if the
endpoint is reached at the current object poses, and never rewinds a path that
received a moving-object contact. Support is re-probed at the actual adjusted
feet so a changed X/Z position cannot retain a stale local anchor.

Tests cover 30 blocked-slope ticks, a deck carrying a member into a wall,
continued support while the deck remains underneath, and transfer to terrain
after the deck slides away. An impossible lift/ceiling gap reports the bounded
solver limit without retaining false platform support. This is detection and
bounded response, not a completed crush/death or recovery policy.

`stage_follow_tests --check-real-solids <collision.cl>` activates the mixed
movement path with a distant stationary box, then runs the original-terrain
route checks. The distant box deliberately does not intersect the route: this
qualifies mixed-path terrain movement, not original moving-object behavior.

The Team suite now passes 1,081 checks. In Win32 Release, Debug, Release
AddressSanitizer and x64 Release, both `--check-real` and `--check-real-solids`
pass 896 original-terrain checks each. The five focused movement, physics,
Session and solid-render groups pass in each configuration, including 64
authored WARP runs. All 16 current Win32/x64 capture pairs remain byte-identical.
Evidence stays under `build/surface-verification-current/blocked-step-*`.
The complete Win32 Release build and 68/68 CTest groups passed with this fix.

## Final overlap and local recovery

`World::Overlap` evaluates the body sphere at one frozen transform time using
the same object/terrain body predicates as movement. It reports penetration
greater than the solver's .001-unit separation tolerance, including identity,
depth and normal. Walkable terrain remains owned by foot support. A work-cap
hit is not evidence of final penetration: initially overlapping walls can
separate during the frame while the early-time response still reaches its cap.

On mixed-world frames, Team checks each member's actual final body pose. An
overlap clears support, action and spring momentum instead of treating the
member as safely grounded. A second bounded, zero-displacement solve at time 1
may recover an initially impossible gap that has since reopened. Recovery is
accepted only when the result has no reported overlap, does not exhaust the
solver and moves at most one body radius. Otherwise the overlap stays explicit.
This does not replay object movement or implement retail crush damage/death.

Reports distinguish `body_limits`, current per-member `body_overlap` records,
`body_overlap_ticks` and accepted `body_recoveries`. A recovered member can
subsequently land normally after the gap reopens. Tests separately cover a
touching deck, penetration depth/identity, pose-time selection, a persistent
impossible gap, a capped solve whose final obstacles are clear, static surface
exclusion, invalid inputs and reopening a lift/ceiling gap. The normal platform
render fixtures require zero overlaps and recoveries.

Verification: 1,084 Team checks and 65 isolated solid checks pass in Win32
Release, Debug, Release AddressSanitizer and x64 Release. All five focused
movement/physics/Session/render groups pass, including 64 authored WARP runs;
the 16 Win32/x64 capture pairs remain byte-identical. Each configuration passes
896 mixed-path original-terrain route checks. The complete Win32 Release build
and 68/68 CTest groups pass. Evidence is local under
`build/surface-verification-current/overlap-*`.

## Spring contact response

Spring flight selects `Response::Stop` instead of the normal sliding response.
The mixed solver discards the remaining requested impulse on body contact,
but continues the interval and applies a moving wall's remaining normal push.
Stopping at the contact and freezing object time would incorrectly leave the
member inside a wall that keeps moving. Walking, ordinary airborne steering
and platform carry retain sliding response.

A regression compares an oblique spring launch against terrain and an
equivalent box. The old mixed path spent the remaining tick sliding upward
after impact; it now stops at the contact height. The terrain-only solver's
existing .01-unit pre-contact clearance is allowed explicitly in the comparison;
the mixed solver retains exact contact time. Additional checks cover continued
moving-wall push, mid-frame landing on a translating/rising deck, and no replay
of spring momentum or platform movement after landing. This preserves host
spring semantics; it does not establish retail player collision parity.

Verification: the complete Win32 Release build and 68/68 CTest groups pass.
Seven focused movement, spring, solid, Session and rendering groups pass in
Win32 Release, Debug, Release AddressSanitizer and x64 Release. These include
2,302 spring checks, 1,084 Team checks and 67 isolated solid checks. Each
configuration also passes 896 mixed-path original-terrain route checks.
Evidence remains local under
`build/surface-verification-current/spring-solid-final-*`.

## Descending carry onto terrain

A member standing on a descending box now sweeps its feet against terrain along
each resolved body segment. Previously only airborne members used this sweep;
the endpoint support probe could miss a floor crossed by a large lift movement.
Walkable terrain is foot-owned, so body response alone could not prevent this.

At contact the member stops following the lift, resolves any remaining moving
objects over the rest of the interval, and revalidates its support. The regression
first failed on a diagonal descent through a floor. Six added checks cover lift
acquisition, exact crossing position, continued lift departure, a later moving
wall, and endpoint contact followed by further descent. They are authored host
physics checks, not recovered elevator SET behavior or retail parity.

Verification: 1,090 Team checks; the full Win32 Release build and 68/68 CTest
groups; seven focused movement, spring, solid, Session and rendering groups in
Debug, Release AddressSanitizer and x64 Release. Each of the four configurations
also passes 896 mixed-path original-terrain route checks. Local evidence:
`build/surface-verification-current/descending-*`.

## Carry into rising terrain

The terrain foot sweep now applies to every platform-carried response segment,
not just downward movement. Whether the path enters terrain depends on its
projection onto the face normal, not the sign of world-space vertical motion.
A horizontal deck movement can cross an upward ramp; restricting the sweep to
descending paths allowed the rider to pass underneath it.

A failing regression now passes: a deck travels 60 units horizontally toward
a ramp starting 10 units away. The rider transfers to the ramp at the first
foot contact and stays there when the deck continues beneath it. The existing
query rejects movement tangent to or away from the face, and preserves surface
filters. This is host-authored support response, not retail qualification.

Verification: 1,093 Team checks; full Win32 Release build and 68/68 CTest groups;
seven focused movement, spring, solid, Session and rendering groups in Debug,
Release AddressSanitizer and x64 Release. All four configurations pass 896
mixed-path original-terrain route checks. Evidence stays local under
`build/surface-verification-current/ramp-carry-*`.

## Interacting deck and barrier fixture (1 December)

The moving deck first raises its rider four units. It then travels right as the
barrier moves left, bringing both boxes into contact with the supported rider.
The Team regression confirms the leader remains supported at the collision
boundary, records wall contact, reaches no body work limit and has no final
overlap. After both boxes are removed, the rider returns to the static terrain.
Another Team case sweeps a barrier across a rider on a stationary deck, checks
the pushed position and support, then moves the barrier away and confirms the
rider is not pulled or pushed a second time.

The updated host and Team test pass with the Visual Studio 18 2026 generator in
Win32 Release, Win32 Debug, Win32 Release AddressSanitizer and x64 Release;
`stage_team_tests` passes **1,101 checks** in each. The complete Win32 Release
build and all **68 CTest groups** pass. The render regression passes all 16
four-roster WARP captures in each configuration (64 captures total) on
Microsoft Basic Render Driver, with wall-contact, support, visibility, jump
and removal assertions. Its three character meshes are authored triangle
fixtures and the boxes are diagnostic host geometry. This is software-rendered
host evidence, not a GPU-driver check, original game asset render, recovered
SET behavior or retail compatibility result. Captures remain under each
configuration's `solid-render-Release/` or `solid-render-Debug/` build folder.

This advances two interacting-solid scenarios; it does not qualify general
blocked carry, complex support transfers, crush/death behavior or recovery.
Gate 12 remains open.

## Adjacent-deck support handoff (1 December)

A Team regression starts on one of two overlapping, coplanar boxes and walks
across their seam. It checks that the stored support ID changes to the second
box, then moves that box 20 units while the first remains still. The rider
finishes 20 units farther along with support still attached to the second box.
This isolates a level support handoff followed by carry; the concurrent-motion
case is qualified separately below.

The Team suite passes **1,123 checks** in Visual Studio 2026 Win32 Release,
Win32 Debug, Win32 Release AddressSanitizer and x64 Release. The Win32 Release
full build and all **69 CTest groups** pass. The renderer also passes **16 WARP
captures per configuration** (64 total) on Microsoft Basic Render Driver, but
it exercises the separate authored elevator/barrier scenario rather than this
handoff. These are synthetic host checks, not recovered SET motion or retail
gameplay.

## Concurrent support motion (1 December)

The Team regression walks from one adjacent deck to another while both decks
translate together. It then moves them at different rates and in opposite
directions over consecutive ticks. The leader remains attached to the arriving
deck and follows only its transform; the departed deck's motion is not replayed.
These cases report no body work limit or final body overlap.

The concurrent host demo runs all four rosters at frames 60, 70, 80 and 100,
covering both sides of the handoff. Its WARP report checks support identity,
support-anchor agreement with the current rendered deck transform, visibility
of all three authored character models, clean shutdown, and zero body limits,
void recoveries and body overlaps. All 16 runs pass in Win32 Release, Win32
Debug, Win32 Release AddressSanitizer and x64 Release (64 runs total) on
Microsoft Basic Render Driver. Win32 Release builds the full tree and passes
all 69 CTest groups; Team plus both solid-render groups pass in the other three
configurations. The Team suite passes 1,123 checks in each configuration.

These are bounded, synthetic host fixtures with diagnostic boxes and authored
character meshes. They do not establish original SET object motion, original
asset rendering, GPU-driver behavior or retail collision parity. Support
handoffs with unequal heights, moving terrain edges, obstructed carry, general
blocked-carry recovery, crushing/death policy, rotation, character-specific
shapes and material behavior remain open.

## Remaining integration and qualification

This is an initial translating-box integration, not a completed collision gate.
Interacting-solid traversal on original terrain, general blocked-carry
recovery beyond the bounded local attempt, crush damage/death policy,
complex support transfers beyond the adjacent level-deck and 1.5-unit height
step cases and precision at distant coordinates need further qualification.
Work-cap hits increment `body_limits`; no crush damage/death policy is
implemented. Rotation,
character-specific shapes and material behavior are also unfinished. Do not
claim retail physics parity.

Next exercise obstructed carry and mixed terrain/platform edges, then connect
decoded original stage-object motion to the task-owned host tracks. Do not add an
unchecked final platform offset: it would bypass relative contacts and replay a
full frame after a mid-frame landing.
