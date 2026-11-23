# Bounded native task diagnostic

`HeroesTaskInspect --report local.json [--cycles 1..32]` runs a native task-tree
scenario and writes a local JSON report. The default is three cycles. Each
cycle executes Exec, Disp, TDisp, PDisp, and ImmAftSetRaster through native
virtual dispatch. Five additional Exec passes inspect mask, pause, continue,
and deferred kill behavior. The maximum is 165 passes, with a 32-node limit,
depth limit eight, and a 1,024-visit budget per pass.

This is a production host diagnostic using real `_aligned_malloc`,
`_aligned_free`, `QueryPerformanceFrequency`, and `QueryPerformanceCounter`.
It needs no game assets. Its five derived task instances are authored diagnostic
objects; the sentinel and eleven roots use the runtime's genuinely empty base
callbacks. It does not execute original gameplay classes, establish GameCube
object layout or retail timing parity, or make the port playable.

## Scenario and independent expectations

The first initialization creates one sentinel and eleven roots. The diagnostic
adds A (label 1) and B (3) under L00, a child (2) under A, one task (4) under SU,
and one task (5) under TimeStop. The report records actual callback labels and
compares them with authored expectations:

| Operation | Authored callback trace | Runtime callback count |
| --- | --- | --- |
| Each of the five normal passes | 4, 1, 2, 3, 5 | 16 |
| Exec with L00 masked | 4, 5 | 12 |
| Exec after clearing the mask | 4, 1, 2, 3, 5 | 16 |
| Exec with L02 through Particle paused | 4, 1, 2, 3, 5 | 9 |
| Exec after Continue | 4, 1, 2, 3, 5 | 16 |
| Exec after requesting A's destruction | 4, 3, 5 | 14 |

The runtime callback count includes the empty root callbacks. The authored
trace contains only the five derived diagnostic objects. Every completed pass
checks its status, a bounded positive visit count, available host timing, and
TaskNest restored to zero. A measured interval may legitimately be zero whole
microseconds; no minimum delay or frame rate is asserted.

Before the kill pass, SourceAlive is false for A and its child because A's kill
is pending. That Exec destroys derived A before its child (destructor labels
1, 2) and invalidates both handles. ResetSelectedRoots then destroys only B (3),
retaining the SU and TimeStop tasks. Shutdown destroys those retained tasks in
order (4, 5). A repeated Shutdown performs no more frees. Reinitialization
changes the epoch and rejects the earlier root handle.

The report's object counts are 12, 17, 15, 14, 0, 12, 0 for initialization,
population, deferred kill, reset, shutdown, reinitialization, and final
shutdown. This scenario requires exactly 29 successful native task allocations
and 29 matching real frees, independently of the cycle count.

## Report and accounting scope

The format is `sonic-heroes-windows-task-v1`. It contains the pinned public
Task.cpp commit and normalized source hash, the native semantic adaptation
statement, observed per-pass work/callback/depth/timing data, actual authored
callback and destructor traces, lifecycle checks, and native task allocation
counters. The source pin identifies the audited contract and repeats the
repository's build metadata; the executable does not inspect or load upstream
source at run time.

A diagnostic-only wrapper delegates all allocations, matched frees, and clock
samples to `MakeHostServices()`. Its fixed storage tracks at most 64 live
pointers, above the runtime's 32-node bound. There is no injected allocation
failure or synthetic clock in this executable. Callback and noexcept
destructor traces also use fixed-capacity storage.

Allocation totals cover only native task object storage requested through the
service interface. They exclude standard-library storage, report buffers, CRT
and operating-system allocations. Zero outstanding native task allocations is
not an all-process leak claim. Timing is host elapsed microseconds and is
neither FPS nor a reproduction of original profiling units.

## Output and command checks

The CLI requires a nonempty `.json` report distinct from its executable. It
rejects duplicate/unknown options, missing/empty values, nondecimal cycle
counts, zero, and values above 32 before executing the scenario. It checks
existing report identity and rejects hard-linked files, directories, and
paths through reparse points. Reports are written to a newly created local
temporary file, flushed, closed, revalidated, and atomically renamed to the
destination using the existing input diagnostic's output policy.

`tests/task_inspect_cli.ps1` runs the real executable at default, one, and 32
cycles. It independently checks the JSON's actual traces, pass sequence,
counts, statuses, timing availability, allocation balance, retained roots,
stale handles, and epoch change. It also checks malformed options and protects
an existing report, a hard-linked file, an executable alias, a directory, and a
junction output path. It does not assert a fixed counter frequency or elapsed
duration.

## Integrated evidence

The 456-check harness passes in main Win32 Release and Debug plus the isolated
instrumented Release AddressSanitizer build. Direct Release and Debug scenarios
each observe 29 allocations, 29 frees, zero outstanding/invalid native task
frees and real 10 MHz QPC samples. The final harness reexecutes the runtime at
all three cycle settings. On 23 November 2026 the complete 43-group suite and
the direct task-runtime checks were rerun in all three configurations. The
runtime suite also covers the 256-level hard-cap teardown and bounded
destruction/work failures. Original game assets and gameplay are not inputs to
this diagnostic.
