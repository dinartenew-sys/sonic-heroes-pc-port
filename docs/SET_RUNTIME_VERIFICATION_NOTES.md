# Independent native SET runtime verification

Executed 22 November 2026 against the staged native SET runtime and the real
0.17 native TaskRuntime/services, SET parser and communication rebuild sources.
This report concerns an explicit host activation component. It establishes
neither an automatic generator nor playable gameplay or retail parity.

## Frozen inputs and independent basis

Tests read the pinned upstream `setObj.cpp`, `sample2_object.cpp`,
`sample2_create.cpp`, `sample2_register.cpp`,
`GetPlayerPositionHistory__12PlayerMasterFiUc.cpp`, and selected scalar bodies
in `misc.cpp`. Root-owned `set_runtime_expected.hpp` contains literal flag and
angle expectations authored before the implementation. No error was found in
those literal expectations; this worker did not alter the header.

Raw fixtures are authored big-endian SET bytes. They traverse the production
parser, explicit Sample2 factory, actual native task construction/publication,
Exec dispatch, deferred kill consumption, native destructor/free, and original
communication rebuild over its private native arena. No assets or SDK service
definitions are fixtures.

SHA-256 hashes of the exact tested files:

| File | SHA-256 |
| --- | --- |
| `tests/set_runtime_tests.cpp` | `25fb252ae521f198fd429c1b0fd612681ff8c16350564b23ee2f24db805b38aa` |
| `tests/set_runtime_expected.hpp` | `f5721500cd1057e64a7f6428a824a31b6656cf9195be2df30a1474b917244067` |
| staged `host/include/port/set_runtime.hpp` | `999f418d66e4a2bf62c1ecaa5f479658d7e740f3408734c2dd9d02a773b81c6f` |
| staged `host/src/set_runtime.cpp` | `7fc56d65d0ab9ed25785153881b8ddce9fe7d5ac4434517fa0d058d09c5c03b3` |

## Executed results

| Win32 configuration | Result |
| --- | --- |
| Strict Release | 3,357 checks, zero failures |
| Strict Debug | 3,264 checks, zero failures |
| AddressSanitizer Release | 3,357 checks, zero failures; no sanitizer diagnostics |

All actual source targets used MSVC v143 19.44.35230, C++17, `/W4 /WX`,
`/permissive-`, `/fp:precise`, `/utf-8` and matching per-configuration CRTs.
The separate ASAN build instruments the actual task services/runtime, parser,
communication kernel, SET runtime and tests with `/fsanitize=address /Zi /MD`;
it uses no `/RTC` and links `/INCREMENTAL:NO`. Its execution sets
`ASAN_OPTIONS=alloc_dealloc_mismatch=1`. PE evidence confirms x86, the
`clang_rt.asan_dynamic-i386.dll` import and load/store report instrumentation.
Real `QueryPerformanceCounter`, `QueryPerformanceFrequency`, `_aligned_malloc`
and `_aligned_free` imports remain present.

Every successful task allocation/free and every timing sample in the counting
adapter delegates to production `MakeHostServices`. The only native-service
refusal is a test-controlled null allocation result. Successful scalar work
allocations use actual native scalar storage; work snapshots/limits and
lifetime cases execute, including facade-first and TaskRuntime-first cleanup.

The test executable additionally replaces scalar/array new and corresponding
unsized/sized deletes with paired real CRT malloc/free. Its thread-local
failure counter is enabled only inside bounded calls to `CreateSample2` and
`SetEnd`, and disabled before assertions or logging. This is test-only fault
injection, not a production allocator or a replacement console service.
Release and ASAN both actually observed:

- Post-constructor native publication allocation failure with one previously
  spawned ordinary task and two permitted C++ allocations in the scoped call.
  The real aligned task allocation succeeded and was then freed; flags, source
  association, original work, reservation and communication remained unchanged,
  and a subsequent factory call succeeded. Tests search bounded public
  publication histories/budgets rather than asserting a vector capacity or
  private allocation size.
- SetEnd communication allocation failure at a zero-allocation scoped budget.
  The result reported committed cleanup, cleared membership/source association,
  freed work, retained the living native task lease and marked the ID dirty.
  A later real rebuild recovered the ordered list and cleared its dirty flag.

Other checks include sparse slots 499/2047, condition1 with zero list/type,
opaque unrequested bytes, no implicit factory mapping, source literal flag
rows, modes 0/1/2/-1, separate source guards, retained work, duplicate/stale and
foreign identities, node/depth/parent/slot refusal, independent contexts,
wrong-thread and same-context reentry, owned inputs and communication values,
selected leaders/history wrap, range0/255, inclusive boundaries, both teams,
0x400 bypass, finite-negative caller squared radius, the source floating-point
association, IEEE overflow outcomes, literal OnEdit/empty edit/Disp, four
600-pass angle vectors and next-sweep destruction.

## Exact limitations

Debug executes normal production behavior and real native-service refusal,
node/depth/parent rollback and lifetime tests. Generic global-new sweeps are
excluded there: the installed MSVC Debug `basic_string` move constructor is
`noexcept` yet allocates a checked-iterator proxy (`xstring` lines1027-1029).
Injecting failure into that allocation terminates rather than reaching the
public failure handler. The diagnostic run reached that boundary at existing
task count0/budget3. This is not reported as successful Debug fault recovery.
No production TaskObject/STL redesign was made to hide that boundary.

The fixed Release Sample2 constructor has no exposed throwing callback or
allocation in its recovered class body. No invented constructor exception was
added, and no successful constructor-failure execution is claimed. Actual
post-constructor publication failure is executed separately as described
above. Revision/generation exhaustion also has no public state-setting seam
and was not forced. No whole-process leak-detector or retail claim follows
from these component ASAN runs.

## Local evidence and main integration

Ignored local logs are under `C:/Users/dinar/SonicHeroesPCPort/local/`:
`set-runtime-independent-{release,debug}-{build,tests}.log`,
`set-runtime-independent-asan-{configure,build,tests}.log`,
`set-runtime-independent-asan-imports.txt`,
`set-runtime-independent-asan-pe.txt`, and
`set-runtime-independent-source-hashes.txt`.

Retained test link maps are
`build/set-runtime-independent/set-runtime-{Debug,Release}.map` and
`build/set-runtime-independent-asan/set-runtime-Release.map`. The isolated
overlay project is an ignored diagnostic build file, not the main CMake input.
The test maps intentionally include the labelled test-only allocation injector;
the main production inspector map/import review must be performed separately.

Integration needs the frozen test CPP plus its root-owned expectation header;
a `set_runtime_tests` executable linked to the actual SET-runtime library and
its task/parser/communication dependencies; the normal strict compile settings;
and a `native_set_runtime_execution` CTest entry. Retain `/OPT:NOREF`,
`/INCREMENTAL:NO` and per-configuration test/production maps. Rebuild the copied
test target in both Win32 configurations, run the main suite and native CLI
tests, and instrument the integrated actual sources consistently for ASAN.
Source pins, NOTICE/adaptation updates and any status/checklist changes are
the main integration owner's responsibility. This worker did not modify the
main authored repository, upstream checkout, co-op project or installed game.

## Main repository integration follow-up

Final frozen tests were copied into the main port without changing source logic.
The integrated native runtime test reports 3,357/0 Release and 3,264/0 Debug. Both
new CTest groups pass in each configuration and instrumented Win32 Release ASAN
with ASAN_OPTIONS=alloc_dealloc_mismatch=1. The CLI harness passes 1,135 checks,
including default/one/1,024 ticks, actual flags/angles/leases/work/communication,
real QPC and output/input guards. The full main Release suite passes 39 groups.
Production NOREF maps retain native Sample2 constructor/Exec/Disp/destructor,
SET range/cleanup/factory methods and the original communication rebuild.
Original heap/vtable/GameCube service definitions are not linked into this
component. The real Kernel32 counter and CRT allocation pair remain in imports.

The integrated sanitizer output directory is build/task-runtime-asan/. Run its
executables with the installed x86 clang_rt.asan_dynamic-i386.dll directory on
the current process PATH. No sanitizer suppression or production source workaround was introduced.
