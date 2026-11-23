# Story team stage controls

The Win32 host runs the stage SET task loop with a selected three-member team.
Run this command from the repository root to control Team Sonic with the keyboard.

```powershell
$app = 'build/managed-win32/Release/HeroesPortHost.exe'
$disc = 'orig/G9SE8P/disc/files'
& $app --stage-prefix "$disc/s01" --stage-team 0 --team-assets "$disc/playmodel"
```

Focus the window. Use the arrow keys to move. X cycles from Sonic to Tails to
Knuckles. Y cycles the other way. Hold a direction to continue moving and
release it to stop. To use a connected XInput controller, add `--controller 0`
and use the left stick and X/Y buttons. The host normalizes input through the
original PADClamp routine. Esc closes the window.

Select a different roster with `--stage-team`. The same number selects the
stage's start locator and team-specific SET layer. X cycles from speed to
flight to power on a speed start. The report lists members in the role order below.

| Stage team | Team | Speed | Power | Flight |
| --- | --- | --- | --- | --- |
| 0 | Sonic | Sonic | Knuckles | Tails |
| 1 | Dark | Shadow | Omega | Rouge |
| 2 | Rose | Amy | Big | Cream |
| 3 | Chaotix | Espio | Vector | Charmy |

The story order comes from the pinned `STORYMANAGE::storyInfo` table. Each
character uses its own local model, texture dictionary, and animation archive.
Shadow's moving clip is `SH_MID_SKATE.ANM`. Omega's model attaches rigid
parts to its animated skeleton. The teams share the host movement and jump
controls. Character-specific actions and story missions remain open.

Add `--team-camera follow` to bind the active leader to the stage follow
camera. The renderer uses the same stage-space eye/look view for the animated
characters and collision terrain. The report includes `team_camera.eye`,
`team_camera.look`, `team_camera.ticks` and an optional blocking polygon. This
is a host-authored follow rig. The original stage camera resource remains
undecoded.

For the deterministic 90-tick check, add `--team-demo --warp --frames 90
--report build/team-demo.json`. The demo moves forward, turns, switches twice
and releases the stick. The report includes stage-space coordinates, selected
leader, per-member animation samples and visible pixel contributions.

## Walking and jumping on Seaside Hill

Supply the collision mesh to place all three characters on the stage floor.
From the repository root, this command starts the terrain diagnostic:

```powershell
$app = 'build/managed-win32/Release/HeroesPortHost.exe'
$disc = 'orig/G9SE8P/disc/files'
& $app --stage-prefix "$disc/s01" --stage-team 0 --team-assets "$disc/playmodel" --team-ground "$disc/collisions/s01.cl"
```

Press Space on the keyboard or A on the selected controller to jump. X and Y
can hand the lead to another character in midair. The new leader inherits the
motion at that position. The followers each query the floor under their own
feet. Leaving the terrain entirely restores the diagnostic's starting
formation. Checkpoints and lives are still open.

Team Chaotix starts at height 250 on Seaside Hill with the floor 220 units
below. For a neutral start, each member with no support in the usual 64-unit
window may start airborne if a walkable floor lies within 256 units below the
locator. Gravity then carries the member to its floor. These distances and the
fall rate are host choices. A void recovery restores the initial airborne or
grounded state of each member.

The shaded surface is the level's collision mesh. Ground and characters share
the depth buffer. The optional terrain mode uses a host-authored point-foot
model and a spatial index over polygon bounds. Upward-facing triangles up to
60 degrees can support a character. Short probes use the reconstructed
one-sided segment/triangle calculation. Supported movement samples each
horizontal stride in steps of at most one stage unit. A descending character
checks the full vertical distance before landing. Wall, ceiling, moving
platform and surface-material responses still need implementation.

## What runs

The stage locator supplies the starting position, yaw and formation. On each
60 Hz simulation tick the stage moves the current leader and adjusts the two
followers. Switching transfers control at the leader's previous position.
The stage writes all three positions into separate history rings before task
dispatch. SET range selection looks up the newly selected leader's latest
position. The renderer draws all three animated characters relative to that
leader with one shared depth buffer. Each character transitions between its
own idle, running and forward-jump clips as its motion and ground contact change.

The formation families and switch direction codes come from the contributor
reconstruction in `locateTable.h` and `fn_80091830.cpp`. The leader-relative
correction in `fn_800EE4D0.cpp` uses one quarter of the displacement. The
revision-0 constant at 0x8042E418 was checked locally. The host supplies its
own input bindings, planar strides, per-formation spacing, immediate handoff
and translation-tracking view. The ground-aware mode adds an authored jump.
Role-specific actions remain open. Source identities are in
[the upstream lock](../upstream.lock.json).

For Team Sonic, the asset loader selects the following case-sensitive entries.
The two ONE files per member contain its model and animations, respectively.
The [roster definitions](../host/src/team_assets.cpp) give the exact entries for all twelve characters.

| Member | Archives and textures | Model | Idle, running and forward-jump clips |
| --- | --- | --- | --- |
| Sonic | so_dff.one, so_anm.one, so.txd | SONIC_LOCATOR.DFF | SN_IDLE.ANM, SN_MID_RUN.ANM, SN_FW_JUMP.ANM |
| Knuckles | kn_dff.one, kn_anm.one, kn.txd | KNUCKLES_LOCATOR.DFF | KN_IDLE.ANM, KN_MID_RUN.ANM, KN_FW_JUMP.ANM |
| Tails | ta_dff.one, ta_anm.one, ta.txd | TAILS_LOCATOR.DFF | TA_IDLE.ANM, TA_MID_RUN.ANM, TA_FW_JUMP.ANM |

The revision-0 executable references the lowercase forms of these forward-jump
names in its animation table. The corresponding body clips in the local player
archives each last 0.25 seconds and match their character skeleton. During
airborne travel the Windows host plays the clip once and holds its endpoint
until contact. The choice of when to enter and leave the pose is host-authored.
If a member's optional jump clip is absent, that member continues using its
idle and running clips. A malformed or ambiguous entry reports a load failure.

## Verification

At checkpoint 0.27, Win32 Release, Debug and Release AddressSanitizer each passed 52 CTest groups.
These include 110 team-state checks, an authored archive test, SET generator
checks that switch the active leader across a wrapped history ring, and WARP
runs of 1, 30 and 90 frames using generated assets. The sanitizer run enabled
`alloc_dealloc_mismatch=1`.

With the local original Seaside Hill SET layers and Team Sonic assets, all
three configurations finished at (-28.8, 20, 2908) with Knuckles leading,
90 samples per member and clean shutdown. Omitting each member separately
from the final draw changed 8,162 pixels for Sonic, 9,693 for Knuckles and
5,133 for Tails. The renderer showed the team against the diagnostic
background in this planar test. A hands-on controller trial remains pending.

At checkpoint 0.28 the authored terrain suite exercises slope traversal,
walking off an edge, landing on a lower platform, one-sided decks, input
rearming, midair handoff and void recovery. An exhaustive scan checks the
spatial index against the original primitive on synthetic triangles. The
bounded render test compares one frame with and without the terrain and with
each member omitted. An interactive early exit reports a null pixel count
when this comparison has not run.

The 90-frame Seaside Hill run uses 15,048 collision triangles. All three feet
finish at height 5 on polygon 4123. Separate exhaustive segment queries at
the final three positions agree within 0.001 stage units. The team jumps
once, switches leaders twice and lands once with zero void recoveries.

At checkpoint 0.29, a 120-frame run with the original Seaside Hill and Team
Sonic files exercised two jumps and two landings. Sonic held his final jump
pose before the first midair handoff. Tails began his own clip at time zero,
and Knuckles jumped after the original 90-frame sequence. All three were
grounded and idle by frame 120. The renderer reported 18, 26 and 8 jump-clip
ticks in speed, power and flight order. The authored cases include complete,
partial and idle/run-only rosters, corrupt and duplicate entries, and a
track-count mismatch. The 120-frame run also passed on the RTX 5080 with all
three characters visible and matching final floor contacts.

At checkpoint 0.31, all four teams completed the 120-frame Seaside Hill run on
WARP in Win32 Release, Debug and Release AddressSanitizer, and on an RTX 5080 in
Release. The three grounded teams jumped and landed twice. Chaotix reached
polygon 3005 at height 30 on frame 42, then performed the second scripted jump.
All final contacts matched separate exhaustive segment queries. The follow
camera also passed the original Rose sight-line obstruction and a synthetic
wall. To exercise the same sequence, choose a team in the terrain command above and append
`--team-demo --warp --frames 120 --report build/team-terrain.json`.
