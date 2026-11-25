# Sonic Heroes Windows port groundwork

This is a separate native Windows port project based on the public
[Jovinull/sonicheroes](https://github.com/Jovinull/sonicheroes) reconstruction.
The Windows host runs a diagnostic stage task loop with any of the four story
teams. It draws the selected team's three animated characters and accepts input
for movement, leader handoffs, jumping and per-character role actions on a
supplied stage collision mesh. The opt-in `--team-camera follow` mode blends
its focus through leadership handoffs and renders the terrain and characters
through the same stage-space camera.

**It is not a playable game.** Game startup, menus, checkpoints, enemy combat,
audio, saving, remaining content and retail parity remain open.

**Current status: checkpoint 0.44 — 11 of 20 delivery gates verified (55%).**
Delivery gate 10 (playable teams, formations and movement) is checked; gate 12
(player/object collision response and surface behavior) is next.
See [PROGRESS.md](PROGRESS.md) for evidence, limits and the next milestone.
All technical documents are indexed in [docs/README.md](docs/README.md).

## Current verification

Checkpoint 0.44 passed all 64 CTest groups in Win32 Release, Debug, Release
AddressSanitizer and x64 Release, including 1,023 team movement/action checks,
62 stage-camera checks, 7,678 companion-traversal checks and 896
original-terrain route checks. All four story rosters completed the movement
and action demos with original characters on WARP in each configuration and on
an RTX 5080: 40 bounded runs, with byte-identical Win32/x64 WARP captures.
Evidence remains local in ignored build paths; original assets are not
committed.

## Milestone history

These entries record early checkpoints and their then-current test counts;
current verification is above and in [PROGRESS.md](PROGRESS.md).

The first milestone compiles the upstream reconstructed matrix unit unchanged
on Windows, supplies explicit host math dependencies, and uses those transforms
in a small native Direct3D 11 graphics test. The second adds three unchanged
RenderWare chunk units and bounded Windows streams to inspect resource headers.
The third milestone decodes selected native texture payloads and displays them
through DX11. The fourth loads supported static DFF models, their frame
transforms and named materials, then draws them with their actual textures.
Game assets and original binaries stay local and are not included in this repository.

For character playback, tested asset combinations and the bounded stage run,
see [character animation](docs/CHARACTER_ANIMATION.md).
For the three-member stage controls, see [Team Sonic movement](docs/STAGE_TEAM.md).
For delayed companion jumps, swept landings and the two-gap diagnostic course,
see [companion traversal](docs/STAGE_FOLLOW.md).
For stationary ring pickups, persistent collection and the visible team counter,
see [ring behavior and verification](docs/STAGE_RINGS.md).
For player-operated plates and group-controlled rings/springs, see
[switch behavior and verification](docs/STAGE_SWITCHES.md).

## Separation from current co-op work

The existing Windows game/co-op project remains at `C:\Users\dinar\HeroesStoryCoop`.
Claude is handling dgVoodoo2 there as the interim graphics route. This workspace
has its own source, build outputs and reference checkout. It does not patch,
launch or replace the user's installed co-op executable.

## Build

Windows, Visual Studio 2022 C++ Build Tools, Windows SDK and CMake are required.
Win32 is the default architecture. Select x64 to build the same diagnostics
with 64-bit native pointers. Both architectures read the original GameCube
resource formats using their serialized field widths.

The build script defaults to one worker with MSBuild node reuse disabled, which
also works in the current managed environment. `-Jobs 0` enables automatic
parallelism; `-BuildDirectory <path>` selects a separate output directory.

```powershell
powershell -ExecutionPolicy Bypass -File scripts/fetch-upstream.ps1
powershell -ExecutionPolicy Bypass -File scripts/build-windows.ps1
powershell -ExecutionPolicy Bypass -File scripts/build-windows.ps1 -Architecture x64
```

Each build command runs the same CTest suite, including the offscreen D3D11
render and readback checks. Launch `build/win32/Release/HeroesPortHost.exe` or
`build/x64/Release/HeroesPortHost.exe` to open that architecture's diagnostic
graphics window. Reports and images remain in the ignored build directory.

The first milestone passed 54 math checks and the render/readback check. A
separate 120-frame run also rendered through the local RTX 5080. See
[the milestone record](docs/STATUS.md) for evidence and remaining limits.

The resource milestone added 25 checks and inspected the headers of 236 real
standalone texture/model files. The texture milestone adds 31 authored decoder
checks and GPU upload/composition validation. All five CTest checks pass.

Three actual base-level textures now match the unchanged, separately compiled
Dolphin decoder byte for byte, including transparent RGB. Their DX11 upload and
point-sampled display checks also pass. Two ran for 120 frames on the RTX 5080.
The model milestone added 36 checks and actual textured static-model rendering.
Two propeller parts also pass independent
geometry comparisons and bounded RTX 5080 runs. Game boot remains future work.

The scene milestone adds 33 checks and an authored nine-object preview with
relative placement, one camera and depth buffer. The archive milestone adds
40 checks and bounded ONE/PRS extraction. All ten CTest groups pass in a fresh
source snapshot. All 198 entries in three actual archives match an independent
unchanged PRS decoder byte for byte.

The portable-world milestone adds 42 checks. All twelve CTest groups pass,
and an actual textured Seaside Hill world resource agrees with a separate reader
on all 1,292 vertices/triangles and its material references, then renders through
DX11. This is one static resource subset; native GX worlds and stage gameplay
remain separate work.

The SET milestone adds 36 authored checks and reads all sparse fixed-capacity
object slots without assigning behavior. All thirteen CTest groups pass.
Seven original Seaside placement variants match a separate reader on every
active field and preserve every input byte. See [SET layout](docs/SET_LAYOUT.md)
and [its independent comparison](docs/SET_REFERENCE.md). To export a local dump:

```powershell
build/managed-win32/Release/HeroesSetInspect.exe --input orig/G9SE8P/disc/files/s01_P1.bin --report build/set-validation/s01_P1/decode.json --dump build/set-validation/s01_P1/dump.json
scripts/validate-set.ps1 -BuildDirectory build/managed-win32
```

The native-world milestone adds 202 authored checks and a native GPU fixture;
all fifteen CTest groups pass. All 63 Seaside RG1 resources match a constrained,
unchanged external native-data converter on 84,076 oriented attribute/material
triangles. Selected resources draw with their named textures through DX11.
This is static conversion, with original effects, visibility and gameplay still
outside the preview. Native decoding is explicit:

```powershell
build/managed-win32/Release/HeroesWorldInspect.exe --native --input build/archive-validation/s01/entries/S01_AFNS_07.RG1 --report build/native-world-validation/S01_AFNS_07/decode.json
build/managed-win32/Release/HeroesPortHost.exe --native --world build/archive-validation/s01/entries/S01_AFNS_07.RG1 --world-textures orig/G9SE8P/disc/files/textures/s01.txd
scripts/validate-native-world.ps1 -BuildDirectory build/managed-win32 -Hardware
```

See [native format](docs/NATIVE_WORLD_FORMAT.md) and
[external comparison](docs/NATIVE_WORLD_REFERENCE.md) for the supported subset.

Version2 preview scenes now combine native and portable worlds. All eighteen
CTest groups pass. A selected 54-resource Seaside overview renders 85,112 vertices
and 84,086 triangles with shared textures, and completes 120 frames on the RTX 5080.
This authored selection omits the overlapping DN background resources; original
visibility and gameplay are still future work. See [scene scope](docs/SCENES.md)
and [texture sharing](docs/IMAGE_POOL.md).

```powershell
scripts/validate-world-scene.ps1 -BuildDirectory build/managed-win32 -Hardware
build/managed-win32/Release/HeroesPortHost.exe --scene build/world-scene-validation/seaside-resources.scene
```

Milestone 0.11 adds a checked reader and static diagnostic view of the
separate big-endian `.cl` resources. All 21 integrated test groups pass; a final
targeted collision run passes 379 authored checks. Three original Seaside files
match an independent reader on every field and preserved byte, then pass static
DX11 drawing and bounded hardware runs. This does not implement original queries,
surface responses or player physics. See [collision format](docs/COLLISION_FORMAT.md),
[comparison](docs/COLLISION_REFERENCE.md) and [preview](docs/COLLISION_PREVIEW.md).

```powershell
scripts/validate-collision.ps1 -BuildDirectory build/managed-win32 -Hardware
build/managed-win32/Release/HeroesPortHost.exe --collision orig/G9SE8P/disc/files/collisions/s01.cl
```

Milestone 0.12 executes the unchanged reconstructed segment/triangle helpers on
Win32, adds an exhaustive host query over every stored polygon, and provides a
bounded batch CLI. The Release build passes all 24 CTest groups, including 1,504
primitive checks, 511 host-policy checks and 24 CLI checks. Independent actual-data
comparisons pass 70 queries in both Release and Debug: 48 normal-crossing hits,
18 misses and four main-resource rays with competing hits. This does not execute
original tree traversal, surface response or player physics. See
[original arithmetic](docs/COLLISION_MATH.md), [host policy](docs/COLLISION_QUERY.md)
and [batch comparison](docs/COLLISION_QUERY_REFERENCE.md).

Milestone 0.13 constructs the unchanged reconstructed `OCTREE` with owned native
tables and executes its X/Z point-to-leaf lookup and center calculation. The
Release build passes all 26 CTest groups, including 87 ownership/lookup checks
and 37 batch CLI checks. Independent Release and Debug comparisons each pass
16,986 point queries covering all 16,785 serialized leaves across three original
collision files, plus split and outside points. Original line/sphere traversal
and player response remain separate work. See [the native boundary](docs/COLLISION_TREE_READINESS.md)
and [the independent comparison](docs/COLLISION_TREE_REFERENCE.md).

Milestone 0.14 adds real Windows XInput reads, an explicit controller mapping,
and execution of the unchanged reconstructed `PADClamp` normalizer. All 29
Release CTest groups pass. Both configurations pass 134,662 normalization checks,
393,242 mapping checks and 76 diagnostic CLI checks. A bounded live read observed
a connected controller; deliberate physical input and gameplay remain untested.
See [normalization](docs/INPUT_NORMALIZATION.md) and
[Windows input](docs/WINDOWS_INPUT.md). `HeroesInputInspect --report build/input.json`
writes a local four-slot diagnostic; it does not control the game or preview.

Milestone 0.15 executes the unchanged original SET communication-list rebuild
over explicit runtime flags and IDs. All 31 Release CTest groups pass; both
configurations pass 4,864 kernel checks and 34 CLI checks. Explicit serialized
condition replay agrees with an independent partition for all 256 IDs in all
seven Seaside layouts: 1,792 queries and 3,102 eligible records per build, zero
discrepancies. This does not activate or spawn objects. See
[the runtime boundary](docs/SET_COMMUNICATION.md) and
[the replay comparison](docs/SET_COMMUNICATION_REFERENCE.md).

Milestone 0.16 adds optional controller navigation to the static resource
previews: `--controller 0` selects the first Windows controller slot. Sticks pan
and orbit, triggers zoom, A toggles rotation and B resets the view. All 34
Release CTest groups pass; both configurations pass 107 helper checks, 27 option
checks and a three-frame render check with byte-exact reset. These are host
preview controls; physical navigation and original gameplay remain unverified.
See [controller previews](docs/CONTROLLER_PREVIEW.md).

Milestone 0.17 adds the native task lifecycle and real Windows allocation/timing
services. It preserves the reconstructed task-pass and flag ordering through an
explicit semantic adaptation, using native C++ objects. All 37 Release CTest
groups pass; the three new groups also pass in Debug and an instrumented Win32
AddressSanitizer build. The task suite passes 2,211 checks per configuration;
the CLI passes 456. Its bounded scenario observes 29 native task allocations,
29 frees and zero outstanding task allocations. Original gameplay classes and
stage boot remain future work. See [adaptation](docs/TASK_RUNTIME_ADAPTATION.md),
[tests](docs/TASK_RUNTIME_TESTS.md), and [diagnostic](docs/TASK_DIAGNOSTIC.md).

```powershell
build/managed-win32/Release/HeroesTaskInspect.exe --report build/task-report.json --cycles 3
```

Milestone 0.18 connects parsed SET records, native task creation and the first
reconstructed object behavior through an explicit Sample2 factory. All 39
Release test groups pass; the new runtime/CLI groups also pass Debug and Win32
AddressSanitizer. Source range, deferred kill, SET work cleanup and communication
behavior execute with owned inputs. See
[object integration](docs/SET_RUNTIME_ADAPTATION.md),
[validation](docs/SET_RUNTIME_VERIFICATION_NOTES.md) and
[the diagnostic](docs/SET_RUNTIME_DIAGNOSTIC.md).

```powershell
build/managed-win32/Release/HeroesSetRuntime.exe --input local-layout.bin --slot 499 --factory sample2 --report build/set-runtime-report.json --ticks 32
```

Milestone 0.19 loads stage SET records into the Windows task runtime. A stage
prefix, team index and mode select the layout files in game order. An optional
PowerPC comparison checks the native import against the local revision-0
reference. See [stage SET loading](docs/STAGE_SET_LOADING.md).

Milestone 0.20 runs the stage generator in the native task diagnostic. It
automatically creates System1 and Sample2 and reports the other requested
object IDs. Win32 Release, Debug and Release AddressSanitizer pass all 41 test
groups. Running-stage activation is the next integration step.
See [stage object generation](docs/STAGE_GENERATOR.md).

## Optional local reference data

To import your own North American GameCube revision 0 RVZ:

```powershell
powershell -ExecutionPolicy Bypass -File scripts/import-reference.ps1 -ImagePath "C:\path\to\your-copy.rvz"
powershell -ExecutionPolicy Bypass -File scripts/inspect-reference-resources.ps1
```

The importer retrieves a checksum-pinned public analysis tool, retains the
image and extraction in ignored `orig/G9SE8P/`, checks the decompressed disc
hash and validates eighteen configured executable/module inputs. It does not
download a game or compiler. Existing different or incomplete inputs are
preserved and cause an error. See [reference validation](docs/REFERENCE_VALIDATION.md).

`HeroesResourceInspect.exe --input <file> [--report <metadata.json>]` runs the
bounded resource inspector on an explicit file. It reports top-level chunk
metadata only. Batch reports remain in ignored `build/`.

## Texture preview and validation

```powershell
build/win32/Release/HeroesPortHost.exe --texture orig/G9SE8P/disc/files/startLoad.txd
powershell -ExecutionPolicy Bypass -File scripts/validate-texture.ps1 -Hardware
```

`--texture-index N` selects a texture in a dictionary. Preview uses point
sampling and a checkerboard to expose alpha. `HeroesTextureDecode` can export
top-down RGBA with `--input`, `--index`, `--rgba` and `--report`.

The validation script compares against checksum-pinned public Dolphin sources
compiled separately in ignored `local/texture-oracle/`, then checks every GPU
upload byte and native-size composite pixel. The scripts use an official,
checksum-pinned embedded Python runtime under ignored `local/tools/` for optional
reference comparisons. It does not install or modify system Python. The ordinary
build tests use authored fixtures and require no game data or Dolphin download.
See [texture format](docs/TEXTURE_FORMAT.md)
and [independent comparison](docs/TEXTURE_REFERENCE.md) for scope and attribution.

## Reference inputs and limits

The upstream target is North American GameCube `G9SE8P`, revision 0. The
user-supplied reference now passes its full-disc hash and all eighteen configured
original input hashes. The GameCube source build and objdiff have not been run;
the CodeWarrior toolchain is not configured. Runtime parity remains unverified.
Windows assets have not been shown to be interchangeable with GameCube assets.

Upstream final executable hashes do not establish complete reconstructed source:
its build can retain unreconstructed regions from the original game. Host
adapters are identified separately from compiled upstream source. They are not
claims of exact GameCube floating-point or camera behavior.

## Static model preview and validation

```powershell
build/win32/Release/HeroesPortHost.exe --model orig/G9SE8P/disc/files/obj09_PropellerLeafTop.dff --model-textures orig/G9SE8P/disc/files/textures/stg09.txd
powershell -ExecutionPolicy Bypass -File scripts/validate-model.ps1 -Hardware
```

The host resolves each material's texture by name in the explicit dictionary,
applies static atomic frame transforms, and uses a preview camera with depth,
perspective, vertex/material color and base-level texture sampling. Missing
required textures fail rather than being replaced. This is a static unlit
preview; original scene lighting, material plugins, animation and transparency
sorting are not reproduced.

`HeroesModelInspect --input <file> --report <metadata.json>` reports supported
model metadata. Its optional `--dump <private-model.json>` writes full geometry
for local diagnostics; such dumps contain original asset data and must stay ignored.
The validation script checks the data with a separately authored Python reader
and tests the actual GPU result at two orientations and with/without textures.
See [model format](docs/MODEL_FORMAT.md) and [independent model comparison](docs/MODEL_REFERENCE.md).

## Multiobject scene preview

For a multiobject preview, run `scripts/create-prop-scene.ps1`, then open
`HeroesPortHost.exe --scene build/scene-validation/propeller.scene`. The
`scripts/validate-scene.ps1 -Hardware` check verifies the actual nine-object
layout. Preview arrows orbit, WASD pans, Q/E zooms, R resets and Space toggles
rotation. See [scene manifests and evidence](docs/SCENES.md). This is an authored
layout using original models, not original stage placement.

## Local archive inspection

```powershell
build/win32/Release/HeroesArchive.exe --input orig/G9SE8P/disc/files/s01.one --report build/s01-index.json
build/win32/Release/HeroesArchive.exe --input orig/G9SE8P/disc/files/s01.one --entry 55 --output build/s01-ons-10.bsp
powershell -ExecutionPolicy Bypass -File scripts/validate-archives.ps1
```

The archive tool expands explicit entries into bounded buffers. Output paths are
chosen by the caller, not archive names; existing different extraction outputs
are preserved. Expanded game resources remain local and ignored. Validation
compiles checksum-pinned public MIT PRS sources separately and compares complete
output bytes. See [archive format](docs/ARCHIVE_FORMAT.md) and
[Seaside Hill resource audit](docs/STAGE_ASSET_AUDIT.md).

For the first portable world subset, run
`scripts/validate-world.ps1 -Hardware`. It extracts Seaside Hill archive entry55,
checks its static geometry independently, and tests DX11 drawing. The preview
command is `HeroesPortHost.exe --world build/world-validation/s01-ons-10.bsp --world-textures orig/G9SE8P/disc/files/textures/s01.txd`.
See [portable world format](docs/WORLD_FORMAT.md) and
[independent world comparison](docs/WORLD_REFERENCE.md).

## Next milestones

The next unchecked gate is 12, tracked in
[issue #1](https://github.com/dinartenew-sys/sonic-heroes-pc-port/issues/1).
Gates 12-20 are tracked as
[repository issues](https://github.com/dinartenew-sys/sonic-heroes-pc-port/issues).

1. Gate 12: moving platforms, solid game-object collision, character-specific
   collision shapes and surface behavior, with verified host execution and
   rendering.
2. Gate 13: moving rings and parents, other SET object classes, formation gates
   and original presentation.
3. Gate 14: enemies, spawning, damage and combat.
4. Gates 15-20: startup and menus, checkpoints and progression, audio, saving,
   remaining content and cutscenes, then settings, packaging and acceptance.

See [PROGRESS.md](PROGRESS.md) for the fixed checklist and current evidence,
and the repository's gate issues for per-gate scope and blockers. Exact
source/ABI assumptions remain in `docs/PORTABILITY_AUDIT.md`,
`docs/MATRIX_PORT.md`, `docs/RESOURCE_STREAM.md` and `docs/WINDOWS_HOST.md`.
This is an unofficial fan engineering project, unaffiliated with SEGA.
