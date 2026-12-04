#pragma once

#include <array>
#include <cstdint>

namespace port::stage_surface {
// Narrow source-observed predicate bits, not a recovered material enum.
// fn_800574AC excludes both flags for static stage floor/ceiling probes;
// fn_800E55EC/fn_800E59D0 exclude only 0x8000 in their facing predicates.
// Applying these masks to the host foot/sphere solvers is an explicit adaptation.
constexpr bool AcceptSupport(std::uint32_t attribute) noexcept {
    return (attribute & 0x8002u) == 0;
}
constexpr bool AcceptBody(std::uint32_t attribute) noexcept {
    return (attribute & 0x8000u) == 0;
}

struct Surface {
    std::uint32_t attribute = 0; // Unmodified serialized bits; no friction mapping.
    std::uint16_t group = 0;
    // Unit geometric normal used by host support, not the opaque stored normal.
    // A degenerate triangle has a zero vector and cannot support feet.
    std::array<float,3> normal{};
};
} // namespace port::stage_surface
