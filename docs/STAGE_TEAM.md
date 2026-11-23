# Team Sonic stage controls

The Win32 host runs the stage SET task loop and a three-member Team Sonic
movement diagnostic. To use the keyboard, launch from the repository root:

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

For the deterministic 90-tick check, add `--team-demo --warp --frames 90
--report build/team-demo.json`. The demo moves forward, turns, switches twice
and releases the stick. The report includes stage-space coordinates, selected
leader, per-member animation samples and visible pixel contributions.

## What runs

The stage locator supplies the starting position, yaw and formation. On each
60 Hz simulation tick the stage moves the current leader and adjusts the two
followers. Switching transfers control at the leader's previous position.
The stage writes all three positions into separate history rings before task
dispatch. SET range selection looks up the newly selected leader's latest
position. The renderer draws all three skinned characters relative to that
leader with one shared depth buffer. Each character transitions between its
own idle and running clips as it moves and settles.

The formation families and switch direction codes come from the contributor
reconstruction in `locateTable.h` and `fn_80091830.cpp`. The leader-relative
correction in `fn_800EE4D0.cpp` uses one quarter of the displacement. The
revision-0 constant at 0x8042E418 was checked locally. The host supplies its
own input bindings, planar strides, per-formation spacing, immediate handoff
and translation-tracking view. Special action states, collisions, vertical
travel and gameplay camera behavior remain open. Source identities are in
[the upstream lock](../upstream.lock.json).

The asset loader selects the following case-sensitive entries by name. The
two ONE files per member contain its model and animations, respectively.

| Member | Archives and textures | Model | Idle and move clips |
| --- | --- | --- | --- |
| Sonic | so_dff.one, so_anm.one, so.txd | SONIC_LOCATOR.DFF | SN_IDLE.ANM, SN_MID_RUN.ANM |
| Knuckles | kn_dff.one, kn_anm.one, kn.txd | KNUCKLES_LOCATOR.DFF | KN_IDLE.ANM, KN_MID_RUN.ANM |
| Tails | ta_dff.one, ta_anm.one, ta.txd | TAILS_LOCATOR.DFF | TA_IDLE.ANM, TA_MID_RUN.ANM |

## Verification

Win32 Release, Debug and Release AddressSanitizer each passed 52 CTest groups.
These include 110 team-state checks, an authored archive test, SET generator
checks that switch the active leader across a wrapped history ring, and WARP
runs of 1, 30 and 90 frames using generated assets. The sanitizer run enabled
`alloc_dealloc_mismatch=1`.

With the local original Seaside Hill SET layers and Team Sonic assets, all
three configurations finished at (-28.8, 20, 2908) with Knuckles leading,
90 samples per member and clean shutdown. Omitting each member separately
from the final draw changed 8,162 pixels for Sonic, 9,693 for Knuckles and
5,133 for Tails. The renderer showed the team against the diagnostic
background. A hands-on controller trial and running on visible level terrain
remain pending.
