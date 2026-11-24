# Original controller normalization

Status: 22 November 2026. The Win32 host executes the unchanged reconstructed
`PADClamp` algorithm on four copied status records. Strict Release and Debug
probes passed **134,662 authored checks across 66,817 frame cases**, with zero
failures. All source and tests here are independent of hardware and game assets.

This is the normalization half of a diagnostic input pipeline. Windows device
polling and Windows-to-GameCube-style mapping are separate host services. This
component does not execute original `PADRead`, `ChkController`,
`MakeGameKeyData`, `periConvertPadData`, soft reset, demo recording/playback,
rumble, a game frame loop or player control. GameCube runtime and controller-feel
parity remain unverified.

## Source and compilation boundary

The reference is `Jovinull/sonicheroes` commit
`2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`. The complete unchanged source
`src/dolphin/pad/Padclamp.c` is textually included by `host/src/input.cpp` in
the private implementation namespace `port::input::original`, inside an
`extern "C"` block. It is therefore **compiled as C++ with C linkage**, not
compiled by the original C compiler. The algorithm's C-compatible bodies and
constant table are preserved. This boundary does not require enabling C in the
host CMake project.

Scoped preprocessor changes restore the source's scalar-header guard and
macros, plus `PAD_MAX_CONTROLLERS` and `PAD_ERR_NONE`. The original exported
function name is scoped to the unique C symbol
`port_input_original_pad_clamp`. Its static helpers retain internal linkage.
No Windows header, CRT header, synthetic SDK or replacement implementation is
processed inside that source scope.

The only warning accommodation is a scoped `C4244` suppression around the
unchanged include. A strict source-only probe identified four such diagnostics
in the unused `ClampCircle` body, at source lines 156/161/162: integer/float
conversion and signed-byte narrowing. The selected octagonal path uses explicit
safe casts and does not produce those diagnostics. `/W4 /WX` remains enabled
for all authored host code and tests. Source hashes prevent this explanation
from being silently applied to a different reference version.

Normalized SHA-256 identities, with CRLF converted to LF:

| Required source | SHA-256 |
| --- | --- |
| `src/dolphin/pad/Padclamp.c` | `672b1c9827ec6e195c71fd930882e1e8428c9dd0c1cb1c7d50149936e8d9711a` |
| `include/types.h` | `f4550b373f541bbffb88db060b64e5a0a40ecca79e5090dddff4e3a665febbb9` |

The source comment still describes `Padclamp.c` as work in progress, while
the pinned `configure.py:400` classifies it as Matching. These are both
reported source facts. This host work did not independently rebuild its
GameCube object or compare original hardware output; a Matching classification
does not establish Windows runtime parity.

## Public API and behavior

`port/input.hpp` exposes `port::input::PadStatus`, `Pads` (an array of exactly
four records), and:

```cpp
Pads Normalize(const Pads& raw) noexcept;
```

Each record has a 16-bit button word; signed-byte main X/Y and substick X/Y;
byte left/right triggers and analog A/B; signed-byte error; and one reserved
byte. The wrapper asserts size 12, alignment two, every field offset, exact
scalar widths, and standard/trivially-copyable layouts for both the public
record and original `PADStatus`. Neither record contains pointers, so the
same layout checks apply to Win32 and x64.

The wrapper copies every field into a local array of four actual original
native records, invokes the unchanged function once, then copies every field
into its value result. It does not overlay public storage as an original type,
pass caller memory to the source or return pointers. It has no dynamic
allocation, device callback or mutable global input state.

For error zero, the source normalizes both sticks and triggers. For any
nonzero signed-byte error, it skips that record entirely. Buttons, analog A/B,
error and reserved bytes are preserved in every record. Inputs are finite
integer domains by construction; there is no pointer/count or float-validation
contract for callers to bypass.

All ten clamp-region values are defined directly in the pinned source:
trigger minimum/maximum `30/180`, main minimum/axis/diagonal `15/72/40`,
substick `15/59/31`, and unused circle radii `56/44`. This component invokes
the original octagonal policy only. Its trigger result is in `0..150`.
Normalize each raw frame once: dead-zone subtraction makes this operation
non-idempotent. For example, a raw main-axis value 16 becomes 1; feeding that
result through the normalizer again produces zero.

The header's named button constants describe the GameCube-style diagnostic
vocabulary. The mapping of a Windows control to those bits is authored host
policy; the original normalizer itself preserves the entire button word.
The companion `Pad.c` and `Peripheral.cpp` corroborate the record layout and
context, but are not compiled by this component.

## Independent authored expectations

Tests derive the expected stick result from an octagon's two first-quadrant
half-planes. For absolute dead-zone-subtracted values `a,b`, axis cap `m` and
diagonal coefficient `d`, the two plane values are `d*a+(m-d)*b` and
`(m-d)*a+d*b`. The exact radial divisor is the maximum of those values and
`m*d`; integer division gives truncated magnitudes, then the original input
signs are restored. This uses no source call or copied branch implementation.

A separate reviewer independently derived the equivalent main denominator
`40*max(a,b)+32*min(a,b)` with threshold 2880, and substick denominator
`31*max(a,b)+28*min(a,b)` with threshold 1829. Test anchors include main
`(87,0)->(72,0)`, `(55,55)->(40,40)`, `(127,16)->(71,0)`, and substick
`(74,0)->(59,0)`, `(46,46)->(31,31)`. The largest source integer products
fit signed 32-bit arithmetic; promoting `-128` to int before negation is safe.

The suite covers:

- Every one of the 65,536 signed-byte stick pairs for both original profiles in
  all four channels, checked against the independently constructed octagon.
- All 256 raw trigger values in both trigger fields of every channel, including
  the threshold and saturation boundaries, with independent clamp expectations.
- Every one of the 255 nonzero signed error values in each of the four channels,
  mixed with active neighbors, proving whole-record preservation and isolation.
- Distinct channel data, the full button mask, changing analog/reserved bytes,
  untouched caller frames and caller storage guards, neutral input, axis/corner
  limits, and the raw-frame/double-normalization contract.

Both configurations report the same **134,662 checks / 66,817 frame cases /
zero failures**. The frame count describes explicitly checked authored frame
cases; the additional double-normalization assertion also invokes the function.
No recorded controller input, game resource or original byte array is a fixture.

## Whole-object link proof and real dependencies

The isolated probe lives outside authored staging at
`C:\Users\dinar\Documents\Codex\pad-normalizer-probe`. It uses installed Visual
Studio 18 Build Tools, MSVC 19.52.37029.0, Windows SDK 10.0.26100.0, and the Win32
generator. Both configurations compile with `/W4 /WX /permissive- /fp:precise
/utf-8` and link with `/OPT:NOREF /INCREMENTAL:NO`. Configuration checks the
normalized hashes above before building. The resulting executable is machine
`14C (x86)` according to `dumpbin /headers`.

Both `original-pad-Release.map` and `original-pad-Debug.map` retain
`_ClampStick`, `_ClampTrigger` and `_port_input_original_pad_clamp` from
`heroes_input:input.obj`. Reference elimination is disabled; this proof does
not rely on discarding unresolved functions from the emitted original object.
The compiler does not emit the unused static-inline circular functions or their
`sqrtf` call in either configuration. Those functions remain unexposed and
unexecuted, and their semantics are outside this milestone.

`dumpbin /symbols` shows the Release object's only undefined externals are real
CRT security-cookie services. Debug additionally references the real CRT
debug-report, runtime stack/check services and `memset`. The actual installed
MSVC runtime resolves them. Neither object references `sqrtf` or a GameCube
driver service, and the bridge supplies no math, device or successful dummy
service definitions. Future compiler changes that emit a circular helper must
resolve its genuine math dependency and renew this proof.

## Integrated target and reproduction

Milestone 0.14 now includes this target in the main project. On 22 November
2026 its full Win32 Release build passed all 29 CTest groups. The original
normalizer's 134,662 checks and full-unit link proof also passed in the integrated
Debug target. The CMake wiring below records the implemented boundary; it is
not a pending dependency or an instruction to copy original source.

Add a normal C++ static target for `host/src/input.cpp`, public `host/include`,
private pinned `upstream/include`, C++17, and the private source-path definition:

```cmake
add_library(heroes_input STATIC host/src/input.cpp)
target_include_directories(heroes_input PUBLIC host/include
  PRIVATE "${PORT_UPSTREAM_DIR}/include")
target_compile_features(heroes_input PUBLIC cxx_std_17)
target_compile_definitions(heroes_input PRIVATE
  PORT_PAD_CLAMP_SOURCE="${PORT_UPSTREAM_DIR}/src/dolphin/pad/Padclamp.c")
add_executable(input_tests tests/input_tests.cpp)
target_link_libraries(input_tests PRIVATE heroes_input)
```

Keep the project's strict options and platform definitions on both targets.
Link the test executable with `/OPT:NOREF /INCREMENTAL:NO` and a distinct map
path for each configuration; run it with no arguments. Add the normalizer source
hash to `upstream.lock.json` while retaining the existing upstream commit,
clean-tree and hash checks. There are no fault-injection or test-only exports
in the production normalizer.

The Windows mapping/polling target may depend on `heroes_input`; keep its SDK
types and real XInput calls outside `port/input.hpp` and this original-source
scope. The diagnostic pipeline must report its authored mapping and device
errors separately from original normalization. A live disconnected observation
does not establish execution with connected hardware.

The upstream MIT license is copyright 2026 Jovinull; its `NOTICE` applies that
grant to contributor-written reconstructed source. Preserve the existing
`UPSTREAM_LICENSE.txt`, source comments and attribution, and expand the port's
`NOTICE.md` description to cover this added source unit. No proprietary Dolphin
SDK, Windows SDK redistribution, original executable or game asset is needed.
