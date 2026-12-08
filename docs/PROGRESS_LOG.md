# Sonic Heroes Windows port: detailed progress log

This file keeps the full dated entries that used to live in `PROGRESS.md`. It is a
historical record: later entries supersede earlier "remaining" lists, and the current
status, gate bar and next milestone are in [PROGRESS.md](../PROGRESS.md). All
collision numbers are synthetic interpreter results, not retail parity.

## Seaside Hill milestone log (5 December 2026)

- Goal ring and clear state (5 December, step 2). Source facts: object id 0x1B
  (`TObjGoalring`), collision info form 0 sphere radius 20, owner kind 5; `state`
  goes 1 to 2 for the first counting player; plain ring calls `fn_80019898` and
  `addVictory` (sound 0x103A), two-part ring `fn_800196AC` (sound 0x103F). No
  editable parameters; Exec stays in assembly. Host model (`port::stage_goal`,
  labelled simplification): each member's body sphere (radius 4, 4 above the
  feet) is swept along its frame motion against the radius-20 sphere; the
  earliest contact wins and ties go to the lower role. A `TObjGoalring/host` SET
  task reports the reach once; the clear survives range unloading and a reloaded
  ring cannot clear again. The stage session records `{frame, member, rings,
  slot}` and then feeds neutral input to the team; the host report adds
  `stage_goal`. This is a host clear state, not the original results screen or
  victory flow. Checks: CTest 79/79 in Win32 Release, Debug, ASan Release and
  x64 Release; `stage_goal_tests` 118 synthetic checks; asset stage-team run 23
  checks (goal out of range at the start). Travelling from the start to the
  goal is not verified.
- Checkpoints, death and restart (5 December, step 3). Source facts: checkpoint
  post is SET id 0x0E; the pass centre is the post raised by 8 (star) + 5 (pass
  height) with squared reach 256 (inclusive); the star goes 1 to 2 on a pass and
  a reloaded passed post starts in 3; the save keeps the post position, yaw
  (placement angle y) and its editor parameter (big-endian s16, negatives
  clamped to 0). Death surfaces are the stage's `sNN_xx.cl` polygons with
  attribute bit 0x10000 (query callback `fn_80056C38`); Seaside Hill's
  `s01_xx.cl` has 48. Host model (labelled simplifications): `port::
  stage_checkpoint` tests feet + body radius 4; a `TObjCheckpoint/host` SET task
  records the latest pass, which outlives range unloading. `port::stage_death`
  kills a member whose feet segment over one tick crosses a death polygon (two
  sided, nearest crossing only); the existing void test also counts as a death.
  The session then calls `Team::Restart` at the latest post (its position and
  yaw, neutral start state) or the original start locator, resets the ring
  count to 0 (collected rings stay collected) and records `{frame, member,
  cause, polygon, checkpoint}`. No death animation, lives, fade or timer; the
  post's editor parameter is recorded but not interpreted. Host options:
  `--team-death <sNN_xx.cl>` (requires `--team-ground`) and report
  `stage_checkpoints`. Checks: CTest 80/80 in Win32 Release, Debug, ASan
  Release and x64 Release; `stage_checkpoint_tests` 107 synthetic checks;
  `stage_team_tests` 1137 checks including team restart; a synthetic session
  (post at the start, four death walls) passes 9 checks: pass, surface death,
  restart at the post with its yaw and zero rings. Asset run: Seaside Hill with
  `s01_xx.cl` loads 48 death polygons and idles 600 frames with no death; no
  post is in range at the start. A death or post pass on original terrain is
  not yet exercised.
- Jump panels (5 December, step 4, first object). Source facts
  (`jump_panel_player.cpp`, `jump_panel_create.cpp`, stage01D rodata): SET id
  0x0F; parameters `ffs` = horizontal speed 5 + f32, vertical speed 5 + f32,
  jump time s16. The trigger box is the placement turned by pitch (angle x -
  0x1200, i.e. 25.3125 degrees up) then yaw, spanning x +-20, y +-3, z -5..50;
  a player inside with a zero wait counter is launched and waits 4 frames.
  Launch (`fn_800E04F4`): local velocity (H, V, 0) turned by angles (x, y -
  0x4000, 0), no control for the jump time. Host model (`port::
  stage_jump_panel`, labelled simplifications): the feet are the test point;
  the wait counts down at the start of each frame; a negative time becomes 0;
  a speed above 15 is rejected; sleds, sound and rumble are not modelled. A
  `TObjJumppanel/host` SET task reports at most one launch per member per frame
  (a spring launch the same frame wins) and the session applies it through
  `Team::LaunchSpring`; the host report adds `stage_jump_panels`. Checks: CTest
  81/81 in Win32 Release, Debug, ASan Release and x64 Release;
  `stage_jump_panel_tests` 75 synthetic checks. Asset run: Seaside Hill idles
  600 frames with 48 death polygons and no panel in range (nearest about 6000
  units from the start). All 11 panel payloads decode within the model's
  limits (largest speed about 11.3). The session's launch path is compiled and
  wired, but no member has been launched by a panel inside a stage session.
- Cannons (5 December, step 4). Source facts (`cannon_*.cpp`, stage01D
  `cannonCtor` and state machine `fn_3_191B0`, still assembly): SET id 0x10;
  twelve s16 in groups S, F, P of elevation (degrees), azimuth (degrees),
  no-control time and power. Angles become `(int)(182.04445 * deg)`; speed is
  5 + 0.1 * power; the formation index is the leader's role (speed S, power P,
  fly F). Idle: the barrel turns back to pitch 0 and the placement yaw, then
  catches the leader within squared distance 1225. Aim: each axis turns at
  most 512 units a frame (16-bit wrap) and the cannon is ready on the first
  unchanged frame. Fire: one queued member a frame leaves the barrel tip
  (pivot + 1 up, 25 along the barrel) at the formation speed along the
  barrel's up axis; each fire sets a 15-frame wait. Cannonball flight falls
  0.1 a frame, never faster than 5. Host model (`port::stage_cannon`, labelled
  simplifications): the whole team enters on the catch frame (queue: leader,
  then the others in role order) and is held at the pivot with pad input
  ignored; the power formation fires automatically (the original waits for a
  button); recoil, smoke, camera shake, sound and the 0x22 game flag are not
  modelled; speeds above 50 are rejected. A `TObjCannon/host` SET task reports
  catches and shots; the session applies them through `Team::Hold` and
  `Team::LaunchCannon`; the host report adds `stage_cannons`. Checks: CTest
  82/82 in Win32 Release, Debug, ASan Release and x64 Release;
  `stage_cannon_tests` 230 synthetic checks. Seaside Hill's four cannons decode
  within the limits (fastest 21.6); the asset run idles 600 frames with no
  cannon in range, so no cannon flight on original terrain is verified.
- Item balloons (5 December, step 4). Source facts (`itembaloon_*.cpp`,
  `itempanel_effect_all.cpp`; stage01D `itembaloonCclInfo`, `itemBoxIcons`
  and the `ItempanelInstance` constructor's item switch, still assembly): SET
  id 0x19; parameters `cf` = item byte and size offset (size = 1 + offset);
  one sphere of radius 12 * size. `itembaloonPlayer` bounces each touching
  member straight up at speed 2 (`fn_800E0CC8` turns (0, 2, 0) about Y only),
  gives the item once (index 0 gives none) and ends the placement (state 1 to
  2, frame flag 0x10000, `SetEnd`). Items: 0-3 add 1, 5, 10 or 20 rings; 4
  barrier; 5 `addChallenge` (presumably the extra life); 6 speed up (900
  frames); 7 team blast gauge; 8 invincibility (1260 frames); 9-11 level up
  for the speed, power and fly member; 12 an unnamed team flag. Host model
  (`port::stage_balloon`, labelled simplifications): the member body sphere is
  swept along its frame motion (as for the goal ring, now the shared
  `stage_goal::SphereContact`); the earliest contact takes the item (lower
  role on ties); invincibility and formation exceptions and the control lock
  are not modelled; only ring items change host state (count capped at 999),
  others are recorded by kind. A `TObjItembaloon/host` SET task reports
  bursts and bounces and ends its placement like a collected ring; the session
  bounces members through `Team::LaunchSpring` unless a spring, panel or
  cannon moved them that frame; the host report adds `stage_balloons`.
  Checks: CTest 83/83 in Win32 Release, Debug, ASan Release and x64 Release;
  `stage_balloon_tests` 92 synthetic checks. Seaside Hill's 15 balloons use
  items 1-5, 7 and 9-11 with sizes 2 and 2.4; the asset run idles 600 frames
  with none in range, so no burst on original terrain is verified.
- Form gates (5 December, step 4). Source facts (`formgate_*.cpp`; stage01D
  `formgateSubCclInfo` and the gate and sub constructors, still assembly):
  SET id 0x26 (editor id 38); parameters `cff` = kind (0 speed/blue, 1
  fly/yellow, 2 power/red), width, height; `SetParameter` halves the width
  (rodata 0x1044) and the height only raises the gate's top record. The gate
  spawns one `TObjFormGateSub` whose trigger is a box record (form 4) centred
  at (0, 14, 10) with half extents (20 + half width, 14, 4). Its Exec state 0
  takes the first touching member that is the leader (not in states 0x3B or
  0x3C), sets passed and calls `fn_80091830` with form 0, 2 or 1 for kinds 0,
  1, 2; state 1 waits until no leader touches, then re-arms. Host model
  (`port::stage_form_gate`, labelled simplifications): the leader's body
  sphere centre is swept along its frame motion through the box grown by the
  body radius, in the placement's full rotation; the record's own angles, the
  poles' collision and the 0x3B/0x3C exception are not modelled. A
  `TObjFormGate/host` SET task reports passes; the session makes the
  requested role leader through the new `Team::SetLeader` (pad-switch
  bookkeeping without the transition lock) unless a member is held by a
  cannon; the host report adds `stage_form_gates`. Checks: CTest 84/84 in
  Win32 Release, Debug, ASan Release and x64 Release; `stage_form_gate_tests`
  93 synthetic checks. Seaside Hill's 6 gates (kinds 0-2, widths 20-50) are
  out of range of the idle start run, so no pass on original terrain is
  verified.
- Breakable walls (5 December, step 4). Source facts (`s01_koware_*.cpp`,
  `fn_8001FAE0.cpp`; stage01D `s01KowareCreate`, Exec at .text 0x85348 and
  data 0xac2c, still assembly): SET id 0x104 (editor id 260, no fields); one
  record, owner kind 5, kind byte 0x13, form 4 box, push 0xFF, word4 0x2400,
  centre (0, 25, 0), half extents 25. Exec state 1 asks `fn_8001FAE0` for a
  hit against a shape of kind 0xC or 0x10, else 0xE (the hitter's type names a
  character or team leader); a hit adds 20 to that player's score, spawns the
  13 piece models, hides the wall, plays 0x5004 and starts an 80-frame timer
  (data 0xab20); when the timer value before the decrement is below zero the
  SET record gets flag 0x10000 and the task ends. Host model
  (`port::stage_breakable`, labelled simplifications): the kinds 0xC/0xE/0x10
  are not identified, so the leader during a speed dash or power strike breaks
  the wall when its body sphere centre, swept along its frame motion, enters
  the box grown by the body radius in the placement's full rotation; earliest
  contact wins. The wall is not solid (the host collision world models no
  yawed box partner and has no removal); debris, effects and sound are not
  modelled; score is recorded only. The swept box test is now shared with the
  form gate (`stage_form_gate::SweptBoxEntry`). A `TObjS01Koware/host` SET
  task reports breaks and ends its placement like a collected ring after the
  timer; the host report adds `stage_breakables`. Checks: CTest 85/85 in
  Win32 Release, Debug, ASan Release and x64 Release; `stage_breakable_tests`
  343 synthetic checks. 39 Seaside Hill walls; none in range of the idle
  start run, so no break on original terrain is verified.
- Dash panels (5 December, step 4). Source facts (`dashpanel_object.cpp`,
  `obj_box_trigger.cpp`, `fn_800E0880.cpp`; stage01D Exec 0x7BBC, rodata
  0x130..0x15C): SET id 0x0B; parameters `fs` = power f32 (editor clamp -5..30)
  and no-control time s16 (0..0x7FFF); speed 5 + power. Each frame
  `objBoxTrigger` inverts the panel frame (yaw Y, pitch X, roll Z, then the
  placement) and dashes a player whose point lies in |x| <= 15, |y| <= 1,
  |z| <= 15 and whose wait is 0; the wait is set to 4 and every nonzero wait
  drops by 1 after the trigger, so a member standing on a panel is dashed every
  4 frames. The dash (`fn_800E0880`) sets action 3 with the time as no-control
  and turns local (speed, 0, 0) by (x, 0x4000 - (yaw - 0x8000), z), the jump
  panel path with the yaw reversed: yaw 0 dashes along -z. Host model (`port::
  stage_dash_panel`, labelled simplifications): feet are the test point; the
  player flag bit 1 test, carried objects, sound, voice and effects are not
  modelled; the roll is passed through the jump panel's orientation
  convention unverified. `Team::DashPanel` stands in for action 3: it ends any
  spring or cannon flight and moves the member by the planar velocity through
  the walking sweep for max(time, 1) ticks at constant speed, with pad input
  locked for the time; the vertical part is ignored; a spring, cannon hold or
  restart ends it. The session dashes a member unless a spring or jump panel
  launched it that frame or it is held; an item balloon bounce does not
  override a dash. Report `stage_dash_panels`. Data: 66 Seaside Hill
  placements, power 3.9..12 (speed 8.9..17), time 0..310. Checks: CTest 86/86
  in Win32 Release, Debug, ASan Release and x64 Release; `stage_dash_panel_tests`
  87 synthetic checks. Real stage runs (idle and the four scripted demos, 400
  to 600 frames) exit 0 with two live panels and no dash; a dash on original
  terrain is not yet exercised.
- Dash rings (5 December, step 4). Source facts (`dash_ring_edit.cpp`,
  `fn_800E0710.cpp`; stage01D vtable 0x1424, Exec 0xD678, trigger 0xD064,
  rodata 0x250..0x284): SET id 0x0C; parameters `fs` = power f32 (editor clamp
  -5..30) and no-control time s16; speed 5 + power. The trigger inverts the
  ring frame (rotate about Z, then X, then Y, then translate; the display frame
  adds 0x8000 to the yaw, the trigger does not) and launches a player with a
  zero wait whose point satisfies x*x + y*y <= 400 and -40 <= z <= 20; the wait
  is 4 and drops after the trigger, as for the dash panel. The launch
  (`fn_800E0710`, action 0x28) takes local speed (speed cos x, speed sin x, 0)
  (`fn_800D7AE4`/`fn_800D7B00` are cosine and sine) with angles (0, y, 0), so
  the pitch sets the climb and the roll only turns the trigger. A team-mode
  branch (`fn_80091FAC` == 2 and `fn_80091F54`) also gives two other members a
  wait; carried objects use radius 25, z -45..25. Host model (`port::
  stage_dash_ring`, labelled simplifications): feet are the test point; the
  team-mode wait and carried objects are not modelled; `Team::LaunchDashRing`
  flies the member as a spring (limit 35, counted in `ring_launches`) rather
  than the unrecovered action 0x28 motion. Under the host's RenderWare
  rotation convention a positive pitch tilts the trigger axis down while the
  launch climbs; this is the literal reading and is unverified. The session
  launches a member unless a spring or jump panel launched it that frame; a
  ring launch takes precedence over a dash panel and a balloon bounce. Report
  `stage_dash_rings`. Data: 23 Seaside Hill rings, speed 5..25, pitch mostly
  positive, most yaws near 0x8000 (launch along -z). Checks: CTest 87/87 in
  Win32 Release, Debug, ASan Release and x64 Release; `stage_dash_ring_tests`
  84 synthetic checks. The real stage run (600 idle frames) exits 0 with no
  ring in range; a launch on original terrain is not yet exercised.
- Item boxes (5 December, step 4). Source facts (`item_box_ctor.cpp`,
  `item_box_edit.cpp`, `item_box_player.cpp`, `item_box_assets.cpp`; stage01D
  `itemBoxCclInfo` .data 0x3D14, `itemBoxIcons` 0x3B88, rodata 0x940): SET id
  0x18 ("ITEMBOX OBJECT"), parameters `cc` = item index (editor clamp 0..12)
  and a flag; flag 0 marks the collision solid (0x40). The collision is one
  record of kind 0x15, form 0: a sphere of radius 8 centred 9 above the
  placement. `ItemboxPlayer` opens the box on the first player hit; a player
  that is not invincible is stopped (`fn_800AB42C`) outside formation modes 5
  and 6, the item (`itemBoxIcons`, index 0 none) goes to the team once with a
  burst effect 12.5 above, sound 0x1033, then the box ends (state 1 -> 2, frame
  flag 0x10000, SetEnd). Host model (`port::stage_item_box`, labelled
  simplifications): swept body-sphere contact as for balloons, earliest member
  opens it; not solid, no stop, no invincibility or formation exceptions; only
  ring items change the ring count. Report `stage_item_boxes`. Data: 26
  Seaside Hill boxes (18 five-ring, 2 ten-ring, 1 twenty-ring, 2 presumed extra life,
  1 speed up, 2 team blast; one extra-life box has flag 1). Checks: CTest 88/88
  in Win32 Release, Debug, ASan Release and x64 Release; `stage_item_box_tests`
  112 synthetic checks. The real stage runs (600 frames idle and with the team
  demo) exit 0 with no box in range.
- Signals (5 December, step 4). Source facts (`signal_class.inc`,
  `signal_exec.cpp`, `signal_assets.cpp`; stage01D `signalCtor` 0x46578,
  collision record .data 0x4B2C, rodata 0xB90..0xBD4): SET id 0x25 ("SIGNAL
  OBJECT"), parameter `c` = sign kind (texture). Exec bobs the height by
  0.8 * sin(frame counter << 8) (a 256-frame period) and re-enters the
  collision at the new position. The collision is one record, owner kind 4,
  form 8 (capsule): centre (0, 0, 2), radius 4, axis half length 10, record
  angles (0, 0, 0x4000), so the capsule lies level along the sign's local x.
  Host model (`port::stage_signal`, labelled simplifications): the bob uses
  the generator frame number; the capsule is reported but not solid, since
  the host collision engine has no tilted form-8 record; only the placement
  yaw turns it (no Seaside Hill signal has pitch or roll). Report
  `stage_signals`. Data: 22 Seaside Hill signals (kinds 0/1/2: 6/13/3).
  Checks: CTest 89/89 in Win32 Release, Debug, ASan Release and x64 Release;
  `stage_signal_tests` 84 synthetic checks. The real stage runs (600 frames
  idle and with the team demo) exit 0 with no signal in range.
- Collision volumes (5 December, step 4). Source facts (stage01D
  `setCollisionCtor` 0x5AFC, record templates .data 0x8A8): SET id 0x50
  (`TObjSetCollision`), settings shape (0 sphere, 1 cylinder, 2 rectangle,
  3 cylinder XZ) and SizeX/Y/Z. In the game the constructor builds one record,
  owner kind 4, from template `shape`, or `shape + 3` for a cylinder or
  rectangle with any nonzero placement angle; it writes the sizes into the
  record dimensions and recomputes the range. Templates: sphere form 0,
  cylinder form 1, rectangle form 4, cylinder XZ form 3 (word4 0x08000000),
  turned cylinder form 3, turned rectangle form 7; all push 0xFF, damage 0xE0,
  centred on the placement. Host model (`port::stage_set_collision`, labelled
  simplifications): a `TObjSetCollision/host` SET task holds the record; each
  frame the stage session rebuilds its default engine world from the live
  volumes, so they push the team from the next frame's engine run (one-frame
  lag). Pitched or rolled volumes add nothing (counted as unmodelled); the
  placement yaw is the record yaw, which the engine turns for forms 2, 3, 8
  and 11 only. A session given its own world by `EnableCclEngine` keeps it
  unchanged. Report `stage_set_collisions` (live, records, unmodelled frames,
  overflow). Data: 28 Seaside Hill volumes (sphere 4, cylinder 12, rectangle
  11, cylinder XZ 1); 4 are pitched or rolled. Checks: CTest 90/90 in Win32
  Release, Debug, ASan Release and x64 Release; `stage_set_collision_tests` 77
  synthetic checks. The real stage run (600 frames, team demo) exits 0 with
  the engine on every frame and no volume in range.
- Solid walls, item boxes and signals (5 December, step 4). Source records
  (stage01D .data; kind, form, push, damage; word4; centre; dims): wall 0xAC2C
  0x13, form 4, 0xFF, 0x00; 0x2400; (0, 25, 0); half 25 (owner kind 5); item
  box 0x3D14 0x15, form 0, 0xFF, 0xE0; 0; (0, 9, 0); radius 8 (owner kind 5,
  settings flag 1 not solid); signal 0x4B2C 0x00, form 8, 0xFF, 0xE0;
  0x04000000; (0, 0, 2); radius 4, half length 10; record angles
  (0, 0, 0x4000). Host model (`port::stage_object_solids`): each frame the
  session adds standing unrotated walls and closed solid item boxes to its
  engine world (interpreter-checked 9/4 and 9/0 responses). Rotated walls
  and every signal go to a host push-out world applied after the engine's
  write-back: the body sphere leaves the oriented box or capsule by the
  shortest way, ending 0.01 inside so the wall's inclusive break test still
  sees a pressed leader; its flags join the engine's (overlap, above). This
  is a labelled approximation: the engine's yawed 9/4 and tilted responses
  are unresolved (docs/COLLISION_SHAPES.md), and the signal's single-axis
  word4 0x04000000 push, wall word4 0x2400 and the item box centre's
  rotation are not modelled. The opening member is not stopped. Report
  `stage_object_solids` (engine records, host solids, overflow, pushes);
  `stage_set_collisions.overflow` is now `engine_overflow` and counts every
  refused engine record. Data: 39 walls (16 unrotated, 23 rotated), 26 item
  boxes (25 solid), 22 signals. Checks: CTest 91/91 in Win32 Release, Debug,
  ASan Release and x64 Release; `stage_object_solids_tests` 28 synthetic
  checks, including a dashing leader pushed out of an unrotated (engine) and
  a rotated (host) wall that still breaks it. The real stage run (600 frames,
  team demo) exits 0 with none of these objects in range.
- Enemies, first pass (5 December, step 5). Source facts: Egg Pawn
  (`TObjEnemyPawn`, SET id 0x1510, registered by stage01D `pawnRegister`)
  reads settings bytes 0-3 as move (0..6), kind (0..7), weapon (0..6: none,
  lance, shots, four machine-gun spreads) and shield (0..3); its score is
  400 for kinds 2 and 3, else 200 (a +100 variant flag at +0x38C is not
  decoded). Searcher (SET id 0x1500) reads quality, shadow, move (wait,
  walk, wander, idle) and weapon (0..6, 6 = searchlight); score 200 with the
  searchlight, else 100. The enemy base (`TObjEnemy`, CheckDamage2 at
  0x800A3F60) and the constructors are assembly only, so hit points, damage
  and the original collision are not modelled. Host model (`port::
  stage_enemy`, labelled simplification): a radius-8 hit sphere centred 8
  above the placement; each member's body sphere is swept against it; the
  earliest contact by an attacking member (the leader in speed dash or power
  strike) defeats it, other contacts are counted as touches. A
  `TObjEnemyPawn/host` or `TObjEnemySearcher/host` SET task records the
  defeat and score and ends the placement as the item box does. Report
  `stage_enemies` (live, defeats, score, touch frames). Seaside data: pawn
  settings mostly (0,0,1,0) x23 and (0,0,0,0) x10; searchers (0,0,0,0) x9,
  (0,1,0,2) x6. Not modelled: movement, attacks, several hits, shields,
  team damage. Checks: CTest 92/92 in Win32 Release, Debug, ASan Release and
  x64 Release; `stage_enemy_tests` 109 synthetic checks. The real stage run
  (600 frames, team demo) exits 0 with no enemy in range.
- Enemy damage (5 December, step 5). Host policy, not source data (the
  original CheckDamage2 response and ring scatter are assembly only): a
  member touching a live enemy without defeating it, while the team is not
  protected, makes the team lose every ring; the lowest touching role is
  knocked back through the spring launch path (2 units per frame away from
  the hit centre, lift 3, 30 frames without control) and the team is
  protected for 120 frames. With no rings the touch is a death
  (`DeathCause::Enemy`, restart at the latest post). Nothing happens after
  the clear, to a held member, or on a frame that already restarted the
  team. `EnemyFrame` reports each member's touched hit centre; the session
  summary adds hurts, rings lost, protection and the last hurt; the host
  report's `stage_enemies` adds `hurts`, `rings_lost` and `protection`, and
  `last_death.cause` may be `enemy`. Not modelled: scattered rings, hurt
  animation, blinking, lives, shields, enemy attacks. Checks: CTest 92/92 in
  Win32 Release, Debug, ASan Release and x64 Release; `stage_enemy_tests`
  112 synthetic checks; the death session (`stage_solids_session`) adds 8
  synthetic checks (ten-ring box, hit, knock-back, protection, enemy death
  at the start). The real stage run (600 frames, team demo) exits 0 with no
  enemy in range.
- Route to the first post (5 December). New host diagnostic
  `HeroesRouteProbe` (`port::stage_route`): it reads the posts (0x0E,
  sorted by editor number) and goal rings (0x1B) from the stage layouts and
  steers the leader straight at each in turn. When stalled it alternates a
  jump with a climb (switch to Tails, jump, fly from the apex towards a
  spring overhead, then fly again from the spring's apex). It reports
  frames, deaths, stalls, climbs and regroups per segment. Its route is not
  the authored route. Fixes found on the way, labelled:
  - Host speed carry and slope launch: dash speed carries after a panel
    dash and decays by `kCarryDecay`; a member leaving an upward slope with
    carry becomes airborne (host policy). This crosses the first gap.
  - One-sided walls in stage sessions (`Ground::SetOneSidedBodies`), after
    the facing test observed in `fn_800E59D0` (source observation; other
    users keep two-sided walls).
  - Triple spring (object 0x0002, `DecodeTriple`): source facts from
    `TObjTriSpring` (payload sizeA, sizeB and launch time; impulse 5 +
    sizeA up; launch time as no-control; per-member timer 4). Host
    policies: trigger half-width 8 + 4 x (1 + sizeB), flight gravity 0.125.
  - Spring flight against a wall slides: the wall clears the planar speed
    but the rise continues; a ceiling ends the flight (host policy).
  - Regroup (host policy): a follower more than 100 units from its slot for
    60 ticks rejoins the formation once the leader stands on ground, not
    in flight. Retail regroups stranded members; its rule is unread.
  - Jump panel launch gravity 2 x vy / jump time, so a panel's arc lasts its
    authored jump time (host policy; retail launched gravity is unread).
    The 160-tick panel at z -2990 now clears the 950-unit gap.
  Result on original files: post 0 (z -4215) reached in 2830 frames with no
  deaths. Later segments fail: the route between posts bends away from the
  straight line (for example post 1 is at x -4509). Checks: CTest 93/93
  (Win32 Release, Debug, ASan Release, x64 Release); new
  `stage_route_tests` (16 synthetic checks), triple spring and jump panel
  gravity checks, and a regroup case in `stage_team_tests`. The 600-frame
  host stage run passes with the earlier terrain pixel counts.
- Route probe to post 1 (5 December, step 6). The probe (`--crumbs`) now
  steers through breadcrumbs: route objects on the cheapest chain of hops of
  at most 3000 units between posts (`stage_route::Chain`, squared hop cost;
  item balloons are left out because they float above the path, and side
  springs that fire away from the next breadcrumb are dropped). Springs,
  tri-springs and dash rings are passed only when they launch the leader; the
  probe aims at a launcher's trigger centre on its up axis, jumps onto raised
  springs, flies up to launchers overhead, flies on after a launch towards a
  breadcrumb that is not below, attacks a standing breakable wall when
  stalled (at most four tries a stall) and leads its target by the spring
  drift once steering returns. Host policies added for the route (labelled,
  not retail parity): a ramp run uses the hit triangle's winding normal
  (`stage_body::Motion::wall_normal`); followers carried in a flight are set
  down beside the leader when it lands (`carried_landings`); a follower that
  crosses a death surface is set down beside the leader instead of killing
  the team (`Team::Rescue`, `rescues`; the retail rule is unread); a regular
  spring flies straight along its axis during its no-control time (paired
  side springs at (-1910, 457) and (-2052, 432) aim at each other and at the
  y 480 ledge, and the pitched spring at (-483, 330, -6582) ends straight
  above the tri-spring at (-612, 430, -6650)); and a speed dash or power
  strike a wall ends in the same tick still counts as an attack that tick
  (`State::attacked`), so a dash pressed against a breakable wall breaks it.
  Result on original files: segments 1 and 2 run chained from the start to
  post 1 (-4509, 180, -6922) with no deaths (segment 2 in 5219 frames, 30 of
  30 breadcrumbs). Segment 3 stops at the cannon at (-4505, 34, -10940):
  its speed formation launch (elevation -36, azimuth 4, power 28, so speed
  7.8) under the sourced cannonball gravity (0.1 a frame) peaks about 200
  units above the barrel, while the target pillar top at (-4400, 300,
  -11360) is about 266 above it and 430 away; the cannon's player flight
  code is still assembly. Tests: wall normal (stage_body_tests), Objects and
  Chain (stage_route_tests 22 checks), carried landing, rescue and the attack
  flag (stage_team_tests), straight spring flight and its gravity opt-out
  (stage_spring_tests, stage_springs.ps1).
- Cannon crossing (5 December, step 6). `CannonPlayer` hands each fired
  member to `fn_800E0B40` (src/game), which sets player action 0x25, keeps
  the formation's time as the action's no-control value and writes a local
  velocity (0, speed, 0) turned by the launch angles, the same shape as the
  spring launch `fn_800E0CC8`. `objCalculateVelocityAsCannonBall` belongs to
  the object's cannonball; the player code that moves action 0x25 is still
  unread. Host policy (labelled, not retail parity): a fired member flies
  like a regular spring, straight along the barrel for the formation's
  no-control time, then under walking gravity. Seaside Hill's speed
  formation (109 frames at 7.8) then clears the water to the shore past
  z -11800. The pillar at (-4400, 300, -11360) is not its target: none of
  the three formations' azimuths (4, 28, -134 degrees, placement yaw 0)
  points at it, and a ballistic fit would need gravity 0.08 and still lands
  in the water. The straight phase also now applies when solids are present
  (`Team::FlightFall` serves both the terrain-only and the solids frame;
  the solids frame used to apply gravity from the first tick). The probe
  resumes, on landing from a cannon, at the nearest of the next five
  breadcrumbs that is not more than 100 above the leader (the pillar's
  rings, jump panel and the dash ring it feeds are skipped). Result on
  original files: posts 0 and 1 are reached in the same frames as before
  (2527, 5219) with no deaths; from post 1 the team lands on the shore at
  z -11830 (frame 1030) with no deaths and walks off the next shore at
  z -12760 (x -4550). The gap beyond has no terrain to z -13300; collision
  volumes (0x50) at (-4509, 12, -12834), (-4509, 48, -12981) and (-4509, 48,
  -13087) are the likely stepping stones (not yet checked). Checks: CTest
  93/93 in the four configurations; the cannon test now checks the straight
  flight and the gravity after it, and a spring test checks the straight
  flight with a solid world present. The 600-frame host stage run is
  unchanged (599384 visible pixels).
- Moving ruins and the second water gap (5 December, step 6). Id 0x105 is
  `TObjS01MoveIseki` and 0x108 its trigger `TObjS01Ciseki` (stage01D ctor
  0x87B18, Exec 0x869E4; upstream `o_s01_ciseki.cpp`), so the earlier
  "never created" hypothesis was wrong: the 0x105 registration is in module
  code the opcode scan missed. Team Sonic's layout has 55 ruins (53 in
  `_P1`, 2 in `_PB`) and 12 triggers. Source observations: a trigger touched
  by any collision writes communication value 1 into the `originalWork` of
  every 0x105/0x106/0x107 record of its group (SET byte 0x2A), allocating
  it on first write; a ruin whose record has no `originalWork` kills itself,
  so a group without a trigger (Seaside Hill's group 20) never stands. A
  signalled ruin rises from its start height (payload f32 at 4) to its
  placement: y += last speed; speed += acceleration (f32 at 8) for 15
  frames, then x0.94 with a floor of 1.5, cut at the placement; on arrival
  condition bit 0x10000 keeps it there. Kinds 0 and 1 register two boxes
  (.data 0xAEF4). Host model (`stage_ruin`, labelled simplifications): no
  sway, state 4 (placement below start) places the ruin at once, axis
  aligned boxes as moving solids, a trigger box against member body
  spheres. Dash ring flight now flies straight along the ring for its
  no-control time, then falls (host policy, as for springs and cannons;
  action 0x28 is unread): the ring at (-4511, 285, -13290) then carries the
  team over the quarter pipe onto the y 400 platform, which the old arc
  (peak near y 380) could not. Route probe (diagnostic) additions: an
  overhead dash ring aimed at the next breadcrumb is inserted and the
  breadcrumbs under its flight dropped; the climb ends at a ring launch;
  hops between non-launching breadcrumbs that cross over 150 units without
  floor are removed and the chain redrawn; an item balloon within 40 of the
  floor is a breadcrumb; a grounded Sonic or Knuckles attacks an enemy
  within 90; deaths are traced with their cause. Result on original files:
  post 0 at 2539 frames and post 1 at 5573 frames, both with no deaths or
  hurts (2527 and 5219 before; the session's ruin tasks shift the timing).
  From post 1 the ruins rise at z -13215, the team climbs them, takes the
  ring, follows the shore loop at z -16700 and walks east to x -1715 (frame
  8200) with no deaths. Blocker: the ruin pillar gap before the jump panels
  at x -1372. The shore ends at x -1715 and the group 4 pillars at x -1540
  (tops y 30) leave gaps of about 150; the host's 90-tick Tails flight at
  1.2 a tick covers about 108 and the speed dash needs ground. A
  RampRun change tried for the quarter pipe was reverted (it threw the team
  off after the dash panels near z -6200). Checks: CTest 94/94 in the four
  configurations; the new ruin test passes 265 synthetic checks; the route
  test checks blocked hops; the dash ring test checks the straight flight.
  The 600-frame host stage run is unchanged (599384 visible pixels).
- Post 2 to post 3 (8 December, source reading, host policy and probe).
  Source: the moving ruin's Exec state 4 (stage01D 0x87538), chosen when the
  placement is below the start height, sinks the ruin: y += last speed, speed
  -= 0.05 (rodata 0x1608), clamped at the placement, then state 5. The host
  ruin now sinks this way with its boxes present (Seaside Hill's group 101
  ruins at z -16684 start at 335 and settle at 132). Host policies: Tails'
  flight budget is 180 ticks (was 90; the original value is unread); a
  ceiling that ends a spring, dash ring or cannon flight also ends its
  control lock; a dash ring flight drops its planar drift when its
  no-control time ends (the ring at (1056, 746, -18837) has a 40-tick time
  that ends over the y 670 platform; with the drift kept, the team flew 400
  units past it into the sea). The cannon snapshot now carries its aims.
  Probe: feeder springs (a lower spring whose axis points at a high spring)
  are inserted before high spring breadcrumbs; a replan from the landing
  point after a fall more than 170 below the next breadcrumb (restored to the
  first plan after a death); a side-facing spring climb hovers 4 units under
  the spring's centre before moving in (contact from a rising flight sent
  the team 4 units over the next spring's 8-unit trigger); before a cannon,
  the leader becomes the member whose formation aim points most towards the
  breadcrumb after it (Tails at z -17967); a cannon-thrown Tails flies on
  from the fall and stops over the next breadcrumb; and breadcrumbs that a
  launch flight leaves behind are skipped. Result on original files: post 0
  at 2518 frames, post 1 at 5285, post 2 at 8096, post 3 at 4081, no deaths
  or hurts. Synthetic checks: the ruin test covers sinking (268 checks) and
  the team test covers dash ring drift (1244 checks). Full CTest 94/94 in
  four configurations; the host stage run is unchanged.
- Ruin pillar gap to post 2 (6 December, host policy and probe). The shore at
  x -1715 is about 150 units from the ruin pillar tops (x -1566..-1514, y 30)
  and the pillars about 140 from the jump panels at x -1372. Tails' walking
  stride (1.2) gave a 90-tick flight about 108 units, so the team now flies at
  a host flight stride of 2.0 a tick (the original flight speed is unread).
  The route probe gained a shore-flight rule: when grounded, the next
  breadcrumb is a panel or launcher 60-400 away at a similar height (within 60)
  and no floor lies 40 ahead, Tails flies toward it, stopping over the nearest
  standing ruin top ahead (within 250) or the breadcrumb. Without the height
  limit the rule fired on a high ledge in the first ruin area and caused deaths.
  Result on original files: post 0 at 2530 frames, post 1 at 5215, post 2 at
  8623, no deaths or hurts. A synthetic team check confirms 2.0 a tick at full
  stick. Full CTest 94/94 in four configurations; the host stage run is
  unchanged. Not retail parity.
- Unnamed Seaside Hill ids (5 December, static reading). A scan of the
  revision-0 modules and DOL for `li rX, id` followed by `sth rX, 0x1C(...)`
  finds 89 registered editor ids in stage01D; it names the ids the inventory
  left unknown because their register code is still assembly: 0x0B
  `dashpanelRegister`, 0x0C `dashRingRegister`, 0x18 `itemBoxRegister`, 0x25
  `signalRegister`, 0x50 `setCollisionRegister`. Id 0x105 (55 placements) is
  the only layout id with no registration in any module or the DOL (its only
  `li 0x105` uses are a RenderWare plugin), so the generator most likely finds
  no entry for it (hypothesis; not checked by running the original lookup).
  Corrected the same day: 0x105 is the moving ruin (entry above).

## Gate 12 collision log (1-5 December 2026)

Done (host code and synthetic tests; source observations, not retail parity):
- Shape tests, pair responses, hit damage, rotated partners and moving platforms.
- Polygon-attribute material mapping decoded and implemented.
- SET object ownership and record lookup decoded and implemented.
- The six pair loops of `fn_800215A8` decoded; an opt-in pair engine runs them and calls the pair handlers.
- Engine versus the real DOL code on synthetic scenes: mismatches cut from 28 of 44 to **0 of 80 golden scenes** (25 skipped as unmodelled); pair handler 9/10 is now the decoded swept-sphere segment test instead of a point test.
- Pair handler 9/12 now modelled for unyawed frames (horizontal and vertical push); yawed frames and a band above its gate stay explicit skips. Synthetic interpreter numbers: golden 0 of 80, fuzz 7000 and 41000 0 of 440 each (skips 100 and 106, were 136 and 141). 9/13, 9/5 and the other groups are not done. Not retail parity; gate bar stays 11/20.
- Pair handler 9/13 decoded from the DOL listing and modelled for kind-0 owners with unyawed, untilted partners (swept one-sided slab). Synthetic interpreter numbers: golden 0 of 80, fuzz 7000 and 41000 0 of 440 each (skips 79 and 84, were 100 and 106). Not retail parity; gate bar stays 11/20.
- Root-cause pass on 9/4 position differences (4 December): random scenes 1000..1299 now 0 of 300 mismatching (was 8; 92 skipped as unmodelled); golden 0 of 80, fuzz 7000 and 41000 0 of 440 each. Synthetic interpreter numbers, not retail parity. The engine stays unconnected to the live team code.
- Pair handler 9/7 side branch (4 December): the "radial fallback" decoded as a `+x` direction, ties push diagonally, and partner word4 `0x10000000` skips the form-9 position write. Synthetic interpreter numbers: golden 0 of 93 (17 skipped), fuzz 7000 and 41000 0 of 440 each, random scenes 0 of 300, 120 targeted scenes and 600 fresh form-7 fuzz scenes 0 mismatches. Not retail parity; gate bar stays 11/20.
- Yawed 9/11 wall (4 December): decoded and modelled; 9/11 runs its record and damage calls before the push gate, which the seed-1115 mismatch exposed. Synthetic interpreter numbers: golden 0 of 93 (17 skipped, was 19), fuzz 7000 and 41000 0 of 440 each, random scenes 1000..1299 0 of 300 (71 skipped, was 77), 838 fresh form-11 fuzz scenes 0 mismatches. Not retail parity; gate bar stays 11/20.
- Pair handler 9/3 with partner word4 0x04000000 / 0x08000000 (4 December): decoded from the DOL listing and modelled (radial side push without landing); the 9/3 landing face fix removes two fresh-seed mismatches. Synthetic interpreter numbers: golden 0 of 93 (17 skipped), fuzz 7000 and 41000 0 of 440 each (41 and 43 skipped), random scenes 1000..1299 0 of 300 (71 skipped). Not retail parity; gate bar stays 11/20.
- Pair handler 9/6 yaw skips (5 December): in the interpreter, 9/6 ignores partner yaw and owner yaw, so yawed and hidden-owner-yaw 9/6 pairs are now modelled instead of skipped. Synthetic interpreter numbers: golden 0 of 93 (13 skipped, was 17), fuzz 7000 and 41000 0 of 440 each, random scenes 1000..1299 1 mismatch of 300 (one 9/2, 9/6, 9/3 chain, open), fresh form-6 fuzz 1 of 500. Not retail parity; gate bar stays 11/20.
- Pair handler 9/7 yaw skips (5 December): yawed and hidden-owner-yaw 9/7 pairs are modelled using the game's sine table instead of being skipped; a yawed 9/7 with a world-space form-9 record stays skipped. Synthetic interpreter numbers: golden 0 of 93 (12 skipped, was 13), fuzz 7000 and 41000 0 of 440 each, random scenes 1000..1299 1 mismatch of 300 (the open 9/2, 9/6, 9/3 chain), fresh form-7 fuzz 0 of 500. Not retail parity; gate bar stays 11/20.
- Pair handler 9/4 yaw skips (5 December): 9/4 turns its frame by owner yaw plus record yaw using the game sine table; modelled except quarter-turn totals. Synthetic interpreter numbers: golden 0 of 93 (10 skipped, was 12), fuzz 0 of 440 each; not retail parity. Gate 12 and 11/20 (55%) unchanged.
- Pair handler 9/8 with partner word4 0x14000000 (5 December): behaves as 0x10000000; 0 of 900 interpreter cases and 0 of 300 engine probe scenes mismatch. Synthetic only, not retail parity. Gate 12 and 11/20 (55%) unchanged.
- Pair handler 9/12 segment band (5 December): the distance-to-segment reaction rule is decoded and modelled; dense 9/12 fuzz 0 of 400 mismatching with 0 skipped (was 84). Synthetic only, not retail parity. Gate 12 and 11/20 (55%) unchanged.
- Pair handler 9/12 yawed frames (5 December): the handler is yaw-invariant (it only uses distance, height and radial direction), so the yaw skip is gone; 840 yawed probe scenes match the interpreter 0 of 840. Synthetic only, not retail parity; the 11 of 20 gate bar is unchanged.
- Pair handler 9/4 quarter-turn totals (5 December): the skip is gone; 1260 random-position probes match the interpreter except one exact-boundary tie. Quarter-unit grid scenes sitting exactly on a face can still differ (float noise). Golden skips 10 to 8. Synthetic only, not retail parity; bar unchanged at 11 of 20.
- Pair handler 9/2 mid-plane band (5 December): when t = b9 + b is within about 0.1 of 3 the side test `y^2 < (t - 3)^2` is empty or tiny, yet for local y in (-0.1, 0.1] the interpreter takes a different reaction: y unchanged, +z by `0.1 * (t - |y|)` (the rho < 0.1 fallback form, whatever rho is), flags 0x11 and partner 0x4, no partner push. The regular side branch still wins where `y^2 < (t - 3)^2`; outside the band the landing and flag-only branches are unchanged. Fixes random scene seed 1126 (9/2 into 9/6 into 9/3 chain). Golden skips unchanged (8), 0 mismatches; rs1000 0 of 300 (was 1), fresh 9/2 fuzz 64000 0 of 400. Exact boundary ties (|y| = 0.1, |y| = |t - 3|) can differ by float noise. Synthetic interpreter only, not retail parity.
- Pair handler 9/6 swept corner contact (5 December, fuzz f6_182): when the previous point is outside the yz box and the swept test fires two faces in one call (z face and y face, a path through the box corner), fn_800311CC records the contact and damage twice, as 9/4 does at a slab corner; `Contact.repeat` is now set for 9/6 when more than one swept face fires. The earlier single face cases are unchanged. Golden skips unchanged (8), 0 mismatches; rs1000 0 of 300, f6_95 0 of 200 (was 1), fresh 9/6 fuzz 66000 0 of 500. Synthetic interpreter only, not retail parity.
- Pair handler 9/7 world-space form-9 record (5 December, golden seed 43): the last yawed 9/7 skip is gone; the record's previous point is its world offset plus the owner's own step. Synthetic interpreter numbers: golden 0 of 93 (7 skipped, was 8), fuzz 7000 and 41000 0 of 440 each, random scenes 1000..1299 0 of 300, 405 targeted and random variant scenes and 300 fresh form-7 fuzz scenes 0 mismatches. Not retail parity; gate bar stays 11/20.
- Pair handler 1/4 and 4/1 (0x800298AC, 5 December): decoded (cylinder versus rotated box: landing, head bump, diagonal-split side push) and modelled. Synthetic interpreter numbers: golden 0 of 93 (4 skipped, was 7), fuzz 7000 and 41000 0 of 440 each, random scenes 0 of 300, 1800 fresh 1/4 scenes 0 mismatches apart from exact diagonal ties. Not retail parity; gate bar stays 11/20.
- Pair handler 0/4, 4/0 and 4/9 (0x8002D338, 5 December): decoded (sphere owner versus rotated box: same landing, head bump and side push as 1/4, vertical half extent equals the radius, side move keeps the owner offset) and modelled. Synthetic interpreter numbers: golden 0 of 93 (3 skipped, was 4), fuzz 7000 and 41000 0 of 440 each, random scenes 0 of 300, 1500 fresh 0/4 scenes 0 mismatches apart from exact ties. Not retail parity; gate bar stays 11/20.
- Pair handler 1/1, 0x8002A55C (5 December): two form-1 cylinders at their world record centres (same placement as 1/4). Horizontal test is squared centre distance below (r1+r2)^2. Landing bands use 0.7/0.3 (not 1/4's 0.6/0.4): record 1 lands on record 2 when bot1 < top2 and 0.7*top2+0.3*bot2 < bot1 (owner 1 moves up by top2-0.001-bot1, flags 0x8 and 0x2); the mirrored case moves owner 2 up by 0.001+top1-bot2 (flags 0x2 and 0x8). Otherwise vertical overlap gives a side contact (flags 0x4 both): owner 1 moves by the unit horizontal normal times 0.45*(r1+r2-dist), owner 2 moves by minus the unscaled unit normal (fallback normal (0,0.1) below squared length 0.01). Contact and damage calls run before the two push gates, each side gated separately. Owner 1 also gets the normal stored at +0x54/+0x5C (not compared). Synthetic interpreter numbers: golden 0 of 93 (3 skipped, unchanged), fuzz 7000 and 41000 0 of 440 each, random scenes 1000..1299 0 of 300 (11 skipped), 500 fresh 1/1 scenes 0 mismatches. Not retail parity; gate bar stays 11/20.
- Owner tilt for the sphere handlers 9/9, 9/0 and 9/10 (5 December): an untilted-record centre on a tilted owner (+0x6C/+0x74 non-zero) is rotated by Ry, then Rx, then Rz (angle * 2pi / 65536, sign as ToWorld for Ry); the interpreter picked this order and sign out of 48 candidates on 300 of 300 scenes. `Place` applies it and only the sphere handlers use the result; every other handler, and any tilted record (+0x24/+0x2C), stays unmodelled. 400 synthetic tilted scenes (132 with hits) are 0 mismatching and 8 are in the golden file (101 scenes, 3 skips). Interpreter-only, not retail parity.
- 9/0 kind-0 rule decoded (5 December): a kind-0 owner with object id 1 or more has its push applied to a separate table object, not itself; id 0 and other kinds move themselves. Synthetic interpreter numbers only, not retail parity: golden 0 of 93, fuzz 7000 and 41000 0 of 440 each, random scenes 1000..1299 0 of 300, 400 fresh 9/0 scenes 0 mismatching. The 3 earlier fresh-seed mismatches (f4_9, f4_24, f1_28) no longer occur. Gate bar unchanged.
- Shadow adapter, ADR-0001 phase 1 (5 December): new `port::stage_ccl_frame::Shadow` runs the opt-in pair engine over the three team bodies and a `stage_ccl::World`'s records and only reports (position, flags, hit count, unmodelled calls); it writes nothing to `Team`. First shadow case (one overlapping 9/9 sphere partner): legacy `World` and engine agree on position and flags 0x11. This is one authored case; team-versus-team pairs and wider scenes are not yet compared, and write-back is not implemented. Full CTest 78/78 in Win32 Release only this round. Widened (5 December): a 660-scene sweep (one authored record per scene, 11 forms, random body and previous position) shows 384 agreements, 258 scenes where neither path reacts and **18 differences**: 17 form-1 partners where the engine also sets owner flag 0x01 (0x15 against legacy 0x14, same position) and 1 form-11 scene where legacy moves the body and the engine does not. Neither is resolved yet; the engine is the side that matches the interpreter goldens. Team-versus-team pairs still not compared. Synthetic, not retail parity; gate bar stays 11/20.
- Shadow differences traced (5 December): the 18 scenes were replayed through the real `fn_800215A8` in the interpreter (`scripts/replay_shadow_scenes.py`). In every one the engine was right and the legacy `World` was wrong:
  - 17 form-1 scenes: the contact record (`fn_8003B7C8`) sets owner flag 0x01 on every reaction, and `World` now sets it too.
  - 1 form-11 scene: the pair loop's owner range test (summed `CalcRange` values) rejects the pair, and the interpreter does not react either. `World` now applies the same range test, and the extent formula is shared as `ccl_shapes::RecordReach`.

  The sweep is now 660 scenes: 401 agree, 259 where neither path reacts, **0 differences**. Full CTest 78/78 in each of Win32 Release, Win32 Debug, Win32 Release AddressSanitizer and x64 Release. Team-versus-team pairs and multi-record scenes are still not compared. Write-back is not implemented. Synthetic, not retail parity; gate bar stays 11/20.
- Multi-record and team scenes compared (5 December). `Shadow::RunTeam` now runs all three team bodies in one engine frame, so they push each other as the pair loop does. Unmodelled calls are now counted per body, so a record-versus-record pair the engine cannot model no longer discards a scene where it cannot affect the body.
  - Multi-record sweep (400 scenes, 2 to 4 records, one body): 306 agree with the legacy `World`, 94 where neither path reacts, **0 differences**.
  - Team sweep (300 scenes, three bodies plus 0 to 2 records): 290 scenes change against running each body alone, which is the expected team-versus-team push that the legacy path never had. 2 are unchanged, 8 are quiet, 0 unmodelled.
  - Interpreter replay (`scripts/replay_shadow_scenes.py --dump`): all 999 reacting scenes from the three sweeps were run through the real `fn_800215A8`. **0 mismatches** with `--history-id0`. Without it, 115 differ, and every one has a form 3, 4, 6 or 7 record. Those handlers read the body's previous position through a history lookup keyed by object id minus 1 (`fn_8003E2E4`). The shadow gives its bodies id 0, which has no entry there, so in the interpreter the push direction came from the record's world position instead. With the lookup resolving id 0 to the calling body (read from r19), all 115 match. All 96 body-only team scenes match without the option.
  - Open point: retail player bodies have ids 1 and up, with a history entry. Id 0 is a shadow-only choice (ids of 1 and up redirect 9/0 pushes to a table object), so write-back must give bodies their real ids and model that redirect.

  Full CTest 78/78 in each of Win32 Release, Win32 Debug, Win32 Release AddressSanitizer and x64 Release. Write-back is not implemented. Synthetic interpreter numbers, not retail parity; gate bar stays 11/20.
- Opt-in write-back, ADR-0001 phase 2 (5 December).
  - `Team` gained a narrow pose interface: `PreviousFeet()`, `CollisionResult` and `ApplyCollision`. The legacy `SetCclWorld` response now goes through `ApplyCollision`, with identical results.
  - `Shadow::SetBodyIds` gives real object ids, and `Shadow::WriteBack(Team&)` runs one team frame and applies it.
  - `stage::Session::EnableCclEngine(world, body)` calls write-back once per frame after the team step, with ids team * 3 + 1..3. It refuses to run beside a legacy world.
  - Table address correction: the object table is **0x802AD0D0**, not 0x802BD0D0 as an earlier entry and `docs/COLLISION_SHAPES.md` said. Both are corrected.
  - The real-id replay stores a scratch object per id in that table and compares its +0x48..0x50 with the engine. The first pass showed 658 mismatching scenes. A store trace found that most handlers *mirror* a push into the table object as well as moving the owner (e.g. 0x8003A4C8, 0x8003AE24, 0x80039C88), and only 9/0 *redirects* it.
  - 9/6 writes no table object. The 9/9 second side writes `-(dir * 0.51 * depth)` instead of its own `0.49 * depth`-scaled push (0x8003AF48..0x8003AF94).
  - With those three rules the engine keeps `table_delta` (all writes) and `redirect_delta` (redirects only). The replay of 999 real-id scenes is **0 mismatches** (401 single, 306 multi, 292 team), without `--history-id0`. The id-0 replay stays at 0.
  - Write-back adds only `redirect_delta` to the body, treating a player's table object as the player itself. That is a host interpretation, not verified.

  Full CTest 78/78 in each of Win32 Release, Win32 Debug, Win32 Release AddressSanitizer and x64 Release. The shadow/write-back test passes 43 checks. The asset-backed stage-team run passes 19 checks. Synthetic interpreter numbers, not retail parity; gate bar stays 11/20.
- Authored records and damage for the engine path (5 December).
  - `scripts/extract_authored_records.py` reads the authored collision records from the local disc copy (301 distinct records; output stays in `build/local-reports/`). `stage_ccl_frame_tests --authored` builds 1984 single-body and 496 team scenes from them.
  - Engine versus legacy `World` on authored records: 751 agree, 31 differ. Every difference is legacy reacting where the engine stays quiet: legacy has no word4 pair-loop filters.
  - Two engine fixes found by the interpreter: the 9/2 ring branch drops the form-9 overlap bit when the partner word4 has 0x04 (not for kind-1 partners); the 9/1 non-zero-push side branch always sets the form-9 overlap bit.
  - Damage sweep (300 scenes, one record each, non-zero attack and hit points, kind mask from 0x80241370): id 0 hurts bodies in 9 scenes and records in 14; real ids 6 and 11; 0 unmodelled calls. Kind-1 records are left out because they reach unmodelled handlers against team bodies. Team rule used: ids 7..10 map to themselves, id 0 is its own team, all other ids map to 0.
  - Real-id interpreter replay of 2564 scenes (401 single, 306 multi, 292 team, 294 damage, 782 authored, 489 authored team), hit points included: **0 mismatches**.
  - Id-0 damage replay: hit points all match; 26 position mismatches, all 9/4, 9/6 or 9/7 history-lookup scenes whose id-0 stand-in (`--history-id0`) does not cover them. The same scenes with real ids match, so this is a harness limitation.

  The shadow/write-back test passes 45 checks. Full CTest 78/78 in each of the four configurations. Synthetic interpreter numbers, not retail parity; gate bar stays 11/20.
- Reprioritised (5 December, user decision): Seaside Hill with Team Sonic playable to the goal ring comes before the remaining exact-collision work; labelled simplifications are allowed. The gate checklist and its denominator are unchanged. New `scripts/inventory_stage_objects.py` lists a stage selection's SET object ids with their class names from the 279 `upstream/src/rel/*_register.cpp` records (ObjectEntry +0x1C). Seaside Hill `_PB`, `_DB`, `_P1`: 1063 placements of 37 types; 17 types have no register record in the stage modules. The inventory output stays local. Deferred gate 12 items: kind-1 records against team bodies, 3 skipped golden scenes, float ties, water, tilted records, per-character shapes and the open team-mode triggers.
- Engine on by default, ADR-0001 phase 3 (5 December): `Session::Open` enables the pair engine in every session with stage ground, using an empty session-owned world and `kDefaultCclBody` `{0,1,0,0}`, so the three team bodies push each other each frame. `EnableCclEngine` replaces the world; `DisableCclEngine` and the host flag `--no-ccl-engine` turn it off; the legacy `SetCclWorld` path still needs it off. The host report adds `stage.ccl_engine_frames`. One render check changed: `team_actions.ps1` asserted that the leader holds still during the power strike, and teammates arriving in formation now push it, so that hold is checked with `--no-ccl-engine`; every other run asserts the engine ran every frame. Full CTest 78/78 in all four configurations; asset-backed stage-team run 22 checks (adds the default and opt-out checks). Host convenience, not retail parity; gate bar stays 11/20.
- Variant pass (4 December): pair handlers 9/8 and 9/4 with word4 0x04000000 / 0x10000000, the 9/7 edge variant and the upright 9/11 wall are modelled and fitted against the real DOL in the interpreter; 9/5, 9/6 other modes and yawed 9/11 walls are explicit skips. Synthetic interpreter numbers: golden 0 of 93 (19 skipped), fuzz 7000 and 41000 0 of 440 each (66 and 67 skipped), random scenes 1000..1299 0 of 300 (77 skipped). Not retail parity; gate bar stays 11/20.
- Pair handler 9/5 decoded from the DOL listing and modelled for kind-0 owners with unyawed, untilted partners (landing, head bump, side push). Synthetic interpreter numbers: golden 0 of 93 (19 skipped), fuzz 7000 and 41000 0 of 440 each (44 and 47 skipped, were 66 and 67), random scenes 0 of 300. Not retail parity; gate bar stays 11/20.
- Pair handler 9/6 other axis modes (global word 0x8042C1A0, modes 1..5) modelled as a permuted and mirrored mode-0 frame; the DOL's only store to that word writes 3, so retail probably runs mode 3, which the earlier mode-0 goldens did not cover. 9/4 is bounded as unmodelled for any non-zero mode. Synthetic interpreter numbers: mode-0 goldens unchanged (0 mismatches), 9/6 scenes 0 mismatches in modes 1 to 5; mode-3 9/1 scenes show 2 unexplained mismatches of 180. Not retail parity; gate bar stays 11/20.
- Pair handler 9/4 other axis modes (same global word 0x8042C1A0, modes 1..5) modelled from the DOL listing: the word only picks the axis and sign of a b9 shift of the form-9 centre. This supersedes the earlier line saying 9/4 is bounded for non-zero modes (now only modes outside 0..5 are bounded). Synthetic interpreter numbers: mode-0 goldens unchanged (0 mismatches), 9/4 fuzz scenes in modes 1 to 5 0 mismatches except one hit-list difference in mode 1 (f4_37 of 100, since explained below), and the mode-3 default scene set has 20 skips (was 34). Not retail parity; gate bar stays 11/20.
- Pair handler 9/1 (non-zero push variant) word4 rules found from the two mode-3 mismatches: form-1 record word4 0x08 drops the overlap bit on the form-1 owner, and 0x10000000 keeps the side-contact flags but moves nothing. Synthetic interpreter numbers: 9/1 scenes 0 mismatches in modes 0 to 5 (150 fresh scenes in modes 0 and 3, 100 in each of 1, 2, 4, 5, plus the 180-scene mode-3 set), mode-0 goldens unchanged. Not retail parity; gate bar stays 11/20.
- Pair handler 9/4 corner double hit (f4_37) explained: the swept side push tests the entering x face and the entering z face independently, so a path through the slab corner fires both and the contact-record and damage calls run twice (the later z face decides the position). Host models it with a `repeat` flag. Synthetic interpreter numbers: 9/4 scenes in modes 1 to 5 now 0 mismatches (500 scenes) and the mode-0 goldens are unchanged. A follow-up fixed the forced-z (partner word4 0x04000000) no-reaction case: a path outside the x half extent at both ends does not react; fresh seeds 60000, 60001, 60003 and 70000 now 0 mismatches. The last one (seed 70002, mode 2, owner on the slab face with zero x velocity) is fixed too: the face counts as touching. No known 9/4 mismatch remains. Not retail parity; gate bar stays 11/20.

## Earlier dated entries

**Upstream re-pin, 4 December (no gate change, 11/20 stays):** `upstream/` and `upstream.lock.json` moved from `2bef9138...` to `c1a87472d74ce6a82051d9340e4c4f1e32276c53` (Jovinull/sonicheroes PR #694; 286 commits, 287 files, nothing edited in `upstream/`). Of the 102 hash-pinned files only `config/G9SE8P/symbols.txt` changed (new SHA-256 `d901e504...`, updated in the lock and the SET/TASK source manifests); `fetch-upstream.ps1` and `verify-reference.ps1` pass (102 hashes, 18/18 reference inputs). Licence text is identical. None of the collision sources we decoded (`C_COLLI`, `fn_800215A8`, `fn_8003B97C`, `fn_8003B7C8`, `fn_80026490`, pair handlers, `fn_800E299C`, octree/calc_colli files) or their symbols changed; only renames of unrelated code (TMD5, TDes, memory card, Bobsleigh, PLAYERWK ctor/dtor) plus `fn_8003EC84` now documented as `PlayerMaster::KeepPlayerPosition` (behaviour unchanged). Verified: full CTest **77/77 in each of Win32 Release, Win32 Debug, Win32 Release ASan and x64 Release**. Source observation only, not retail parity.

**Fresh baseline, 1 December:** A new Visual Studio 2026 Win32 Release
configure and full build succeeded with MSVC 19.52.37029 and Windows SDK
10.0.26100. All **69 CTest groups** passed. The host executable passed 16
authored WARP runs for interacting solids, 16 for concurrent supports, and 28
for surface rendering. These are software-rendered host fixtures and source
tests; this reruns the existing checkpoint and closes no gate. Build logs and
captures remain local under ignored `build/gate12-vs2026-baseline/`.

**Partial Gate 12 slice, 1 December:** Added a host-side implementation of the
verified form-9/form-9 and form-9/form-0 overlap predicates. It compares the
three-dimensional center distance strictly against the sum of dimension zero;
exact tangency is excluded, and dimensions one and two are ignored on these
paths. The helper is not connected to character records, stage movement,
moving-object response or rendering. The common host body sphere is unchanged.

The new helper's target build and 13-case executable passed in Win32 Release,
Win32 Debug, Win32 Release AddressSanitizer and x64 Release. A full Visual
Studio 2026 Win32 Release build and **70/70 CTest groups** passed. The complete
suite includes 16 interacting-solid and 16 concurrent-support WARP captures,
plus the existing stage surface and team render fixtures. Those render the
existing host-authored components; they do not visualize or validate the new
predicate. This source slice does not complete Gate 12; the delivery checklist
remains **11/20 (55%)** with its bar unchanged.

**Form-9 pair response connection, 3 December (partial Gate 12, unchecked):**
`port::ccl_shapes` now has host C++ for the decoded form-9 pair responses (push
gating tables, owner flags, 9/0, 9/1 landing and head bump, 9/2, 9/3, 9/7 box
variant, 9/8, 9/9, 9/10 trigger, 9/11 cap contact, 9/6 axis choice, 9/4 landing and
swept side push), and `stage_ccl` plus an opt-in `Team::SetCclWorld` hook (off by
default) apply them to the three team bodies against host-authored upright
records. All expectations are **synthetic** (reference-DOL reading and interpreter
fits, 1250 generated golden cases); retail parity is unverified. **Not
implemented:** 9/5, 9/12, 9/13, 9/4 and 9/6 other modes, 9/7 edge variant, 9/11
wall contact, 9/1 side contact and zero-push variant, tilted partners and yawed 4/6/7, rotating
platforms, crush policy, material mapping, SET ownership of records. Gate 12 stays
unchecked and the delivery checklist stays **11/20 (55%)**. Verification, 3 December:
full builds (no compiler errors or warnings flagged) and **72/72 CTest groups**
passed in Win32 Release, Win32 Debug, Win32 Release AddressSanitizer and x64
Release. New groups: `form9_pair_response_synthetic_expectations` (5568 checks)
and `stage_ccl_team_synthetic_expectations` (56 checks). These are synthetic
expectations, not retail parity.

**Rotated partners and moving platforms, 3 December (partial Gate 12, unchecked):**
Static reading plus the interpreter show the reference DOL has **no rider carry**:
the partner's previous position is never read, so a moving or rotating platform
only affects a character through the response to the current overlap. Owner
angles do take part in the partner frame. The host now models yawed partners
(owner +0x70 plus record +0x28) for pair forms 9/2, 9/3, 9/8 and 9/11, where the
interpreter shows exact yaw equivariance; 160 synthetic cases are in
`tests/data/form9_rotated_expectations.txt` (CTest group
`stage_ccl_team_synthetic_expectations`). Yawed 4/6/7 and tilted partners are
flagged unmodelled (their behaviour is irregular or order-dependent). Checked in
Win32 Release, Win32 Debug, Win32 Release ASan and x64 Release with the full
CTest suite: **72/72 passed, 0 failed in each of the four configurations**. Synthetic
expectations, not retail parity. Gate 12 and **11/20 (55%)** are unchanged.

**Material mapping decoded, 4 December (partial Gate 12, unchecked):** The reference
has no material enum; a collision polygon's attribute word is an opaque bit field
and each query applies its own mask. Eight polygon-accept callbacks (death
`0x10000`, water `0x2`, support reject `0x8002`, sphere reject `0x8080`,
triangle-jump `0xC002`+`0x80000`, body reject `0x8000`) were run from the real DOL in the
interpreter on 1239 synthetic words with 0 mismatches
(`scripts/probe_material_mapping.py`, golden
`tests/data/material_mapping_expectations.txt`; synthetic, not retail parity).
Host: `port/surface_material.hpp` and opt-in `Team::EnableSurfaceMaterials`
(classification only). No friction, ice or slope-slide consumer was found, and
death/water consequences are not decoded or applied; octree roles are static
reading. (SET ownership was decoded later the same day; see the entries below.) Gate 12 and **11/20 (55%)** are unchanged.
Full CTest: **73/73 passed (72 plus the new `surface_material_synthetic_expectations`) in each of Win32 Release, Win32 Debug, Win32 Release ASan and x64 Release.**

**SET record to object entry lookup, 4 December (partial Gate 12, unchecked):** The reference matches a SET record's ID halfword (`+0x28`) against the ID halfword (`+0x1C`) of each registered object entry in list order and calls that entry's create hook; this is verified in the interpreter on synthetic tables (47 rows, 0 mismatches, not retail parity) and modelled opt-in in `port/set_factory.hpp`. How the entry list is filled, the spawn conditions and the create hooks are not decoded, and no real stage object is wired in. Gate 12 and **11/20 (55%)** are unchanged.

Verification of the lookup checkpoint: full ctest in four configurations passed (Win32 Release 75/75, Win32 Debug 75/75, Win32 Release ASan 76/76, x64 Release 76/76; counts differ because another session added a test mid-run).

**SET ownership decoded, 4 December (partial Gate 12, unchecked):** A placed object
owns its collision records through the C_COLLI object embedded in it: the
constructor calls `Init(info, count, kind)` (private record copy, flags `0x8000`,
`0x40` for kinds 2, 3, 7, range from `CalcRange`, -1 on allocation failure); each
frame, after the object updates its pose, it calls `Entry` (clear transient flags and hit
slots, append to the per-kind list of kinds 0..9 with caps 16/128/128/128/256/128/128/128/256/16,
extra entries dropped) or `ClearInfo` (no registration); the frame function
zeroes the lists and the destructor releases reactor refcounts and the array. These
stages ran from the real DOL in the Gekko interpreter on synthetic objects:
`scripts/probe_set_ownership.py` shows 71 rows and 0 mismatches, golden
`tests/data/set_ownership_expectations.txt` (synthetic interpreter numbers, not retail
parity). Owner kind and the push/damage/word4 bytes are caller literals (a partial
static survey of 38 upstream `Init` calls: kind 4 x22, kind 3 x12, kind 1 x4, kind 5 x1).
Static reading only at the time of this entry (the six pair loops and the word4 category
table were executed afterwards, see the pair-loop entry below; the SET-ID to object-class
factory is covered by the SET lookup entry): the six pair loops and their kind pairs, the word4 category
table, and the SET-ID to object-class factory were not executed. Host (opt-in, off by default):
`port/ccl_owner.hpp` (`Owner`, `Registry`, `UpdateFromParent`, `ExportToWorld` into
`stage_ccl::World` for `Team::SetCclWorld`; tilted records skipped and counted).
**Gate 12 assessment (unchecked, 11/20 stays):** met: sphere/box/cylinder pair
responses 9/0-9/4, 9/6-9/11 for upright and yawed 9/2, 9/3, 9/8, 9/11 partners
(synthetic); hit damage and contact recording; crush decoded (no rule); material predicates
decoded; owner lifecycle decoded and modelled. Missing: 9/5, 9/12, 9/13, yawed 9/4, 9/6, 9/7,
tilted partners, carry on rotating or moving platforms (none exists in the pair path, so
moving riders are unresolved), handler wiring behind the decoded pair dispatch,
terrain re-sweep, death/water/kill consequences, per-character shapes, wiring of real
SET objects (no factory) and contact/damage into `Team`, and any retail parity.
Full CTest: **74/74 passed in each of Win32 Release, Win32 Debug, Win32 Release ASan and x64 Release** (73 baseline plus `set_ownership_synthetic_expectations`).

**Collision pair-loop engine decoded, 4 December (partial Gate 12, unchecked):** The
six pair loops called from `fn_800215A8` were run from the reference `main.dol` (SHA-1
9214426b...) in the Gekko interpreter on synthetic multi-owner scenes:
`scripts/probe_pair_loops.py` shows 366 scene/loop runs and 0 mismatches against its
model. Decoded: the kind pairs and inner order of each loop, same-list pass first,
the 0x100 owner skip, the strict squared-range broad phase, the word4 category table
(0x8024137C) and 0x10 skip, the special-owner 0x20000000 rule (L1 and L2), the L1 target
side lists (256-entry cap exercised), and a 54-row `fn_80026490` form-pair dispatch table.
A normal frame calls `fn_800215A8` once; the earlier "three passes per step" was wrong.
Host (opt-in, off by default): `port/ccl_pairs.hpp` and `ccl_pairs.cpp`; golden
`tests/data/pair_loop_expectations.txt` (synthetic interpreter numbers, not retail parity),
test `ccl_pair_loop_synthetic_expectations`. **Not decoded or not verified:** retail
parity; handler internals and contact/hit recording through the pair path (routes are not
wired to the host resolvers); record-byte-dependent handler choice; a reference quirk
(L1 target store through a stale pointer when A.id is outside 1..6) that the host does not
model; the 656 near-list cap; the frame function's own steps (static reading only).
Full CTest: **76/76 passed in each of Win32 Release, Win32 Debug, Win32 Release ASan and x64 Release** (74 baseline plus `set_factory` and `ccl_pair_loop_synthetic_expectations`). Gate 12 stays unchecked; **11/20 (55%)** is unchanged.

**Pair loops wired to the form-9 handlers, 4 December (partial Gate 12, unchecked):** New
opt-in host engine (`port/ccl_engine.hpp`, `ccl_engine.cpp`, default off, not called by
`Team`) drives the decoded pair loops into the decoded form-9 handlers over a `ccl_owner`
registry, with hit recording and damage. `scripts/probe_pair_engine.py` runs the real
`fn_800215A8` loops, dispatcher and handlers from the pinned `main.dol` in the Gekko
interpreter on 80 synthetic scenes (golden `tests/data/pair_engine_expectations.txt`,
synthetic numbers, not retail parity). **Honest result after a second pass:** 36 scenes are still
skipped because they reach handlers the host does not model (mostly 0x8002FD44, 0x8002B11C, 0x800311CC,
0x800383A4), and **12 of the other 44 mismatch** the interpreter (was 28): fixed the 9/9 depth, the 9/7
tangency, a harness lookup bug, and the partner-side push; 33 of 80 scenes now match the interpreter on every
handler call. Remaining mismatches are the unexplained 9/2 partner gate, 9/3 and 9/4 flag bits and a few
position offsets (listed in `docs/COLLISION_SHAPES.md`); the counts are pinned in
`ccl_engine_synthetic_expectations`. Also decoded: the 9/1 variant choice uses push-byte bit 0
(`stage_ccl.cpp` updated), and the L1 stale-pointer target store is now modelled. Not done:
engine results are not connected to `Team::SetCclWorld`, tilt and non-form-9 handlers, partner
flags, retail parity. Gate 12 stays unchecked: **11/20 (55%)**, bar unchanged.
**Pair engine third pass, 4 December (Gate 12 still unchecked):** against the pinned DOL in the Gekko
interpreter the opt-in engine now has **4 mismatching and 25 skipped of 80 golden scenes** (was 12 and 36);
a 660-scene local fuzz shows 0 mismatches (205 skipped). Decoded: both 9/1 variants (owner-position centre,
axis-select global), 9/3 landing flags, 9/4 and 9/6 and 9/11 tie rules, 9/8 half-split, 9/4 partner flag bits.
Full CTest after this pass: **77/77 in Win32 Release, Win32 Debug, Win32 Release ASan and x64 Release**. Still wrong: seeds 40, 41, 51, 73; unmodelled and bounded: 9/5, 9/12, 9/13, 9/11 wall, 9/7 edge, some 9/6 modes,
non-form-9 pairs. Not connected to `Team::SetCclWorld`. Synthetic numbers, not retail parity. **11/20 (55%)** unchanged.
**Pair engine fourth pass, 4 December (Gate 12 still unchecked):** the opt-in engine now has **1 mismatching and 25 skipped of 80 golden scenes** (was 4 and 25). Fixed: 9/4 and 9/6 previous-position store, world-space record previous position, 9/0 3-D depth. Remaining: seed 41 (9/10 is a swept-sphere test, host uses a point test). Default 440-scene fuzz: 0 mismatches; fresh seeds expose more (2 of 200 and 10 of 180), so the engine is not verified and stays unconnected to `Team::SetCclWorld`. Synthetic numbers, not retail parity. **11/20 (55%)** unchanged.
After the 9/10 sweep (sixth pass) full CTest: **77/77 in all four configurations again**.
Full CTest: **77/77 passed in each of Win32 Release, Win32 Debug, Win32 Release ASan and x64 Release** (76 baseline plus `ccl_engine_synthetic_expectations`). Re-run after the second pass (4 December): **77/77 in all four configurations again**.

**Crush policy decoded, 3 December (partial Gate 12, unchecked):** The reference
DOL has no crush rule: pair handlers move owners in place in sequence, so opposing
pushes are last-writer-wins, unclamped and order dependent, and nothing ejects or
kills a squeezed character. Harm comes only from attack-level damage
(`fn_8003B97C`) and contact recording (`fn_8003B7C8`), now host C++ in
`port::ccl_shapes` (`ApplyDamage`, `RecordContact`) with synthetic tests; the
order dependence is pinned in `stage_ccl_tests`. The local reference main.dol was
briefly overwritten by an outside process, then restored and hash-verified; the
interpreter damage golden `tests/data/hit_damage_expectations.txt` (1500 rows) is
emitted from it. Full CTest: **72/72 passed in each of Win32 Release, Win32 Debug,
Win32 Release ASan and x64 Release.** Gate 12 and
**11/20 (55%)** are unchanged. (Material mapping and SET ownership were decoded in the entries above, dated later the same day.)

**Matrix on merged `main`, 4 December:** Full CTest on `main` (`origin/main` 0e88632, containing the merged crush-policy, pair-loop and SET lookup work, PRs #11, #12 and #13): **76/76 groups passed in each of Win32 Release, Win32 Debug, Win32 Release ASan and x64 Release.** These are host builds with synthetic interpreter-derived expectations, not retail parity. No gate changed; **11/20 (55%)** is unchanged.

**Stage probe callback audit, 1 December:** The tracked
`scripts/audit_stage_probe_callbacks.py` statically inspects the local DOL
(SHA-1 checked). `fn_800E59D0` and `fn_800E57CC` are each passed twice, as the
polygon-acceptance callback, to the original moving-sphere polygon sweep
(`0x80054900`). `fn_800E59D0` is a plane-side test (threshold 0.0), not a slope
limit. An earlier draft's "+Y 250-unit floor query" figures are withdrawn
because nothing reproduces them. A static trace of the first call site shows a player-class object passing its
own position, a scaled displacement and a radius, which points to a body/wall
sweep rather than a floor probe. Callback choice depends on player fields `+0x6F0` (action 29) and
`+0x6F6` low bits, and the tested point is only written from the object's own
position. What those values mean and any floor/ceiling roles are unestablished; no host collision rule changed. Details in
[`docs/CHECKPOINT_2026-12-01.md`](docs/CHECKPOINT_2026-12-01.md). Gate 12 stays
unchecked at 11/20.

**Character shape dimensions, 1 December:** The tracked
`scripts/audit_character_shape_parameters.py` statically reproduces each
character's construction-time form-9 dimensions from the local DOL (SHA-1
checked): twelve constructors, one parameter row each, **six distinct size
pairs**. Omega, Big and Vector are larger than the host's common radius-4
sphere; Cream and Charmy are smaller. These are initial values only. The
original class updates also switch radius to one smaller value in certain
linked states and change the vertical extent for Charmy, Omega, Big and Vector. The host sphere is unchanged and
Gate 12 stays 11/20. See [`docs/COLLISION_SHAPES.md`](docs/COLLISION_SHAPES.md);
exact values stay in an ignored local report.

**Moving solids are integrated with visible authored host fixtures.**
Session publishes translating-box poses before Team movement. Members track
stable platform support, receive swept carry only for the remaining time after
landing, detach on jump/spring/removal, and respond to moving-wall pushes.
Blocked slope steps retain verified terrain support. Final body penetration is
reported separately from contact-budget exhaustion; a small, bounded correction
can recover a reopened gap without replaying object movement.

Platform carry now sweeps feet against terrain in every direction and transfers
support at contact. This prevents descent through a floor and horizontal carry
under a rising ramp. Later moving-wall impacts still resolve in that frame.

Spring impacts now stop the original launch impulse at contact while retaining
subsequent object pushes. Tests cover equivalent terrain/box walls, a moving
wall, mid-frame deck landing and no momentum/carry replay on the next tick.

The authored interaction fixture raises its rider four units, then carries the
deck right while a barrier moves left. The leader stays supported at the wall
with no body-limit hit or final overlap; removing both boxes lets the rider
return to terrain. A second case sweeps a moving wall across a rider on a
stationary deck and back, checking that retreat does not pull the rider. These
are bounded host fixtures and do not implement crushing, death or general
recovery.

A focused Team regression starts on one of two overlapping, level decks,
walks across the seam, verifies that the saved support identity changes, then
moves the newly selected deck. The rider follows that deck by 20 units while
remaining supported, which checks that the departed deck's transform is not
replayed. This is a synthetic host qualification case.

A separate fixture walks from a lower deck onto its adjacent deck 1.5 units
higher, then back down. It checks support identity and foot height in both
directions, with no unresolved overlap or contact-limit hit during either
transition. Win32 Release, Win32 Debug, Win32 Release AddressSanitizer and x64
Release each pass **1,123 Team checks**. The authored elevator/barrier renderer
also passes 16 WARP captures per configuration (64 total); those captures
exercise the existing rendered solid demo, not the raised-deck transition.
This remains synthetic host physics, and Gate 12 remains unchecked.

Concurrent support qualification now moves two adjacent decks together while
the leader walks across their seam, then moves the decks at different rates and
in opposite directions. The leader transfers to the arriving deck and follows
only that support on later ticks, with no body limit or final overlap. A new
host WARP scenario covers all four rosters at frames 60, 70, 80 and 100; it
checks support identity before and after the handoff, rendered support anchors,
three visible authored character models, clean shutdown and no void recovery,
overlap or body limit. The 16 runs pass in Win32 Release, Win32 Debug, Win32
Release AddressSanitizer and x64 Release (64 total) on Microsoft Basic Render
Driver. Win32 Release full build and all **69 CTest groups** pass; the Team and
two solid-render groups also pass in the other three configurations. This is
synthetic host behavior and diagnostic rendering, not original SET movement,
GPU-driver coverage or retail physics parity.

Host task-owned solid tracks now stage bounded translating poses in a separate
pre-physics task pass, publish them atomically with caller updates before Team
movement, and advance their cursors in the original Exec pass after movement.
The host elevator/barrier demo uses this task path. Session regressions cover
moving support, duplicate-update rejection without cursor consumption, retry,
track completion and removal. In Win32 Release, Debug, Release AddressSanitizer
and x64 Release, the focused task runtime, Team, Session and solid-render CTest
groups passed. Runtime passed **2,263 checks** and Team passed **1,119 checks**
in each configuration; the Win32 Release Session log reports **13 checks** and
its CTest group passed in all four configurations. Each configuration passed
all 16 WARP captures (64 total). The full Win32 Release build and **68/68 CTest
groups** passed. This verifies host-authored translation tracks and task ordering only;
it does not establish original SET ownership or behavior, concurrent moving
support transitions, rotation, crushing policy or retail parity.

Visual Studio 2026 Win32 Release built the full tree and passed **68/68 CTest
groups**, including host execution and rendering. The Team suite passes
**1,119 checks** in Win32 Release, Win32 Debug, Win32 Release AddressSanitizer
and x64 Release. The interacting-solids renderer also passes in all four
configurations, with **16 WARP captures per configuration** (64 total) across
four rosters on Microsoft Basic Render Driver. The earlier mixed-path Seaside
route checks passed 896 per configuration with a distant box selecting that
path; they do not qualify original moving-object behavior. Earlier logs are
local under `build/surface-verification-current/ramp-carry-*`.

The authored platform-and-moving-barrier fixture covers all four rosters
through travel, wall contact, jump, re-landing and removal with return to
terrain. All three authored triangle models must be visible, foot anchors must
match the rendered platform, and removed boxes must contribute zero pixels.
This is host-authored physics and diagnostic rendering, not original SET
behavior or retail parity.

The [collision-shape source audit](docs/COLLISION_SHAPES.md) pins the generic
GameCube record layout and range calculation. A hash-verified local executable
scan also links twelve candidate constructors to three shared record arrays
and one creation dispatcher. Constructor texture references resolve the roster
selectors; shared class names alone do not. All twelve constructors call a
reset helper that rewrites the first record's three dimensions from player
state and pooled constants. The state origins, primitive dispatch and contact
meaning remain unestablished; the common host sphere stays in use.
Win32 configuration verified the added source pins and clean upstream checkout.
No runtime code changed in this audit.

A follow-up contact-response audit pins the generic collision reactors, the
player support-hit selector and a player push-away routine. It identifies a
player/object response path but does not map its hit categories to character
body records or connect the reactor virtual calls to the host solid solver.
This is source research only; Gate 12 remains unchecked at 11/20.

The [30 November research checkpoint](docs/CHECKPOINT_2026-11-30.md) now records
the parameter-table initialization chain and two form-9 overlap paths.
Bounded original PPC fragments passed 216 overlap checks and 3,456 direct or
translation-only center checks. Two later center-writing paths were inspected;
their rotation execution and complete action-dependent dimension changes remain
unverified. These findings do not change the host sphere or complete gate 12.

The tracked `scripts/verify_character_collision_centers.py` now reproduces the
three final center-write checks against the local DOL pinned by SHA-1: 243 cases,
81 each for power, flight and speed. It executes only those bounded original
PPC fragments with authored positions and already-rotated offsets; it does not
verify rotation, action-dependent dimensions, complete class updates, host
gameplay, rendering or retail behavior. Its report stays in ignored
`build/character-collision-centers/`. Another 54 cases verify rotation-helper
control flow with stubbed math dependencies. The installed emulator fails on
the original paired-single transform, so rotation output remains unverified.
See the checkpoint's follow-up section for exact limits and next steps.

The reusable scalar rotation verifier now passes all 65,536 original sine-table
entries, 24 original lookup checks and 28 original replace-mode matrix cases.
It requires the local reference DOL and Unicorn 2.1.4. Paired-single composition
and vector transformation remain unverified; this adds verification tooling,
not host gameplay behavior. Reports stay in ignored `build/rotation-scalar/`.

**Gate 12 remains unchecked at 11/20.** The current moving-solid tests cover
terrain-wall carry, descent onto terrain, transfer onto a rising ramp and
concurrent support handoffs. Remaining work includes general blocked-carry
recovery, crush/death policy, rotating platforms, source-supported
character-specific shapes and material behavior, plus integration with decoded
original stage objects. Next, finish tracing original shape updates and their
rotation math before choosing host character geometry; do not infer dimensions
from model bounds or shared constructor names.
[Contracts, verification history and remaining work](docs/STAGE_SOLIDS.md).

**Static terrain now applies distinct surface filters for feet and bodies.**
Foot probes and swept landings skip polygon flags `0x8000` and `0x2`; body
wall/ceiling sweeps skip only `0x8000`. Other bits remain uninterpreted.
Reports expose each supported member's raw surface attributes, group and
geometric normal, clearing those values in the air. These are narrow
source-observed predicates adapted to the existing host movement policy.
[Surface behavior and limits](docs/STAGE_SURFACES.md).

Win32 Release, Debug, Release AddressSanitizer and x64 Release at source
commit `f8b2e22` each passed **65/65 CTest groups** and **896 original-terrain
traversal checks**. Focused suites passed 748 ground checks and 195 body checks.
The new surface harness passed 28 WARP runs per configuration (112 total),
covering four authored rosters, excluded floor overlays, dash-through-wall and
flight-through-ceiling comparisons, support metadata and clean task shutdown.
All **28 Win32/x64 Release capture pairs are byte-identical**. The corrected
ceiling capture visibly contains all three authored models. No sanitizer
diagnostic was reported. [Local evidence](build/surface-verification-current/).

Gate 12 stays unchecked: broader moving-platform and solid-object qualification,
character-specific shapes and material behavior remain open. No named
ice/friction mapping or retail collision parity is claimed. The next milestone
is qualification of blocked carry, crushing and mixed terrain/platform support
transitions. Pair handlers 9/2, 9/3 and 9/8 now have exact formulas (reaction tests, push targets, landing offsets, flag bits, 9/8's NaN on the exact axis) matching the interpreter on 900 randomized synthetic cases each (upright partner; `scripts/fit_form9_pairs.py`); 9/6 is now exact for mode 0 (x- band, x+ band, then a yz wedge or swept face; 1 float-tie mismatch of 1,200) and 9/4's landing rule is exact (top and bottom blocks, 0 of 1,500; side-entry push 0 of 2,400); 9/4's swept side-push classification is now exact too (0 of 3,167 random cases; face nearest the previous point when it starts inside, else the slab entry face; y gate `-b_p - b9 + 0.3 < y < b_p + b9 - 0.01`); only nonzero yaw, modes 1 to 5 and set record flag bits remain undecoded for form 9 (see `docs/COLLISION_SHAPES.md`), all synthetic interpreter observations, no retail parity. Interpreter probes now also describe pair handlers 9/13 (one-sided slab) and 9/5 (sloped box top) on synthetic input; 9/12 is decoded on synthetic input (retail argument order, yaw-only frame, mirrored horizontal push and a vertical lift; no form-12 or form-13 record found in any DOL or stage REL init array (1,322 REL call sites scanned), so its dimensions are unknown; no store of 12 or 13 to a record's form byte was found in the DOL or REL code and the two runtime-pointer Init sites only reuse forms 3 and 8, so the 9/12 and 9/13 handlers look unused in retail, still static evidence only; no retail parity). The earlier
[pause checkpoint](docs/CHECKPOINT_2026-11-29.md) is retained as history.

**Gate 10 is complete: playable teams, formations and movement.**
All four story rosters dispatch each of the twelve characters to its own
leader action through an explicit roster table, and handoffs start a six-tick
formation transition whose remaining five ticks refuse another leader request,
matching the reconstructed formation setter's mid-transition early return; the
duration is a host choice. Position-preserving handoffs, the focus blend, the
three formation families, flight spread, follower re-slotting and terrain
movement supply the rest of the gate. [Team behavior](docs/STAGE_TEAM.md).

Win32 Release, Debug and Release AddressSanitizer and x64 Release each passed
**64/64 CTest groups**, including **1,023 team movement/action checks**, **62
stage-camera checks**, **7,678 companion-traversal checks**, **896
original-terrain route checks** and **2,297 spring checks**. All four rosters
completed the movement and action demos with original characters and the
Seaside Hill collision mesh: **32 WARP runs** across the four configurations
and **8 RTX 5080 runs**, with all twelve characters visible and acting, every
final foot supported and every action-demo target broken on frame 87. All
**8 Win32/x64 WARP capture pairs are byte-identical**.
[Local evidence](build/follow-check-041/).

Gate 10 covers its fixed checklist wording: playable teams, formations and
movement. Character-specific combat semantics, enemy reactions and the
original formation-gate objects remain under gates 13, 14 and 19 and are not
claimed here. The next unchecked gate is 12: player/object collision response
and surface behavior.

**The follow camera now blends the team focus through leadership handoffs.**
After X or Y changes the leader, the follow rig eases its focus from the
previous member to the new leader over four host ticks instead of snapping.
The blend restarts from the current focus when another handoff arrives and
ends when its factor reaches one or the target is within one unit.
`fn_8009AFF0` supplies the structure; the step and duration are host choices.
Reports add `team_camera.focus`.
[Camera behavior](docs/STAGE_TEAM.md).

Win32 Release, Debug and Release AddressSanitizer and x64 Release each passed
**64/64 CTest groups**, including **62 stage-camera checks**, **965 team
movement/action checks**, **7,678 companion-traversal checks**, **896
original-terrain route checks** and **2,297 spring checks**. All four rosters
completed the movement and action demos with original characters and the
Seaside Hill collision mesh: **32 WARP runs** across the four configurations
and **8 RTX 5080 runs**, with every member visible, every final foot supported
and every action-demo target broken on frame 87. All **8 Win32/x64 WARP
capture pairs are byte-identical**. [Local evidence](build/follow-check-041/).

At checkpoint 0.43, gate 10 was still open; checkpoint 0.44 closed it. The
blend is host-authored camera policy. The checked count and bar were 10/20
(50%) at the time.

**Leadership handoffs now keep every member in place.**
X and Y change the team's leader index instead of exchanging two members'
positions. The new leader keeps its own foot contact, vertical speed and
spring momentum, becomes the formation origin, and the other two members
converge to their new slots through the existing quarter-gap correction. The
diagnostic strike target now sits on the power member's formation slot along
the scripted speed-dash line, so the generated and original-terrain action
demos still break it at frame 87. The reconstructed leader-selection routines
change member indices only; the motion policy remains host-authored.
[Team controls and behavior](docs/STAGE_TEAM.md).

Win32 Release, Debug and Release AddressSanitizer and x64 Release each passed
**64/64 CTest groups**, including **965 team movement/action checks**, **7,678
companion-traversal checks**, **896 original-terrain route checks** and **2,297
spring checks**. All four rosters completed the movement and action demos with
original characters and the Seaside Hill collision mesh: **32 WARP runs**
across the four configurations and **8 RTX 5080 runs**, with every member
visible, every final foot supported and every action-demo target broken on
frame 87. All **8 Win32/x64 WARP capture pairs are byte-identical**.
[Local evidence](build/follow-check-041/).

At checkpoint 0.42, gate 10 was still open; checkpoint 0.44 closed it. The
queued formation form values remain host-driven and enemy reactions belong to
gate 14. The checked count and bar were 10/20 (50%) at the time.

**The terrain diagnostic now traverses varied-height courses, detours around
wall blocks and climbs supported ledges.**
Three authored gate-10 fixtures join the companion-traversal suite. A
varied-heights course lifts the middle deck and lowers the final one, driving
all three leader speeds in four orientations at two world origins with two
controlled jumps and delayed companion takeoffs. A blocked corridor closes the
straight lane with a wall face on a continuous floor; every member detours
around it by formation with no jump or tunneling. A supported ledge carries
the whole team up one level on a single forward jump. `--write-varied-course`
serializes the varied course as `varied.cl` beside the two-gap `course.cl`.
[Behavior, limits and reproduction](docs/STAGE_FOLLOW.md).

Win32 Release, Debug and Release AddressSanitizer and x64 Release each passed
**64/64 CTest groups**, including **7,678 companion-traversal checks**. Those
checks cover all three leader roles, four orientations and two world origins on
the two-gap and varied-heights courses, plus a wall-block detour, a supported
ledge transfer, takeoff cancellation, mixed airborne starts, recovery and
collision order. Each build also passed **896 original-terrain route checks**
across all four Seaside Hill starts, including exhaustive checks of supported
foot positions. The lifecycle, Windows memory/timing and end-to-end task
diagnostic groups pass in each configuration.

At checkpoint 0.41, the next unchecked gate was 10: playable teams,
formations and movement. The checked count and bar were 10/20 (50%) at the
time; checkpoint 0.44 later closed the gate.

**Companions now follow a leader's jump at the takeoff point.**
The Windows terrain diagnostic lets all three members cross two gaps and turn
together. Running jumps wait until each companion reaches the saved takeoff
plane; standing jumps lift supported companions immediately. Requests expire
and clear on handoffs, lost input, flight, springs or recovery. Airborne foot
checks follow the actual wall-slide path, catch narrow platforms between frame
endpoints and stop before later collisions. This is host-authored movement
policy; original general jump-follow dispatch remains unverified.
[Behavior, limits and reproduction](docs/STAGE_FOLLOW.md).

**Team members now operate switches that reveal rings and springs.**
The Windows terrain diagnostic supports alternate, touch, once and interlock
SET switches. Their state survives unloading. Three-member contact tests cover
ordered interlocks; grouped springs launch on activation, while rings start
collecting on the following task update. Visible red/amber/green plates and
foot-contact volumes are authored diagnostics. Original switch models, sound,
moving-parent attachment and other switch classes remain open.
[Switch behavior, limits and reproduction](docs/STAGE_SWITCHES.md).

At checkpoint 0.39, Win32 Release, Debug and Release AddressSanitizer and x64 Release each passed
**62/62 CTest groups**. Focused runs pass **497 switch/group checks**, 669 ring
checks and 2,297 spring checks. All 336 original ID-5 switch placements passed
16,656 isolated transform/settings/contact/restoration checks per configuration.
The Seaside Hill audit now collects all **1,085 rings in 281 placements**, with
16,448 checks per build, including both previously excluded ID-100 groups.
Original scalar switch comparisons passed 288 state vectors with modeled
collision/draw services; 73 original group-query cases also passed.

All twelve original characters completed the switch/unlock/pickup/launch
sequence on WARP in all four configurations and on the RTX 5080: 100 runs.
Twenty WARP captures are byte-identical
between Win32 and x64 Release. The Debug suite passed after rebuilding a corrupt
intermediate library cleanly. [Local evidence](build/switch-check/).
These checks establish the diagnostic components described above, not retail
runtime parity or complete stage navigation.

**Team members now collect stationary rings in the Windows terrain diagnostic.**
Single, line, circle and arc placements create visible spinning rings; groups
now wait for their switch condition.
Contact removes each ring once and updates the visible team counter up to 999.
Partial collection survives task unloading and re-entry; exhausted placements
retire cleanly. The contact sphere, ring geometry and counter graphics are
authored diagnostics. Moving rings, original effects, ring loss, score,
extra lives and checkpoint restoration remain open.
[Ring behavior and reproduction](docs/STAGE_RINGS.md).

Checkpoint 0.38 passed all 60 then-current CTest groups in Win32 Release, Debug,
Release AddressSanitizer and x64 Release, including 663 focused ring checks. Each build collected all 1,077
substances in 279 ungrouped original Seaside Hill placements in a 15,374-check
audit using diagnostic contacts. Two activator-controlled placements were excluded at that checkpoint and
are covered by checkpoint 0.39. Bounded original scalar-code comparisons, with modeled matrix calls,
also passed for 3,081 synthetic/original ring positions. These checks do not
establish retail runtime parity or complete the interactive-objects gate.

All twelve original characters passed ring disappearance and visible counter
checks on WARP and the RTX 5080. Sixteen combined ring/target WARP captures
are byte-identical between Win32 and x64 Release. The original-layout audit
also passed in all four configurations. [Local evidence](build/ring-check/).

**The power leader can break a target in the Windows terrain diagnostic.**
Enable `--team-target`, approach the orange cube, face it and press B as the
power leader. A strike within reach removes the cube on contact. A miss or
an intervening wall leaves it intact. All four rosters broke the target on
frame 87 of the generated action demo and it stayed broken through frame 270.
Checkpoint 0.37 passed all 58 then-current groups in Win32 and x64 Release.
Gate 13 remains open for
original stage objects and their behavior.
[Target controls and checks](docs/STAGE_TEAM.md#breakable-target).

**The Windows terrain diagnostic now runs as a native 64-bit executable.**
Win32 and x64 Release each passed all 58 CTest groups. With Team Sonic's
original character assets, the Seaside Hill collision mesh and one generated
spring placement, both builds produced byte-identical Direct3D 11 WARP captures
at frames 52, 58 and 150. Six frames after launch the leader had risen from
Y=5 to Y=35.75. By frame 150 all three members had launched once and landed.
The x64 AddressSanitizer build also passed 6,456 checks across springs,
collision-tree lookup, SET communication and textures.
The build script defaults to Win32 and accepts `-Architecture x64`.
[Build instructions](README.md#build).

**Springs now launch team members along their placed direction.**
Upright, pitched and sideways springs rotate their trigger and visible geometry
together. Contact interrupts the current action and briefly locks controls.
The member carries the launch momentum until landing or hitting a wall or
ceiling. The foot sweep catches narrow platforms crossed between frame
endpoints. The contact box, geometry and control policy are authored diagnostics;
original spring graphics and sound remain open; group activation now runs.
[Spring behavior and reproduction](docs/STAGE_SPRINGS.md).

All four rosters passed upright, pitched and sideways spring rendering checks.
Sixty-four additional runs used all twelve original characters in Release
WARP/RTX 5080, Debug WARP and AddressSanitizer WARP. All 99 spring placements
across the four Seaside Hill team selections activated, emitted the selected
placement's rotated impulse and shut down cleanly in each build. Shared base
placements are counted per selection; this audit uses diagnostic contact inputs.
This did not complete the interactive-objects gate, so the bar remained 50% at
that checkpoint.

**The terrain diagnostic now stops bodies at walls and ceilings.** Members
slide along walls, a wall stops a dash, and a head impact ends a jump's rise or
held flight. A low ceiling over a slope keeps the last supported position.
Each member uses the same host-authored sphere; this is static terrain
collision groundwork. Moving platforms and solid gameplay-object collision
remain open. [Body collision and verification](docs/STAGE_BODY.md).

**B now performs a host-authored role action in the terrain diagnostic:** a
short speed dash, a stationary power strike, or held flight that lifts both
companions. Flight runs out after 90 simulation ticks and recharges when the
whole team lands. Handoffs and lost input cancel actions. The power strike
breaks the diagnostic cube during its contact window. Enemy damage remains open.
These controls do not establish the original game's ability behavior.
[Role controls and reproduction commands](docs/STAGE_TEAM.md#role-actions).

All four teams exercised their original action and flight body clips on the
Seaside Hill collision terrain. Dash, strike, flight and landing snapshots
passed on WARP and the RTX 5080. Debug and AddressSanitizer also completed the
270-tick sequence for every roster. The final foot contacts matched exhaustive
collision queries. Bounded captures now show the final reported frame.

**All four story teams can move, switch leaders, jump and land in the Seaside
Hill terrain diagnostic.** The host loads each team's three characters, start
position and object layout. Team Chaotix starts 220 units above the floor and
lands after 42 simulation ticks. Each team completed 120 frames on the Windows
software renderer and the RTX 5080. All twelve characters' final foot positions
agreed with an exhaustive scan of the original stage collision mesh.

The opt-in follow camera now binds the camera-slot update to the active leader.
It drives one stage-space view for characters and collision terrain, turns
through handoffs, shortens its sight line around blocking triangles and recovers
after clearing them. Rose's blocked Seaside Hill start and a synthetic wall
passed the obstruction check.
[Try the terrain controls](docs/STAGE_TEAM.md#walking-and-jumping-on-seaside-hill).

The lifecycle, memory and timing gate was rerun after the camera integration.
Managed Win32 Release and Debug and the isolated x86 Release AddressSanitizer
build each passed all 54 CTest groups. Direct task-runtime runs passed 2,240
checks in the managed and sanitizer builds. The production
diagnostic passed 456 CLI checks in each configuration, including depth-256
teardown, destruction-budget preflight, allocation rollback, stale handles,
real aligned CRT storage, real QPC samples and balanced 29-allocation runs.
This verification does not advance the checklist.

At this earlier checkpoint, gate 10 was still open. It later gained enemy
interactions under gate 14, per-character dispatch in 0.44 and fuller
formation behavior. Broader collision handling and game startup also remain
unfinished.

Checkpoint 0.25 runs the reconstructed camera-slot calculations on caller-supplied
Windows state. It also tests two task teardown boundaries. A kill that fits the
remaining work budget exactly retires the entire subtree. A restart that runs
short after retiring one child leaves the next subtree intact for shutdown.

The bar counts completed gates in the checklist below. Each gate counts once,
although their size and difficulty vary greatly. It is a checklist percentage;
the port is still at the foundations stage and does not boot into gameplay.

Win32 Release, Debug and Release AddressSanitizer and x64 Release each pass
**64 automated test groups**. These include character hierarchy, skin, animation, deformation and
stage rendering tests, 497 switch/group checks, 669 ring checks, 2,297 spring checks,
7,678 companion-traversal checks, 1,023 team movement/action checks, 177 body-sweep checks,
710 terrain checks, 62 stage-camera checks, 156 generator checks,
2,240 task lifecycle checks, 456 end-to-end task diagnostic checks and the
stage-host integration checks. Test counts are evidence for individual gates.
A whole-game effort estimate or finish date is not reliable yet.

The task diagnostic exercised default, one-cycle and 32-cycle runs on the
Windows performance counter. Each run freed all 29 native task allocations.
The stage follow camera is host-authored. The original stage camera resource
remains undecoded.

Checkpoint 0.24 rebuilt the managed Win32 Release and Debug configurations and
the isolated x86 Release AddressSanitizer configuration. All 43 groups passed
in each build with `ASAN_OPTIONS=alloc_dealloc_mismatch=1` for the sanitizer
run. Direct task-runtime tests passed 2,211 checks per configuration. Windows
service tests passed the elapsed-time vectors, aligned CRT allocation cases
and real QPC checks. The end-to-end task diagnostic CLI passed 456 checks per
configuration, including default, one-cycle and 32-cycle runs with 29 native
allocations, 29 matching frees and zero outstanding task storage. Teardown
coverage includes the 256-depth cap, destruction-budget preflight, allocation
rollback, stale handles and nested depth/work limits. This verification does
not add a delivery gate.
