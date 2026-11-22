#pragma once

#include <array>
#include <cstdint>
#include <optional>

namespace port::stage_locator {

struct Start {
    float x, y, z;
    std::int32_t yaw, formation, state;
    std::uint32_t data;
};

// Ordinary starts only. In versus mode the original selects the first occupied
// slot matching the requested team kind. Both slots here represent live teams.
std::optional<Start> LookupStart(std::int32_t stage_id, std::int32_t team_kind,
    std::optional<std::array<std::int32_t, 2>> versus_teams = std::nullopt);

} // namespace port::stage_locator
