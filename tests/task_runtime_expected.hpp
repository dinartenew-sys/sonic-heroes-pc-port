#pragma once

#include <array>
#include <cstdint>

namespace task_test_expectations {
// Authored trace specifications derived directly from Task.cpp:449..482 at
// Jovinull/sonicheroes 2bef91384a8b4bf9ad3cec57b8e8bd0f06c0c208.
// The fixture is parent -> [P -> C, S]. Labels beginning ~ denote the
// most-derived destructor body; base destruction subsequently visits children.
// This literal table is deliberately independent of the runtime implementation.
struct FlagCase {
    std::uint16_t flags;
    const char* trace;
    bool survives;
    std::uint16_t remaining_flags;
    unsigned int remaining_children;
};
inline constexpr std::array<FlagCase, 32> kExecFlagCases{{
    {0x00, "P C S", true, 0x00, 1},
    {0x01, "~P ~C S", false, 0x00, 0},
    {0x02, "~C P S", true, 0x00, 0},
    {0x03, "~P ~C S", false, 0x00, 0},
    {0x04, "S", true, 0x04, 1},
    {0x05, "~P ~C S", false, 0x00, 0},
    {0x06, "~C P S", true, 0x04, 0},
    {0x07, "~P ~C S", false, 0x00, 0},
    {0x08, "S", true, 0x08, 1},
    {0x09, "~P ~C S", false, 0x00, 0},
    {0x0a, "~C P S", true, 0x08, 0},
    {0x0b, "~P ~C S", false, 0x00, 0},
    {0x0c, "S", true, 0x0c, 1},
    {0x0d, "~P ~C S", false, 0x00, 0},
    {0x0e, "~C P S", true, 0x0c, 0},
    {0x0f, "~P ~C S", false, 0x00, 0},
    {0x20, "P C S", true, 0x20, 1},
    {0x21, "S", true, 0x20, 1},
    {0x22, "~C P S", true, 0x20, 0},
    {0x23, "~C P S", true, 0x20, 0},
    {0x24, "S", true, 0x24, 1},
    {0x25, "S", true, 0x24, 1},
    {0x26, "~C P S", true, 0x24, 0},
    {0x27, "~C P S", true, 0x24, 0},
    {0x28, "S", true, 0x28, 1},
    {0x29, "S", true, 0x28, 1},
    {0x2a, "~C P S", true, 0x28, 0},
    {0x2b, "~C P S", true, 0x28, 0},
    {0x2c, "S", true, 0x2c, 1},
    {0x2d, "S", true, 0x2c, 1},
    {0x2e, "~C P S", true, 0x2c, 0},
    {0x2f, "~C P S", true, 0x2c, 0},
}};

inline constexpr std::array<const char*, 11> kRootNames{{
    "TL_SU", "TL_00", "TL_01", "TL_02", "TL_03", "TL_04", "TL_05",
    "TL_06", "TL_07", "TL_PARTICLE", "TL_TIMESTOP"
}};
// One ordinary child is attached under each root, using the same name as its
// root. Reset visits children of only the following roots, in this order.
inline constexpr const char* kResetDestruction =
    "~TL_PARTICLE ~TL_07 ~TL_06 ~TL_05 ~TL_04 ~TL_03 ~TL_02 ~TL_01 ~TL_00";
inline constexpr const char* kShutdownDestruction =
    "~TL_SU ~TL_00 ~TL_01 ~TL_02 ~TL_03 ~TL_04 ~TL_05 ~TL_06 ~TL_07 ~TL_PARTICLE ~TL_TIMESTOP";
inline constexpr const char* kForwardRootOrder =
    "TL_SU TL_00 TL_01 TL_02 TL_03 TL_04 TL_05 TL_06 TL_07 TL_PARTICLE TL_TIMESTOP";
inline constexpr const char* kPreorder = "A A1 A1a A2 B B1 C";
inline constexpr const char* kDestroyPreorder = "~A ~A1 ~A1a ~A2 ~B ~B1 ~C";
inline constexpr const char* kDisplaySleepPreorder = "B B1 C";
} // namespace task_test_expectations
