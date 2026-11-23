# Animated characters on Win32

Checkpoint 0.26 draws one explicitly selected character in the Windows
preview or alongside the stage task loop. The host resolves the original
material textures, samples a type-1 ANM clip, blends the mesh on the CPU
and updates the existing D3D11 vertex buffer each frame. Rigid attachments
follow their animated DFF frame. The stage camera still frames the selected
character in preview space. Team control, movement in stage space, automatic
action-to-clip selection and console framebuffer parity remain open.

## Reproduction

From the repository root, build Win32 Release and run the following PowerShell
commands with the verified local G9SE8P reference installed. The example uses
the Sonic model and `HERO_SN.ANM` from the same character's archives.

```powershell
$bin = 'build/managed-win32/Release'
$disc = 'orig/G9SE8P/disc/files'
$localRun = 'build/character-playback'
New-Item -ItemType Directory -Force $localRun | Out-Null
& "$bin/HeroesArchive.exe" --input "$disc/playmodel/so_dff.one" --entry 4 --output "$localRun/sonic.dff"
& "$bin/HeroesArchive.exe" --input "$disc/playmodel/so_anm.one" --entry 2 --output "$localRun/sonic.anm"
$argsList = @('--warp', '--frames', '31', '--stage-prefix', "$disc/s01", '--stage-team', '0',
    '--model', "$localRun/sonic.dff", '--model-textures', "$disc/playmodel/so.txd",
    '--animation', "$localRun/sonic.anm", '--report', "$localRun/sonic.json")
$run = Start-Process "$bin/HeroesPortHost.exe" -ArgumentList $argsList -Wait -PassThru -WindowStyle Hidden
if ($run.ExitCode -ne 0) { throw 'Character stage run failed' }
Get-Content "$localRun/sonic.json" -Raw | ConvertFrom-Json
```

For Tails use `ta_dff.one` entry 4, `ta_anm.one` entry 2 and `ta.txd`.
For Knuckles use `kn_dff.one` entry 2, `kn_anm.one` entry 2 and `kn.txd`.
Model geometry, textures, animation streams and framebuffer captures stay local.

## Verification

The bounded run sampled frames 0 through 30 at 60 Hz. D3D11 WARP compared
the first pose to the pose at 0.5 seconds with the same camera and viewport.
A pixel counts as changed if any RGB channel differs by more than three.
The frame loop also advanced 31 stage ticks and checked shutdown.

| Character | Bones | Vertices moved | Triangles | Changed pixels |
| --- | ---: | ---: | ---: | ---: |
| Sonic | 57 | 1,484 | 2,396 | 8,622 |
| Tails | 49 | 1,410 | 2,136 | 125,945 |
| Knuckles | 45 | 1,546 | 2,368 | 59,160 |

Release, Debug and Release AddressSanitizer produced the same counts. All 49
CTest groups passed in each build. The asset-free character tests cover stream
validation, quaternion interpolation and hierarchy traversal. A two-bone
fixture checks vertex positions at three poses, including a 25/75 blend and a
rigid accessory. Its eight-frame WARP run changed 31,497 pixels. A separate
local reader scan decoded 887 clips across 15 character animation archives,
including grinding clips with missing predecessor links in the second block.
The three characters in the table received the end-to-end rendering check.

## Stream and transform contracts

The character path requires one unambiguous HAnim hierarchy in a standard DFF.
Frame extension 0x11e associates signed IDs with frames and gives palette
indices and push/pop flags on the hierarchy owner. The port resolves every
index through its ID and checks the resulting parent against the DFF ancestry.
Skin extension 0x116 stores a used-bone list, four global indices and four
little-endian weights per vertex, followed by inverse bind matrices. Only the
three affine values of each matrix row enter the transform. The fourth word
can contain flags or padding. The supported skin has an unsplit, zero footer.

ANM chunk 0x1b uses little-endian 36-byte keys containing time, quaternion
(x, y, z, w), translation and a predecessor byte offset. The first two key
blocks pair tracks by position. Later keys link to the preceding key for that
track. The decoder validates offsets, duration, track order and numeric
values. Sampling interpolates translation and uses the shortest quaternion
arc. For row-vector transforms, a bone's local pose composes with its parent's
world transform. The skin multiplies the inverse bind by that result, transforms
the original vertex and blends the weighted positions. Native GX geometry,
split skins and compressed animation schemes need additional readers.

## Source identities

Hierarchy traversal uses the pinned reconstruction's
`src/game/fn_8013EFA0.cpp` and `include/game/object.h` in
[`upstream.lock.json`](../upstream.lock.json). The following independent stream
and math references are pinned to
[aap/librw commit 18532c2](https://github.com/aap/librw/tree/18532c2e13efbc1aa43f0b00b4459831f9414de0).

| Path | SHA-256, UTF-8 with LF |
| --- | --- |
| src/anim.cpp | `e424d283f3493e65c93d4f249db321a1e9717aeee229b6a3bad46a8c751eb834` |
| src/hanim.cpp | `52216ba57b30d99e29f43b645b311504821930be80fcd0cb7d2d31f9f814936d` |
| src/rwbase.h | `0458ed9e188c601a0d059d5f76d474d7bbe4bff7a1f53370a1e5cd1b574d4e11` |
| src/base.cpp | `cd276eb875515ee8116832e6f92cfc39e6a6b7939c68aa2cde9cbeefc19e5ec1` |
| src/skin.cpp | `ff7b088e19c9685f6b7d65eae2fe48a2cdae1955f5ef600fb2edb4261911dbd1` |
| src/d3d/d3d9skin.cpp | `70e9b4eb906de591d159955ac3bd8692f486eb956c2b454b7d05f7fe2ea833f8` |

### librw license

The MIT License (MIT)

Copyright (c) 2014 aap

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
