# Windows task platform services

`host/src/task_services.cpp` supplies the Windows implementation of the public
`port::tasks::Services` interface. It is separate from reconstructed task
ordering and the GameCube task ABI. The verified component is a Win32 host
service and its focused executable tests; this does not establish retail task
timing parity, frame pacing, gameplay, or a playable PC port.

## Allocation

`MakeHostServices()` constructs the production service. `Allocate` calls the
real Microsoft CRT `_aligned_malloc`, and `Free` calls its paired `_aligned_free`.
Null can be freed. Other pointers passed to `Free` must be live allocations from
the paired service and must be freed exactly once.

Allocation returns null for zero bytes, alignment smaller than `sizeof(void*)`,
or alignment that is not a power of two. It also rejects size arithmetic that
cannot accommodate alignment padding and a conservative reserve of two pointer
widths before entering the CRT. A valid request can still return null when the
CRT cannot allocate it. These checks avoid invoking the CRT invalid-parameter
handler for malformed service inputs. Microsoft's
[`_aligned_malloc` documentation](https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/aligned-malloc?view=msvc-170)
specifies the power-of-two requirement, invalid-input behavior, and paired free.

There is no allocation-failure switch or injected allocator in the production
implementation. Test wrappers may implement the interface independently.

## Counter and conversion

`Sample` uses the real Windows SDK `QueryPerformanceCounter`. Its frequency is
obtained once through `QueryPerformanceFrequency` and cached in a thread-safe
function-local static. Failed calls, nonpositive signed frequencies, and
negative signed counter values produce an invalid, zeroed `ClockSample`.
Microsoft documents the counter frequency as fixed at system boot and suitable
for caching in
[`QueryPerformanceFrequency`](https://learn.microsoft.com/en-us/windows/win32/api/profileapi/nf-profileapi-queryperformancefrequency).
Counter values are counts used to measure intervals, as documented for
[`QueryPerformanceCounter`](https://learn.microsoft.com/en-us/windows/win32/api/profileapi/nf-profileapi-queryperformancecounter).
This implementation does not emulate a GameCube clock.

`ElapsedMicroseconds` computes the exact mathematical floor of
`(end.ticks - begin.ticks) * 1,000,000 / frequency` using unsigned integers. It
first separates whole seconds and the remaining ticks. The fractional term
uses twenty steps of binary multiplication with a quotient and bounded
remainder, comparing each addition with the complementary remainder. It never
forms the potentially overflowing product of remaining ticks and 1,000,000.
It requires neither floating-point arithmetic nor a 128-bit integer extension.

The conversion rejects invalid samples, zero or changed frequency, backwards
ticks, whole-second overflow, and overflow when adding the fractional result.
Every rejection clears the output to zero. Zero-duration and sub-microsecond
intervals are valid and can return zero. Synthetic samples can cover the full
unsigned 64-bit domain even though production samples must first pass the
signed Windows result checks.

## Verified checks

On 2026-11-22, a separate local probe compiled the staged production source and
`tests/task_services_tests.cpp` with Visual Studio 2022 MSVC 19.44.35230.0,
Windows SDK 10.0.26100.0, C++17, and Win32. Both Release and Debug compiled and
ran with `/W4 /WX /permissive- /fp:precise`, reporting zero failures.

- Twenty fixed successful conversion vectors cover floor rounding, small
  intervals, `UINT64_MAX` results, and frequencies/remainders large enough to
  overflow a direct 64-bit multiplication. Ten rejection vectors cover bad
  samples, changed/zero frequency, backwards ticks, and both overflow paths.
  A separate successful check subtracts ticks near the unsigned limit.
- Thirty-two actual CRT allocations cover eight alignments from the pointer
  width through 65,536 bytes and four allocation sizes. The tests check the
  address alignment, inspect real aligned-CRT allocation metadata, write and
  read every requested byte, and free every allocation. Debug also verifies
  heap consistency.
- Twelve malformed or arithmetically overflowing allocation requests return
  null under a test-only CRT invalid-parameter counting handler. Its count
  remains zero.
- Direct SDK counter reads bracket a production `Sample`; its count lies
  between those reads and its frequency equals a direct SDK frequency query.
  A later production sample advances and converts to positive microseconds.
  Both tested processes observed a 10,000,000 Hz frequency. The observed
  elapsed durations are measurements, not fixed timing expectations.
- The Release executable's PE headers identify x86. Its import table contains
  `QueryPerformanceCounter`, `QueryPerformanceFrequency`, `_aligned_malloc`,
  and `_aligned_free`, confirming linkage to the real host APIs.

The conversion vectors are synthetic arithmetic checks. The allocation and
counter checks execute the production Windows services. Neither forces Windows
API failure or proves GameCube/retail timing parity. The probe, build outputs,
executables, and local reports remain outside authored source staging. No
Windows SDK implementation or proprietary console SDK source is copied into
this component.

## Main integration

Checkpoint 0.17 links the actual services into the native task library and
HeroesTaskInspect. The service suite passes in the main Win32 Release and Debug
builds and an isolated Win32 Release AddressSanitizer build. All 37 main Release
CTest groups pass; all three task groups pass Debug and AddressSanitizer. Retained
production maps resolve QPC to Kernel32 and the aligned pair to the matching real
CRT. Reports and binaries remain ignored. No original heap or profiling parity
is asserted.
