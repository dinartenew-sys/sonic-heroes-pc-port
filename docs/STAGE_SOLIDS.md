# Translating solid query foundation

`stage_solids::World` is an authored host component with up to 64 translating
axis-aligned boxes. It is not yet used by Session or Team and does not create
original SET objects. Gate 12 remains unchecked. This component has no new
render path; rendering and collision response require subsequent integration.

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
`build/surface-verification-current/response-*-{build,test}.log`. There is still
no Session/Team call site or new rendered moving-object behavior.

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

## Next integration

Session must own the world and publish coherent transforms before Team moves.
Team needs tagged static/object support identities, local anchors and explicit
interval time for resolved slide segments. Both body-call sites and all foot
queries must participate in the same earliest-contact choice. Carry must use
the remaining interval after landing, avoid double application, and stop or
detach when blocked. Stationary members must revalidate support after removal
or platform movement. Jump/spring launches must detach immediately.

Do not simply add the final platform offset after moving the team: that skips
relative contacts, permits tunneling, and treats a mid-frame landing as a
full-frame ride. Rotation needs a separate continuous-motion contract; this
translation-only primitive does not silently approximate rotating solids.

After response integration, add moving-platform/solid rendering, all-roster
host fixtures, simultaneous terrain/object ordering, blocked carry/crushing
and removal tests, then the full four-configuration build/render matrix.
