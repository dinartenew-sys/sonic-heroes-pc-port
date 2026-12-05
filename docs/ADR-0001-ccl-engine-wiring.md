# ADR-0001: Wiring the CCL pair engine to the live team code

**Status:** Proposed
**Date:** 2026-12-05
**Deciders:** Project owner

Scope note: this is a design proposal. It does not change gate state. All engine
expectations cited here are synthetic Gekko-interpreter numbers from the pinned
`main.dol`; retail parity is unverified, and Gate 12 stays unchecked (11/20).

## Context

Two collision paths exist side by side and neither knows about the other.

- **Live path (`Team::SetCclWorld`, opt-in, off by default).** `Team::Step` runs
  `StepCore`, then `ApplyCcl`. For each of the three roles it builds a body centre
  (feet + `bodyRadius`) and previous centre and calls `stage_ccl::World::Resolve`.
  `World` is a static list of at most 32 upright host-authored records, applied in
  insertion order against the running position. Team members never collide with
  each other, and there are no kinds, word4 categories, skip table or hit lists.
- **Engine path (`port::ccl_engine::Engine`, default off, called by nothing).**
  `RunFrame` runs the six pair loops of `fn_800215A8` over a `ccl_owner::Registry`
  and calls the decoded form-9 handlers, with contact recording and damage.
  Against the interpreter: 0 of 93 golden scenes mismatch (12 skipped), fuzz
  seeds 7000 and 41000 are 0 of 440 each, and random scenes 1000..1299 show 1
  mismatch of 300 (an open 9/2, 9/6, 9/3 chain). Unmodelled handlers and branches
  are counted and change nothing. Skips are listed in `Stats::unmodelled_by_handler`.

`ccl_owner::ExportToWorld` already converts owners into `World` records, so a
one-way bridge exists but only feeds the old path.

Forces:

- Retail runs `fn_800215A8` once per frame over all owners. Calling an engine
  once per `Team::Step` would be wrong whenever several things register owners.
- The engine works on owner centres and an owner `pose`. `Team` stores feet
  positions, vertical speed and grounded/support state that terrain and solids
  also write. Collision write-back must not fight those.
- The engine is not verified. Wiring must be reversible, observable and default
  off. A silent behavior change in team movement would invalidate 1,000+ existing
  team checks and the render fixtures.
- Per `AGENTS.md`, results stay labelled synthetic and the gate bar does not move
  for partial work. The first host target is 32-bit Windows; the engine already
  uses 1-based `handle` ids instead of owner pointers in hit lists, so no
  pointer-width contract crosses this boundary.

## Decision

Adopt **Option B: a separate adapter component with a shadow phase before any
write-back**, and keep `SetCclWorld` as the unchanged legacy path until the
engine path passes the same team checks.

1. Add `port::stage_ccl_frame` (working name): owns a `Registry`, an `Engine`
   and one `Owner` per team role (plus any `ExportToWorld`-style static
   records). It exposes `Sync(Team&)`, `RunFrame()` and `WriteBack(Team&)`.
2. `Team` exposes only a narrow pose interface: read feet/previous positions,
   and apply a position delta plus a landing flag. It does not include
   `ccl_engine.hpp`.
3. The stage session calls the adapter **once per frame after all owner updates**,
   not inside `Team::Step`.
4. Phases, each its own checkpoint:
   - **Shadow:** the adapter runs and records what it would move and flag. It
     writes nothing. Compare against the legacy `World` result on the existing
     authored scenes and log differences.
   - **Opt-in write-back:** behind a config flag, positions, landing flags and
     `ccl_flags` come from the engine. The legacy path is off whenever this is on.
   - **Default:** only after the shadow diff is explained and the full CTest suite
     passes in all four configurations. Even then, "default" is a host convenience,
     not a parity claim.
5. Unmodelled engine results leave the body unmoved and increment the existing
   `ccl_unmodelled` counters, so the session can surface them.

## Options Considered

### Option A: Replace `World`/`ApplyCcl` and have `Team` drive the engine directly
| Dimension | Assessment |
|-----------|------------|
| Complexity | Medium: fewest new types, but `Team` gains registry, engine and owner lifetime |
| Cost | Medium: touches `Team` and every team test that sets a world |
| Scalability | Low: `Team` owns a per-frame global pass, which belongs to the session |
| Team familiarity | High: same place the legacy hook lives |

**Pros:** smallest surface; one collision path.
**Cons:** per-`Step` calls conflict with the once-per-frame retail loop; no safe
rollback; team checks change at the same time as behavior; drops the legacy
baseline needed to detect regressions.

### Option B: Adapter component, shadow first, then opt-in write-back (chosen)
| Dimension | Assessment |
|-----------|------------|
| Complexity | Medium: one new component plus a narrow `Team` interface |
| Cost | Medium: more files, but each phase is small and testable |
| Scalability | High: SET objects can register owners later without touching `Team` |
| Team familiarity | Medium: new boundary, mirrors the existing `SetCclWorld` opt-in style |

**Pros:** once-per-frame ordering is correct; shadow diff gives evidence before
behavior changes; legacy path stays as a baseline; `Team` stays free of engine headers.
**Cons:** two paths live for a while; the adapter must define the feet/centre and
previous-position mapping and keep it consistent with terrain and solids.

### Option C: Keep `World`, backport only the missing responses into it
| Dimension | Assessment |
|-----------|------------|
| Complexity | Low per feature, high in total (re-implements kinds, skips, hit lists) |
| Cost | Ongoing duplication of every decoded handler |
| Scalability | Low: a static 32-record list cannot express owner pairs |
| Team familiarity | High |

**Pros:** no new boundary.
**Cons:** forks the decoded behavior into two implementations that will drift;
cannot model body-vs-body pairs, damage or hit lists; contradicts the work already
done in the engine.

## Trade-off Analysis

The real choice is between **safety of rollout** and **number of moving parts**.
A is simplest but changes behavior and structure at once, with no baseline. C
avoids a new boundary but permanently duplicates the decoded handlers. B pays
for one adapter to get ordering that matches the reference, a measurable diff
before any write-back, and a boundary that SET objects can use later. Because
retail parity is unverified, the ability to observe before committing outweighs
the extra component.

## Consequences

- **Easier:** once-per-frame ordering; comparing engine and legacy results;
  adding SET-owned records later; reporting unmodelled handlers per frame.
- **Harder:** two collision paths to keep consistent during migration; the
  adapter must own the feet/centre and previous-position mapping.
- **Behavior change to decide explicitly:** the engine includes team-vs-team
  pairs and hit damage that the legacy path never had. Shadow output should
  show these separately so they are not mistaken for regressions.
- **To revisit:** the open 9/2, 9/6, 9/3 chain mismatch; the skipped scene
  categories; the axis-select global (`0x8042C1A0`), where retail probably runs
  mode 3 but the goldens use mode 0; terrain re-sweep and support ownership;
  whether to retire `SetCclWorld` once the engine path is default.

## Action Items

1. [ ] Define the pose interface on `Team` (read feet and previous, apply delta
       and landing) and keep `ccl_engine.hpp` out of `stage_team.hpp`.
2. [x] Implement `stage_ccl_frame` (shadow mode: `Shadow::Run`; takes feet positions, so no `Team` pose interface is needed yet).
3. [~] Add a shadow-diff test: authored upright records, engine versus `World`,
       with expected differences listed (team pairs, damage). Done for one body against one record:
       a 660-scene sweep over 11 forms with 0 differences. The 18 earlier differences were legacy `World` bugs,
       traced in the interpreter: the missing overlap bit on form 1, and no owner range test.
       Team-versus-team pairs and multi-record scenes are still pending.
4. [ ] Decide where the stage session calls it (once per frame, after owner updates).
5. [ ] Add opt-in `WriteBack` behind a flag; run full CTest in Win32 Release,
       Win32 Debug, Win32 Release ASan and x64 Release.
6. [ ] Update `PROGRESS.md` at each saved checkpoint; keep the 11/20 bar unchanged
       and describe results as synthetic.
7. [ ] Revisit the default-on decision after the open mismatches are explained.
