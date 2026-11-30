# Translating solid query foundation

`stage_solids::World` is an authored host component with up to 64 translating
axis-aligned boxes. Session now owns the world and Team consumes its published
translations. It does not create original SET objects. Gate 12 remains unchecked.
Moving-solid rendering and broader response qualification remain unfinished.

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

## Remaining integration and qualification

This is an initial translating-box integration, not a completed collision gate.
Moving-platform rendering, all-roster visual fixtures, sustained original-terrain
traversal with solids present, blocked step/carry recovery, crushing policy,
multiple interacting supports and precision at distant coordinates need further
qualification. Work-cap hits increment body_limits; no crush damage/death policy
is implemented. Rotation, character-specific shapes and material behavior are
also unfinished. Do not claim retail physics parity.

Next add visible authored platforms and host-driven transform fixtures, exercise
obstruction/support transitions and all rosters, then run the complete build and
render matrix. Do not add an unchecked final platform offset: it would bypass
relative contacts and replay a full frame after a mid-frame landing.
