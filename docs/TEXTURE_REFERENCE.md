# Independent texture-decoder comparison

The optional `tests/reference_texture_oracle.py` compares the port's decoded
base-level RGBA pixels with the **unchanged generic decoder from Dolphin**.
This is independent of the port's C++ codec and its synthetic tests. It is not
a comparison against a console framebuffer or original game camera/material.

## Source and license boundary

The oracle pins Dolphin commit
`d5a4f48d9b852d26db045831009759e79e508034` and SHA-256 hashes for:

- `Source/Core/VideoCommon/TextureDecoder_Generic.cpp`.
- `Source/Core/VideoCommon/TextureDecoder_Util.h`.
- `Source/Core/VideoCommon/LookUpTables.h`.

These files are GPL-2.0-or-later. They are fetched separately into ignored
`local/texture-oracle/`, verified, and compiled there. Their implementations
are not vendored into this repository or linked into the MIT-licensed port.
The source hashes are recorded in the driver and each local comparison report.

The driver supplies small, independently authored type/platform declarations,
a byte-swap intrinsic, and a file-based harness. The actual pixel conversion,
palette expansion, tiled addressing and CMPR interpolation run through the
unchanged Dolphin implementation and original helper headers. XFB is excluded
and throws if called. The build uses Visual Studio C++20 in a separate Win32
diagnostic target.

## Running

First build the port and export one texture through `HeroesTextureDecode`:

```powershell
build/win32/Release/HeroesTextureDecode.exe --input orig/G9SE8P/disc/files/startLoad.txd --index 0 --rgba build/startLoad.rgba --report build/startLoad.json
py -3 tests/reference_texture_oracle.py --input orig/G9SE8P/disc/files/startLoad.txd --index 0 --port-rgba build/startLoad.rgba --report build/startLoad-oracle.json
```

The driver independently parses the little-endian RenderWare container and
big-endian native GameCube header. It extracts the selected palette and base
level, runs Dolphin, crops any padded tile dimensions, and compares every RGBA
byte with the port output. RGB values under zero alpha remain part of the
comparison; no premultiplication or color-space conversion is applied.

A different byte count or value fails with a nonzero exit status. The ignored
JSON report identifies the source commit/hashes, input hash, selected texture,
output hashes and differing-byte count. Temporary extracted buffers are removed
after each comparison. Game assets and decoded output remain local.

## Relevant reference behavior

- Chunk headers are little-endian; native texture and raster headers contain
  big-endian fields. No blanket byte swapping applies to an entire TXD.
- Palette values and direct 16-bit colors use GameCube storage order. IA8 stores
  alpha before intensity; palette interpretation must use its own TLUT format.
- GameCube CMPR is not interchangeable with native PC DXT1 decoding. Dolphin's
  reference uses its own interpolation and preserves RGB in a transparent entry.
- The generic decoder works on full tiles. The oracle pads dimensions before
  decoding and crops the result to the declared image size.

Useful local candidates identified independently through Dolphin are:

| Reference texture | Base level | Coverage |
| --- | --- | --- |
| `startLoad.txd`, index 0 | 64x64 C8, RGB565 palette | Indexed colors, opaque alpha. |
| `event0002.txd`, index 0 | 128x128 CMPR | Block ordering and compression interpolation. |
| `playmodel/be.txd`, index 0 | 64x64 RGB5A3 | Opaque, transparent and fractional alpha. |
| `textures/loading.txd`, index 0 | 64x64 C8, RGB5A3 palette | Indexed transparency. |
| `textures/ef_rain.txd`, index 0 | 128x128 RGB5A3 | Fractional alpha on a second resource. |

The independent scan found 2,940 zero-alpha and 134 fractional-alpha texels in
the selected `be.txd` base level. It found 3,094 zero-alpha texels in the selected
`loading.txd` base level. These counts describe the selected actual resources,
not every texture in either dictionary.

## Observed port comparison, 16 November 2026

`scripts/validate-texture.ps1` passed for `startLoad.txd` index 0,
`event0002.txd` index 0 and `playmodel/be.txd` index 0. All three produced zero
different bytes against the actual unchanged Dolphin decoder, including alpha
and RGB under zero alpha. Their native-size DX11 WARP upload/composition checks
also passed. The loading and bee textures additionally completed bounded
120-frame hardware-window runs on the RTX 5080. See STATUS.md for counts.

## Evidence limits

A zero-difference result establishes agreement with the pinned Dolphin CPU
decoder for that selected base level. It does not prove the game chooses the
same texture or mip level, or reproduce its filtering, sampler state, lighting,
materials, gamma, animation, camera or final framebuffer. DX11 upload and
composition are checked separately by the Windows graphics host.

Primary references: [Dolphin generic decoder](https://github.com/dolphin-emu/dolphin/blob/d5a4f48d9b852d26db045831009759e79e508034/Source/Core/VideoCommon/TextureDecoder_Generic.cpp),
[Dolphin conversion helpers](https://github.com/dolphin-emu/dolphin/blob/d5a4f48d9b852d26db045831009759e79e508034/Source/Core/VideoCommon/TextureDecoder_Util.h),
[Dolphin channel expansion](https://github.com/dolphin-emu/dolphin/blob/d5a4f48d9b852d26db045831009759e79e508034/Source/Core/VideoCommon/LookUpTables.h),
and the pinned reconstruction's `src/game/fn_801B1960.cpp` for native headers.
