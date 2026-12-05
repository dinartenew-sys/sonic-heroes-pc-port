#pragma once

#include "port/stage_spring.hpp"

#include <array>
#include <cstdint>
#include <optional>

// Cannon, SET id 0x10 (TObjCannon, "CANNON OBJECT"). Source observations (src/rel/cannon_*.cpp; stage01D
// cannonCtor, the exec state machine fn_3_191B0 and its helpers, still assembly in the reconstruction):
// - Parameters: twelve s16 ("ssssssssssss"), three groups (S:, F:, P:) of Elevation (degrees), Azimuth
//   (degrees), No Ctrl Time (frames) and Power. The constructor turns each angle into (int)(182.04445 * deg),
//   keeps the time as the launch kind and sets the launch speed to 5 + 0.1 * power. The barrel starts at pitch
//   0 and yaw -(placement yaw).
// - Idle (state 1): the barrel turns back to pitch 0 and the placement yaw, then CatchLeaderPlayer: after a
//   wait counter, the nearest team leader with squared distance <= 1225 (reach 35) is caught.
// - The team is gathered (state 2), the barrel turns toward the leader formation's elevation and azimuth by at
//   most 512 angle units a frame per axis (fn_800D7A94, 16-bit wrap), and the frame it stops changing the
//   cannon is ready (state 3 to 4).
// - Speed and fly formations then fire one queued member a frame (CannonPlayer): the member is set at the
//   barrel tip (pivot (0, 1, 0) plus (0, 25, 0) turned by the barrel) and launched at the formation speed
//   along the barrel's up axis (RotX(pitch) then RotY(yaw)); the no-control time is the formation's. Every
//   fire sets the wait counter to 15.
// - Cannonball flight (objCalculateVelocityAsCannonBall): vertical speed -0.1 a frame, never below -5.
// Host simplifications, not retail parity: the whole team enters on the catch frame (the gather and its order
// are not recovered; the queue is the leader, then the others in role order); members are held at the barrel
// pivot until fired; the power formation also fires automatically (the original waits for a button); the
// leader's feet are the catch point; recoil, smoke, camera shake, sounds and the 0x22 game flag are not
// modelled. Launch speeds above 50 (5 + 0.1 * 450, the editor's power bound) are rejected.
namespace port::stage_cannon {
inline constexpr std::uint16_t kObjectId = 0x10;
inline constexpr float kCatchReachSquared = 1225, kSpeedBias = 5, kPowerScale = .1f, kMaxSpeed = 50;
inline constexpr float kDegreesToAngle = 182.04444885f; // cannon rodata 0x404
inline constexpr std::int32_t kAimStep = 512;
inline constexpr std::int16_t kRefireWait = 15;
inline constexpr float kPivotHeight = 1, kBarrelLength = 25; // barrel offset (0, 6 - 5, 0); tip (0, 25, 0)
inline constexpr float kBallGravity = .1f, kBallMaxFall = 5;
using Point = stage_spring::Point;
using Angles = stage_spring::Angles;

struct Aim { std::int32_t pitch = 0, yaw = 0; std::int16_t no_control = 0; float speed = kSpeedBias; };
// Indexed by team role (speed, power, fly), the formation the leader's role selects.
struct Parameters { std::array<Aim, 3> aims{}; };
// Explicit big-endian SET payload: S, F, P groups of (elevation, azimuth, time, power) s16.
Parameters Decode(const std::array<std::uint8_t, 32>& payload);
// The source's angle approach: target when within `step`, else one step toward it; 16-bit result.
std::int32_t Approach(std::int32_t current, std::int32_t target, std::int32_t step) noexcept;
// Barrel up axis for pitch about X then yaw about Y.
Point Direction(std::int32_t pitch, std::int32_t yaw) noexcept;

enum class Phase : std::uint8_t { Idle, Aim, Fire };
struct State {
    Point position{};
    std::int32_t rest_yaw = 0, pitch = 0, yaw = 0;
    Phase phase = Phase::Idle;
    std::int16_t wait = 0;
    std::uint8_t formation = 0;
    std::array<std::uint8_t, 3> queue{};
    std::uint8_t queued = 0;
    std::uint64_t catches = 0, launches = 0;
};
struct Shot { Point origin{}; stage_spring::Launch launch{}; };
struct Frame {
    std::array<bool, 3> caught{};              // Roles that entered the cannon this frame.
    std::array<std::optional<Shot>, 3> shots{}; // Roles fired this frame.
};

class Cannon final {
public:
    Cannon(Point position, Angles angles, Parameters parameters);
    // Team feet after this frame's movement and the leader role.
    Frame Step(const std::array<Point, 3>& feet, std::uint8_t leader);
    Point Pivot() const noexcept;
    Point Tip() const noexcept;
    const Parameters& Settings() const noexcept { return parameters_; }
    const State& Snapshot() const noexcept { return state_; }
private:
    State state_;
    Parameters parameters_;
};
} // namespace port::stage_cannon
