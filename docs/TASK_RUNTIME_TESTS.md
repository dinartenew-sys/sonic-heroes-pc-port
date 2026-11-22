# Independent authored Task runtime validation

Reference: public reconstructed `src/game/Task.cpp`,
Jovinull/sonicheroes commit `2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208`.
The independent source audit is `TASK_RUNTIME_READINESS.md`. Expected
traces were specified before the native runtime header/implementation was
available. No game asset, recorded gameplay, proprietary SDK or retail vector
is a fixture.

## Source-derived expectations

`tests/task_runtime_expected.hpp` contains a literal 32-row Exec table for
parent -> [P -> C, S]. The labels `~P` and `~C` mean entry to the most-derived
destructor body. Child deletion belongs to base cleanup, so deleting P logs
`~P ~C`, whereas restart flag 2 deletes C before invoking P and logs `~C P`.
Rows specify survival, final signals and immediate child count as well as the
trace. These are authored scalar/string expectations, not a duplicate runtime
or a call to the implementation under test.

For the lower nibble 0 through 15, ordinary Exec is selected only by zero.
Odd values consume kill before pause/restart and destroy the subtree. Even
values containing 2 delete current children, run the node once, clear 2 and
never recurse in that branch. Other even nonzero values skip the subtree.
With high source flag 0x20 present, kill clears 1 but does not delete; it does
not fall through to ordinary Exec. Flag 2 can still execute its special branch.
The native ownership teardown guard must remain distinct from this source
signal, so authored testing of that branch does not recreate the source's
infinite destructor loop.

All five child passes have the preorder `A A1 A1a A2 B B1 C` and exclude the
starting parent's callback. Only Disp/TDisp skip a 0x10 node and its subtree;
PDisp/Imm do not. Exec reads next before callbacks; the other four read it
after callbacks and recursion. Appending at the old tail is therefore invisible
to that Exec pass but visible to a display pass. Appending before the old tail
can become visible when the previous tail's next is prefetched later. Appending
a child during ordinary Exec is visible to the immediately following child
traversal. Restart-branch appended children wait for a later pass.

The eleven roots are ordered SU, 00 through 07, PARTICLE, TIMESTOP. Reset deletes
children of PARTICLE, 07 down through 00, retaining SU/TIMESTOP children and root
signals/remembered mask state. Shutdown removes roots in forward creation order.
Pause XORs 8 only on 02 through 07 and PARTICLE; Continue clears those same bits.

Mask wrapper tests must preserve trigger dependence: unchanged triggers do not
repair manually changed flags. Disp/TDisp/PDisp share one remembered display
trigger. Imm remembers its own trigger, applies the current display mask, and
its traversal ignores the display flag it just updated. Every root-mask bit is
covered independently.

Literal legacy KillChild marks only the repeated first-child branch. A tree
with sibling groups proves this distinction; an all-visit budget bounds the
repetition without replacing it with an all-descendant operation.

## Native boundary checks

The test-only service adapter forwards successful allocations and frees to
`MakeHostServices()` and records each actual storage lifetime. It injects
allocation failures explicitly and supplies deterministic clock samples only
for tests. Production services and their platform tests are separate. Native
objects are constructed normally; callbacks and derived destructors use actual
C++ virtual dispatch.

Acceptance requires fail-atomic root initialization and spawn/constructor
failure, checked root/child ownership and unlinking, invalid/stale/foreign
handles including reinitialization epochs, source-alive ancestor kill queries,
callback mutation visibility, rejection of immediate teardown and public
reentry during dispatch, bounded work/nested-depth faults, atomic node/structural-depth rejection, exception cleanup,
and restored dispatch/nesting guards. Configuration depth is capped at256; a
maximal admitted chain must dispatch and tear down with balanced real storage.
Shutdown must still release every real
allocation after a fault.

Immediate teardown, public Run/RunChildren reentry and topology transfer are
outside the supported callback operations. Callback LegacyKillChild is an
explicitly admitted source flag mutation: it invokes no callbacks, changes no
links, shares the existing work/depth budget and does not reset TaskNest or
timing. Tests cover same-pass kill consumption and nested budget exhaustion.
No reparent method is fabricated for a source operation that does not exist.

## Evidence boundary

These are authored well-formed native object tests of the available Task
component and its deliberate host safety adaptations. They do not execute
original enemy/player classes, the action loop, SET activation, GameCube ABI,
original heap/timer services, rendering, gameplay or retail timing. A passing
source-derived trace does not establish retail runtime parity.

## Verified execution on 22 November 2026

The final independent suite passed **2,192 checks with zero failures in each
of Win32 Release and Debug** against the staged native runtime and production
platform service. MSVC 19.44.35230.0 (v143, tool directory 14.44.35207) and Windows
SDK 10.0.26100.0 compiled the tests and runtime with
`/W4 /WX /permissive- /fp:precise /utf-8`. The actual compiler was confirmed by
the build's compiler metadata and CL input log; the newer CMake/MSBuild program
location does not change that compiler identity. Debug and Release use their
respective matching native CRT runtimes.

The executables were linked with `/OPT:NOREF` and map generation. Both maps
resolve QueryPerformanceCounter/QueryPerformanceFrequency to Kernel32 and
aligned allocation/free to the real Release UCRT or Debug UCRT. The reviewed
maps contain no original OSGetTime, THeapCtrl, CodeWarrior TObject vtable or
PADControlMotor implementation. There is no SDK archive, GameCube object,
asset reader or fabricated platform-service definition in this test link.

The final coverage includes the literal 32-row source flag table; distinct
virtual callbacks for all five passes; exact preorder/nesting and all root mask
bits; shared/unchanged triggers and Imm's display-mask quirk; XOR pause; Reset
retention/order; forward teardown of all eleven root subtrees with each root
identity cleared after its cleanup; immediate counts and intrusive head/middle/
tail/singleton unlink; complete derived destructor ordering; a genuine nonzero
TaskObject base offset in a multiple-inheritance allocation; source-alive while
the native object is being destroyed; stale generation/epoch and foreign
handles; callback append/kill/restart visibility; public reentry restrictions;
and admitted callback legacy mutation with shared budgets.

Every initialization service-allocation position is failed individually, then
retried. Allocation, complete derived-construction, node-limit and structural-
depth spawn failures publish no partial child. Callback exceptions and invalid
begin/end clock samples fault cleanly. Work exhaustion is exercised during
ordinary traversal, continuously appended display siblings, standalone/nested
legacy repetition and destruction preflight. The preflight case proves no
partial derived destructor starts when its subtree cannot fit the remaining
budget. Shutdown still releases every native allocation exactly once after
each fault. A configuration with depth 257 is rejected; a real chain of 254
authored nodes below a root reaches the supported depth 256, including the
empty leaf traversal, and completes native recursive teardown in both builds.
Nested legacy work independently exercises the depth-fault path. No passing
sanitizer result is asserted.

The isolated local probe is
`C:\Users\dinar\Documents\Codex\task-runtime-tests-probe\build18`.
Its `Release/task_runtime_tests.exe` and `Debug/task_runtime_tests.exe` each
printed `Native authored Task runtime: 2192 checks, 0 failures`. Executables,
map files and intermediate build logs stay outside commits. Only the authored
three test files and these durable notes are staged for integration.

Final tested implementation SHA-256 pins:

| File | SHA-256 |
| --- | --- |
| `host/include/port/task_runtime.hpp` | `e4820382ae9fa917c99e5a09ab7ed62875a40d7aca61a3dcf158d1462db54494` |
| `host/src/task_runtime.cpp` | `5ba41902dedfa5ce7ea58ca47244b3aa63fa2de8f59b294847d89c93f36f330e` |
| `host/include/port/task_services.hpp` | `225eeb5a2b8c4cf38b1323dfe59ffe27f0ead3305abcd8c1c3146a29be985783` |
| `host/src/task_services.cpp` | `a270c11fe357542142ec094e174a413e9e0a9215850e7d82fd46accca6b6b4e9` |

This is isolated staged-component evidence. The main port's integration,
full CTest regression and diagnostic executable are separate acceptance gates.
Runtime work/depth guards bound the runtime's own traversal and admitted tree;
they cannot preempt arbitrary C++ code that blocks or loops inside a callback.

## Main integration and final review follow-up

The integrated suite adds 19 checks to the independently authored 2,192-check
baseline: **2,211 checks, zero failures** in main Win32 Release and Debug and an
isolated instrumented Win32 Release AddressSanitizer build. A production-delegating
service hook runs after actual CRT free during Reset and Shutdown. It proves
lifecycle reentry returns Busy and Root/Main queries expose only live handles,
including after root and sentinel destruction. A separate ending-Sample hook
performs bounded legacy flag mutation and exhausts the shared work budget; the
returned status/counters must describe that final fault instead of stale success.

All 37 main Release CTest groups pass after these corrections. All three new
component groups pass Debug and AddressSanitizer; CLI coverage is 456 checks per
configuration. The actual sanitizer PE imports x86 ASAN instrumentation. No
AddressSanitizer diagnostic occurred in those bounded runs. Logs, PE evidence,
source hashes and maps remain ignored under local/task-runtime-asan-* and
build/task-runtime-asan/. This does not claim arbitrary callback safety, retail
parity or full-game memory validation.

The preceding SHA table describes the independent staged baseline. Integrated
final source SHA-256 values are:

- `host/include/port/task_runtime.hpp`: `e4820382ae9fa917c99e5a09ab7ed62875a40d7aca61a3dcf158d1462db54494`.
- `host/src/task_runtime.cpp`: `d8949bc2d3ec253e4e92ea3059c1c1606bc9d868183746052017caa08c614a73`.
- `tests/task_runtime_tests.cpp`: `4f5bf02f62e99a3e94b8037f235a74f21ff719f2d613ce52a092e26fdffb8175`.
- `tests/task_runtime_test_services.hpp`: `8071bf04eda628f706524b642aceed942c4b934d388e7f97147ad194edc54004`.
