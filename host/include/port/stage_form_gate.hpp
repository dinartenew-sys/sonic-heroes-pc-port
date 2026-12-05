#pragma once

#include "port/stage_spring.hpp"

#include <array>
#include <cstdint>
#include <optional>

// Form gate, SET id 0x26 (TObjFormGate + TObjFormGateSub, editor id 38). Source observations
// (src/rel/formgate_*.cpp; stage01D formgateSubCclInfo, the gate and sub constructors, still assembly):
// - Parameters "cff": kind s8 at 0 (0 speed/blue, 1 fly/yellow, 2 power/red), width f32 at 4, height f32 at 8.
//   SetParameter halves the width; the height only raises the gate's own top record.
// - The constructor spawns one TObjFormGateSub at the gate's position and angles, with the halved width as an
//   offset. Its trigger is one box record (form 4): centre (0, 14, 10), half extents (20 + offset, 14, 4).
// - TObjFormGateSub::Exec state 0: the first touching member that is the team leader (and not in states 0x3B or
//   0x3C) passes the gate; fn_80091830 then sets the formation (kind 0 -> 0, 1 -> 2, 2 -> 1). State 1 waits until
//   no leader touches the trigger, then the gate can be used again.
// Host simplifications, not retail parity: the leader's body sphere centre is swept along its frame motion
// against the box grown by the body radius (not the CCL hit list); the box uses the placement's full angles but
// not the record's own angles (0, 0, 0x4000); the gate's poles and top bar are not solid; the 0x3B/0x3C state
// exception, effects and sound are not modelled.
namespace port::stage_form_gate {
inline constexpr std::uint16_t kObjectId = 0x26;
inline constexpr float kWidthScale = 0.5f;                         // rodata 0x1044
inline constexpr float kBoxHalfX = 20, kBoxHalfY = 14, kBoxHalfZ = 4; // formgateSubCclInfo a, b, c
inline constexpr float kBoxCentreY = 14, kBoxCentreZ = 10;
inline constexpr float kMaxExtent = 1000;
using Point = stage_spring::Point;
using Angles = stage_spring::Angles;
using Motion = stage_spring::Motion;

// Shared swept box test: the earliest fraction (0..1) at which the segment a -> b, in the box frame with the box
// centred at the origin, is inside the half extents; nothing when it never is.
std::optional<double> SweptBoxEntry(const Point& a, const Point& b, const std::array<float, 3>& half) noexcept;
bool InsideBox(const Point& p, const std::array<float, 3>& half) noexcept;

enum class Kind : std::uint8_t { Speed = 0, Fly = 1, Power = 2 };
// Team role (0 speed, 1 power, 2 fly) the gate makes leader.
unsigned FormationRole(Kind kind) noexcept;

struct Parameters { Kind kind = Kind::Speed; float width = 0, height = 0; }; // width already halved
// Explicit big-endian SET payload; kinds above 2 and out-of-range sizes are rejected.
Parameters Decode(const std::array<std::uint8_t, 32>& payload);

class Gate final {
public:
    // body_radius: the member sphere's radius, its centre that far above the feet.
    Gate(Point position, Angles angles, Parameters parameters, float body_radius);
    // One frame of the leader's motion. Returns the role to make leader on the frame the leader enters an armed
    // gate; the gate re-arms once the leader is outside the trigger at the end of a frame.
    std::optional<unsigned> Step(const Motion& leader);
    bool Passed() const noexcept { return passed_; }
    const Point& Position() const noexcept { return position_; }
    const Angles& Rotation() const noexcept { return angles_; }
    const Parameters& Settings() const noexcept { return parameters_; }
    float HalfWidth() const noexcept { return kBoxHalfX + parameters_.width; }
    std::uint64_t Passes() const noexcept { return passes_; }
private:
    Point Local(const Point& feet) const noexcept;
    Point position_{};
    Angles angles_{};
    stage_spring::Basis basis_{};
    Parameters parameters_;
    float body_radius_ = 0;
    bool passed_ = false;
    std::uint64_t passes_ = 0;
};
} // namespace port::stage_form_gate
