#include "port/task_services.hpp"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <malloc.h>

#include <limits>

namespace port::tasks {
namespace {
constexpr std::uint64_t microsecondsPerSecond = 1000000;

std::uint64_t HostCounterFrequency() noexcept {
    // Windows fixes the performance-counter frequency at system startup.
    static const std::uint64_t frequency = []() noexcept {
        LARGE_INTEGER value{};
        if (::QueryPerformanceFrequency(&value) == FALSE || value.QuadPart <= 0) {
            return std::uint64_t{0};
        }
        return static_cast<std::uint64_t>(value.QuadPart);
    }();
    return frequency;
}

class HostServices final : public Services {
public:
    void* Allocate(std::size_t bytes, std::size_t alignment) noexcept override {
        if (bytes == 0 || alignment < sizeof(void*) ||
            (alignment & (alignment - 1)) != 0) {
            return nullptr;
        }

        // Reserve alignment padding and a conservative pair of pointer-sized
        // metadata slots before entering the CRT. All arithmetic is checked.
        constexpr std::size_t metadataReserve = 2 * sizeof(void*);
        constexpr std::size_t maximum = (std::numeric_limits<std::size_t>::max)();
        if (alignment > maximum - metadataReserve ||
            bytes > maximum - (alignment - 1) - metadataReserve) {
            return nullptr;
        }
        return ::_aligned_malloc(bytes, alignment);
    }

    void Free(void* storage) noexcept override {
        ::_aligned_free(storage);
    }

    ClockSample Sample() noexcept override {
        const std::uint64_t frequency = HostCounterFrequency();
        LARGE_INTEGER counter{};
        if (frequency == 0 || ::QueryPerformanceCounter(&counter) == FALSE ||
            counter.QuadPart < 0) {
            return {};
        }
        return {true, static_cast<std::uint64_t>(counter.QuadPart), frequency};
    }
};

// Returns floor(remainder * 1,000,000 / frequency), with remainder < frequency.
// Long multiplication maintains the quotient and a remainder below frequency;
// comparing against the complementary remainder makes each addition safe even
// when frequency is close to UINT64_MAX. The multiplier has only twenty bits.
std::uint64_t FractionalMicroseconds(std::uint64_t remainder,
                                    std::uint64_t frequency) noexcept {
    std::uint64_t quotient = 0;
    std::uint64_t residue = 0;
    for (std::uint32_t mask = 1U << 19; mask != 0; mask >>= 1) {
        quotient *= 2;
        if (residue >= frequency - residue) {
            residue -= frequency - residue;
            ++quotient;
        } else {
            residue += residue;
        }
        if ((microsecondsPerSecond & mask) != 0) {
            if (residue >= frequency - remainder) {
                residue -= frequency - remainder;
                ++quotient;
            } else {
                residue += remainder;
            }
        }
    }
    return quotient;
}
} // namespace

std::shared_ptr<Services> MakeHostServices() {
    return std::make_shared<HostServices>();
}

bool ElapsedMicroseconds(ClockSample begin, ClockSample end,
                         std::uint64_t& microseconds) noexcept {
    microseconds = 0;
    if (!begin.ok || !end.ok || begin.frequency == 0 ||
        begin.frequency != end.frequency || end.ticks < begin.ticks) {
        return false;
    }
    const std::uint64_t elapsed = end.ticks - begin.ticks;
    const std::uint64_t seconds = elapsed / begin.frequency;
    const std::uint64_t remainder = elapsed % begin.frequency;
    constexpr std::uint64_t maximum = (std::numeric_limits<std::uint64_t>::max)();
    if (seconds > maximum / microsecondsPerSecond) {
        return false;
    }
    const std::uint64_t whole = seconds * microsecondsPerSecond;
    const std::uint64_t fraction = FractionalMicroseconds(remainder, begin.frequency);
    if (fraction > maximum - whole) {
        return false;
    }
    microseconds = whole + fraction;
    return true;
}
} // namespace port::tasks
