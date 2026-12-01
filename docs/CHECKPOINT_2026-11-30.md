# Collision research checkpoint — 30 November 2026

Resume in `C:\Users\dinar\SonicHeroesPCPort` on
`codex/collision-surface-groundwork` in private repository
`dinartenew-sys/sonic-heroes-pc-port`. Read AGENTS.md, PROGRESS.md,
HANDOFF_PORT.md and COLLISION_SHAPES.md first. This checkpoint saves research
and handoff notes; it introduces no host runtime changes.

The delivery checklist remains **11/20 (55%)**. Gate 12 is incomplete.
The host still uses its common radius-4 sphere; do not replace it solely from
constructor defaults. Original gameplay and retail compatibility are unverified.

## Evidence since the preceding published checkpoint

The local executable audits use the original main.dol with SHA-1
`9214426b8a3fb1d6fe3dcff09bcc1a959e1e04a8`. Scripts, disassembly and reports
remain ignored under `build/surface-verification-current/`. They are available
in this workspace, not supplied by cloning this checkpoint.

- `shape_parameter_chain.py` / `shape-parameter-chain.json`: all twelve
  constructors store their selector at player +0x761/+0x763, call
  `fn_8003EE58`, then `fn_8003FBD8`. Registration uses table 0x80241560,
  stride 0x84, with table +0x70/+0x80 copied to player +0x898/+0x8A8.
  The twelve initial parameter pairs contain six distinct pairs. Numeric
  extracted values remain local. Later action changes are not fully traced.
- `shape_dispatch.py` / `shape-dispatch-targets.json`: dispatch at
  `fn_80026490` routes form 9/0 to `fn_800308F0` and 9/9 to
  `fn_8003A7B0`. These two overlap predicates use center distance and the
  sum of shape +0x14 radii, rejecting exact tangency. This does not establish
  every form-9 interaction or terrain collision geometry.
- `shape_predicate_oracle.py` / `shape-predicate-oracle.json`: 216 authored
  checks passed against bounded original PPC dimension-load and overlap
  fragments in Unicorn. Centers were precomputed; transforms, response and
  terrain were excluded.
- `shape_center_oracle.py` / `shape-center-oracle.json`: 3,456 checks passed
  for original center resolution and those predicates. Attribute 0x20 uses
  the record center directly; 0x8000 adds object position; 0x20 takes priority
  when both are present. Initial player attribute 0x420 selects direct center.
  Rotation/matrix paths, contact response and full constructors were excluded.
- `shape_center_update_check.py` / `shape-center-update-evidence.json`:
  verified 36 original center-copy/position-add instructions and two direct
  calls to rotation helper `fn_8003E9B4`. Functions `fn_8007A2CC` and
  `fn_80086818` build a vertical offset from record +0x148, rotate it, and
  add action position before writing the first shape center. These update
  paths also contain conditional dimension changes. Their callers and full
  mutation rules remain unresolved. This was instruction verification, not
  execution of the rotation helper or complete update functions.

## Next bounded work

### Follow-up evidence, 1 December 2026

Local audits now identify the three class update paths. Four flight constructors
store table 0x80249F18, whose +0xC entry is `fn_8007A83C`; its call at
0x8007BEF4 reaches `fn_8007A2CC`. Four speed constructors store table
0x8024D420, whose +0xC entry is `fn_80087030`; its call at 0x80087DC0 reaches
`fn_80086818`. Four power constructors store table 0x80246898, whose +0xC
entry is `fn_80070240`; its call at 0x800717DC reaches `fn_8006F86C`.
The constructor table stores use object +0x18. These are static links;
whole update dispatch has not been executed.

`shape_update_liveness.py` checks 2,302 instructions in the flight/speed
callers without finding direct clobbers of the saved argument registers.
Calls still assume the nonvolatile-register ABI; callees were not all audited.
`shape_center_write_oracle.py` passes 243 cases executing the three original
final center-write fragments with authored already-rotated offsets. Neighboring
record bytes stay unchanged. The power path also conditionally changes radius
and height before rotation; those branches remain unqualified.

`shape_rotation_calls.py` passes 54 original helper-body control-flow cases
with instrumented trig, matrix and vector-transform stubs. It verifies -Y, X, Z
angle order, matrix combine selectors 0/2/2, one-minus-cos and sin forwarding,
cache reuse and the in-place one-vector transform arguments. It does not
verify mathematical output, the prologue/epilogue or the complete update.

`shape_rotation_probe.py` and `shape_paired_models.py` record a failed attempt
to execute the original paired-single transform. The installed Unicorn 2.1.4
raises a CPU exception at 0x80199484 with the tested 750 and two 750CL models.
Changing CPU model did not resolve it. Do not count these probes as passing
rotation checks or treat a stubbed transform as original execution.

Next: independently qualify matrix construction and vector transformation, then
the class/action-dependent dimension branches. The earlier instruction to find
the power update path below is now satisfied by the static link above.
All new scripts and reports remain in the ignored local evidence directory.

The scalar subset is now reproducible using authored
`scripts/verify_rotation_scalar.py` (Unicorn 2.1.4 must already be installed
locally; the script performs no download). Run from the repository root:

```powershell
& scripts/invoke-python.ps1 -ScriptPath scripts/verify_rotation_scalar.py
```

It verifies the original DOL hash, executes the sine-table initializer body and
its original `sin` dependency, compares all 65,536 entries with an independent
calculation, checks 24 phase/wrap lookups, and executes 28 replace-mode
axis-angle matrix cases. The latest run passed with zero table error and matrix
error below 0.0000001. The initializer's paired-single prologue/epilogue are
excluded; matrix cases use authored trig inputs. Composition and vector
transformation remain unverified. The report defaults to ignored
`build/rotation-scalar/report.json`; original data is neither embedded in the
script nor emitted into the report. Invalid DOL hashes and nonignored report
destinations were checked and rejected.

Trace callers of `fn_8007A2CC` and `fn_80086818`, verify argument identities,
and find the corresponding remaining roster update path. The latter function
is inside local split object `auto_fn_800857AC_text.o`; an object can contain
several functions. Pin any newly relied-on reconstructed source in
`upstream.lock.json`. Build a reusable source-only oracle before host shape
integration, covering center transforms and action-dependent mutations.
Do not commit original instructions, disassembly, extracted tables or assets.

Latest host validation remains the previously recorded 68/68 Win32 Release
CTest groups, seven focused groups across Win32 Release/Debug/ASan and x64
Release, and 896 mixed-path terrain checks per configuration. These were not
rerun for this documentation-only checkpoint. See PROGRESS.md for exact
component limits and local evidence paths.

A separate pre-existing `CMakeLists.txt` sanitizer-flags change remains local
and excluded. Preserve it and review it independently. Keep upstream read-only
and the separate co-op workspace untouched.
