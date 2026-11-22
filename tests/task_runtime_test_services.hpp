#pragma once

#include "port/task_services.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <unordered_set>

namespace task_tests {
// Test-only failure/counting adapter. Successful memory operations always use
// the production aligned CRT service. Only the profiling samples are authored
// deterministic inputs; no replacement OS/SDK symbol is supplied or linked.
class TestServices final : public port::tasks::Services {
public:
    TestServices() : backing_(port::tasks::MakeHostServices()) {}

    void* Allocate(std::size_t bytes, std::size_t alignment) noexcept override {
        const auto attempt = allocation_attempts++;
        if (attempt >= permit_allocations) return nullptr;
        void* storage = backing_->Allocate(bytes, alignment);
        if (!storage) return nullptr;
        try {
            live_.insert(storage);
        } catch (...) {
            backing_->Free(storage);
            return nullptr;
        }
        ++allocations;
        return storage;
    }
    void Free(void* storage) noexcept override {
        if (!storage) return;
        const auto found = live_.find(storage);
        if (found == live_.end()) { ++invalid_frees; return; }
        live_.erase(found);
        ++frees;
        backing_->Free(storage);
        if (after_free) {
            try { after_free(); } catch (...) { hook_failed = true; }
        }
    }
    port::tasks::ClockSample Sample() noexcept override {
        ++samples;
        ticks += 100;
        if (after_sample) {
            try { after_sample(); } catch (...) { hook_failed = true; }
        }
        return {clock_ok && samples != fail_sample_at, ticks, 1000000};
    }
    std::size_t Outstanding() const noexcept { return live_.size(); }
    void FailNextAllocation() noexcept { permit_allocations = allocation_attempts; }
    void PermitAllocations() noexcept { permit_allocations = (std::numeric_limits<std::size_t>::max)(); }

    std::size_t allocation_attempts = 0, allocations = 0, frees = 0, invalid_frees = 0;
    std::size_t permit_allocations = (std::numeric_limits<std::size_t>::max)();
    std::uint64_t ticks = 0;
    std::size_t samples = 0, fail_sample_at = 0;
    bool clock_ok = true;
    std::function<void()> after_free;
    std::function<void()> after_sample;
    bool hook_failed = false;
private:
    std::shared_ptr<port::tasks::Services> backing_;
    std::unordered_set<void*> live_;
};
} // namespace task_tests
