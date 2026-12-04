# Native Task semantic port: adaptation ledger

This component adapts the contributor-written `src/game/Task.cpp` from
Jovinull/sonicheroes, commit `c1a87472d74ce6a82051d9340e4c4f1e32276c53`, for
native Win32 execution. Contributor source is MIT, copyright 2026 Jovinull.
Retain the port's upstream license and narrow attribution notice when
integrating this component. This is not a GameCube ABI object implementation,
original allocator, gameplay loop, retail clock, SET factory or playable game.

The read-only audit at `TASK_RUNTIME_READINESS.md`
contains the 34-function body census, exact source line references and concrete
call-site evidence. Its `TASK_RUNTIME_SOURCES.json` pins all supporting sources.
Task.cpp's normalized SHA-256 is
`3cef6b7f7a5e4e67877b14037258679473d41f5563d1f345f929764fb648e505`;
its raw Windows-file SHA-256 is
`2e62afa1e5f65ae0ba64de70936dd7a1086f97a9f281893b86e2a30279779e5c`.
No original source or asset is vendored by this component.

## Source behavior retained

- Eleven roots in order: SU, 00, 01, 02, 03, 04, 05, 06, 07, PARTICLE,
  TIMESTOP. The main sentinel and roots count as twelve live objects.
- Private intrusive sibling lists retain the first child's previous pointer
  as the tail, singleton previous-self, and null last-next. Constructors append.
- Five independent preorder passes. Exec prefetches next; other passes read
  next after callbacks and recursion. Disp/TDisp skip bit-0x10 subtrees;
  PDisp/ImmAftSetRaster do not. No generic traversal erases those differences.
- Exec's low-nibble branch is literal: kill is consumed before pause/freeze;
  bit 0x20 suppresses that deletion; bit 2 deletes children and executes once
  without normal recursion; there is no ordinary fallthrough from that branch.
  Callback-set kill/sleep/freeze flags do not cancel already-selected ordinary
  recursion. High bits alone do not select the special branch.
- Masks update root signals only when their trigger changes. The three display
  wrappers share the remembered display mask. Imm's separate trigger applies
  the display mask. Pause XORs bit 8 on roots 02..07 and PARTICLE; Continue clears it.
- Reset deletes children of PARTICLE, 07..00 in that reverse order and retains
  SU/TIMESTOP children, roots, root signals and remembered masks.
- Shutdown destroys roots in initialization order. Each root handle remains
  registered during its derived cleanup, then is invalidated by base cleanup.
  Root/Main identities clear after destruction, before external Free; the native
  destruction guard remains active through that service call.
- Derived destructors execute before base child deletion; child-first unlink
  and live-object decrement occur in the base destructor before storage free.
- SourceAlive is a valid-handle check followed by the source ancestor kill-bit
  query. It does not reinterpret sleep, freeze or source bit 0x20 as dead.
- LegacyKillChild literally loops over sibling count while marking/repeating
  only the first child and that child's first-child chain. It is deliberately
  not corrected into an all-descendant operation.
- A callback may call LegacyKillChild as bounded flag mutation. It shares the
  active operation's work/depth limits without resetting counters, sampling
  the clock or changing TaskNest. Ordinary Exec recursion can consume the newly
  marked first-child branch in the same pass. Remaining siblings stay unmarked.
- The seven base virtual callbacks are real native empty methods. The source
  Debug wrapper's two complete empty callee bodies and Error's complete empty
  callee have no observable service effect; no SDK/logging service is invented.
  Debug, Render and ErrorMessage are not added to the five tree passes.

## Necessary platform/ABI and explicit safety changes

1. Native constructors and compiler-generated virtual dispatch replace the raw
   CodeWarrior vptr at 0x18, target vtable arrays and deleting-destructor flags.
   No native size, vptr offset or pointer overlay is asserted to equal 0x28.
   Native `std::size_t`, owned strings and typed links replace target casts.
2. Real paired allocation is supplied by Services/MakeHostServices through the
   installed CRT. Nodes require at most 16-byte alignment. The allocation's
   actual beginning is stored separately from the TaskObject subobject so
   native multiple inheritance does not free an adjusted base pointer.
3. allocated_native_bytes counts live native task object storage. It excludes
   CRT metadata, registry capacity, strings, snapshots and caller-owned task
   resources. It is not original arena usage or fragmentation accounting.
4. Real QPC samples and exact host microseconds replace PowerPC OSGetTime,
   absolute clock memory, 32-bit arithmetic wrap and 16-bit profiling overlays.
   RunResult carries availability; invalid timing faults a previously successful
   operation. No frame pacing or original profiling-unit equivalence is claimed.
5. Runtime ownership is explicit and single-threaded. Initialize/Shutdown are
   idempotent; reinitialization uses a new epoch. There is no global constructor,
   static teardown order or successful dummy heap. Generation/runtime/epoch
   handles reject stale and foreign references before dereference.
6. Nodes are fully constructed before publication. Construction failure or
   allocation failure leaves the parent unchanged. Constructors cannot mutate,
   dispatch or shut down the owning runtime. Handle()/Runtime() become usable
   after publication; a detached object's Runtime() throws a logic error.
7. During callbacks, append-only Spawn and signal mutation are supported with
   original pass visibility. Immediate DestroySubtree/Reset/Shutdown and public
   Run/RunChildren are rejected. Reparent/topology transfer has no public API.
   Spawn directly under Main is rejected: only the fixed eleven roots may
   occupy its mask-indexed child list. This narrows source TObject(parent),
   which did not protect that list. Main and roots cannot be killed, directly destroyed or reached through a
   main-sentinel legacy kill; RootId identities remain stable while initialized.
8. Native destroying state is separate from literal source signal 0x20. Tests
   may seed source 0x20 and exercise suppressed-kill branches. Base cleanup sets
   it, but replaces the original infinite-loop guard with controlled ownership.
   Destructors may RequestKill on other live tasks, including during faulted
   shutdown, but cannot spawn, dispatch or change links. Destructors must not throw.
9. Callback exceptions fault the runtime. Scope guards restore dispatch and
   traversal depth; no rollback of completed callback side effects is claimed.
   Shutdown remains available for controlled cleanup after a fault.
10. Configured depth is restricted to 2..256; larger values fail initialization.
    This fixed native stack policy prevents an arbitrarily large caller limit
    from admitting an unsafe recursive destructor chain. Structural depth is checked atomically before Spawn, protecting teardown
    recursion as well as dispatch. Runtime-controlled traversal also checks
    depth/work. This makes ordinary dispatch depth exhaustion unreachable from
    a valid admitted tree; nested legacy work can still exhaust combined depth.
    Node/spawn-depth failure is a visible operation error, not a partial node.
11. Root initialization failure rolls back completed roots and sentinel. A
    subsequent Initialize may retry with a new epoch. Newly initialized mask
    state is zero; source repeat-initialize's unchecked leaked state is not kept.

## Work accounting and fault boundaries

max_work bounds runtime-controlled traversal, not arbitrary user C++ inside a
callback. A blocking or infinite callback cannot be preempted by this library;
callers must obey the callback contract. The library is single-threaded and
does not make concurrent raw C++ access or deleting task/runtime pointers safe.

One work unit is charged for each entered child traversal, including an empty
one, each sibling iteration, each root-mask visit, each entered legacy call and
each legacy loop iteration. Repeated first-child legacy work is charged every
time, not just per unique node. Public LegacyKillChild outside a pass starts a
new bounded operation; inside a pass it consumes that operation's remaining
budget and reports its work delta. It does not claim a separate timing sample.

Before dispatch destroys a subtree, a bounded preflight visits its nodes and
reserves one additional work unit per node for actual base destruction. If the
budget cannot cover the subtree, it stays alive and the runtime faults. Once a
C++ destructor starts, its entire owned subtree is destroyed; cleanup is never
interrupted midway by a work limit. Bit-2 child deletion can have completed
earlier sibling subtrees before a later subtree exceeds the budget, leaving a
valid owned remainder for shutdown. No callbacks run after the fault.

SourceAlive/ChildCount queries have their own bounded read traversal and report
WorkLimit instead of a partial successful answer. Inspect/Snapshot are value
diagnostics over the bounded owned registry; snapshots may allocate and are not
charged as scheduler traversal. Standard allocation exceptions from diagnostic
snapshots propagate to the caller and fault the runtime if thrown by a callback.
Idle explicit destruction/Reset/Shutdown use the already bounded owned tree and
must complete cleanup even when scheduler work is exhausted.

Literal source flag 0x20 is not writable native lifetime state. A valid
SourceAlive query during a derived destructor can still report the source's
true kill-bit result; native destroying status is separately observable in a
snapshot. Freed handles are invalid, never a SourceAlive memory probe.

## Current build/test boundary

The staging CMake project links the authored native runtime and the sibling
authored platform service to genuine CRT/Kernel32 only. It requires Windows,
MSVC and Win32, uses strict warnings, and links its smoke executable with
OPT:NOREF. The smoke is implementation-owned preliminary validation; the
independently authored official suite is staged by another worker and covers
source-derived traces, all 32 low-nibble/0x20 cases, mutation, masks, lifecycle,
limits and actual host allocation/timing.

Integration into the separate port, source pin checks, notices, final Debug and
Release official test results, executable/map evidence and release wording
remain the parent task's responsibility. No test result is asserted by this
ledger until the corresponding command has actually completed.

## Integrated checkpoint 0.17

The main port now compiles this native runtime and its real platform services.
All 37 Release CTest groups pass; all three task groups pass Debug and a Win32
Release AddressSanitizer build. The final official task suite passes 2,211 checks
per configuration and the production CLI passes 456. See TASK_RUNTIME_TESTS.md,
TASK_SERVICES.md, TASK_DIAGNOSTIC.md and STATUS.md for exact evidence and limits.
No implementation-owned preliminary smoke result is used as acceptance evidence.

Review strengthened the external Free boundary: native teardown stays guarded
through the real free and Root/Main never dereference ended object storage in
a post-free hook. Ending counter samples precede the final result snapshot so
admitted service-side flag mutation cannot hide a new traversal fault.
