# Shared stage object generation on Win32

The stage session now supplies team histories and drives this generator from
its frame loop. Controlled terrain sessions additionally enable the bounded
[upright spring task](STAGE_SPRINGS.md). The original generator comparison
below retains its System1/Sample2 scope and is evidence for checkpoint 0.20.

Checkpoint 0.20 runs the generator inside the native task tree in
`HeroesSetRuntime`. It takes an imported SET table and one or two diagnostic
team leaders. Each eligible System1 or Sample2 creates a real task. The report
identifies requests for other classes by slot and ID. A running stage must
still supply its team history and drive the frame loop.

## Frame behavior

The generator runs under `TL_00`. Its first two Exec frames count down. On each
following frame it visits all 2,048 slots in order. Objects created under
`TL_05` get their first Exec later in the same pass. The plain companion task
under that root is allocated at load, with one retry at countdown expiry.

An active slot skips creation when already bound, when destruction mode equals
one, or when bit `0x02000000` is set and game byte 5 is zero. Either leader can
activate it. Each distance comparison is strict and uses single precision.
The last comparison sums squared X, Z, then Y against `10000 * range_byte^2`.
Bits `0x400` and `0x08000000` bypass the test. A dispatch consumes
`0x08000000` and `0x40`. System1 requests deferred deletion on range exit or
the must-kill flag. Sample2 also updates its angle during an in-range Exec.

An inactive slot with saved membership and flag `0x01000000` arms after both
active leaders leave its range (one leader in single-team mode). The next scan
restores the saved conditions and rebuilds its communication list. Creation
can occur on a later scan. Win32 also waits for any previous task to release
its ownership of the slot. If a native factory allocation fails, the scan
restores the slot's flags, visits later slots and reports the failure. The next
frame can retry.

## Check against the reference

The source and registry evidence uses Jovinull/sonicheroes at
`c1a87472d74ce6a82051d9340e4c4f1e32276c53`. CMake checks the source hashes in
`upstream.lock.json`. The local revision-0 DOL and each REL are hash-checked
before emulation. The two scan functions in the DOL have these SHA-256 digests.

| Leaders | Function start | Bytes | SHA-256 |
| --- | --- | ---: | --- |
| One | `80059D90` | 1,288 | `99781114146eeac846bc6e9af7a7589c2af0bf8c060759fd851095356c43d3cb` |
| Two | `800595BC` | 2,004 | `edfe0fdadcf1ffe53620b29e646cdf6ae015eb4182060b6be790f747d6daed6a` |

The local Unicorn 2.1.4 harness executes the first three registrars in each
of the 13 shared stage modules. It verifies the constructor pointers, table
order, IDs and factory addresses for System1 (`0xfff0`), Sample1 (`0xffff`)
and Sample2 (`0xfffe`). The diagnostic selects this registry explicitly via
`--generator shared`. Stage40 uses a different module revision.

For a frame comparison, the harness supplies stationary leader coordinates
and runs the original countdown, scan and supported table lookup. It observes
unported IDs before lookup and models SetInit at the two supported factory
calls. Windows runs the constructors, callbacks and shutdown. The comparison
covers trials whose supported tasks stay alive throughout. It checks request
order, every imported slot's final condition words and native execution counts.
Whole-stage behavior and retail gameplay parity remain unverified.

To repeat the five-frame s13 trial in PowerShell, use the ignored local files
and a Python environment with Unicorn 2.1.4 (or pass `--unicorn-dir`).

```powershell
$tool = './build/managed-win32/Release/HeroesSetRuntime.exe'
$selection = @('--stage-prefix', 'orig/G9SE8P/disc/files/s13', '--team-index', '0')
$layout = 'build/s13-stage.json'
& $tool @selection --report $layout
$raw = (Get-Content -Raw $layout | ConvertFrom-Json).records[716].serialized_bytes
$center = (0,4,8 | ForEach-Object {
    $axis = [byte[]]$raw[$_..($_ + 3)]
    [array]::Reverse($axis)
    [BitConverter]::ToSingle($axis, 0).ToString('R', [cultureinfo]::InvariantCulture)
}) -join ','
$reference = @('--dol', 'orig/G9SE8P/disc/sys/main.dol', '--module', 'orig/G9SE8P/disc/files/stage13D.rel')
& $tool @selection --generator shared --leader $center --ticks 5 --report build/s13-single.json
python tests/stage_generator_reference.py @reference --layout-report $layout --generator-report build/s13-single.json
& $tool @selection --generator shared --leader '0,0,0' --second-leader $center --ticks 5 --report build/s13-dual.json
python tests/stage_generator_reference.py @reference --layout-report $layout --generator-report build/s13-dual.json
```

The s13 team-0 runs matched 8 and 89 ordered requests respectively in Release,
Debug and Release AddressSanitizer. All 824 imported slots matched. System1
at compacted slot 716 ran on frames three through five in each trial. A separate
authored layout matched five requests with both supported factories in one scan.
The 134 native generator checks also exercise moving leaders, exact distance
equality, reactivation, deferred deletion, allocation failure and retry. All
43 CTest groups passed in each build. The stage-host integration adds the final
stage-owned leader-history, D3D11 WARP, retirement and teardown checks.
