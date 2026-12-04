# Native SET-associated Sample2 runtime: source census and adaptation ledger

This is the historical 0.18 design ledger. The later generator and stage-session
integration completed gate 8; see `PROGRESS.md` for current gate status and
[STAGE_SPRINGS.md](STAGE_SPRINGS.md) for the first contact-driven stage object.

Source/design checkpoint: 22 November 2026, proposed milestone 0.18. Reference:
`Jovinull/sonicheroes`, GameCube `G9SE8P`, commit
`c1a87472d74ce6a82051d9340e4c4f1e32276c53`.

This design joins the bounded SET reader, the existing communication rebuild
and the native Task runtime with the available `TObjSetObj` lifecycle/range
methods and `TObjSample2` constructor, Exec and destructor. Its intended path is
parse -> explicit factory selection -> native task publication -> source-adapted
Exec -> deferred task kill -> SET cleanup -> communication query. It is not an
automatic SET generator, a running stage, an interactive stage object, a
GameCube ABI implementation or retail runtime parity. Gate 8 remains incomplete.

This ledger records source observations and accepted host design. It is not a
test report: no build, execution, original compiler comparison, objdiff or
retail game run was performed for this documentation task. Integration must
record its own actual build/test results. Contributor-written reference source
is MIT, copyright 2026 Jovinull; preserve the upstream license and the port's
narrow attribution notice when this component is integrated.

Evidence labels: **VERIFIED** means directly read source/configuration;
**CORROBORATED** means consistent upstream evidence, not newly reproduced;
**AUTHORED** means an explicit Windows policy; **UNKNOWN** means unavailable
source or evidence. `SET_RUNTIME_SOURCES.json` pins the actual supporting files
with raw-byte and UTF-8/LF SHA-256 hashes. Reading `.git/HEAD` and its main ref
confirmed the stated commit identifier; that alone does not prove a clean tree.

## Complete available SET base census

The nine emitted surviving functions are all in `upstream/src/game/setObj.cpp`.
Addresses and sizes are configuration identifiers, not native function addresses.

| Original method | Source lines | G9SE8P address / bytes | Native disposition |
| --- | --- | --- | --- |
| `EditOnChange(SETDATA_PARAM*)` | 38 | `8005B8B8 / 4` | Preserve complete empty operation. |
| `CheckMustKill()` | 39..42 | `8005B8BC / 28` | Test condition mask `4`; independent of task Signal and native ownership. |
| `OnEdit()` | 43..46 | `8005B8D8 / 8` | Preserve literal zero; no invented editor-state service. |
| `CheckRangeOutWithoutIgnorRangeFlag()` | 48..69 | `8005B8E0 / 272` | Inclusive squared-distance test with radius `100 * range`; no `0x400` bypass. Native API corrects only the spelling to `WithoutIgnoreRangeFlag`. |
| `CheckRangeOut()` | 70..93 | `8005B9F0 / 304` | Preserve `0x400` early success and radius `100 * (range + 1)`. |
| `setobjCheckRangeOut2(pos, range2)` | 94..106 | `8005BB20 / 228` | Use the supplied squared threshold directly; team order and short-circuit behavior stay literal. |
| `SetEnd()` | 131..140 | `8005BC04 / 312` | Clear membership, apply guarded cleanup, free remaining work, rebuild the affected ID; does not request task kill. |
| `~TObjSetObj()` | 150..153 | `8005BD3C / 304` | Apply guarded `SetDestroy`; no automatic communication rebuild. |
| `TObjSetObj()` | 154..157 | `8005BE6C / 88` | Native construction prepares a binding; source SetInit effects commit after successful task publication. |

The two lifecycle helpers have complete inline source; they are not missing
function bodies:

| Inline helper | Source lines | Literal behavior |
| --- | --- | --- |
| `SetDestroy()` | 108..130 | Runs only when generator and SET-buffer guards are both present; clears masks `2` and `4`, clears source association, applies work/disposal-mode rules below. |
| `SetInit()` | 141..149 | With both guards present, selects the current record, sets mask `2`, clears mask `4`, stores the `TObjSetObj` base identity in `objPointer`. |

`include/game/setObj.h:36..41` supplies the three complete condition-bit inline
operations. `setObj.cpp:11` supplies the complete leader-member lookup. There
are nine emitted functions plus two inline lifecycle helpers, not eleven
independent emitted functions or a reconstructed generator. Upstream
`docs/setobj-unit-evidence.md` reports original layout and matching evidence;
this task did not reproduce its build claims.

## Sample2 and dependency census

| Available source / symbol | Source basis | Configuration / admission |
| --- | --- | --- |
| `rel/sample2_object.cpp::sample2Disp` | line 126, complete empty body | stage01D `.text 0x564`, size 4; retain empty Disp. |
| `sample2Exec` | 128..146 | stage01D `0x568`, size `0xb0`; preserve range-before-kill short circuit, then OnEdit, then rotation/subtraction. |
| `sample2Dtor` | 148..160 | stage01D `0x618`, size `0x8c`; native SET-base cleanup precedes native Task-base child deletion/unlink and the runtime's paired free. |
| `sample2Ctor` | 162..178 | stage01D `0x6a4`, size `0x9c`; copy SET position and all integer angles. |
| `rel/sample2_create.cpp::TObjSample2(parent)` | 35..43 | Inline C++ form of the same constructor; coherent native class replaces the conflicting target-local views. |
| `sample2Create` | `sample2_create.cpp:49..52` | stage01D `0x740`, size `0xc4`; native factory uses actual `TaskRuntime::Spawn`. |
| `sample2Register` | `sample2_register.cpp:40..66` | stage01D `0x804`, size `0x88`; source registers the factory with no resource hooks/schema. Reference evidence, not an automatic dispatcher. |
| `sample2CtorEntry` | `sample2_register.cpp:68` | `.ctors` pointer to registration, not a missing hand-written function; native factory selection is explicit. |
| `PlayerMaster::GetPlayerPositionHistory` | `game/GetPlayerPositionHistory__12PlayerMasterFiUc.cpp:6..12` | `8003E394`, size `0x28`; retain unsigned-byte history-index wrap over owned storage. |
| `Distance2P2P` | `game/misc.cpp:719..730` | `800D71DC`, size `0x3c`; adapt the available scalar body and its arithmetic order. |
| `SubVectorReturnToVector` | `game/misc.cpp:760..765` | `800D72C0`, size `0x34`; adapt componentwise subtraction. |
| `TObjSetGen::RebuildCommunicateIdList` | `game/RebuildCommunicateIdList__10TObjSetGenFUc.cpp:29` | `80059434`, size `0xf8`; reuse the existing complete unchanged-source host kernel and checked value snapshots. |
| `TObject` allocation, native callbacks and lifetime | `game/Task.cpp`; existing `host/include/port/task_runtime.hpp` and `host/src/task_runtime.cpp` | Reuse milestone 0.17's actual native runtime, allocator and host clock; do not reintroduce target class layouts. |

**VERIFIED:** `configure.py:905` classifies `setObj.cpp` as Matching;
`:1467/:3012` classify history lookup/communication rebuilding as Matching;
the selected Sample2 object/create/register entries are Matching. These are
upstream classifications. **VERIFIED:** `configure.py:1269` classifies the
entire `game/misc.cpp` unit as **NonMatching**. Its two selected scalar source
bodies exist; their use does not establish a completed/matching misc unit.
No native helper is described as unchanged-source execution or a newly proven
GameCube match. Stage01D symbols/splits provide the concrete Sample2 census;
stage13D moves the data/vtable addresses. Source/config evidence excludes the
different stage40D revision from this shared fragment claim.

## Native API and ownership boundary

The API contract is `host/include/port/set_runtime.hpp` in the staging tree.
`StageSetRuntime` is a single-thread facade over shared owned `detail::State`.
Each `Sample2Task` retains that State, not the facade and not a borrowed
`TaskRuntime*`. Destroying the facade before the tasks is supported. Last-state
destruction owns final cleanup of any retained work. The task runtime still
owns each actual task allocation and destruction; the SET context never
deletes a task pointer directly and does not own a task runtime through State.

**AUTHORED:** stable slot/generation identity and an independent native
reservation/lease prevent duplicate factory publication and stale cleanup.
The source `objPointer` is a SET-base identity, not the complete task address.
Public snapshots expose handles/values and logical association state, never a
native pointer. Condition masks `1/2/4/0x10` are source state, not proof of a
valid native lease. Clearing source association or condition mask `2` cannot
release an existing task's native lease.

The staged `host/src/set_runtime.cpp` was read against this contract. This was
a source-contract/lifetime review, not a new runtime verification. It uses an
acyclic ownership chain: task -> Binding -> State, with only a nonowning lease
pointer from each State record back to Binding. Native generation identities
may be consumed by failed Spawn attempts; rollback preserves the prior source
flags, work, association, published binding generation and public revision,
not reuse of an unpublished native identity.

The two `SourceGuards` booleans model the literal availability tests separately
from real memory ownership. They are not fabricated generator or buffer
pointers and do not implement missing original services. Factory creation
requires both available. Disabling either guard does not invalidate State or
its owned record. Source destructor cleanup is then skipped, so source flags
and logical association remain unchanged; native ownership/lease must still
clear. If a source association remains after actual task destruction, report a
stale logical identity without retaining/dereferencing the destroyed pointer.

## Serialization and explicit factory transaction

Retain all 2,048 original 48-byte slot records and four big-endian condition
words. The reader's nonzero list/type test is `serialized_present`, not runtime
eligibility. Sample2 has no parameter schema and does not consume a misc
pointer. Preserve its misc index/bytes without inventing a settings type.
An explicitly selected zero/zero list/type slot is permitted when runtime
condition mask `1` is set and its consumed placement is finite. Decode and
validate that placement at selection; unselected opaque slots need not contain
finite float encodings. No serialized bytes are overlaid as native C++ objects.

`CreateSample2` requires source condition mask `1`; it does not set that bit or
infer a factory from `0xfffe`, list/type bytes or model names. Source activation
and central factory policy remain missing. `SetConditionBits` is an explicit
host state operation, not execution of that missing loader.

The transaction is:

1. Validate thread/context guards, selected slot, eligibility, source guards,
   finite consumed placement, generation/revision capacity and absence of a
   native live/reserved lease. Reserve the slot without changing prior source
   conditions, work or association.
2. Call `TaskRuntime::Spawn<Sample2Task>` with shared State and the reserved
   binding. The constructor copies the selected placement and prepares native
   state. It cannot use `TaskObject::Runtime()/Handle()` before publication.
3. Constructor failure or failed `Publish` destroys only pending native state
   and releases the reservation. No source `SetDestroy`, work free, source flag
   clearing or association replacement is permitted on this path.
4. After successful Spawn, commit non-allocating source SetInit effects: mask
   `2` set, mask `4` clear, SET-base association installed, native handle/lease
   installed. The commit must have no remaining failure point. This ordering
   deliberately differs from the original constructor's global SetInit call.

This is an explicit Windows construction/publication policy, not reconstructed
original constructor-failure behavior. Constructor and publication failure
coverage belongs in test fixtures or test-only allocation controls, not a
production runtime API that invents gameplay constructor failures. A test-only
global scalar-new budget is authorized for the isolated native test process;
it must preserve real allocation/deallocation and stay out of shipped runtime
sources. Publication-allocation fault injection is required in addition to
native task allocation failure. A generic task constructor-exception baseline
does not prove that the concrete Sample2 constructor threw or that a pending
SET binding was unwound through that exact path; report those cases separately.

## Range/history inputs and arithmetic

`RangeInputs` owns eight players' 256 positions, all eight unsigned-byte heads,
two three-member teams and their leader indices, multiplayer state, and the
Sample2 subtraction reference position. These are labelled input snapshots;
they do not establish player movement, a game mode singleton or original
global memory. Publication validates every owned history/reference position as
finite. Each active team's leader must be below three and its selected member
below eight; the second team is ignored when multiplayer is false. Callbacks
read the owned snapshot without invoking arbitrary providers. History lookup
uses `uint8_t(head[player] - offset)`, modulo 256.

Preserve first-team-before-second-team access and inclusive `<=` comparisons.
The second team is consulted only after the first fails and multiplayer is
true. Preserve float subtraction and squared-distance expression order
`z*z + (x*x + y*y)`; do not insert a square root or substitute another norm.
The standard range byte is promoted before `+1`, so `255` becomes a radius of
25,600 rather than wrapping to zero. A finite supplied negative `range_squared`
remains a direct threshold comparison in `CheckRangeOut2`; nonfinite arguments
are outside the checked host input contract. Finite operands may produce
infinity through IEEE float overflow: an infinite squared distance is outside
a finite range, and the observed discarded subtraction may contain infinity.
Do not reject those source outcomes merely because the inputs were finite.
Native compiler floating-point behavior is not claimed to reproduce all
PowerPC rounding/exception behavior. Query `CheckRangeOut` honors `0x400`
before consuming/validating an otherwise opaque selected placement. Factory
creation always consumes a finite placement because the constructor reads it.

`OnEdit` remains zero and `EditOnChange` remains empty. Their presence does not
authorize a fabricated editor mode. Sample2's position-copy branch exists in
the source but is unreachable through this recovered OnEdit implementation.

## Exact cleanup and work rules

| Operation / guards | Required source effects |
| --- | --- |
| `SetDestroy`, both guards available | Clear condition masks `2/4`, clear source association. If `0x10` was set, clear it and free/null work. If destruction mode is exactly `1`, clear `1/0x10` and free/null any remaining work. Other mode values do not take this branch. |
| `SetDestroy`, either guard unavailable | Skip all those source effects. Native destructor still clears its lease and records any stale logical association. |
| `SetEnd`, generator available, both guards available | Clear `1`, perform SetDestroy, unconditionally free/null remaining work, rebuild the record's communication ID. Native task/lease survives. |
| `SetEnd`, generator available, buffer unavailable | Clear `1`; SetDestroy is skipped, so `2/4/0x10` and source association can remain; free/null remaining work and rebuild the ID. Lease survives. |
| `SetEnd`, generator unavailable | Checked host rejection before changes: the original final generator call has no safe implementation in this state. |

The checked native SetEnd API requires a live lease as an authored ownership
precondition, permits repeated calls and never implicitly sets task Signal
kill. A later source-adapted callback remains
eligible to run until the task runtime consumes an actual kill request or the
owner destroys it. Ordinary source destructor cleanup does not rebuild links.

Original work is bounded, owned scalar raw `::operator new/delete` storage.
No borrowed pointer, custom deleter, `new[]`, task allocator or nontrivial
typed destructor is admitted. Host Write/Clear operations require no live or
reserved lease and publish only complete copies; reads return independent byte
values. Last-state destruction frees retained raw work as explicit host
container cleanup, irrespective of source guards. It is not an extra original
SetDestroy mode. Work counts and byte quotas describe native ownership.

## Communication and Sample2 callback behavior

Communication membership uses only condition mask `1` and communication ID,
including unbound records. SetInit's `2/4` changes do not imply list changes.
Mode-1 destruction can clear membership without a source rebuild; mark the ID
dirty. Any explicit membership change also invalidates its cached state. No
stale chain is exposed as current. `RebuildCommunication` copies authoritative
flags/IDs into the existing `set_communication::Rebuild` input; its unchanged
original kernel runs over its real private native arena and returns validated
slot-valued links. No temporary arena pointer becomes a live SET pointer.

SetEnd changes/free occur before the allocating communication result. If that
rebuild fails, report `state_committed=true`, failure and a dirty ID; do not
claim rollback or resurrect freed work. A later explicit successful rebuild
can obtain current membership. Fallible public mutators check revision
exhaustion before changes. Unavoidable native destruction still releases its
ownership and source work safely if the revision cannot advance, then records
`RevisionExhausted`; this is controlled teardown, not failure atomicity or
recovery of the exhausted revision. Fault/dirty metadata must not conceal
committed state. Sample2's callback counters/angles are diagnostic task values,
not communication membership revisions.

Sample2's Exec first checks range, then condition mask `4` if needed. Either
raises task Signal mask `1` through the real runtime's `RequestKill`; the next
applicable Task Exec traversal consumes it according to existing source task
ordering. It is not immediate deletion or a new frame-end destruction queue.
Otherwise the recovered OnEdit is zero, so increment the Y angle by `0x38e`
using explicit modulo-2^32 arithmetic, then perform componentwise reference
minus SET-position subtraction. The source discards that local result; exposing
`observed_discarded_delta` and `exec_calls` is host diagnostic instrumentation.
Sample2's Disp is genuinely empty; no missing renderer is hidden by a stub.

## Execution envelope and acceptance still required

Use one owner thread. Same-context public operation/callback reentry is rejected
by owned guards. No arbitrary external callbacks/deleters run inside this
boundary. There is no global TaskRuntime busy query; unrelated task dispatch
is not claimed to be detected. Actual Spawn/RequestKill results are checked.
Context snapshots own values and never extend borrowed input lifetime.

Required integration evidence includes Win32 Debug and Release strict builds,
real scalar work and task allocation/free, real task dispatch, retained link
maps, exact source pins, no GameCube vtable/deleting-destructor/allocator/service
success substitutes, and the following independent expected behaviors:

- Authored sparse/zero-list-type parsed slots, input lifetime independence,
  explicit eligibility, multiple contexts and duplicate native lease rejection.
- All source flag/guard/destruction-mode work combinations; retained work on
  ordinary destruction, scalar disposal once, facade-before-task destruction,
  native lease versus cleared/stale source association, repeated SetEnd and
  its generator/buffer preconditions.
- Allocation, constructor and post-constructor Publish failure with exact
  pre-state preservation; successful commit; revision/generation exhaustion;
  work limits and current ownership accounting.
- History wrap, leader/member validation, single/multiplayer range order,
  inclusive boundaries, range byte 0/255, `0x400`, the no-bypass helper, direct
  finite-negative threshold and floating operation order.
- Actual source-adapted Sample2 callback snapshots, 32-bit angle wrap, literal
  OnEdit/empty edit/Disp, deferred kill consumption and cleanup ordering.
- Communication membership while unbound, source End versus ordinary destroy,
  dirty IDs on membership changes, committed End failure and later recovery,
  no pointer escape and clean controlled Task shutdown.

The central loader/factory source remains **UNKNOWN/unavailable** for
`fn_80058FDC`, `fn_800595BC`, `fn_80059D90`, `fn_8005A298`, `fn_8005A5EC`,
`fn_8005A960`, `fn_8005ACF0`, `fn_8005AFBC` and `fn_8005B5B8`. Their declarations
or symbol entries do not supply implementations. This slice does not fill
them in, infer stage activation, install original models, animate characters,
run player physics or establish playable gameplay. Main repository progress
and actual verification results are integration-owner work, not claims made
by these staged documents.

## Integrated checkpoint 0.18 evidence

The main port integrates this semantic component and the explicit console driver.
All 39 Release CTest groups pass. The new runtime/CLI groups pass main Debug and
instrumented Win32 Release AddressSanitizer with allocation-mismatch checks.
Independent runtime counts are 3,357 Release/ASAN and 3,264 Debug; CLI 1,135 each.
See SET_RUNTIME_VERIFICATION_NOTES.md and SET_RUNTIME_DIAGNOSTIC.md for exact
commands, real failure paths, toolchain limits and actual-data diagnostic scope.
The preceding census/design observations remain historical source evidence;
this follow-up records completed native integration rather than retail parity.
All 39 source-manifest entries, including 26 upstream files, were rehashed against
the pinned clean reference. Gate 8 is still unfinished; explicit Sample2 selection
is not automatic original stage loading. Original assets and co-op remain local
and separate.
