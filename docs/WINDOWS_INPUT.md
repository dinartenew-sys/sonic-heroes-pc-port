# Windows controller snapshots and original normalization

The new input boundary reads the installed Windows XInput service, maps its
four value snapshots to explicit GameCube-style status records, then executes
the unchanged reconstructed original `PADClamp` on a copy. Raw Windows fields,
mapped records and normalized records remain separate in the diagnostic report.

This is input groundwork. It does not execute `Peripheral.cpp` button edges,
repeat/reset/demo conversion, player control, vibration, a game frame loop or a
playable game. It does not establish original physical calibration, controller
feel or retail numerical parity. Existing keyboard preview controls are separate.

## Real Windows boundary

`host/src/windows_xinput.cpp` includes the genuine installed SDK `<windows.h>`
and `<Xinput.h>` and calls `XInputGetState` directly for user indices zero through
three. It links the installed SDK's Win32 `xinput.lib`, selecting the Windows 8
or later XInput 1.4 service. No Windows SDK header, import library or runtime DLL
is copied into this repository. The probe used SDK `10.0.26100.0`.

Compile-time assertions check the scalar widths, four-slot count, success and
disconnected error values, every exposed named Windows button constant, and the
actual `WINAPI` function-pointer type including the SDK's `WIN_NOEXCEPT` contract.
The implementation supplies no handwritten Windows API declaration or fake
controller service. See Microsoft's references for
[XInputGetState](https://learn.microsoft.com/en-us/windows/win32/api/xinput/nf-xinput-xinputgetstate)
and [XINPUT_GAMEPAD](https://learn.microsoft.com/en-us/windows/win32/api/xinput/ns-xinput-xinput_gamepad).

`port/xinput.hpp` exposes a portable `Snapshot`, four-element `Snapshots`, pure
`Map` overloads, `PollSlot` and `Poll`. A snapshot holds the Windows status,
packet number, raw button word, four signed-16 axes and two unsigned trigger
bytes. `PollSlot` rejects an index above three before calling Windows. `Poll`
reads each valid slot independently. There are no state-changing controller calls.

Each real read starts with an initialized SDK `XINPUT_STATE`. On success it
copies the documented fields. On any failure it preserves the exact Windows
status and returns zero packet/control fields; it never exposes undefined or
stale fields from a failed API call. Status zero means connected, `1167`
(`ERROR_DEVICE_NOT_CONNECTED`) means disconnected, and every other Windows
status remains separately observable as an unexpected API error.

## Authored mapping policy

The mapping is an explicit initial host policy, separate from the original
normalizer. `PadStatus` has twelve bytes: a U16 button word, four signed axis
bytes, four unsigned trigger/analog-face bytes, signed error and reserved byte.
The bridge owns its original native copies; no Windows structure is overlaid as
a GameCube record.

| Windows input | Mapped status before original normalization |
| --- | --- |
| A/B/X/Y and Start | Corresponding named button |
| D-pad Up/Down/Left/Right | Corresponding named direction |
| Left/right shoulder | Digital L/R, an authored convention |
| Back | Z, an authored convention |
| Thumb clicks, Guide and reserved bits | No mapped button |
| Signed-16 stick component | Signed division by 256, truncating toward zero |
| Left/right analog trigger | Independent unchanged U8 byte |
| Independent analog A/B | Zero, because XInput has no such values |

Axes retain raw right/up orientation. There is no Y flip, circular dead zone,
extra calibration or dead zone before `PADClamp`. The integer conversion maps
`-32768 -> -128`, `32767 -> 127`, `-256 -> -1`, and the complete interval
`[-255,255] -> 0`. The later original game-input conversion has its own Y
handling and analog calculations; it is not executed by this boundary.

Windows and GameCube-style D-pad masks differ and are translated by name, never
copied as one word. The Windows selected mask `0xF33F` becomes mapped `0x1F7F`;
ignored Windows bits are `0x0CC0`. Reconstructed `Pad.c` corroborates GameCube
A/B/X/Y/Start and digital L/R values. The diagnostic D-pad vocabulary
Left/Right/Down/Up = `1/2/4/8` and Z = `0x10`, and its physical Windows mapping,
are explicitly authored host conventions. They are not newly recovered source
constants or proof of the game's final input mapping.

For a disconnected snapshot, mapping returns a completely zero record except
signed error `-1`. Other nonzero Windows statuses produce the same cleared
record with error `-3`. Those values correspond to reconstructed PAD no-controller
and transfer error vocabulary; assigning Windows failures to them is host policy.
The full original Windows error code stays in the raw snapshot. Pure mapping
does not mutate even an injected snapshot containing stale controls on failure.

## Original normalization boundary

`port::input::Normalize(const Pads&)` executes the complete unchanged reconstructed
`src/dolphin/pad/Padclamp.c` through the separately documented bridge. It copies
four records before normalization and returns the result. Callers retain their
raw mapped input unchanged. Original dead-zone subtraction is not idempotent;
feed each raw frame once rather than reclamping the previous normalized output.

The selected source uses octagonal integer stick normalization and trigger
limits from its own constant table. Trigger inputs at or below 30 become zero;
values above 180 saturate to the normalized maximum 150. Main and substick axis
maxima are 72 and 59. Records with any nonzero signed error are preserved, as
are buttons, analog A/B and reserved bytes for all records. This is the original
selected normalizer, rather than the XInput documentation's example dead zone.

`Pad.c` is source evidence only; its hardware SI polling and OS callbacks are
not compiled as a replacement Windows driver. The complete `Peripheral.cpp`
conversion, reset and demo system remain a separate boundary. Its unresolved
platform services and numerical assumptions are not satisfied by this diagnostic.

## Bounded diagnostic and report

```powershell
build/managed-win32/Release/HeroesInputInspect.exe --report build/input-validation/snapshot.json
build/managed-win32/Release/HeroesInputInspect.exe --report build/input-validation/live.json --samples 10 --interval-ms 100
```

The console diagnostic accepts a required nonempty JSON report path, 1..120
samples, 0..1000 milliseconds interval, and at most thirty seconds requested span
between first and last samples. Defaults are one immediate four-slot sample.
Unknown, repeated, incomplete or malformed options fail before polling. There
is no simulated-input option or hardware-write path.

The JSON format is `sonic-heroes-windows-input-v1`. The root records API and
mapping/normalization policy names, sample count, requested interval, four slots
per sample, and connected/disconnected/other-error observation totals. Each
monotonically timed sample contains four slot records with `slot`, `raw`,
`mapped` and `normalized`. Raw fields include exact Windows status and packet
number. Both status records contain every named byte/word field, including error
and reserved values. Full reports remain ignored local diagnostics.

`passed: true` and exit zero mean all observed calls returned either success
or the documented disconnected status. A machine with no connected controllers
can validly pass; that does not prove connected input was exercised. Any other
Windows error is retained, makes the report fail and returns one. Syntax/output
errors return two and need not replace an earlier report. Always check the
current exit status before accepting an existing report.

Reports must have a `.json` extension. The actual running module path is obtained
from Windows and protected against file-identity aliases. Existing linked files,
reparse outputs and paths through symlinks/junctions are rejected. A newly
created temporary file is written, flushed and closed before atomic replacement,
with output checks repeated before replacement. The CLI writes only the
explicitly chosen report; validation uses ignored `build/` paths.

## Authored and actual verification

On 22 November 2026 the integrated Win32 Release build passed all 29 CTest
groups. The original normalizer's 134,662 checks, mapping's 393,242 checks and
76-check diagnostic CLI suite also passed in the integrated Debug build.
The production Debug map retains the original selected normalizer and real
Windows import. The observations below distinguish authored snapshot tests
from the separately performed live Windows reads.

The Win32 MSVC probe uses C++17, `/W4 /WX /permissive- /fp:precise /utf-8` and
the real installed Windows import library. Release and Debug builds both pass
393,242 authored checks across four mapping groups:

- Every signed-16 value on each of four axis fields, against an independent
  magnitude/shift expectation, plus distinct-field endpoint and sign anchors.
- Every 16-bit button word against an independent numeric permutation, including
  ignored bits and the complete selected mask.
- Every independent left/right U8 trigger pair, plus explicit analog-face policy.
- Disconnect, reconnect and unexpected error behavior; all four slots; invalid
  index rejection; unchanged input snapshots; actual original-normalizer joins.

These injected snapshots test the pure conversion boundary and are never
described as physical hardware reads. The separate original normalizer suite
checks its complete signed-byte stick domains and trigger/error/preservation
contracts; its counts and source-link evidence are recorded with that component.

`tests/input_inspect_cli.ps1` passes 76 checks in each configuration. It reads
three actual four-slot snapshots, checks report and normalization contracts,
rejects option/count/span/numeric errors including an empty first report followed
by a duplicate, verifies that rejected calls preserve a prior report, and checks
real hardlink report/module aliases and unchanged protected bytes. Both recorded
CLI test runs observed twelve disconnected channels and no unexpected errors.

A separate three-sample Release read at 100 ms intervals observed two successful
connected slot-zero snapshots and ten disconnected snapshots, with no other
Windows error. The connected packet number was retained. No physical button,
stick, wireless mode or calibration action was requested or verified. The
same observed totals occurred in the probe and integrated root run. The complete
integrated report remains at ignored `build/input-validation/live-release.json`;
counts are observations of those calls, not a guarantee of later connection state.

The Debug executable is PE32, machine `14C (x86)`. Its explicit `/OPT:NOREF`
map retains the original `ClampStick`, `ClampTrigger` and unique
`port_input_original_pad_clamp`, alongside the real `XInputGetState` import from
`XINPUT1_4.dll`. No substitute math/PAD/XInput driver is linked to make the
selected object succeed. Tests, maps, binaries and raw reports stay local.
