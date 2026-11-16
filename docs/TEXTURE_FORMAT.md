# First native texture payload decoder

This host component parses a GameCube-native RenderWare texture dictionary and
converts one selected texture's base mip to RGBA8. It does not execute the
original GameCube resource loader or create a retail RenderWare raster.

## Evidence and implementation boundary

The pinned reconstruction's `src/game/fn_801B1960.cpp` describes a 0x58-byte
platform-6 native texture header followed by a 0x10-byte raster header. Its
fields establish bounded names, dimensions, depth, mip count, platform-format
bytes, optional 16-bit palette and pixel-block byte count. The file is read-only
reference evidence. Some field roles in that reconstruction are explicitly
inferred rather than independently matched ABI names.

`host/src/texture.cpp` is new host code. It calls `port::resource::InspectMemory`
at each RenderWare container boundary, thereby executing the three unchanged
reconstructed chunk-reader/classification units. The full original texture
reader is not compiled here: its allocator, raster, GX and texture-object
dependencies have not been ported. No successful dummy resource loaders are used.

RenderWare chunk headers and dictionary counts are little-endian. Platform-6
native headers, 16-bit palette entries and raster byte counts are big-endian.
These are separate serialization rules; no blanket file byte swap is applied.

GX tiling and pixel equations were corroborated against primary public Dolphin
sources, not copied into this project's implementation:

- [TextureDecoder_Generic.cpp](https://github.com/dolphin-emu/dolphin/blob/d5a4f48d9b852d26db045831009759e79e508034/Source/Core/VideoCommon/TextureDecoder_Generic.cpp)
- [TextureDecoder_Util.h](https://github.com/dolphin-emu/dolphin/blob/d5a4f48d9b852d26db045831009759e79e508034/Source/Core/VideoCommon/TextureDecoder_Util.h)

The host supports I4, I8, IA4, IA8, RGB565, RGB5A3, RGBA8, C4, C8 and CMPR base
levels. C4/C8 palettes accept IA8, RGB565 or RGB5A3. Other GX formats fail
explicitly. RGB component/alpha expansion repeats source bits. IA8 source bytes
are alpha then intensity. RGBA8 uses separate AR and GB tile planes.

CMPR uses four 4x4 blocks within each 8x8 tile, big-endian color endpoints and
most-significant selectors first. Its interpolated endpoints use 5/8 and 3/8
weights. In the transparent branch, RGB retains the directed midpoint and only
alpha becomes zero; this differs from PC BC1's transparent black convention.

## Bounds and scope

The reader checks every container boundary through the existing chunk parser,
requires one texture dictionary and its declared native-texture count, validates
the selected native platform/header/version, and rejects malformed sizes before
pixel allocation. Selected names have a 32-byte maximum. File, texture-count and
pixel budgets are configurable; native dimensions are limited to 1024 per side.

The full mip-chain byte size must match the native block. Sizes use complete GX
tiles even at small mip levels. Only the base mip is decoded. Edge-tile pixels
outside a non-tile-aligned dimension are clipped. Invalid input returns no
partial output. The reader intentionally does not attempt unknown legacy native
layouts, C14 palettes, plugin payloads, animation or material reconstruction.

`DecodeTxdFile` reads an explicit local file; `DecodeTxdMemory` supports bounded
buffers. `DecodeGxLevel` exposes the bounded raw conversion for tests and an
independent comparison. The returned RGBA vector is top-down, straight-alpha
8-bit channels in R,G,B,A order. Transparency is retained, including RGB values
of fully transparent pixels.

## Meaningful authored tests

The synthetic suite exercises bit replication, both RGB5A3 paths, all supported
tile classes, C4/C8 palettes, CMPR selectors/subblock placement/3-8 interpolation/
transparent RGB, clipped tiles, incomplete input, unsupported formats, missing
palettes, dictionary/header counts, platform/dimension checks and byte/pixel
budgets. Its full native TXD fixture is authored test data, not extracted assets.

`texture_tests --write-fixture <path>` additionally writes that authored C8 /
RGB5A3 dictionary for the asset-free GPU rendering test. It contains opaque,
partially transparent and fully transparent pixels with nonzero RGB, so the
GPU check can test channel order and alpha compositing rather than a blank image.

The verified local reference includes `startLoad.txd`, texture 0 (`loadone`),
64x64 C8 with an RGB565 palette, and `event0002.txd`, texture 0
(`walky_talky_t2`), 128x128 CMPR. They are useful actual-data validation inputs.
Original files, raw decoded pixels, screenshots and complete comparison reports
stay in ignored local paths. Actual pixel-oracle/rendering results must be
recorded separately; compiling this decoder alone is not console runtime parity.
