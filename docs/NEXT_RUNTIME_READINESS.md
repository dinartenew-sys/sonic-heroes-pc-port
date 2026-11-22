# Next original runtime component audit

Audit date: 2026-11-21. Reference: `Jovinull/sonicheroes` commit
`2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`. This is a read-only source audit
with small compile-only probes, following the native collision-tree milestone.
No new gameplay feature was implemented. No original asset, executable, SDK
archive, extracted code or vector dump was read or staged. The port, upstream
and co-op workspaces were not changed.

Follow-up on 22 November 2026: option one was implemented and tested in milestone
0.14. See INPUT_NORMALIZATION.md and WINDOWS_INPUT.md for the selected C++/C-linkage
boundary, actual execution evidence and remaining limits. The recommendations
below retain the audit's original source observations and proposal context.

## Recommendation

**First choice: real Windows controller snapshots through an explicit host
mapping into GameCube-style status records, followed by unchanged `PADClamp`.**
This is useful input groundwork rather than another isolated math primitive.
The original normalizer is complete integer source, with all thresholds present
in the file, and needs no GameCube service in its reachable call graph. It can
be tested without a controller; an optional live read can exercise the actual
installed Windows XInput service. It does not execute the later game-input,
demo, reset or player-control code.

**Second choice: original SET communication-index rebuilding over owned native
records.** This executes a real 2,048-entry runtime scan and pointer-list update
without platform dependencies. It advances SET runtime representation while
keeping runtime activation explicit. It does not resolve object factories,
spawn policy, model selection or behavior.

The full scheduler, full peripheral/game-input unit and automatic SET spawning
are larger boundaries with concrete blockers below. None should be made to
link using successful dummy services.

## Option 1: Windows snapshots and original controller normalization

### Exact original source and call path

Compile the complete unchanged `src/dolphin/pad/Padclamp.c`, pinned separately
with `include/types.h`. Its only include is that reconstructed scalar header;
there is no `dolphin/pad.h` in this checkout and none is needed. The native
`PADStatus` declaration is in this source at line 20. Assert size `0x0c`,
alignment two, button offset zero, stick bytes `0x02..0x05`, trigger bytes
`0x06..0x07`, analog face bytes `0x08..0x09`, signed error at `0x0a`, and padding
at `0x0b`. `Peripheral.cpp::SKYPAD` independently has the same record shape.

The original reachable chain is:

```text
action.cpp:985/1475: ChkController()
  Peripheral.cpp:462: PADRead(four raw statuses)
  Peripheral.cpp:465: PADClamp(four statuses)
    Padclamp.c:177: for exactly four controller records
      ClampStick:74 (integer main-stick and substick normalization)
      ClampTrigger:165 (integer analog-trigger normalization)
  Peripheral.cpp:466..470: reset masks for disconnected controllers
action.cpp:986/1479: MakeGameKeyData()
  Peripheral.cpp:377: connection/mapping selection
  Peripheral.cpp:603: periConvertPadData()
    game button edges, second dead zone, angles/strokes, analog directions,
    repeat counts, then soft-reset timing through MakeGameKeyData()
```

The proposed first milestone replaces the physical `PADRead` service with real
Windows reads and ends after `PADClamp`. The later calls are source context,
not included execution. `src/game/main.c:191` initializes the original hardware
PAD library; that SI/OS driver is outside the Windows boundary.

### Constant provenance and selected behavior

`Padclamp.c:54..72` defines all ten clamp-region bytes directly in source:
trigger minimum/maximum `30/180`; main stick minimum/maximum/diagonal `15/72/40`;
substick `15/59/31`; circular-only radii `56/44`. The selected `PADClamp` uses
the first eight fields. It skips a record whose signed error is nonzero,
normalizes two signed-byte stick pairs with integer arithmetic, then clamps
each analog trigger to the `0..150` result range. It preserves button, analog
face, error and padding bytes. Its octagonal integer policy must not be replaced
by Windows' circular dead-zone example.

The source's circular functions are marked static inline and described as
unused by the game. Their only `sqrtf` reference is outside the selected path.
The source comment still says work in progress, while `configure.py:400` lists
the unit as Matching. Those are upstream claims/classifications; this audit did
not rebuild or compare a GameCube object.

The companion reconstructed `src/dolphin/pad/Pad.c:20..83` corroborates record
layout, error values, face/Start and digital L/R button values. It is reference
only: do not compile its SI polling, absolute low-memory declarations, hardware
callbacks or OS services. Include its source pin if using its named constants.
D-pad/Z masks must also be documented from source evidence or as explicit host
mapping policy; never copy the XInput button word as a GameCube word.

### Real Windows boundary

Use the installed Windows SDK's `<windows.h>` and `<Xinput.h>`, with the real
`XInputGetState` import library. This machine has SDK `10.0.26100.0`, its real
`um/Xinput.h`, and Win32 `xinput.lib` plus `Xinput9_1_0.lib`. The former supports
the Windows 8-or-later XInput 1.4 boundary; the latter is an explicit older-system
option. Poll only user indices zero through three, preserve each real API error,
and distinguish disconnected from other failures. No vibration/reset API is
needed for a read-only diagnostic. [Microsoft XInputGetState reference](https://learn.microsoft.com/en-us/windows/win32/api/xinput/nf-xinput-xinputgetstate)

Separate the real read from a pure, authored conversion function so tests can
supply snapshots without pretending to poll hardware. XInput axes are signed
16-bit values, triggers are independent `0..255` bytes, and its button mask is a
different vocabulary. Its positive axes point right/up. [Microsoft XINPUT_GAMEPAD reference](https://learn.microsoft.com/en-us/windows/win32/api/xinput/ns-xinput-xinput_gamepad)

A reviewable initial mapping policy is:

- Translate D-pad by direction and A/B/X/Y/Start by their named buttons.
- Keep analog triggers separate; a proposed digital convention is shoulders to
  GameCube L/R and Back to Z. This convention is authored, remappable host policy.
  Thumb-click/undefined/reserved bits have no automatic GameCube counterpart.
- Define one exact integer axis rescale, for example truncating signed values
  toward zero after division by 256, giving `-32768 -> -128`, `0 -> 0`, and
  `32767 -> 127`. Preserve raw right/up orientation at this stage; the later
  original `periConvertPadData` separately negates its Y axes.
- Start analog A/B at an explicit host value such as zero; XInput has no
  independent analog face-button values. Preserve raw trigger bytes before the
  original clamp. Do not claim original physical calibration or identical feel.
- Apply no hidden XInput dead zone before the original normalizer. Extra host
  dead zones, remaps or calibration should be named policies with their own
  tests, because they change the input received by the unchanged algorithm.

These choices are proposals for root review, not recovered game behavior.
The result should expose raw Windows snapshot, mapped status and normalized
status separately, with connection/error and mapping-policy metadata. The
existing preview host's `WM_KEYDOWN` camera controls are new host code, so a
controller-driven diagnostic camera would remain an explicitly host feature.

### Compile evidence and next execution gate

An x86 MSVC `19.52.37029.0` compile-only probe ran against the unchanged source:

- `/TC /c /W4 /WX /fp:precise` failed with only four `C4244` diagnostics, all in
  unused `ClampCircle`, lines 156/161/162 (integer/float and signed-byte narrowing).
- The same command with a per-source `/wd4244` succeeded. This is an identified
  compatibility accommodation, not a source edit or blanket host warning change.
  A scoped wrapper can isolate it still more narrowly.
- `dumpbin /symbols` on that default-optimization object contains `ClampStick`,
  `ClampTrigger` and `PADClamp`, with **no undefined external symbols**. The unused
  circle function and `sqrtf` call are not emitted in this probe.

Objects stayed in `C:\Users\dinar\Documents\Codex\next-runtime-probe`, outside
authored staging. No source or SDK substitute was generated. Link and execution
proof remain future work: use real Win32 Release/Debug builds, `/OPT:NOREF`, maps
and exact source hashes; demonstrate that no math/driver placeholder resolves
the object. Prefer a separate C translation unit, enabling C in CMake. Keep
source typedefs/macros isolated, and give the exported normalizer a unique host
symbol if it will coexist with other PAD implementations.

Meaningful authored tests:

- Exhaust all 65,536 signed-byte pairs for each stick against an independent
  integer expectation; include `-128`, sign quadrants, zero, thresholds
  `14/15/16`, octagon corners, maxima and axis symmetry. Never assume applying
  the dead-zone-subtracting function twice is idempotent.
- Exhaust all 256 trigger bytes, checking `29/30/31/179/180/181/255`, and prove
  the inactive record is unchanged byte-for-byte for each nonzero error kind.
- Check exactly four records, sentinel guards, and preservation of buttons,
  analog face bytes, error and padding.
- Exhaust the signed-16 axis conversion domain independently; verify raw axis
  sign, endpoint behavior, named button mapping, independent triggers, ignored
  inputs, all four slots and invalid-slot rejection.
- Test injected snapshot-to-status conversion directly, with disconnect and
  API-error propagation; then optionally perform a bounded actual
  `XInputGetState` read. A disconnected machine is a valid observed result,
  not evidence that the connected-controller path executed.

No game frame loop, original button edge/repeat conversion, reset, rumble, demo
record/playback, player locomotion or retail controller parity follows from
this gate. Analog response in `Peripheral.cpp` remains a later decision.

## Option 2: original SET communication index

The complete body is
`src/game/RebuildCommunicateIdList__10TObjSetGenFUc.cpp:29`, symbol address
`0x80059434`, size `0xf8` in `config/G9SE8P/symbols.txt` and its own split.
`configure.py:3012` marks it Matching. It includes only `types.h` and has one
external: the real `0x800`-entry `lbl_802D63A0` record table.

Its `SetObject80059434` is `0x40` bytes on Win32: condition word at `0x18`,
communication ID at `0x2a`, native previous/next pointers at `0x34/0x38`.
The generator view has 256 head pointers at `0x30` and 256 tails at `0x430`.
For the requested byte ID, it clears both ends, scans every table entry in slot
order, and links entries whose condition bit zero is set and whose ID matches.
It does not allocate, call an object factory or depend on a GameCube SDK service.

The unchanged source compiled cleanly with x86 `/c /W4 /WX /permissive-
/fp:precise`. Its only undefined object symbol is `_lbl_802D63A0`; `dumpbin`
confirms there are no service-function dependencies. Supply an actual owned,
typed native record array, using a unique scoped symbol and checked ABI assertions,
not a placeholder table or pointers into serialized big-endian bytes.

The existing checked SET reader supplies sparse slot numbers and raw conditions.
Decode the condition word explicitly from the first raw four-byte group, retain
original fields and all 2,048 slots, and keep records alive throughout list use.
**A nonzero serialized list/type ID is not the runtime condition-bit-zero test.**
The missing loader/factory code decides activation; do not silently set that bit
for every serialized object. Initially either replay preserved condition words
as a labelled data diagnostic, or require explicit authored runtime activation
state from the host. An empty result is meaningful. Return slot IDs/value
snapshots, not native addresses.

Good tests are empty/single/many matches, IDs zero and 255, slots zero/2047,
sparse matching order, inactive records with matching IDs, head/tail termination,
bidirectional link consistency, repeated rebuild, activation/ID changes followed
by rebuilding affected lists, and stable lifetime after source bytes disappear.
The source clears/relinks only matching entries; stale links in unselected
records must not be exposed as current membership. A checked wrapper should
reject cycles or foreign pointers if accepting externally mutable native state;
prefer owning that state privately instead.

Useful later adjacent kernels exist:

- `fn_8005B8A0.cpp` clears the four condition words at `0x18..0x24` in a runtime
  record. `fn_8005B864.cpp` is the static array-constructor wrapper and additionally
  needs the compiler runtime `__construct_array`; avoid inventing that service.
- `fn_8005952C.cpp` sets kill bit `4` on every runtime record and updates the
  generator cursor/current-record globals. It is an original flag sweep, not a
  demonstrated spawn loop. Keep its distinct local record view honest if joining
  multiple sources; incompatible same-symbol C++ declarations must not be hidden.
- `setObj.cpp::SetEnd` calls the generator's C++ member
  `RebuildCommunicateIdList`; a typed member-to-C adapter is required to reach the
  reconstructed C symbol. The full source also needs owned original-work
  allocations, leader/team/mode views, position-history and distance services.
- `enemy/e_communication.cpp` consumes lists in `DeleteStandByEnemy`,
  `IsExistSummonEnemy` and `IsAnnihilated`; `enemy/e_summon.cpp` also traverses
  `listTop`. These are useful call-site evidence, not automatically runnable
  enemy systems.

Do not include `fn_800593D0` as a proven list-unlink service. Its source uses
one-element head/tail arrays indexed by an arbitrary byte, and its head/tail
branches write through the selected node rather than assigning the list-end
pointer. Its comment describes unlinking, but the C++ body does not establish
that bounded behavior. Correcting it requires a separate compatibility/source
decision and tests; calling it unchanged would undermine this small safe gate.

## Why automatic SET spawning is not yet this milestone

The source supplies generator construction, a tentative file-buffer preparation
wrapper, destructor/lifetime wrappers and several small record/list operations.
It does not supply the central executable loader/factory chain needed to assign
models and behavior from decoded list/type bytes.

Source searches found symbol-table entries and caller declarations, but no
implemented source definitions or configured reconstructed source units for:
`fn_80058FDC`, `fn_800595BC`, `fn_80059D90`, `fn_8005A298`, `fn_8005A5EC`,
`fn_8005A960`, `fn_8005ACF0`, `fn_8005AFBC`, and `fn_8005B5B8`. This is a missing
source boundary, not a set of portable completed implementations. Upstream's
build can retain original objects for unreconstructed ranges; linked artifact
hashes do not fill these bodies in for a native Windows build.

Concrete consumers demonstrate the gap:

- `fn_80058F80.cpp:6..10` walks sentinel-terminated `0x1c` records and calls
  missing `fn_80058FDC` for each. That input is not the fixed-capacity `0x30`
  serialized SET table and must not be substituted for it.
- `rel/propeller_create_all.cpp:51` and `rel/item_box_create_at.cpp:27` call that
  same missing factory. Selected resource names or decoded propeller models
  do not execute the factory.
- `action.cpp:678/1837/1906/2892` calls missing generator operations, including
  `fn_8005A298`, `fn_8005A5EC` and `fn_8005B5B8`.
- `fn_8005B2C4.cpp` creates an original `ONEFILE` and a 1 MiB external buffer;
  its source labels roles hypothetical and is NonMatching. It needs actual
  file/allocator/lifetime implementation and can spin on allocation failure.
- `__ct__10TObjSetGenFP7TObject.cpp` constructs TObject/TObjSetObj bases but
  does not initialize a complete runnable generator/dispatch system by itself.

The misleadingly named `object_dispatch.cpp` is a RenderWare platform pathname
destroy callback; `task_create.cpp` is a camera-raster callback. Neither is the
SET behavior dispatcher or original task factory.

## Larger present sources with separate blockers

`Task.cpp` contains the complete reconstructed 34-function task-tree unit, not
only declarations. It is nevertheless unsuitable for an unchanged quick host
scheduler. A strict x86 compile actually fails `C2821`: its `operator new` size
parameters use `unsigned long`, whereas MSVC Win32 requires its exact `size_t`
type. String-literal-to-`char*` assignments also fail strict C++, and CodeWarrior
pragmas require scoped handling.

The ABI issue remains after syntax accommodation: `makeRoot:262..291` writes a
CodeWarrior vtable address at raw offset `0x18` into malloc storage. MSVC's
polymorphic TObject layout cannot be assumed to put that vptr there, and its
vtable format is different. The profiling wrappers read absolute bus-clock
address `0x800000f8`; native calls would access invalid platform memory. Real
heap behavior, generated/static lifetime, deletion during callbacks, nesting,
mutation bounds and the source's unusual `KillChild` loop also need review.
Its ELF layout normalizer must not be applied to Windows COFF objects.

`Memory.cpp` is also complete (six methods), but uses the incompatible
`operator new(unsigned long)` form, pointer-to-u32/free-list arithmetic and
boundary assumptions. It is not permission to supply a successful task heap
dummy. `time.cpp` is one timer callback whose bus-clock divisor reads the same
absolute register; a real host monotonic clock would be new platform service
work, not evidence of original frame scheduling.

`Peripheral.cpp` is a complete reconstructed game-input/demo unit. Its
`periConvertPadData` path is more than integer normalization: it calls a PPC
reciprocal-square-root estimate and `atan2`, and references six scalar constants
whose values are not defined in its source. Its full object adds reset/callback,
mode, allocator, demo-file, formatting and demo-player state dependencies.
Repeat queries require nonzero intervals and bounded history; demo allocation
also needs explicit size/player/frame validation. Neither the selected
normalizer nor a host `1/sqrt` substitute proves original analog-stroke
rounding, hardware calibration, game-input parity or demo safety.

`setObj.cpp` similarly has nine complete surviving methods, but its GameCube
standalone polymorphic layout places ObjParam at zero and its vptr at four;
MSVC does not share that assumed external layout. A future semantic bridge must
isolate the native class and honor every cross-source view. It must not overlay
decoded SET bytes as a GameCube C++ object.

## Pinning, attribution and verification limit

`NEXT_RUNTIME_SOURCES.json` records normalized source SHA-256 identities for both
options and the important rejected boundaries. The runnable minimum for option
one is `Padclamp.c` plus `types.h`; `Pad.c` and `Peripheral.cpp` are separately
pinned source evidence. Option two's minimum is its reconstruction plus
`types.h`, with the existing bounded SET reader as a host data boundary.

The pinned upstream `LICENSE` is MIT, copyright 2026 Jovinull, and `NOTICE`
limits that grant to contributor-written source. Preserve those source comments
and attribution; update the port's narrowly worded `NOTICE.md` if it executes
additional reconstructed units. The port already retains
`UPSTREAM_LICENSE.txt`. This plan uses public reconstructed source and the
genuine installed Windows SDK; it requires no copied proprietary Dolphin SDK,
runtime library, compiler or game asset.

These recommendations distinguish source availability, compile evidence,
proposed host policy and future execution tests. Neither option establishes
original GameCube runtime behavior or a playable port. Root should choose the
next implementation scope after reviewing this audit.
