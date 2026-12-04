# Native GameCube world readiness

The native world stream is sufficiently identified to implement a bounded static-preview subset. The original RG1 buffers remain local and private. No original arrays, images, reconstructed SDK material, or binaries belong in the source repository.

## Verified local coverage

An independent ONE/PRS validation produced a local set of 63 Seaside RG1 resources. A read-only structural survey found 133 populated native leaf plugins, four combinations of U8/U16 attribute index widths, and 24,914 native primitive commands. Every surveyed command was a VAT-0 GX triangle strip; all descriptors were ordered POS/CLR0/TEX0 with strides 12/4/8 and a zero trailing descriptor byte. The largest command referenced 108 corners, so this corpus does not test the GX count's high byte. Referenced U16 indices stayed below the signed16 boundary; separate authored tests are required for both cases.

The smallest useful resource contains empty leaves plus one populated leaf with two native material ranges. It can establish array byte order, separate attribute indexing, multiple strip commands inside one range, end padding, tree traversal, material references, and raw coordinate bounds with little diagnostic noise. Mesh counts and range details are kept in local reports; no decoder logic depends on resource names or these observed counts.

An initial host execution decoded all 63 resources without format failures. Its aggregate emitted triangle count differs slightly from the world declarations, and candidate strips include repeated-position connectors. These counters are deliberately separate. Full-corpus parse success is a coverage result, not independent proof that every face, material effect, or visibility rule matches the original renderer.

## Source boundaries

The pinned reconstruction at `c1a87472d74ce6a82051d9340e4c4f1e32276c53` remains unchanged. Its `fn_8015C3A4.cpp` corroborates attribute binding: per-stream data pointer, byte stride, GX descriptor type, `GXSetVtxDesc`, `GXSetVtxAttrFmt`, and `GXSetArray`. Other reconstructed native readers include skin/raster paths with unrelated layouts and unresolved types; they must not be relabelled as a proven world decoder or executed as portable host code.

New code lives in `host/include/port/native_world.hpp` and `host/src/native_world.cpp`. It reuses the project's validated RW chunk inspection boundary and returns the existing static `model::Model`. The standard portable reader in `world.cpp` stays separate. Renderer texture lookup can use the existing material-name path; parsing does not choose a camera, normalize positions, implement collision, or reproduce the GX render pipeline.

## Independent comparisons

The strongest currently identified external conversion path is [RenderWareFile](https://github.com/igorseabra4/RenderWareFile/tree/7df8dee1a27ede0cf9164245214d7c9c3afbf99a), especially `Other/NativeDataGC.cs` and native BinMesh parsing. Its source-backed layout agrees with the local bytes. An unchanged, isolated invocation can compare positions, colors, UVs, material order, and expanded triangles on canonical inputs that avoid its known count/index/stride limitations. The host reader must never accept a guessed corner-layout fallback merely because that tool does.

[HeroesPowerPlant](https://github.com/igorseabra4/HeroesPowerPlant/tree/f5ac4e418a142b41d81b6f28f87dc97c37ba2954) uses that exact RenderWareFile revision as a submodule. Its BSP OBJ/Assimp exporters demonstrate separate-index expansion and alternating strip winding, but are not a second independent decoder. [librw](https://github.com/aap/librw/tree/18532c2e13efbc1aa43f0b00b4459831f9414de0) at the inspected revision explicitly lacks BSP support and an active GameCube backend, so it supplies no native-world oracle here.

## Remaining validation boundary

The first subset must pass authored structural/bounds tests, constrained external conversion comparisons, and an actual D3D11 static draw with correct named textures before being described as a native world preview milestone. The current implementation covers float POS, RGBA8 CLR0, float TEX0, independent U8/U16 indices, and VAT-0 triangles/strips/fans. Native normals, matrix-index bytes, other VATs or packed attribute encodings, secondary UVs, original sector visibility, effect materials, collision, and gameplay are outside that subset and fail or remain explicitly unimplemented.

The exact supported schema and counter semantics are recorded in [NATIVE_WORLD_FORMAT.md](NATIVE_WORLD_FORMAT.md).
