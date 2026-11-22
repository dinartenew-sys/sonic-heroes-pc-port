#pragma once
#include <array>
#include <cstdint>

// Authored literal expectations from the pinned setObj.cpp source, before the
// native SET runtime implementation was available. These are not retail data.
namespace set_runtime_expectations {
struct LifecycleFlags {
    std::uint32_t initial, after_bind, after_destroy_mode0, after_destroy_mode1, after_end;
};
inline constexpr std::array<LifecycleFlags, 5> lifecycle_flags{{
    {0x00000001u, 0x00000003u, 0x00000001u, 0x00000000u, 0x00000000u},
    {0x00000005u, 0x00000003u, 0x00000001u, 0x00000000u, 0x00000000u},
    {0x00000011u, 0x00000013u, 0x00000001u, 0x00000000u, 0x00000000u},
    {0x00000415u, 0x00000413u, 0x00000401u, 0x00000400u, 0x00000400u},
    {0x80000015u, 0x80000013u, 0x80000001u, 0x80000000u, 0x80000000u},
}};
struct AngleBits { std::uint32_t initial, after_one, after_600; };
inline constexpr std::array<AngleBits, 4> angle_bits{{
    {0x00000000u, 0x0000038eu, 0x000854d0u},
    {0xfffffc72u, 0x00000000u, 0x00085142u},
    {0x7fffffffu, 0x8000038du, 0x800854cfu},
    {0xfffffff0u, 0x0000037eu, 0x000854c0u},
}};
} // namespace set_runtime_expectations
