#pragma once

#include "port/ccl_engine.hpp"
#include "port/stage_ccl.hpp"

#include <array>
#include <cstddef>
#include <cstdint>

// ADR-0001 phase 1: shadow adapter. Runs the opt-in pair engine over the three team bodies and a
// stage_ccl::World's records and REPORTS what the engine would do. It never writes to Team:
// callers pass feet positions in and read ShadowResult out. Synthetic interpreter-derived
// expectations, not retail parity. Team bodies are resolved one at a time against the static
// records (the legacy World semantics); team-versus-team pairs are not run in this phase.
namespace port::stage_ccl_frame {

struct ShadowResult {
    ccl_shapes::Vec3 position{}; // engine form-9 centre after the frame
    std::uint16_t flags = 0;     // owner flag halfword
    std::uint16_t hit_count = 0;
    bool moved = false;
    std::size_t unmodelled_calls = 0;
};

class Shadow final {
public:
    Shadow(const stage_ccl::World& world, ccl_shapes::PushSide body, float radius);
    // `feet` and `previous_feet` are the Team's foot positions; the form-9 centre is one radius above.
    std::array<ShadowResult, 3> Run(const std::array<ccl_shapes::Vec3, 3>& feet,
                                    const std::array<ccl_shapes::Vec3, 3>& previous_feet);
private:
    const stage_ccl::World& world_;
    ccl_shapes::PushSide body_;
    float radius_;
};

} // namespace port::stage_ccl_frame
