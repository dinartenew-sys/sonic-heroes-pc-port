# Authored multiobject preview scenes

The host can now display multiple actual static objects with one camera and
depth buffer. This is an authored preview layout, not the original SET placement
or a loaded game stage. Resource files stay in ignored local storage.

## Manifest

```text
heroes_scene 1
assets "relative/or/absolute/asset-root"
object "unique name" "relative/model.dff" "relative/textures.txd" tx ty tz rx ry rz scale
```

The root is relative to the manifest when not absolute. Assets must resolve to
regular files beneath that explicit root, including after canonical resolution.
Use forward slashes in paths. Quoted fields follow C++ quoted-string escaping;
blank lines, leading comments and trailing `#` comments are accepted.

Positions receive a positive uniform scale, X/Y/Z Euler rotations in degrees,
then translation. Source frame-world coordinates are preserved before this
object transform. Scale is limited to 0.0001..10000; transforms must be finite.
Names are unique and at most 128 bytes. Defaults allow 64 objects and a 1 MiB
manifest. Aggregate render geometry/material/texture budgets also apply.

The scene loader and transforms are new host code. It does not claim to parse
the game's own scene format. Original model header reading still goes through
the reconstructed chunk-reader component.

## Run and inspect

```powershell
powershell -ExecutionPolicy Bypass -File scripts/create-prop-scene.ps1
build/win32/Release/HeroesPortHost.exe --scene build/scene-validation/propeller.scene
powershell -ExecutionPolicy Bypass -File scripts/validate-scene.ps1 -Hardware
```

Arrows orbit, WASD pans, Q/E zooms, R resets and Space toggles rotation when the
preview window has focus. These controls are implemented but manual key
interaction has not been verified. Deterministic GPU checks use fixed views.

`--scene-self-test --scene <file>` draws two views and white texture bindings,
then removes each object in turn at each view. Reports record each object's
largest pixel contribution; fully occluded parts may legitimately contribute
zero. At least two objects must have a visible contribution for this test to
pass. Model texture uploads are read back exactly as in the model test.

## Observed milestone, 16 November 2026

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
