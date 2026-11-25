# Story team stage controls

Terrain sessions now activate supported ungrouped SET springs at any orientation.
Contact launches the touching member, interrupts role actions and applies the
spring's temporary control lock. Planar momentum follows its axis until landing or body
impact; handoffs leave it with the launched member. See
[spring behavior and the bounded demo](STAGE_SPRINGS.md).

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
controls. The host role actions below add B; character-specific abilities and
story missions remain open.

Add `--team-camera follow` to bind the active leader to the stage follow
camera. The renderer uses the same stage-space eye/look view for the animated
characters and collision terrain. The report includes `team_camera.eye`,
`team_camera.look`, `team_camera.focus`, `team_camera.ticks` and an optional
blocking polygon. After a leadership handoff the focus blends from the
previous member to the new leader over four host ticks, restarting from the
current focus on repeated handoffs and ending when the factor reaches one or
the target is within one unit. `fn_8009AFF0` supplies the blend structure; the
step and duration are host choices. This is a host-authored follow rig. The
original stage camera resource remains undecoded.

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
can hand the lead to another character in midair. The handoff changes only the
leader index: every member keeps its own position, floor contact and vertical
or spring motion, and the new leader becomes the formation origin. Followers
re-slot through the normal quarter-gap correction. A handoff starts a six-tick
formation transition; a new leader request during the following five ticks is
refused, while movement, jumps and actions continue. `fn_80091830` checks a
mid-transition state, but its duration is not recovered, so this duration is a
host choice. The followers each query the floor under their own feet. Supported
companions now follow a running jump when they reach its saved takeoff plane; a
standing jump lifts them immediately. Requests expire and clear on handoffs,
lost input, flight, springs or recovery.
See [companion traversal](STAGE_FOLLOW.md) for the authored policy and checks.
Leaving the terrain entirely restores the diagnostic's starting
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
horizontal stride in steps of at most one stage unit. Airborne motion checks
the full diagonal foot path for support, including narrow surfaces between
frame endpoints. Ordinary jumps trace the actual wall-slide portions in order,
while a directional spring stops at its first body impact. A host-authored body sphere
now sweeps walls and ceilings, slides along blockers, and stops an ascent when
there is no headroom. Moving platforms, dynamic objects and surface-material
responses still need implementation. See [body collision](STAGE_BODY.md).

## Role actions

With `--team-ground` enabled, press B on the keyboard or the selected XInput
controller to use the leader's role action. An explicit roster table maps each
of the twelve story characters to its own action and clip: speed characters
dash, power characters strike and fly characters use held flight. These
controls, speeds, durations and action transitions are authored Windows-host
policy. They do not establish original controller dispatch, attack semantics or
retail parity.

| Leader role | B behavior | Limits at 60 Hz |
| --- | --- | --- |
| Speed | Dash along the current heading; a direction held on the initial press sets that heading. | Grounded start, 18 ticks, 4.5 stage units per tick. Steering and jump input are ignored during the dash. |
| Power | Play a stationary strike through wind-up, contact and recovery. | Grounded start, 30 ticks. On zero-based ticks 6 through 13 the strike can break the optional diagnostic target. |
| Flight | Hold B to rise and lift the companions. The companions spread sideways and approach the flyer's height. | Grounded or airborne start; 0.75 units of rise per tick and a shared allowance of 90 ticks. Release B to resume gravity. |

The flight allowance recharges only once all three members are grounded. An
airborne re-press can spend its remainder; handoffs cannot refill it. Switching
leaders cancels an action while preserving position and vertical motion.
Losing focus or controller input also cancels it, and B must be released before
the next press is accepted. Dash and strike continue after releasing B; holding
B never repeats them. A handoff wins over a simultaneous action press. B wins
over a simultaneous jump when the action can start.

Flight currently assists the entire formation using point-foot support and
the shared body sweep. A head impact cancels flight; each companion also checks
its own body. There are no hand attachments. The spread and
vertical correction are diagnostic formation choices, not reconstructed
carrying constraints. Character-specific abilities, combat and gameplay
object reactions remain open.

The stage uses these optional body clips. Each member also loads its own
`*_FLY_IDLE.ANM` for the companion flight pose. Accessory clips with additional
suffixes do not substitute for body clips.

| Team | Speed dash clip | Power strike clip | Flight leader clip |
| --- | --- | --- | --- |
| Sonic | SN_ATC_DASH.ANM | KN_ATC_01.ANM | TA_FLY_UP.ANM |
| Dark | SH_ATC_DASH.ANM | OM_ATC_A.ANM | RO_FLY_UP.ANM |
| Rose | AM_TOP_RUN.ANM | BI_ATC_BATT.ANM | CR_FLY_UP.ANM |
| Chaotix | ES_TOP_RUN.ANM | VE_ATC_A.ANM | BE_FLY_UP.ANM |

The selected local action clips range from 0.233333 to 2.15 seconds; the
companion clips last 0.983333 seconds. A dash or strike fits one complete clip
cycle into its authored duration, so these are not original playback rates.
Flight loops at the clip's recorded duration. The loader checks skeleton track
counts, and the original-asset checks deform all twelve rigs at five phases
of each selected clip, including its endpoint. Missing clips retain the
member's jump or idle/run fallback without changing simulation. Malformed,
ambiguous and incompatible optional entries produce a load error.

To run the deterministic action sequence with the local original assets:

```powershell
$app = 'build/managed-win32/Release/HeroesPortHost.exe'
$disc = 'orig/G9SE8P/disc/files'
& $app --stage-prefix "$disc/s01" --stage-team 0 --team-assets "$disc/playmodel" --team-ground "$disc/collisions/s01.cl" --team-camera follow --team-action-demo --warp --frames 270 --report build/team-actions.json --capture build/team-actions.bmp
```

The demo waits for elevated starts to land, dashes, switches to power and
strikes, then switches to flight and uses its full allowance before landing.
Frames 60, 89 and 160 capture dash, strike and flight respectively. Change
`--stage-team` to 1, 2 or 3 for the other rosters. Omit `--warp` to use hardware.
The action demo requires terrain and a bounded frame count, and cannot be
combined with the movement demo or a live controller selection.

### Breakable target

Add `--team-target` to the terrain command to place an orange cube on the
sampled floor, 87 stage units along the speed dash line from the team's start
and offset to the power member's formation slot. For manual control,
approach the cube, switch to the power leader, face it and press B. The cube
disappears on the first successful hit and stays broken until the session ends.
The same option works with `--team-action-demo`: that demo hands the lead to
the power member, whose slot places it within strike reach of the cube.

The cube is six units wide. During the strike's contact window a two-unit
sphere centered six units in front of the leader and three units above their
feet must touch the cube. Terrain between the leader and the contact point
blocks the hit. These dimensions and the reaction belong to the host diagnostic.
Original breakable objects and enemy damage remain open.

The optional `stage_target` report contains the cube's center, `broken` and
the one-based `hit_frame` (zero while intact). In bounded runs, `visible_pixels`
counts final-frame pixels changed by omitting the cube. The WARP action test
uses generated assets for all four rosters. Each breaks the target at frame 87
and retains that hit through frame 270. The Team Sonic test also checks that
the target is visible at frame 86 and disappears on frame 87.

Reports include `team_action.name`, `team_action.character`, its zero-based
`tick`, `strike_active`, `flight_remaining`, and start/tick counters in speed,
power, flight order. `team_control.switch_transition` reports the remaining
formation-transition ticks. The animation report includes `action_clip_ticks`
and `carry_clip_ticks`.
Bounded captures now contain the final reported frame. Reports, captures and
all extracted original data remain local in ignored output paths.

## What runs

The stage locator supplies the starting position, yaw and formation. On each
60 Hz simulation tick the stage moves the current leader and adjusts the two
followers. Switching changes the leader index; every member keeps its own
position, support and momentum, and the new leader's slot becomes the formation
origin. Followers converge to their new slots through the ordinary quarter-gap
correction. A six-tick transition then refuses another leader request for its
remaining five ticks. The stage writes all three positions into separate
history rings before task dispatch. SET range selection looks up the newly
selected leader's latest position. The renderer draws all three animated
characters relative to that leader with one shared depth buffer. Each character
transitions between its own idle, running and forward-jump clips as its motion
and ground contact change.

The formation families and switch direction codes come from the contributor
reconstruction in `locateTable.h` and `fn_80091830.cpp`. The reconstructed
leader-selection routines (`fn_80092AFC` and `fn_800929E0`) change member
indices only. The leader-relative correction in `fn_800EE4D0.cpp` uses one
quarter of the displacement. The revision-0 constant at 0x8042E418 was checked
locally. The host supplies its own input bindings, planar strides,
per-formation spacing, position-preserving handoff and translation-tracking
view. The ground-aware mode adds an authored jump.
The role-action policy above is also host-authored; the pinned reconstruction
does not supply a verified complete controller-to-ability dispatch. Source identities are in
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

Checkpoint 0.44 completes gate 10. An explicit twelve-character dispatch
table replaced the role-only action selection, and handoffs start a six-tick
formation transition. All four build configurations pass all 64 test groups,
including 1,023 team movement/action checks and 62 stage-camera checks. All
four original rosters completed the movement and action demos on WARP in each
configuration and on the RTX 5080: 40 bounded runs. All twelve characters
acted with their own clips, every final foot was grounded on the original
terrain sampler, every action target broke on frame 87, and all eight
Win32/x64 WARP capture pairs were byte-identical. Gate 10 is checked against
its fixed wording; combat and enemy semantics remain under gate 14.

Checkpoint 0.43 added the post-switch focus blend to the follow rig. All four
build configurations pass all 64 test groups, including 62 stage-camera checks
and 965 team movement/action checks. All four original rosters completed the
movement and action demos on WARP in each configuration and on the RTX 5080:
40 bounded runs. Every member was visible, every final foot was grounded on
the original terrain sampler, every action target broke on frame 87, and all
eight Win32/x64 WARP capture pairs were byte-identical. The blend structure
comes from `fn_8009AFF0`; its step and duration are host choices.

Checkpoint 0.42 changed leadership handoffs to keep each member's position,
support and momentum with that member, and placed the diagnostic strike target
on the power member's formation slot. All four build configurations pass all
64 test groups, including 965 team movement/action checks. All four original
rosters completed the movement and action demos on WARP in each configuration
and on the RTX 5080: 40 bounded runs. Every member ended grounded on the
original terrain sampler's 15,048 triangles, every member was visible, all eight
Win32/x64 WARP capture pairs were byte-identical, and every action target
broke on frame 87. The reconstructed leader-selection routines change member
indices only; follower motion remains host-authored. At this checkpoint gate
10 was still open for per-character dispatch; checkpoint 0.44 closed it.

Checkpoint 0.40 adds delayed companion takeoffs and support along resolved
airborne paths. All four build configurations pass 64 test groups; all twelve
original characters pass generated-course and short original-terrain runs on
WARP and RTX 5080. [Companion traversal evidence and limits](STAGE_FOLLOW.md).

At checkpoint 0.34, all 56 CTest groups pass in Release, Debug and AddressSanitizer.
The body and team suites cover 177 and 890 checks respectively. The D3D11 room
case stops the dash at a wall and ends flight at a ceiling, then verifies landing
and recharge. The original four-team action runs and exhaustive final contact
checks still pass. [Detailed body verification](STAGE_BODY.md#verification-and-limits).

At checkpoint 0.33, all 55 CTest groups passed in Win32 Release, Debug and
Release AddressSanitizer, including 582 movement/action checks. The action
stage regression renders all four synthetic rosters at dash, strike, flight
and landing phases. It checks clip endpoints and loops, mixed archives,
per-member fallback and changed GPU pixels at identical world positions.

All four original rosters completed the Seaside Hill action sequence on WARP
in each build and on the RTX 5080 in Release. Additional Release snapshots
on both renderers checked the three active phases, for 40 bounded runs in
total. The full runs each recorded 18 dash, 30 strike and 90 flight ticks,
two handoffs, three final contacts, a restored allowance and zero void
recoveries. All final feet matched separate exhaustive queries across the
15,048 original collision triangles. This is role-action groundwork; gate 10
was later closed at checkpoint 0.44.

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
