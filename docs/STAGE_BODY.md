# Stage body collision

Checkpoint 0.34 adds a host-authored continuous body sweep to the existing
terrain diagnostic. Every team member uses a sphere of radius four stage units,
centered four units above its foot. This common diagnostic shape does not
describe each character's original collision volume or match the animated mesh.

The original downward segment/triangle calculation still owns foot support and
landing. Upward-facing triangles up to 60 degrees remain one-sided support;
the body sweep skips them. Other triangles, including steep walls and
downward-facing ceilings, block from both sides. Surface attribute bits do not
yet select special collision behavior.

## Motion and response

The sweep analytically finds the first entering contact with a triangle face,
edge cylinder or vertex sphere. It uses double intermediates with float input
and output. A broadphase queries the existing X/Z polygon-bounds tree using
the whole swept sphere, and file order resolves equal candidates. Tangent and
outward movement from a touching face remain free.

Movement stops just before contact with a 0.01-unit separation. Walking and
ordinary airborne movement project remaining displacement along the contact
plane. Supported floor-height adjustments and spring impacts use stop mode.
Initial overlap receives a separating correction.
Opposed overlaps in an impossibly narrow gap stop immediately. Otherwise a
query permits at most eight contact/correction iterations and drops remaining
motion when that bound is reached. `team_ground.body_limits` reports this
condition; it is not a claim that arbitrary intersecting geometry can always
be resolved.

The public query accepts finite components within one million stage units and
radii from 0.1 to 1,024 units. The stage uses radius four. These are host numeric
bounds, independent of the serialized collision format's wider coordinate range.

The team samples supported strides at intervals of at most one unit, applying
a continuous sweep at each interval. Subdivision endpoints are anchored to the
complete stride to avoid accumulated rounding at distant stage coordinates.
Floor-height adjustments also sweep the body. If a low ceiling prevents a
slope ascent, the member retains the last supported sample rather than moving
underneath the rising floor. Ordinary airborne movement combines steering with
vertical displacement, then checks foot support on each actual resolved body
segment. The first support ends that tick's motion, excluding later contacts.
This avoids missing narrow decks and avoids landing on a false shortcut across
a wall-slide corner. [Companion traversal](STAGE_FOLLOW.md) covers these cases.

Directional spring motion uses the complete diagonal foot segment against the
same one-sided support triangles. Its earliest support contact limits the
body sweep, so a wall past the landing point cannot stop the member early.
Narrow platforms can be caught even when neither endpoint is over them.
Spring motion stops on a body impact, clears its planar impulse and resumes
gravity on the next tick. Ordinary planar walking retains wall sliding. See
[directional springs](STAGE_SPRINGS.md) for the source boundary and checks.

A wall contact cancels a speed dash. A head impact zeroes upward velocity;
gravity resumes on subsequent ticks. A head impact also cancels flight without
restoring its budget. The companions receive their own collision queries.
The existing input-edge rules require another press before restarting an
interrupted action. Reports expose per-role `wall_contacts` and
`ceiling_contacts`. These diagnostic totals do not count unique triangles or
rendered frames; an airborne slide may contribute multiple resolved contacts.

## Source boundary

The pinned `calc_movcolli.cpp` declares moving sphere/triangle and sphere/line
helpers. Its `clDetectMS2P_` body deliberately returns `CL_MOVING_NONE` for all
inputs. This observation does not establish that retail gameplay misses every
vertex, since its complete collision call chain is not running here. Importing
that unit unchanged would not supply the general vertex-contact contract used
by this host solver.

The new solver is independently authored in `host/src/stage_body.cpp`; it does
not compile or modify the moving-collision unit. The observed source and header
are pinned in `upstream.lock.json` at
`c1a87472d74ce6a82051d9340e4c4f1e32276c53`. The contributor attribution in
`NOTICE.md` applies to the reference source. Existing support queries continue
to execute the unchanged pinned `clDetectLS2T` through its checked host bridge.
No GameCube arithmetic parity or retail player collision equivalence is claimed.

## Verification and limits

At checkpoint 0.34, Win32 Release, Debug and Release AddressSanitizer passed all 56 CTest groups.
There are 177 body-sweep checks and 890 team movement/action checks. Cases cover
both windings, exact endpoints, face/edge/vertex contacts, degenerate triangles,
10,000-unit displacement, a translated stage, initial overlap, release from a
wall, sliding, perpendicular corners, impossible gaps, ceilings, interrupted
dash/flight, and a low ceiling over a slope. Analytic nearest-wall distances
are compared against the indexed response across 25 planes and three radii.

The D3D11 action-stage test includes an authored room. A dash stops one body
radius before its wall. Flight hits its ceiling before the budget expires,
then all three members land and recharge with clean task shutdown. The existing
four-roster movement, action, animation, camera and rendering tests also pass.

With the local Seaside Hill resource, 19,070 face sweeps across 9,535
non-walkable, nondegenerate triangles match the analytic four-unit contact
distance from both sides in all three builds. Those checks isolate individual
triangles; they do not constitute a complete stage traversal. The original
four-team action sequence also passed on WARP in each build and on the RTX 5080
in Release, including the Release intermediate snapshots: 40 bounded runs.
Every final foot matched an exhaustive query of all 15,048 stage triangles.

Reproduce the extra local geometry check with:

```powershell
build/managed-win32/Release/stage_body_tests.exe --check-real orig/G9SE8P/disc/files/collisions/s01.cl
```

This is static terrain body collision. It leaves moving platforms, dynamic
objects, shape changes, player/enemy contact, surface responses and full
formation constraints open. Feet still use point support, and upward-facing
decks intentionally permit passage from below. Starts are resolved by the
existing foot-placement rules; body overlap is handled when movement is queried.
Gate 12 remains unchecked;
[issue #1](https://github.com/dinartenew-sys/sonic-heroes-pc-port/issues/1)
tracks the remaining collision work. Captures and original geometry stay local.
