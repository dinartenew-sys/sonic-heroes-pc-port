# Authored multiobject preview scenes

The host uses authored manifests to combine bounded static resources with one
camera and depth buffer. This is an authored preview layout, not the original
SET placement or a loaded game stage. Resource files stay in ignored local
storage.

## Manifest

```text
heroes_scene 1
assets "relative/or/absolute/asset-root"
object "unique name" "relative/model.dff" "relative/textures.txd" tx ty tz rx ry rz scale
```

Version 1 remains model-only. Version 2 adds explicit portable and GameCube
native world entries while retaining the same `object` directive:

```text
heroes_scene 2
assets "relative/or/absolute/asset-root"
object "prop" "relative/model.dff" "relative/textures.txd" tx ty tz rx ry rz scale
world "portable" "relative/world.bsp" "relative/textures.txd" tx ty tz rx ry rz scale
native_world "native leaf resource" "relative/world.RG1" "relative/textures.txd" tx ty tz rx ry rz scale
```

`object` selects the standard DFF model reader, `world` selects the portable
world reader, and `native_world` selects the supported GameCube native-world
reader. Selection is explicit: there is no format autodetection or retry using
another reader. Version 1 rejects both world directives. Unsupported formats
still fail in their selected reader; a manifest does not extend a decoder's
supported subset.

Geometry extensions are checked without ASCII case sensitivity: model entries
require `.dff`, portable worlds require `.bsp`, and native worlds permit `.rg1`
or `.bsp` (also used for authored native fixtures). Every entry requires a
`.txd` texture path. The extension does not override the selected reader.

The root is relative to the manifest when not absolute. Assets must resolve to
regular files beneath that explicit root, including after canonical resolution.
Asset paths themselves must be relative, without a drive or root directory.
Use forward slashes in paths. Quoted fields follow C++ quoted-string escaping;
blank lines, leading comments and trailing `#` comments are accepted.

Positions receive a positive uniform scale, X/Y/Z Euler rotations in degrees,
then translation. Source frame-world coordinates are preserved before this
entry transform. World source coordinates and inverse-origin metadata are not
silently normalized by the scene loader. Scale is limited to 0.0001..10000;
transforms must be finite. Names are unique across all three directives and at
most 128 bytes. Defaults allow 128 entries and a 1 MiB manifest. Configured entry
limits must be between 1 and 4096, and all source kinds share that count budget.
Aggregate render geometry/material/texture budgets also apply.

The scene loader and transforms are new host code. It does not claim to parse
the game's own scene format. Original model header reading still goes through
the reconstructed chunk-reader component.

The API records `SourceKind::Model`, `SourceKind::World` or
`SourceKind::NativeWorld` on each `Object`. Programmatically created entries
default to `Model`. The existing `model_path` member holds the selected geometry
resource for every kind; `texture_path` and transform fields retain their prior
meaning. A load failure returns an empty scene.

## Run and inspect

```powershell
powershell -ExecutionPolicy Bypass -File scripts/create-prop-scene.ps1
build/win32/Release/HeroesPortHost.exe --scene build/scene-validation/propeller.scene
powershell -ExecutionPolicy Bypass -File scripts/validate-scene.ps1 -Hardware
```

Arrows orbit, WASD pans, Q/E zooms, R resets and Space toggles rotation when the
preview window has focus. These controls are implemented but manual key
interaction has not been verified. Deterministic GPU checks use fixed views.

`scene_tests --write-fixture <path>` still writes the version 1 pair of authored
models. `scene_tests --write-world-fixture <path>` writes a version 2 scene with
`synthetic-world.bsp` and `synthetic-native-world.bsp`, both using
`synthetic-texture.txd` beside the manifest. Generate those authored resources
first; neither mode copies original game resources or chooses a decoder by
inspecting resource bytes.

`--scene-self-test --scene <file>` draws two views and white texture bindings,
then removes each object in turn at each view. Reports record each object's
largest pixel contribution; fully occluded parts may legitimately contribute
zero. At least two objects must have a visible contribution for this test to
pass. Model texture uploads are read back exactly as in the model test.

## Combined world resources, 18 November 2026

Version 2 integration passes all eighteen CTest groups. Scene fixtures run 73
checks each, and include a portable/native pair with separate visible pixel
contributions. Immutable image sharing is described in IMAGE_POOL.md.

`scripts/create-world-scene.ps1 -BuildDirectory build/managed-win32` extracts an
explicit resource collection into ignored local storage. Identity transforms
preserve the source files' relative positions. The default includes 52 native
and two portable textured worlds: 54 resources, 85,112 vertices and 84,086
triangles. This is an authored resource selection, not original stage streaming
or SET placement. It does not choose objects or run their behavior.

The eleven `S01_DN_*` resources are omitted by default. Their large overlapping
sky shells obscure the level from the host's outside orbit camera when both
sides are drawn. They also contain other geometry; this is a preview selection,
not a claim to reproduce original background/culling rules. `-IncludeSkyShells`
writes a separate manifest with all 65 audited textured resources. That collection
loads with 45 unique payloads/9,797,888 bytes but fails the object-contribution
check because the overlapping shells hide the other pieces. The failed local
report and initial overview are retained as evidence.

`scripts/validate-world-scene.ps1 -BuildDirectory build/managed-win32 -Hardware`
checks the default 54-resource view. WARP reports 6,919 visible, 7,588 changed-view
and 6,991 texture-effect pixels. Twenty-three entries contribute at least four
pixels in the two omission views; occluded or repeated pieces can contribute
zero. All 433 material bindings share 42 verified payloads/9,011,456 bytes. An
RTX 5080 run completes 120 frames, and its capture shows the combined coastal
geometry from a host overview camera. Original visibility, materials/effects,
animation, collision and gameplay remain unimplemented.

## Earlier object scene, 16 November 2026

Win32 Release /W4 /WX build and all nine CTest groups passed. Scene tests ran
33 authored checks covering transform order, finite/overflow handling, path
bounds, syntax, count/byte budgets and generated fixtures.

The actual-data preview contains three authored propeller assemblies, each
composed of Base, Handle and Top. Its nine entries total 894 vertices,
954 triangles and fifteen material ranges. All nine entries changed pixels
in the omission check. The scene verified 540,672 uploaded RGBA bytes,
3,290 visible pixels, 4,153 changed-view pixels and 3,290 texture-effect pixels.
A 120-frame RTX 5080 window run passed and its capture was visually inspected.

This does not establish original object behavior, animation, stage placement,
lighting, alpha sorting, collision or gameplay. Captures and raw reports remain
in ignored `build/scene-validation/`.

The historical results above apply to the version 1 propeller scene. Adding
version 2 syntax and source kinds does not establish an actual native-world GPU
milestone; native geometry, named textures and omission/camera checks require
their own validation.
