#include "port/stage_locator.hpp"

#include <cstdlib>
#include <mutex>

// Private bindings for the four external symbols of the pinned translation unit.
// Its timer callback is unreachable from SearchStartStageLocator.
#define lbl_8029C310 port_locator_action
#define lbl_8042C180 port_locator_mode
#define lbl_80303DC8 port_locator_teams
#define fn_80018F38 port_locator_unavailable_timeover
namespace port::stage_locator::source {
#include PORT_STAGE_LOCATOR_SOURCE

namespace {
MODESWITCH mode{};
TObjTeam teams[2]{};
std::mutex lookup_mutex;
}
extern "C" {
ACTION port_locator_action{};
MODESWITCH* port_locator_mode = &mode;
TObjTeam* port_locator_teams[4]{};
void port_locator_unavailable_timeover() { std::abort(); }
}
} // namespace port::stage_locator::source
#undef fn_80018F38
#undef lbl_80303DC8
#undef lbl_8042C180
#undef lbl_8029C310

namespace port::stage_locator {

std::optional<Start> LookupStart(std::int32_t stage_id, std::int32_t team_kind,
    std::optional<std::array<std::int32_t, 2>> versus_teams) {
    const auto valid_kind = [](std::int32_t kind) { return kind >= 0 && kind < 4; };
    if (!valid_kind(team_kind) ||
        (versus_teams && (!valid_kind((*versus_teams)[0]) || !valid_kind((*versus_teams)[1])))) {
        return std::nullopt;
    }
    std::lock_guard<std::mutex> lock(source::lookup_mutex);
    source::port_locator_action.currentStageNo = stage_id;
    source::mode.modeswitchflags[0x1e] = versus_teams ? 1 : 0;
    for (std::size_t i = 0; i < 2; ++i) {
        if (versus_teams) {
            source::teams[i].teamKind = (*versus_teams)[i];
            source::port_locator_teams[i] = &source::teams[i];
        } else {
            source::port_locator_teams[i] = nullptr;
        }
    }
    const auto* row = source::SearchStartStageLocator(team_kind);
    if (!row) return std::nullopt;
    return Start{row->pos.x, row->pos.y, row->pos.z, row->angy,
                 static_cast<std::int32_t>(row->formation),
                 static_cast<std::int32_t>(row->state), row->data};
}

} // namespace port::stage_locator
