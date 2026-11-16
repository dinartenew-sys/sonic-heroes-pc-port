# Milestone 0.1: Windows maths and DX11 host

Recorded 16 November 2026. This milestone executes a reconstructed game-code
component on Windows. It does not boot Sonic Heroes, display menus or load stages.

## Implemented

- Separate source/build workspace; no changes to the existing PC co-op project.
- Pinned public reconstruction at
  `2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`, with commit, cleanliness and source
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

The user currently has only the Windows PC game. No GameCube `G9SE8P` inputs,
matching console build or retail runtime comparison are available. The host
math contracts have not established console floating-point or flag parity.

No game assets, game executable or proprietary SDK is included. PC and
GameCube assets have not been proven interchangeable. Menus, gameplay,
animation, audio, input, saving, stage modules and a RenderWare/GX resource
bridge are not implemented. Interactive resize/minimize behavior has not been
manually verified.

## Next work

1. Inventory the user's PC resource formats read-only, map their relation to the
   reconstruction's readers, and choose a concrete resource-input strategy.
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
