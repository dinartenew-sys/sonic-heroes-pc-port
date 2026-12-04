# Native Task/TObject runtime audit, version 2

Date: 22 November 2026. Reference: public reconstructed GameCube G9SE8P source,
`Jovinull/sonicheroes` commit `c1a87472d74ce6a82051d9340e4c4f1e32276c53`.
Target proposal: the separate Win32 Windows port at
`C:\Users\dinar\SonicHeroesPCPort`.

## Recommendation and claim boundary

**The next substantial runtime milestone should be a native Task/TObject tree,
with real allocation, explicit lifetime, the original callback-pass ordering,
and a bounded host diagnostic that exercises creation, execution, sleep,
kill requests, and destruction together.** This is a semantic port of the
available Task source. It is not an unchanged-source compilation and is not a
gameplay, retail-timing, GameCube ABI, or original-object-factory milestone.

The smallest useful boundary is the Task tree itself plus an explicit native
allocator and monotonic profiling service. Keep the original Memory allocator,
GameCube OS timer, complete action loop, SET factory, enemy classes and renderer
outside its link graph. Give the first diagnostic authored task subclasses and
label them as host diagnostics. This still advances the foundation needed to
run original classes: it establishes ownership, native virtual dispatch,
parent/child ordering, callback lifetime and teardown rather than another
isolated arithmetic helper.

Do not try to make the raw Task source runnable by supplying a CodeWarrior
vtable symbol, a successful fake heap, an invented OS clock, a dummy SDK, or an
ELF-to-COFF object patch. Constructor-based native objects and real host
services are necessary platform work. Preserve the branch ordering described
below, including surprising source behavior, unless a separately named host
policy deliberately changes it.

This report recommends scope and decisions; it implements no runtime feature.
The parent task is separately finishing the optional controller preview after
the already completed PADClamp/XInput and SET communication-index milestones.

## Evidence coverage and audit limits

Evidence labels used here:

- **VERIFIED**: observed directly in the local source or metadata during this audit.
- **CORROBORATED**: consistent with more than one source view or with upstream evidence notes.
- **PROPOSED**: authored Windows behavior or API, requiring implementation and tests.
- **UNKNOWN**: this source audit cannot decide the original runtime behavior or contract.

The port `AGENTS.md` and `docs/NEXT_RUNTIME_READINESS.md` were read first.
The upstream `AGENTS.md`, portability-readiness instructions, relevant project
documentation, complete 545-line `Task.cpp`, complete `Memory.cpp` and
`time.cpp`, relevant headers and concrete consumers were then reviewed.
`TASK_RUNTIME_SOURCES.json` records raw-byte and LF-normalized SHA-256 pins for 39
source/evidence files; it contains hashes and metadata, no copied source.

The upstream `.git/HEAD` points to `refs/heads/main`, whose file contains the
requested commit exactly. The Git process could not change into the upstream
directory (`Permission denied`), so this audit does **not** claim an independently
verified clean Git working tree. The source files read are pinned individually.
No Git operation, checkout, branch change, source edit, build, original-input
inspection, object normalizer, or gameplay execution was performed. The
upstream environment doctor was inspected but not executed: it reads original
input headers and its Git helper treats an unsuccessful empty status query as
clean, which would not establish a trustworthy result in this environment.

The existing readiness report's MSVC compile-only failure (`operator new`
parameter type, strict string literal conversion and CodeWarrior pragmas) is
**prior evidence**, not a new compile run in this audit. Upstream `Matching`
classifications and published exact-object claims are also reported as
upstream evidence, not newly reproduced GameCube build or runtime verification.

## The complete 34-function source census

**VERIFIED:** all 34 configured Task functions have source bodies or a normal
C++ generated-initializer basis. This is more than a symbol inventory.
`tools/fix_game_task_object.py:19..54` supplies the 34-entry emission order;
its rename table connects the member names to split symbols.
`config/G9SE8P/symbols.txt:4182..4215` independently supplies their contiguous
target range, `0x80016514..0x800189A4`.

All line references below are to `src/game/Task.cpp`. A macro-generated wrapper
is a complete body, not a missing implementation. The standalone static
initializer is generated from the ordinary global object's constructor; there
is no missing hand-authored function to recover there.

| # | Function / split address | Source basis | Native disposition |
| ---: | --- | --- | --- |
| 1 | `TMainTask::Reset`, `80016514` | 167..178 | Preserve selected-root deletion and order; idle only. |
| 2 | `PauseChild`, `800166E8` | 180..189 | Preserve XOR semantics; do not silently turn it into idempotent pause. |
| 3 | `ContinueChild`, `80016778` | 191..200 | Preserve clearing bit 8 on the selected roots. |
| 4 | `Debug`, `80016808` | 202..206 | Two complete empty debug functions exist in separate source; no SDK service needed. |
| 5 | `ImmAftSetRaster`, `8001682C` | 208..233 | Preserve mask/control flow; replace clock and raw field write explicitly. |
| 6 | `TDisp`, `80016910` | 208..230, 234 | Same, with its own pass ordering. |
| 7 | `PDisp`, `800169F4` | 208..230, 235 | Same; its traversal does not check display sleep. |
| 8 | `Disp`, `80016AD8` | 208..230, 236 | Same; preserve display sleep check. |
| 9 | `Exec`, `80016BBC` | 208..230, 237 | Preserve sleep-mask update and exec traversal; replace profiling service. |
| 10 | `Finalize`, `80016CA0` | 239..260 | Replace deleting-destructor ABI with explicit idempotent native shutdown. |
| 11 | `Initialize`, `80016E88` | 262..323 | Replace raw roots/vtable injection with construction and failure-atomic attachment. |
| 12 | `~TMainTask`, `8001766C` | 364..368, base destruction | Native RAII teardown; prevent duplicate heap teardown after explicit finalize. |
| 13 | `CheckAlive`, `80017800` | 370..379 | Preserve ancestor kill-bit query for a valid live node; not a pointer-validity probe. |
| 14 | `GetChildCount`, `80017830` | 381..390 | Preserve immediate-child count, not descendant count. |
| 15 | `Error(char*)`, `80017854` | 392..395 | Complete source no-op callee exists, but unify its conflicting declaration explicitly. |
| 16 | `ImmAftSetRasterChild`, `80017878` | 397..407 | Preserve preorder traversal, no sleep-bit test, post-callback next read. |
| 17 | `TDispChild`, `80017AEC` | 409..421 | Preserve preorder and bit `0x10` subtree skip. |
| 18 | `PDispChild`, `80017DF0` | 423..433 | Preserve unconditional preorder traversal and post-callback next read. |
| 19 | `DispChild`, `80018064` | 435..447 | Preserve preorder and bit `0x10` subtree skip. |
| 20 | `ExecChild`, `80018368` | 449..482 | Preserve exact low-nibble branch order and prefetch of next. |
| 21 | `KillChild`, `800184C8` | 491..499 | Literal source repeatedly targets the first-child branch; decision required, see below. |
| 22 | `DeleteChild`, `8001867C` | 325..329 | Preserve repeated deletion of current first child, subject to callback/teardown restrictions. |
| 23 | `~TObject`, `800186D0` | 336..362 | Preserve child-first unlink/count behavior on valid ownership; replace infinite-loop guard policy. |
| 24 | `TObject(parent)`, `80018818` | 501..527 | Preserve append and count semantics using real native construction. |
| 25 | static initializer, `800188AC` | inline `TMainTask()` 529..534 and global `MainTask` at 536 | Replace implicit process-wide construction with explicit per-runtime ownership. |
| 26 | `TObject::Exec`, `8001894C` | 538 | Complete intentional empty base callback. |
| 27 | `ImmAftSetRaster`, `80018950` | 543 | Complete intentional empty base callback. |
| 28 | `Debug`, `80018954` | 544 | Complete intentional empty base callback. |
| 29 | `Render`, `80018958` | 545 | Complete intentional empty base callback; not called by the five tree passes. |
| 30 | `operator delete`, `8001895C` | 331..334 | Replace actual task-heap free with actual paired native deallocation. |
| 31 | `TDisp`, `80018984` | 540 | Complete intentional empty base callback. |
| 32 | `PDisp`, `80018988` | 541 | Complete intentional empty base callback. |
| 33 | `Disp`, `8001898C` | 539 | Complete intentional empty base callback. |
| 34 | `Kill`, `80018990` | 484..489 | Preserve setting flag 1; does not immediately destroy anything. |

`TObject::operator new(unsigned long)` is declared at line 57 but has no
standalone definition in this unit, and it is **not** an extra missing function
among the 34. Other units supply inline heap-forwarding versions, for example
`scanpath.cpp:926..934` and `include/game/effect/eff_bomb.h:37..38`.
The native class needs one coherent allocation contract, not weak/linker
selection between incompatible local declarations.

`configure.py:1236..1244` classifies Task and Memory as Matching, with C++
exceptions enabled and original optimization flags. Task's layout normalizer
requires a big-endian ELF32 object. It moves compiled functions, relocations
and exception records and renames target symbols; it is not a native ABI bridge.

## Original tree, ordering and lifetime contracts

### List shape and object ownership

**VERIFIED:** this is an intrusive, null-terminated sibling list, not a circular
list. For the first child, `prev` points to the last child. For every later
child, `prev` points to the preceding sibling. The last child's `next` is null.
A singleton has `prev == this` and `next == nullptr`. `parent->child` is the
first child. Constructors append at the tail, so construction order controls
dispatch order. A parentless object is not implicitly linked to a global list.

`TObject::~TObject` marks bit `0x20`, deletes its children in first-child order,
then repairs its parent's links and decrements `ObjectCount`. Deleting the
first child transfers the saved tail to the new first child's `prev`; deleting
the last updates the first child's tail pointer. The list must remain valid
through each derived destructor and base destructor. No refcount, handle
generation, synchronization, cycle detection, depth bound or foreign-pointer
check is supplied by this source.

Standard C++ destruction invokes the most-derived destructor body before the
base destructor, so the base's bit `0x20` guard is not a general protection
against reentry into arbitrary derived cleanup. Source code spins forever if
that bit is already set on entry to the base destructor. The host must not
present that as safe repeated deletion or recreate a hang as normal recovery.

`ObjectCount` includes the static `MainTask` itself. It is one after main-task
construction, twelve after the eleven list roots are initialized, and one
after all those roots and their descendants are explicitly finalized, assuming
no other parentless objects exist. The final base destruction accounts for
the last decrement. A host metric that excludes the sentinel must say so.

### Root identities and lifecycle order

Initialization creates eleven children of MainTask in this exact order:

`TL_SU`, `TL_00`, `TL_01`, `TL_02`, `TL_03`, `TL_04`, `TL_05`, `TL_06`,
`TL_07`, `TL_PARTICLE`, `TL_TIMESTOP`.

`Reset` deletes **children of** roots, in this order:
`PARTICLE`, `07`, `06`, `05`, `04`, `03`, `02`, `01`, `00`.
It retains the roots and the children of `SU` and `TIMESTOP`. It does not clear
root flags or old sleep-mask values. This is materially different from clearing
the entire runtime.

`Finalize` deletes roots themselves in initialization order and clears each
root pointer after its deletion, then destroys the heap controller and clears
its pointer. A derived destructor could still observe its root global during
the root's destruction; clearing before the callback would change that
observation. The destructor of the process-wide MainTask also deletes children
and calls the heap deleting-destructor entry. The source does not define a
high-level initialized/finalized state machine. Whether the target's generated
heap deleting-destructor safely accepts null is an ABI question, not permission
to call an ordinary native member destructor on null.

Initialization is unchecked beyond `makeRoot` returning null: each caller
immediately writes the returned root's name. Heap-backing failure is also not
propagated safely from the heap constructor to its later allocations. Repeated
initialization can overwrite TaskHeap while old tree nodes remain attached.
The host should require exactly one active initialization and support explicit,
idempotent shutdown/reinitialization only through a defined state machine.

### Five passes, including their deliberate differences

All child passes are depth-first preorder: invoke each child's callback, then
its child pass, then move to its next sibling. They do not invoke the starting
object's own callback. `TaskNest` increments for each entered child traversal,
including an empty one, and decrements when it returns normally.

| Pass | Skip condition at node entry | When sibling `next` is read | Other behavior |
| --- | --- | --- | --- |
| Exec | Special low-nibble decision tree below | Before any callback or deletion | The only pass that consumes pending kill and restart flags. |
| Disp | `flags & 0x10` skips callback and whole subtree | After callback and child traversal | No deletion processing. |
| TDisp | Same as Disp | After callback and child traversal | No deletion processing. |
| PDisp | None | After callback and child traversal | Ignores bit `0x10`. |
| ImmAftSetRaster | None | After callback and child traversal | Ignores bit `0x10`. |

The Exec decision sequence at lines 450..481 is exact:

1. Continue while both the parent's current `child` and the prefetched cursor
   are non-null. Save `object = cursor`, then prefetch `cursor = cursor->next`.
2. If `object->flags & 0xF` was zero at the initial test, call Exec and then
   ExecChild. Flags changed by Exec do not rerun that initial decision.
3. Otherwise, if bit 1 is set, clear it. If bit `0x20` is not set, immediately
   delete the object and continue to the prefetched sibling.
4. If bit 2 is set, delete all its current children, call Exec once, then clear
   bit 2. Do not recurse into children created by that callback in this branch.
5. Bits 4 and 8 cause continue. If neither is set, the special branch simply
   ends; it does **not** fall through to ordinary Exec/ExecChild.

Consequences to retain and test:

- A pending kill is consumed before pause/freeze; flags `1|8` still delete.
- Bit 2 runs its special callback even if bits 4 or 8 are also set, because the
  checks of 4 and 8 occur afterward.
- If kill bit 1 is cleared but destruction was suppressed by `0x20`, there is
  no ordinary callback/recursion that pass unless bit 2 separately requests it.
- An ordinary Exec that sets its own kill bit still traverses its children in
  that pass; destruction happens on a later ExecChild entry.
- Likewise, callback-set bits 4 or 8 do not stop the same-pass recursion that
  has already been selected.
- A marked sibling can be deleted later in the current Exec pass if it has not
  yet been reached. Marking an already-visited sibling takes effect later.
- High flags alone, including `0x10` and `0x20`, do not select the low-nibble
  special branch. Do not reinterpret `0x20` as a global scheduler exclusion.

### Mask propagation and profiling quirks

Each TMainTask wrapper times the pass and, only if its trigger differs from
its remembered value, walks **global `MainTask.child`**, assigns successive mask
bits to roots in list order, and sets/clears a sleep flag. It then calls the
selected child pass on `this`. The source assumes the singleton context;
turning `this` into an arbitrary independent scheduler without changing globals
would break that assumption.

- Exec uses ExecSleepFlag as trigger and mask, remembers ExecSleepFlagOld, and
  writes flag 8.
- Disp/TDisp/PDisp share DispSleepFlag and **one** remembered value. The first
  of those wrappers after a change updates roots; the others do not recompute
  until the trigger changes again.
- ImmAftSetRaster uses ImmAftSetRasterSleepFlag as trigger but **DispSleepFlag
  as the actual mask**, remembers its own old trigger, and writes `0x10`.
- PDisp and Imm traversal do not check `0x10`, despite their wrappers updating
  it. An Imm update can affect a later Disp/TDisp pass through shared root flags.
- Changing flags directly and invoking the wrapper with an unchanged trigger
  does not restore the root flags from the mask. Recomputing every pass changes
  this source behavior.
- `PauseChild` XORs bit 8 on `TL_02..TL_07` and `TL_PARTICLE`; a second call
  resumes those same roots. `ContinueChild` clears that bit on those seven.
  `SU`, `00`, `01`, `TIMESTOP` are excluded.

The timing expression truncates both OSGetTime values to 32 bits, subtracts
and multiplies by eight as `u32`, divides by a divisor obtained from absolute
bus-clock memory `0x800000F8`, and narrows the result to `u16`. This can wrap;
there is no source validation of a zero divisor. The writes target `0x1C`
(Exec), `0x1E` (Disp), `0x20` (TDisp and Imm), and `0x22` (PDisp). Thus Disp
overwrites the field initialized to object size, and Imm overwrites the same
field as TDisp. Cross-source descriptive names such as `DispTime` do not prove
those fields are purely timing storage. Keep size and host profiling as
separate named native data instead of copying those offsets.

## Mutation, deletion, reentrancy and ambiguous behavior

### What the raw source does and does not protect

`Kill` is a deferred flag mutation. It is the safe normal way for an executing
task to request its later destruction. `CheckAlive` checks that bit on the node
and its ancestors; it does not verify memory ownership or lifetime. Calling it
through a dangling pointer is still unsafe. It ignores freeze, sleep and the
destruction bit, and Exec clears kill before invoking deletion, so it can
report true for an object already being destroyed if queried during cleanup.

Exec's prefetched next permits the scheduler's own deletion of its current
node before callbacks without needing that node afterward. It does not make
arbitrary callback mutation safe. Deleting the prefetched next sibling or an
ancestor can invalidate saved traversal state. In the ordinary branch,
deleting self inside Exec leaves the following ExecChild call using a dead
object. Display, PDisp and Imm also access the current object after its
callback, so self deletion there is unsafe too. Deleting or reparenting parents
can invalidate the active traversal receiver. No mutation lock/epoch protects
any of these operations.

Append visibility is also pass-specific, not a universal "new tasks run next
frame" rule:

- Creating a child inside ordinary Exec makes it visible to the immediately
  following ExecChild traversal. Creating one in the bit-2 special callback
  leaves it for a later traversal, because that branch does not recurse.
- An appended sibling when Exec is processing the old tail is not seen through
  the already-null saved next pointer. An append before the old tail is reached
  can be seen when that tail later prefetches its then-current next.
- Display/Imm/PDisp read next afterward, so appending while processing the old
  tail can extend the current pass. A callback that continually appends can
  prevent termination. Unbounded child creation can likewise exhaust recursion.

`TaskNest` is a depth metric, not a mutex or reentrancy guard. The supplied code
does not restore it with a scope guard if a callback throws. C++ exceptions
being enabled does not establish a valid throwing-callback contract. Nested
calls to MainTask wrappers also share old masks and timing fields. The source
alone cannot establish which game callbacks intentionally reenter dispatch.

### KillChild is available but not an all-descendant implementation

The loop advances a local `object`, but its body invokes `child->Kill()` and
`child->KillChild()` every time. On a valid immutable finite tree it repeatedly
marks the **first child and that child's first-child chain**, once for each
sibling counted at each level. Later siblings remain unmarked. This is not
inherently an infinite loop on a valid acyclic tree, since Kill only sets a bit;
it can repeat substantial recursive work. Cycles already violate the tree
contract. Source searches found no direct `fn_800184C8` call or named KillChild
call outside this definition in the reviewed `src` corpus; that is not proof
that the retail executable never reaches it indirectly.

**PROPOSED initial decision:** expose only single-node `requestKill(handle)` in
the first native public API. Record literal KillChild behavior in source tests
and documentation, but keep it out of the supported runtime API until root
chooses its contract. If a convenience subtree request is needed, name it
`requestKillDescendants` and document it as authored behavior that visits every
descendant. Do not quietly substitute it for the historical function or claim
the original behavior has been recovered. A source-fidelity implementation
could instead preserve the literal behavior under an explicitly named legacy
entry, with a dispatch/work budget and tests of the first-child-only effect.

### Proposed safe first-milestone mutation envelope

This envelope narrows unsafe source behavior rather than claiming retail
compatibility:

1. One owning runtime and one dispatch thread. Tree pointers and raw deletion
   are private. External users receive generation-checked handles and snapshots,
   not addresses or GameCube object overlays.
2. Allow flag requests during callbacks and append-only creation under a live,
   owned parent. Fully construct a node before publishing its link; forbid
   dispatch during construction so this does not expose a partially constructed
   derived object. Preserve the pass-specific visibility above.
3. Immediate subtree destruction, Reset, Finalize, topology transfer and
   reparenting are rejected while a public pass is active. The scheduler's own
   entry-time kill and bit-2 child deletion are permitted internal operations.
   RequestKill is not converted into immediate callback deletion.
4. Reject nested public dispatch; allow only the runtime's own recursive child
   traversal. Destructors may release their own resources and mark other live
   tasks, but must not dispatch, construct, directly delete siblings/ancestors,
   or mutate active tree links. This is a contract for authored C++ callbacks;
   it does not make arbitrary foreign code's `delete this` safe.
5. Enforce finite node, depth and callback-work limits. A limit fault stops the
   pass with a visible error and leaves owned state available for controlled
   shutdown. It must not be reported as successful completion of a frame.
6. Use scope guards for dispatch/depth bookkeeping. Decide and test an explicit
   exception policy. The recommended first callbacks/destructors have a
   no-throw contract; a detected contract violation faults the runtime. Do not
   claim rollback of callback side effects or safe recovery from throwing
   destructors.

This admits useful task spawning while avoiding dangling cursor behavior.
Supporting arbitrary immediate mutation later would require a different
traversal/lifetime design and new source-compatibility decisions; a generic
deferred-destruction queue silently changes original deletion timing.

## Necessary Windows/platform changes

### Native types, C++ ABI and cross-source isolation

**VERIFIED:** Task's base stores a four-byte class-name representation and
fixed-width fields, while makeRoot allocates exactly 40 bytes and writes a
CodeWarrior vtable address at raw offset `0x18`. It writes a pointer through
`kind[4]`. Those operations depend on the target object model; allocating
unconstructed storage and installing that table cannot create an MSVC C++
object. Win32 pointers being four bytes does not make the vtable layout,
deleting-destructor calling convention, member offsets, inheritance adjustment,
or aliasing contracts portable. Widening to x64 would add pointer truncation.

**PROPOSED:** define exactly one namespaced native `TaskObject`/`TaskRuntime`
declaration and derive all host task types from it. Use actual native virtual
methods and constructors, named fields, typed class-name strings, and native
`std::size_t` allocation parameters. Do not assert a native size of `0x28` or
vptr offset `0x18`; assert only the host ABI facts that the host API actually
requires. Separate any serialized/target layout as data with explicit endian
decoding and no native virtual pointers. Construct all eleven roots normally.

If source code is adapted into the port, keep the upstream files read-only,
pin their hashes, preserve contributor attribution and MIT terms, and keep a
short semantic change ledger. Do not apply CodeWarrior pragmas or target ELF
normalizers to native objects. The exact `std::size_t` first parameter is an
MSVC language requirement, not a warning to suppress.
[Microsoft allocation-operator documentation](https://learn.microsoft.com/en-us/cpp/cpp/new-and-delete-operators?view=msvc-170)

The existing readiness probe already shows why macro-renaming symbols and
scoped warning disables alone are insufficient. Removing the compile error
does not resolve vptr injection, lifetime, allocator, or clock contracts.

### Real allocation rather than the original heap unit

All six Memory methods are complete: class allocation/deallocation, controller
constructor/destructor, Malloc and Free. Its external allocator is a function
table at `MemoryAllocator + 0x134`, not an implemented Windows service. The
constructor requests a `0x70000`-byte task arena in Task and uses boundary 16.
The split owns TaskHeap itself; Task imports it.

Native execution of unchanged Memory is not the smallest safe step:

- allocation operators use target `unsigned long`, not native `size_t`;
- `Free` converts an address to `u32`, relies on address ordering and embedded
  free-list headers, and walks a nullable next pointer without a null-first
  condition;
- successful allocation depends on valid nonzero power-of-two boundary,
  sufficient arena size, suitable backing alignment and no arithmetic wrap;
- constructor failure does not establish a usable empty controller;
- invalid/double/foreign frees and extreme sizes are unchecked;
- simply replacing the cast with `uintptr_t` does not validate those list
  assumptions or prove native behavior.

**PROPOSED:** use an actual installed host allocator, preferably a private
runtime allocation wrapper over MSVC `_aligned_malloc(size, 16)` paired only
with `_aligned_free`, with construction/destruction and leak accounting. Both
functions are real CRT services. Validate sizes, track ownership and reject
unsupported over-aligned node types. Return a visible allocation error and
roll back partially initialized roots before publishing the runtime. A
standard native allocator is also valid if its alignment and failure contract
are explicit; do not call either choice the original `THeapCtrl` algorithm.
[Microsoft aligned-allocation documentation](https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/aligned-malloc?view=msvc-170)

If preserving an arena limit is useful, enforce a separately named host quota
and expose requested native bytes. Native `sizeof` and allocator overhead mean
it is not an equivalent original `0x70000` arena or fragmentation experiment.
Use failure injection only through an explicitly labelled test allocator,
alongside actual real-allocation execution. A fail-always or success-always
stand-in is not production memory support.

### Real clock, profiling and separation from frame pacing

`src/dolphin/os/OSTime.c` obtains OSGetTime using PowerPC timebase registers.
The header declares signed 64-bit OSTime, whereas Task manually declares the
same C symbol as unsigned 64-bit. `time.cpp` divides by an absolute bus-clock
value to supply the RenderWare timer callback. None is a Windows frame clock.

**PROPOSED:** use genuine Windows QueryPerformanceCounter and a cached,
validated QueryPerformanceFrequency for diagnostic intervals, imported from
Kernel32 through the installed Windows SDK. Store a 64-bit host duration in
named pass metrics. Check frequency/return values and arithmetic; convert
using a documented overflow-safe quotient/remainder policy. Report unavailable
or faulted timing explicitly. Do not implement `OSGetTime` by returning zero,
invent a bus frequency, or claim original profiling units and rounding.
[Microsoft counter reference](https://learn.microsoft.com/en-us/windows/win32/api/profileapi/nf-profileapi-queryperformancecounter),
[Microsoft frequency reference](https://learn.microsoft.com/en-us/windows/win32/api/profileapi/nf-profileapi-queryperformancefrequency)

A deterministic test clock can test formatting/arithmetic, clearly marked as a
test dependency. The shipped diagnostic must also query the real host service.
These measurements do not schedule gameplay, limit FPS or emulate GameCube
time. Let the existing preview host explicitly invoke a bounded pass; adding
original action-loop pacing, catch-up, rendering phases, pause and input/demo
work is a later scope.

### Empty source functions are not fabricated services

`fn_8005751C.cpp`, `fn_80057574.cpp`, and `fn_80057520.cpp` each contain a complete
intentional empty body. TMainTask Debug calls the first two. TObject Error
passes `char*` to the third, while its own translation unit declares a `void`
parameter list. A native program should use one coherent signature or inline
the proven empty operation in its adapter. This declaration mismatch must be
recorded; a successful target link that tolerates an unused extra argument
does not justify conflicting C++ function types across native translation
units. None of these bodies supplies logging or SDK functionality.

## Cross-source views and existing task-class readiness

The following are concrete source consumers, not promises that a class is
ready merely because its constructor or vtable symbol exists.

| Source | Available implementation and observed use | Native integration limit |
| --- | --- | --- |
| `include/game/scanpath.h` | A near-identical TObject/THeapCtrl declaration plus TObjPathManage API. | Still uses target allocation sizes/layout and duplicated class declarations. |
| `include/game/effect/eff_bomb.h` | TObjectBase uses `ClassName/Signal/Tag`; the five 16-bit tail fields have timing names and inline heap operators. | Consolidate into native header; do not overlay GameCube offsets. Collision/render/resource services remain. |
| `include/game/enemy/e_obj_enemy.h` and `Exec__9TObjEnemyFv.cpp` | Real enemy Exec body: KillMySelf, IsSleep/ClearInfo, eight timer decrements, virtual Update. Multiple inheritance includes collision and TObjSetObj. | Concrete derived behavior, collision, SET association, resource/render services and coherent inheritance are needed. Calling these virtuals on authored test doubles would be a test, not original enemy gameplay. |
| `src/game/__ct__10TObjSetGenFP7TObject.cpp` | Real constructor initializes TObject and TObjSetObj bases, class name/size, one global and one field. | Not a complete SET generator/factory. Previously identified central factory/activation bodies remain absent; do not infer them from this constructor. |
| `include/game/setObj.h`, `setObj.cpp` | Complete nine surviving bodies plus inline lifecycle. TObjSetObj is separately polymorphic and has no virtual destructor. | Target standalone ObjParam at 0 and vptr at 4 differ from native layout; enemy/set-generator base adjustments must be typed. Needs owned work, history/team/mode views and real communication-list bridge. |
| `vibration.cpp` | Four complete top-level entry bodies, inline construction, explicit target vtable and owned four-slot array. Exec sets kill after duration or mode change; destructor clears its slot. | Raw vtable at 0x18 and deleting-destructor flags require semantic adaptation; PADControlMotor is a real missing host output boundary, not a safe no-op. Game-state and controller-index bounds require review. |
| `movie.cpp` | Real task constructor, destructor, counter/fade callback and factory. | Local virtual names/order differ from the canonical Task declaration; its StartFadeOut occupies a Task callback slot. Constructor immediately calls mode/event services. Needs a source-to-native callback-slot map and those services. |
| `enemy_voice.cpp` | Complete controllers with explicit target vtables, task construction, owned voice/SE arrays, exec and deleting-destructor bodies. | Plain structs with manual vtable fields are not native subclasses. Audio functions/state, unbounded sentinel scanning and allocation bounds remain. |
| `obj_set_damage_collision.cpp` | Complete three surviving bodies: empty TDisp, Exec deletes a stored task, startup clears a pointer. | No complete constructor/destructor or coherent task lifecycle in this source. Its immediate delete of another task needs lifetime review, not automatic admission to callback-safe runtime. |
| `scanpath.cpp` | Complete surviving path-manager methods, constructor, destructor, Exec and helpers. | Exec depends on player history, CLASS_PATH methods, real game state and PPC reciprocal-square-root behavior. Its useful source presence is not a dependency-free task. |
| `fn_801302B0.cpp` | Menu scene-manager methods call ExecChild on an owned scene object and transition when Child is null; render passes call DispChild/TDispChild. | Partial TObject view and substantial RenderWare/camera/light/resource/state-handler dependencies. Demonstrates why child lifecycle matters before scene execution. |

Two particularly important identity traps:

1. `main/main.cpp:29..45` calls a local mode-state record **TMainTask**, with
   fields well beyond the scheduler object and a no-argument constructor.
   `tools/fix_game_main_symbols.py:25..26` explicitly renames its allocation
   symbol to global new and its constructor to `__ct__10MODESWITCHFv`.
   It is **not Task.cpp's scheduler TMainTask**. Its `new TMainTask` at line 288
   must not be resolved to the scheduler's inline constructor by common-header
   integration. Use a distinct native mode-switch type/view when porting it.
2. `movie.cpp`, `enemy_voice.cpp`, `vibration.cpp` and numerous per-function
   units deliberately use local reconstructed views, some non-polymorphic with
   explicit function-pointer arrays and others with partial virtual lists.
   Equal symbol names or 32-bit object sizes do not establish C++ ODR-compatible
   native classes. Every admitted unit needs a reviewed field/slot/ownership map.

Concrete caller evidence connects this foundation toward gameplay:

- `main/main.cpp:225` initializes the task tree during actual 3D startup;
  `:250` finalizes it during shutdown, surrounded by real engine/resource work.
- `action.cpp:976..979` directly executes children of the first four roots
  during one path; `:1445` executes the main wrapper in another. A single
  blanket “all roots exactly once per frame” claim would be false.
- `action.cpp:1118`, `:1238`, `:1295`, `:1350` calls the five-pass rendering-side
  wrappers within camera/render work. They do not establish a universal host
  pass order outside that context.
- `action.cpp:1978` calls PauseChild, whose source toggles rather than sets;
  several paths use ContinueChild. `:2434` invokes Reset, retaining SU/TIMESTOP
  children by source behavior.
- Scene manager `fn_801302B0.cpp:269..271` dispatches an owned subtree and then
  observes the resulting empty/nonempty children. Deferring all destruction to
  frame end would change that observation.
- Enemy and effect bodies set Signal bit 1 to request deletion. `CheckAlive`
  consumers exist in effects, enemies and per-function units, but they do not
  validate arbitrary addresses. The native handle query and source kill-bit
  query should therefore be distinct APIs.

These call sites justify the Task milestone. They do not justify linking the
entire action/main unit or claiming that original enemies, SET activation,
player movement, animation, physics, RenderWare or audio already run.

## Proposed concrete public API and first deliverable

Names below are design proposals, not upstream recovered declarations.

| Operation / native type | Contract |
| --- | --- |
| `TaskRuntime::create(config)` | Fail-atomic construction of real native sentinel and eleven typed roots. Returns result/error, never a partly usable singleton. |
| `RootId` | Fixed eleven-value root identity in original order; no externally supplied root pointer. |
| `TaskHandle` | Runtime identity plus slot/generation; stale/foreign handles rejected before any dereference. |
| `spawn<T>(parent, args...)` | Own allocation, complete native derived construction, append publication, handle registration; failure leaves parent invariant unchanged. |
| `run(Pass)` / `runChildren(handle, Pass)` | One bounded original-style pass; five explicit pass identities; reject invalid lifetime or public reentry. Return counts/fault and host timing metadata. |
| `requestKill(handle)` | Set source kill bit 1 on a valid node; no immediate free. |
| `setSignals(handle, setMask, clearMask)` | Checked limited signal changes needed by adapters; no public write access to destruction bit or tree links. Preserve original entry decisions. |
| `sourceAlive(handle)` | Valid-handle precheck, then source ancestor kill-bit semantics; distinguish invalid from valid-but-killed. |
| `childCount(handle)` / `snapshot()` | Values/IDs only; owned traversal with bounded validation. |
| `setExecMask`, `setDispMask`, `setImmTrigger` | Preserve original trigger/old-mask behavior and document Imm's use of the Disp mask. |
| `togglePauseSelectedRoots()` / `continueSelectedRoots()` | Literal original root selection and XOR/clear behavior. A future idempotent pause API must use a different name/policy. |
| `resetSelectedRoots()` | Idle-only source Reset deletion order and retained roots/subtrees. |
| `destroySubtree(handle)` | Idle-only immediate owned destruction; no raw caller `delete`. |
| `shutdown()` and runtime destructor | Explicit lifecycle state, ordered child/root destruction, paired real frees, idempotent disarming. No static destruction dependency. |

The first reviewable implementation should include:

- One native task header/implementation and one genuine platform-services
  implementation; no direct inclusion of incompatible upstream classes.
- A semantic adaptation ledger covering native layout/allocation/static
  lifetime/clock, supported mutation and reentrancy envelope, infinite-loop
  guard replacement, limits, and KillChild decision.
- A bounded diagnostic that creates multiple roots' children and grandchildren,
  logs actual callbacks/destructors by stable IDs, changes masks, requests kills,
  resets and shuts down, then verifies zero leaked native allocations. The
  sentinel count convention is explicit.
- An optional preview-host integration where these authored tasks consume
  already owned input/SET diagnostic snapshots and update host diagnostic
  state. Label any camera/motion/scene task as authored host behavior. Do not
  turn serialized SET entries into active original tasks or synthetic original
  gameplay objects.
- Separate source-availability inventory and source pins. Preserve MIT
  attribution and update the port's narrow NOTICE only when the adaptation
  actually executes. No original assets are required for the Task diagnostic.

## Execution and review gates

These gates are proposed and were **not run** by this read-only audit.

### Native build and real-service gate

Build Win32 Debug and Release with the existing installed MSVC/Windows SDK,
strict C++ warnings and actual CRT/Kernel32 linkage. Keep a link map and source
hashes. Confirm no symbol named as a CodeWarrior vtable, deleting destructor,
GameCube allocator, OSGetTime, PAD/GX/OS hardware API, SET factory or original
absolute address is supplied by a success dummy. Link with `/OPT:NOREF` when
auditing dependencies so dead-stripping cannot hide a missing service. Report
only the exact source/adapted component executed.

Execute actual aligned allocate/construct/virtual-dispatch/destroy/free cycles,
verify alignment and balanced ownership, and query real QPC/frequency. Test
injected failures separately and label them. A successful run must not depend
on controller connection, an original asset, SDK archive or retail executable.

### Tree/lifecycle gate

- Empty, singleton, head/middle/tail unlink; first child's tail pointer; append
  order; parentless sentinel; child count versus total descendant count.
- Derived destructor precedes its base child deletion, descendants are deleted
  in first-child order, unlink/count happens once, and ownership remains valid
  through callback cleanup. Distinguish destructor entry from freed storage.
- Initialization order for all eleven roots; allocation failure at every root
  and a derived-constructor failure; no partial attachment or leaks.
- Reset's exact reverse selected-root order, retained SU/TIMESTOP subtrees,
  preserved root flags and old masks. Finalize's forward root order and clear
  after destruction. Repeated shutdown and an initialize/shutdown/initialize
  sequence use the new explicit state machine safely.
- Generation invalidation after free, foreign-runtime handles, stale handles
  reused after allocation, and no exposing stale addresses as valid nodes.

### Dispatch/flag gate

- Exact preorder logs for all five passes across siblings and grandchildren;
  start node's callback is excluded from runChildren; TaskNest/depth behavior
  includes empty child visits and returns to its entry value.
- Exhaust all low-nibble flags `0..15`, with and without `0x20`, checking the
  ordered kill/bit-2/freeze/sleep behavior against a separately specified trace
  table. Do not implement expected output by calling the code under test.
- Bit-2 deletion plus one callback without normal recursion, including children
  created by that callback. Verify kill precedes pause, callback-set kill and
  callback-set pause/freeze still permit the selected same-pass recursion.
- Bits `0x10/0x20` by themselves do not alter ordinary Exec selection; Disp
  and TDisp skip `0x10` subtrees while PDisp/Imm still visit them. Render/Debug
  are not accidentally added to the five child passes.
- All root mask bits and unchanged-trigger behavior; sharing of old Disp mask
  across the three wrappers; Imm trigger uses Disp mask; direct root flag
  changes and repeated pause toggles remain observable as in source.
- CheckAlive's ancestor kill behavior, invalid handle distinction, and its
  difference from freeze/sleep/destroying status.

### Mutation and policy gate

- Append child during ordinary Exec versus bit-2 callback, append sibling at
  old tail versus before old tail, and post-callback display append visibility.
- Mark next/already-visited sibling, mark ancestor and self, then observe the
  precise pass where deletion is consumed. No eager frame-end queue changes.
- Reject supported-API requests to immediately destroy self/next/ancestor,
  reset/finalize during dispatch, reparent, cross-runtime attach, or reenter a
  public pass. Foreign C++ pointer misuse is outside the supported contract,
  not an asserted recoverable error.
- Exercise node/depth/callback limits with a continuously appending diagnostic
  and prove bounded failure and controlled shutdown. Guard restore is checked
  on each error path. Throwing destructor recovery is not promised.
- If legacy KillChild is included, use at least two siblings and nested sibling
  groups to prove the literal first-child-only repeated effect. If a corrected
  authored request is included, give it separate tests/name and change ledger.
- Run available Windows memory diagnostics/address sanitizer appropriate to
  the chosen target when they add coverage for ownership hazards; report
  unavailable tooling rather than replacing it with an empty passing check.

## Decisions required before implementation approval

1. Accept the native semantic-port boundary and explicit original-behavior
   limits; unchanged raw Task.cpp is not a runnable Windows object system.
2. Accept the real host allocator and host duration metrics as new platform
   behavior, without claiming original arena/fragmentation/profiling parity.
3. Accept append-only callback mutation, no immediate deletion/reparenting,
   no public reentrancy, and bounded work/depth as the first supported envelope.
4. Choose whether the initial API omits KillChild (recommended), exposes a
   clearly named literal legacy version, or adds a separately named authored
   all-descendant request. Do not silently fix the source method.
5. Keep XOR pause, differing display passes, shared old mask and Imm/Disp-mask
   quirk literal initially. Any desired correction needs a separate source
   decision and trace tests, not a generic scheduler cleanup.
6. Require one coherent native definition per class/API before admitting an
   original task class; do not combine target local views by matching names.

The audit leaves the separate port, upstream reference, original assets and
co-op workspace untouched. Its only staged artifacts are this authored report
and the source-hash manifest in `Documents\Codex\task-runtime-audit-v2`.

## Integration follow-up, 22 November 2026

This audit is retained as the pre-implementation source census and decision
record. Its earlier Git access limitation is historical: integration reverified
upstream HEAD at the pinned commit, a clean worktree with filesystem-monitor and
untracked-cache bypasses, and all 38 raw/normalized upstream entries in
TASK_RUNTIME_SOURCES.json. The manifest's port-document entry remains an audit-time
snapshot rather than a claim about later documentation bytes.

Checkpoint 0.17 implements the native semantic boundary, real aligned CRT/QPC
services, literal legacy KillChild with bounded work, native mutation/lifetime
restrictions and the recorded source quirks. The engineering decisions above
were resolved in TASK_RUNTIME_ADAPTATION.md under the user's authorized port work.
They do not require a new user approval flow. Full Release regression passes 37
groups; the three new groups pass Debug and instrumented AddressSanitizer. See
TASK_RUNTIME_TESTS.md and TASK_DIAGNOSTIC.md for final coverage and scope. Original
classes, automatic factories, action loop, GameCube ABI and retail parity remain
unverified. The source census did not itself implement those systems.
