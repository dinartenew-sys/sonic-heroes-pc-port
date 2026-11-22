#include "port/stage_locator.hpp"

#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace {
using port::stage_locator::LookupStart;
using port::stage_locator::Start;
using Slots = std::array<std::int32_t, 2>;

void Check(bool value, const char* detail) {
    if (!value) throw std::runtime_error(detail);
}

std::uint32_t FloatBits(float value) {
    std::uint32_t bits;
    static_assert(sizeof(bits) == sizeof(value));
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
}

std::array<std::uint32_t, 7> Words(const Start& start) {
    return {FloatBits(start.x), FloatBits(start.y), FloatBits(start.z),
            static_cast<std::uint32_t>(start.yaw), static_cast<std::uint32_t>(start.formation),
            static_cast<std::uint32_t>(start.state), start.data};
}

void NativeChecks() {
    Check(!LookupStart(-1, 0) && !LookupStart(1000, 0), "Unexpected unknown-stage result");
    Check(!LookupStart(2, -1) && !LookupStart(2, 4), "Invalid team accepted");
    Check(!LookupStart(2, 0, Slots{-1, 0}) && !LookupStart(2, 0, Slots{0, 4}),
          "Invalid versus slot accepted");
    int single_starts = 0, versus_stages = 0;
    for (int stage = 0; stage < 64; ++stage) {
        for (int team = 0; team < 4; ++team) {
            if (LookupStart(stage, team)) ++single_starts;
        }
        const auto first = LookupStart(stage, 0, Slots{0, 1});
        const auto second = LookupStart(stage, 1, Slots{0, 1});
        Check(bool(first) == bool(second), "Only one versus start found");
        Check(!LookupStart(stage, 3, Slots{0, 1}), "Unrepresented versus team accepted");
        if (first) {
            ++versus_stages;
            Check(Words(*LookupStart(stage, 2, Slots{2, 2})) == Words(*first),
                  "Duplicate team did not select first slot");
            Check(Words(*LookupStart(stage, 2, Slots{3, 2})) == Words(*second),
                  "Versus team did not select second slot");
        }
    }
    Check(single_starts == 39 * 4 && versus_stages == 23, "Pinned locator coverage differs");
}

// Each request comes from the optional local DOL reader. Preserve all float
// bits and signed angle bits during comparison; only counts go to stdout.
void CompareReference() {
    int stage, team, first, second, count = 0;
    while (std::cin >> stage) {
        int present;
        Check(bool(std::cin >> team >> first >> second >> present), "Incomplete reference request");
        std::optional<Slots> slots;
        if (first != -1) slots = Slots{first, second};
        const auto result = LookupStart(stage, team, slots);
        Check(result.has_value() == (present != 0), "DOL lookup presence differs");
        if (result) {
            for (auto word : Words(*result)) {
                std::uint32_t expected = 0;
                Check(bool(std::cin >> expected) && expected == word, "DOL locator field differs");
            }
        }
        ++count;
    }
    Check(std::cin.eof() && count > 0, "Reference input failed");
    std::cout << count << " DOL locator selections matched.\n";
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc == 2 && std::string_view(argv[1]) == "--compare-input") CompareReference();
        else if (argc == 1) {
            NativeChecks();
            std::cout << "Stage locator checks passed (156 single-team starts, 23 versus stages).\n";
        } else throw std::runtime_error("Unexpected stage locator test option");
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
