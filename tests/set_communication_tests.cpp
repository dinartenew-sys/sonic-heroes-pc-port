#include "port/set_communication.hpp"

#include <atomic>
#include <iostream>
#include <thread>

// Every runtime flag and ID is authored. No serialized SET data or game asset
// supplies activation state or an expected list.
namespace {
using namespace port::set_communication;
std::size_t checks = 0, failures = 0, sequentialQueries = 0;
void Check(bool condition, const char* label) {
    ++checks;
    if (!condition) {
        if (failures < 12) std::cerr << "FAIL: " << label << '\n';
        ++failures;
    }
}
std::vector<std::uint16_t> Expected(const RuntimeTable& runtime, std::uint8_t id) {
    // Independent expectation: stable filtering of slot indices. No pointers,
    // source call, native record view or linked-list algorithm is involved.
    std::vector<std::uint16_t> slots;
    for (std::size_t i = 0; i < runtime.size(); ++i)
        if ((runtime[i].condition_flags & 1u) != 0 && runtime[i].communication_id == id)
            slots.push_back(static_cast<std::uint16_t>(i));
    return slots;
}
bool Matches(const Result& result, const std::vector<std::uint16_t>& slots) {
    if (!result.ok || !result.error.empty() || result.entries.size() != slots.size()) return false;
    if (result.head != (slots.empty() ? kNoSlot : slots.front()) ||
        result.tail != (slots.empty() ? kNoSlot : slots.back())) return false;
    for (std::size_t i = 0; i < slots.size(); ++i) {
        if (result.entries[i].slot != slots[i] || result.entries[i].previous != (i ? slots[i - 1] : kNoSlot) ||
            result.entries[i].next != (i + 1 < slots.size() ? slots[i + 1] : kNoSlot)) return false;
    }
    return true;
}
bool Equal(const RuntimeTable& first, const RuntimeTable& second) {
    for (std::size_t i = 0; i < first.size(); ++i)
        if (first[i].condition_flags != second[i].condition_flags ||
            first[i].communication_id != second[i].communication_id) return false;
    return true;
}
Result Run(const RuntimeTable& runtime, std::uint8_t id, const char* label) {
    const auto saved = runtime;
    const auto slots = Expected(runtime, id);
    auto result = Rebuild(runtime, id);
    ++sequentialQueries;
    Check(Matches(result, slots), label);
    Check(Equal(runtime, saved), "caller runtime fields are unchanged");
    return result;
}
void BoundaryCases() {
    RuntimeTable runtime{};
    Check(kEntryCount == 2048 && kNoSlot > kEntryCount - 1, "public slot count and absent sentinel");
    auto empty = Run(runtime, 0, "empty table for ID zero");
    Check(empty.head == kNoSlot && empty.tail == kNoSlot, "empty endpoints do not alias valid slot zero");
    Run(runtime, 255, "empty table for maximum byte ID");
    runtime[0] = {1, 0};
    auto first = Run(runtime, 0, "single eligible slot zero");
    Check(first.entries.size() == 1 && first.entries[0].previous == kNoSlot && first.entries[0].next == kNoSlot,
          "single-node endpoints terminate in both directions");
    runtime[2047] = {1, 255};
    Run(runtime, 255, "single eligible last slot and maximum ID");
    Run(runtime, 1, "active records with other communication IDs excluded");
    for (auto& entry : runtime) entry = {0xffffffffu, 255};
    auto full = Run(runtime, 255, "full table builds ordered bidirectional list");
    Check(full.head == 0 && full.tail == 2047 && full.entries.size() == 2048, "all entries are representable without sentinel collision");
    Run(runtime, 0, "full table for another ID yields empty list");
    runtime = {};
    constexpr std::array<std::uint32_t, 9> flags{0, 1, 2, 3, 4, 0x80000000u, 0x80000001u, 0xfffffffeu, 0xffffffffu};
    for (std::size_t i = 0; i < flags.size(); ++i) runtime[i * 239] = {flags[i], 73};
    auto bitCases = Run(runtime, 73, "only low bit controls runtime membership; other condition bits preserved");
    Check(Matches(bitCases, {239,717,1434,1912}), "explicit low-bit flag expectations independent of other bits");
    for (unsigned int bit = 0; bit < 32; ++bit) {
        runtime = {}; runtime[17] = {std::uint32_t{1} << bit, 0};
        const auto result = Run(runtime, 0, "every single flag bit");
        Check(result.entries.size() == (bit ? 0u : 1u), "only bit zero is the active flag");
    }
}
void ExhaustSlotsAndIds() {
    RuntimeTable runtime{};
    for (std::size_t slot = 0; slot < kEntryCount; ++slot) {
        runtime = {};
        const auto id = static_cast<std::uint8_t>(slot & 255u);
        runtime[slot] = {3, id};
        Run(runtime, id, "every table slot can be the sole list member");
    }
    for (std::size_t slot = 0; slot < kEntryCount; ++slot)
        runtime[slot] = {static_cast<std::uint32_t>((slot % 3) ? 0x80000001u : 0xfffffffeu),
                         static_cast<std::uint8_t>((slot * 73u + slot / 256u) & 255u)};
    for (unsigned int id = 0; id < 256; ++id)
        Run(runtime, static_cast<std::uint8_t>(id), "every communication ID over sparse interleaved records");
}
void FreshnessAndLifetime() {
    Result kept;
    std::vector<std::uint16_t> expected;
    {
        RuntimeTable temporary{};
        for (std::size_t slot = 0; slot < kEntryCount; ++slot)
            temporary[slot] = {(slot % 2) ? 1u : 0u, static_cast<std::uint8_t>((slot % 5) ? 0 : 255)};
        kept = Run(temporary, 0, "snapshot of temporary runtime table");
        expected = Expected(temporary, 0);
        temporary = {};
        Check(Matches(kept, expected), "snapshot survives caller mutation");
        Run(temporary, 0, "fresh call clears earlier native membership and links");
    }
    Check(Matches(kept, expected), "snapshot survives caller destruction and arena reuse");
    auto altered = kept;
    if (!altered.entries.empty()) altered.entries[0] = {2047,2047,2047};
    Check(Matches(kept, expected), "independent result copies cannot mutate each other");
    RuntimeTable other{};
    other[0] = {1, 255}; other[2047] = {1, 255};
    for (unsigned int iteration = 0; iteration < 64; ++iteration) {
        const auto id = static_cast<std::uint8_t>((iteration % 2) ? 0 : 255);
        other[0].condition_flags ^= 1u;
        other[2047].communication_id = id;
        Run(other, id, "repeated queries change activation and IDs with no retained caller state");
    }
    Check(Matches(kept, expected), "long-lived snapshot stays unchanged across unrelated queries");
}
void ConcurrentQueries() {
    constexpr std::size_t threadCount = 8, callsPerThread = 64;
    std::atomic<unsigned int> ready{0}, mismatch{0};
    std::atomic<bool> start{false};
    std::array<std::thread, threadCount> workers;
    for (std::size_t worker = 0; worker < threadCount; ++worker) {
        workers[worker] = std::thread([worker, &ready, &mismatch, &start] {
            RuntimeTable runtime{};
            const auto id = static_cast<std::uint8_t>((worker * 37u) & 255u);
            for (std::size_t slot = 0; slot < runtime.size(); ++slot)
                runtime[slot] = {((slot + worker) % (worker + 2)) ? 1u : 0u,
                    static_cast<std::uint8_t>((slot % 3) ? id : (id ^ 0xffu))};
            ++ready;
            while (!start.load()) std::this_thread::yield();
            for (std::size_t call = 0; call < callsPerThread; ++call) {
                runtime[(call * 31u + worker) % kEntryCount].condition_flags ^= 1u;
                const auto expected = Expected(runtime, id);
                const auto result = Rebuild(runtime, id);
                if (!Matches(result, expected)) ++mismatch;
            }
        });
    }
    while (ready.load() != threadCount) std::this_thread::yield();
    start = true;
    for (auto& worker : workers) worker.join();
    Check(mismatch.load() == 0, "eight threads with independent tables/IDs receive 512 uncontaminated snapshots");
    Run({}, 255, "sequential call remains fresh after concurrent traffic");
}
} // namespace
int main() {
    BoundaryCases(); ExhaustSlotsAndIds(); FreshnessAndLifetime(); ConcurrentQueries();
    std::cout << checks << " authored SET communication checks across " << sequentialQueries
              << " sequential queries and 512 concurrent queries; " << failures << " failures\n";
    return failures ? 1 : 0;
}
