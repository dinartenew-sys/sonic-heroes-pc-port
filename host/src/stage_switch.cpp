#include "port/stage_switch.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

// Semantic adaptation of Jovinull/sonicheroes, MIT, copyright (c) 2026
// Jovinull, commit c1a87472d74ce6a82051d9340e4c4f1e32276c53:
// switch_update.cpp and switch_ctor.cpp. See docs/STAGE_SWITCHES.md.
namespace port::stage_switch {
namespace {
bool Contact(const Motion& motion, const State& state) noexcept {
    double enter = 0, leave = 1;
    constexpr double low[] = {-8,0,-8}, high[] = {8,4,8};
    for (unsigned axis = 0; axis < 3; ++axis) {
        double start = 0, delta = 0;
        for (unsigned k = 0; k < 3; ++k) {
            start += (static_cast<double>(motion.before[k])-state.position[k])*state.basis[axis][k];
            delta += (static_cast<double>(motion.after[k])-motion.before[k])*state.basis[axis][k];
        }
        // Fixed tolerance in local units, independent of placement distance.
        if (delta == 0) {
            if (start < low[axis]-1e-5 || start > high[axis]+1e-5) return false;
        } else {
            const double a = (low[axis]-1e-5-start)/delta, b = (high[axis]+1e-5-start)/delta;
            enter = (std::max)(enter,(std::min)(a,b));
            leave = (std::min)(leave,(std::max)(a,b));
            if (enter > leave) return false;
        }
    }
    return true;
}
}
Parameters Decode(const std::array<std::uint8_t, 32>& p) {
    if (p[0] > 3 || p[1] > 1 || p[3] > 1)
        throw std::invalid_argument("Invalid switch type, reference mode or sound flag");
    return {p[0], p[1] != 0, p[2], p[3] != 0};
}
Logic Update(unsigned type, Logic previous, bool contact, bool all_active, bool blocked) {
    if (type > 3 || previous.state < 0 || previous.state > 2)
        throw std::invalid_argument("Invalid switch state");
    if (blocked) return previous;
    auto next = previous;
    next.pressed = contact;
    switch (type) {
    case 0: if (contact && !previous.pressed) next.state = previous.state == 0 ? 2 : 0; break;
    case 1: next.state = contact ? 2 : 0; break;
    case 2: if (contact) next.state = 2; break;
    case 3: next.state = all_active ? 2 : contact ? 1 : 0; break;
    }
    return next;
}
Switch::Switch(Point position, Angles angles, Parameters parameters, std::int32_t restored) {
    if (!stage_spring::Valid({position,position}) || parameters.type > 3 || restored < 0 || restored > 2)
        throw std::invalid_argument("Invalid switch placement or saved state");
    state_.position = position; state_.angles = angles;
    state_.basis = stage_spring::Orientation(angles);
    state_.parameters = parameters;
    state_.logic.state = restored;
    state_.visible = !parameters.reference;
}
void Switch::Step(const std::optional<std::array<Motion, 3>>& motions, bool all_active, bool reference_active) {
    if (motions) for (const auto& motion : *motions)
        if (!stage_spring::Valid(motion)) throw std::invalid_argument("Invalid switch contact motion");
    if (!state_.visible) { state_.visible = reference_active; return; }
    const bool contact = motions && std::any_of(motions->begin(),motions->end(),
        [&](const Motion& motion) { return Contact(motion,state_); });
    const auto next = Update(state_.parameters.type,state_.logic,contact,all_active);
    if (next.state != state_.logic.state) ++state_.transitions;
    state_.logic = next;
}
} // namespace port::stage_switch
