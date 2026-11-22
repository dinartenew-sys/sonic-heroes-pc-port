# Explicit SET-associated Sample2 execution

`HeroesSetRuntime --input layout.bin --slot 0..2047 --factory sample2
--report local.json [--ticks 1..1024]` loads the actual bounded SET serialization
and explicitly selects the recovered Sample2 behavior for one existing eligible
slot. The default is three Exec ticks. Selection requires source condition bit 1;
the diagnostic neither sets eligibility nor infers a serialized class mapping.
Zero list/type bytes do not prevent explicit selection of a finite eligible slot.

This is an authored host activation driver around native semantic adaptations
of TObjSetObj and TObjSample2. It does not execute the missing automatic generator,
recover a stage's original class mapping or boot gameplay. Sample2's source Disp
is empty, and this console diagnostic renders nothing. Source and adaptation
identities are recorded in SET_RUNTIME_ADAPTATION.md and the pinned source manifest.

The driver copies an authored player-history snapshot centered on the selected
placement. These are controlled test inputs, not live players. It allocates eight
authored raw originalWork bytes, invokes the explicit factory, runs the requested
normal Exec callbacks and four other task passes, then calls source SetEnd. It
checks the copied initial position/angles and Y-angle advance of 0x38e per normal
Exec, including explicit native modulo32 arithmetic.

SetEnd frees originalWork and removes membership through the original
communication-list rebuild, but does not kill the task. The diagnostic verifies
the live task still holds its slot lease. It then sets source condition bit4.
The next Exec raises task kill; the following sweep consumes it and performs
ordinary SET/native destruction. Shutdown is repeated to check idempotence.

The JSON report records six observed lifecycle states, source condition words,
actual native task counts, Sample2 values, per-pass work and real host timing,
communication counts and final ownership. Thirteen native task allocations and
thirteen matching frees cover the sentinel, eleven roots and one Sample2. This
counts only task storage plus explicit SET work, not every process allocation.
All allocations, frees and counter samples delegate to genuine CRT/QPC services.
Host microseconds are not FPS or original profiling units.

The report must be a JSON file distinct from the executable and input. Duplicate,
unknown, missing, empty and out-of-range options fail before execution. Report
paths reject linked files, directories and reparse traversal, and replacement is
atomic after write/flush/revalidation. Original inputs remain unchanged. Reports
using original files may contain original metadata and belong in ignored local
build directories. The repository commits only authored code/tests/documentation.

The PowerShell harness owns a sparse authored SET fixture with a zero-type member
and a later serialized-present member. It tests default/one/maximum tick runs,
actual source flag/angle/communication/lifecycle observations, real timing and
allocation balance, malformed arguments and input/output identity protection.
Execution results are recorded only after the build and commands complete.

## Verified checkpoint 0.18

The 1,135-check CLI harness passes main Release, Debug and instrumented Release
AddressSanitizer, with no sanitizer diagnostic and allocation-mismatch checks
on. Windows PowerShell 5.1 also passes Release/Debug. Native runtime integration
and full Release regression pass 39 groups. A separate actual s01_P1.bin slot 499
explicit Sample2 selection passes 32 ticks in Release/Debug, observing13 task
allocations/frees and communication counts 513 -> 512. Those generated metadata
reports stay ignored under build/set-runtime-validation/; the deliberately
selected Sample2 behavior is not a recovered class mapping for that original
slot. See STATUS.md and SET_RUNTIME_VERIFICATION_NOTES.md.
