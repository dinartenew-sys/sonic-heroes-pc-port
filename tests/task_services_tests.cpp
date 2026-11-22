#include "port/task_services.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <crtdbg.h>
#include <malloc.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>

namespace {
using port::tasks::ClockSample;
using port::tasks::ElapsedMicroseconds;

int failures = 0;
int invalidParameterCalls = 0;

void Check(bool passed, const char* description) {
    if (!passed) {
        ++failures;
        std::fprintf(stderr, "FAIL: %s\n", description);
    }
}

void __cdecl CountInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*,
                                   unsigned int, std::uintptr_t) {
    ++invalidParameterCalls;
}

void TestConversion() {
    // Fixed, independently calculated integer expectations. In particular, the
    // huge-frequency cases require a mathematical product wider than uint64_t.
    struct Vector {
        std::uint64_t elapsed;
        std::uint64_t frequency;
        std::uint64_t expected;
    };
    constexpr std::uint64_t maximum = (std::numeric_limits<std::uint64_t>::max)();
    constexpr Vector vectors[] = {
        {0, 1, 0},
        {1, 1, 1000000},
        {1, 3, 333333},
        {2, 3, 666666},
        {8, 7, 1142857},
        {9999999, 10000000, 999999},
        {10000001, 10000000, 1000000},
        {18446744073709ULL, 1, 18446744073709000000ULL},
        {36893488147419ULL, 2, 18446744073709500000ULL},
        {maximum, 1000000, maximum},
        {maximum - 1, maximum, 999999},
        {maximum, maximum, 1000000},
        {maximum, maximum - 1, 1000000},
        {9223372036854775808ULL, maximum, 500000},
        {9223372036854775807ULL, maximum, 499999},
        {9223372036854775808ULL, 9223372036854775809ULL, 999999},
        {maximum, 9223372036854775808ULL, 1999999},
        {1000002, 1000003, 999999},
        {1, maximum, 0},
        {0, maximum, 0},
    };
    for (const auto& vector : vectors) {
        std::uint64_t result = 42;
        const bool ok = ElapsedMicroseconds({true, 0, vector.frequency},
                                            {true, vector.elapsed, vector.frequency}, result);
        Check(ok && result == vector.expected, "exact elapsed conversion vector");
    }
    std::uint64_t result = 42;
    Check(ElapsedMicroseconds({true, maximum - 100, 3}, {true, maximum, 3}, result) &&
              result == 33333333,
          "ticks near uint64 limit subtract without wrapping");

    struct InvalidVector { ClockSample begin; ClockSample end; };
    constexpr InvalidVector invalid[] = {
        {{false, 0, 1}, {true, 1, 1}},
        {{true, 0, 1}, {false, 1, 1}},
        {{true, 0, 0}, {true, 1, 0}},
        {{true, 0, 1}, {true, 1, 0}},
        {{true, 0, 1}, {true, 1, 2}},
        {{true, 2, 1}, {true, 1, 1}},
        {{true, 0, 1}, {true, 18446744073710ULL, 1}},
        {{true, 0, 3}, {true, 55340232221129ULL, 3}},
        {{true, 0, 999999}, {true, maximum, 999999}},
        {{true, 0, 1}, {true, maximum, 1}},
    };
    for (const auto& vector : invalid) {
        result = maximum;
        Check(!ElapsedMicroseconds(vector.begin, vector.end, result) && result == 0,
              "invalid or overflowing conversion clears output");
    }
    std::printf("elapsed conversion: %zu fixed success vectors, %zu rejection vectors\n",
                sizeof(vectors) / sizeof(vectors[0]), sizeof(invalid) / sizeof(invalid[0]));
}

void TestRealAllocation(port::tasks::Services& services) {
    constexpr std::size_t alignments[] = {sizeof(void*), 8, 16, 32, 64, 256, 4096, 65536};
    constexpr std::size_t sizes[] = {1, 3, 31, 4097};
    for (const auto alignment : alignments) {
        for (const auto bytes : sizes) {
            void* const storage = services.Allocate(bytes, alignment);
            Check(storage != nullptr, "real CRT allocation succeeds");
            if (storage == nullptr) {
                continue;
            }
            Check(reinterpret_cast<std::uintptr_t>(storage) % alignment == 0,
                  "real CRT storage satisfies requested alignment");
            Check(::_aligned_msize(storage, alignment, 0) >= bytes,
                  "storage has real aligned CRT metadata");
            auto* const data = static_cast<unsigned char*>(storage);
            for (std::size_t index = 0; index < bytes; ++index) {
                data[index] = static_cast<unsigned char>(index % 251);
            }
            for (std::size_t index = 0; index < bytes; ++index) {
                Check(data[index] == static_cast<unsigned char>(index % 251),
                      "every allocated byte remains writable and readable");
            }
            services.Free(storage);
        }
    }
    services.Free(nullptr);

    struct InvalidAllocation { std::size_t bytes; std::size_t alignment; };
    constexpr std::size_t maximum = (std::numeric_limits<std::size_t>::max)();
    constexpr std::size_t highestPower = std::size_t{1} <<
        (std::numeric_limits<std::size_t>::digits - 1);
    constexpr InvalidAllocation invalid[] = {
        {0, sizeof(void*)}, {1, 0}, {1, 1}, {1, 2}, {1, 3}, {1, 6},
        {1, sizeof(void*) + 1}, {maximum, sizeof(void*)}, {maximum, highestPower},
        {maximum - 7, 8}, {maximum - highestPower, highestPower}, {1, maximum},
    };
    const auto previous = ::_set_thread_local_invalid_parameter_handler(CountInvalidParameter);
    for (const auto& vector : invalid) {
        Check(services.Allocate(vector.bytes, vector.alignment) == nullptr,
              "invalid allocation is rejected before CRT entry");
    }
    ::_set_thread_local_invalid_parameter_handler(previous);
    Check(invalidParameterCalls == 0, "invalid allocation never invokes CRT invalid-parameter handler");
#ifdef _DEBUG
    Check(::_CrtCheckMemory() != 0, "debug CRT heap remains consistent");
#endif
    std::printf("real CRT allocation: 32 write/read/free cases, 12 prevalidated rejections\n");
}

void TestRealWindowsClock(port::tasks::Services& services) {
    LARGE_INTEGER nativeFrequency{};
    LARGE_INTEGER before{};
    LARGE_INTEGER after{};
    Check(::QueryPerformanceFrequency(&nativeFrequency) != FALSE && nativeFrequency.QuadPart > 0,
          "installed Windows performance frequency is available");
    Check(::QueryPerformanceCounter(&before) != FALSE && before.QuadPart >= 0,
          "native counter before host sample succeeds");
    const ClockSample first = services.Sample();
    Check(::QueryPerformanceCounter(&after) != FALSE && after.QuadPart >= 0,
          "native counter after host sample succeeds");
    Check(first.ok && first.frequency == static_cast<std::uint64_t>(nativeFrequency.QuadPart),
          "production sample exposes actual Windows frequency");
    Check(first.ok && first.ticks >= static_cast<std::uint64_t>(before.QuadPart) &&
              first.ticks <= static_cast<std::uint64_t>(after.QuadPart),
          "production sample is bracketed by real Windows counter reads");
    ::Sleep(2);
    const ClockSample second = services.Sample();
    Check(second.ok && second.frequency == first.frequency && second.ticks > first.ticks,
          "real counter advances and cached frequency stays stable");
    std::uint64_t elapsed = 0;
    Check(ElapsedMicroseconds(first, second, elapsed) && elapsed > 0,
          "real counter interval converts to positive microseconds");
    std::printf("real Windows QPC: frequency=%llu Hz, observed interval=%llu us\n",
                static_cast<unsigned long long>(first.frequency),
                static_cast<unsigned long long>(elapsed));
}
} // namespace

int main() {
    static_assert(sizeof(void*) == 4, "This test proves the initial Win32 host target.");
    TestConversion();
    const auto services = port::tasks::MakeHostServices();
    Check(services != nullptr, "production host services are constructed");
    if (services) {
        TestRealAllocation(*services);
        TestRealWindowsClock(*services);
    }
    std::printf("task services: %s (%d failures)\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
}
