#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>

namespace port::tasks {
struct ClockSample {
    bool ok = false;
    std::uint64_t ticks = 0;
    std::uint64_t frequency = 0;
};

// Host services, separate from reconstructed task ordering and GameCube ABI.
// Production uses real paired aligned CRT allocation and the Windows counter.
class Services {
public:
    virtual ~Services() = default;
    virtual void* Allocate(std::size_t bytes, std::size_t alignment) noexcept = 0;
    virtual void Free(void* storage) noexcept = 0;
    virtual ClockSample Sample() noexcept = 0;
};

std::shared_ptr<Services> MakeHostServices();

// Exact floor of elapsed counter ticks converted to microseconds. Rejects
// invalid samples, frequency changes, backwards ticks and uint64 overflow.
// Failure clears microseconds; this does not implement frame pacing.
bool ElapsedMicroseconds(ClockSample begin, ClockSample end,
                         std::uint64_t& microseconds) noexcept;
} // namespace port::tasks
