#pragma once

#include <algorithm>

namespace Poseidon
{

enum class AimDeadZoneMode : int
{
    Original = 0,
    Off = 1,
    Custom = 2,
};

inline constexpr int kAimDeadZoneModeCount = 3;
inline constexpr int kAimDeadZoneMinDeg = 1;
inline constexpr int kAimDeadZoneMaxDeg = 30;
inline constexpr int kAimDeadZoneDefaultDeg = 5;

struct GunTurnRange
{
    float min = 0.0f;
    float max = 0.0f;
};

// Yaw range, in radians relative to the body, that the player's weapon moves through
// before the body turns. Original keeps the soldier config; Off and Custom stay inside
// the soldier's AI limit, which bounds how far the gun can actually swing.
inline GunTurnRange ResolvePlayerGunTurn(int mode, int customDeg, GunTurnRange config, GunTurnRange aiLimit)
{
    switch (static_cast<AimDeadZoneMode>(mode))
    {
        case AimDeadZoneMode::Off:
        {
            const float zero = std::clamp(0.0f, aiLimit.min, std::max(aiLimit.min, aiLimit.max));
            return {zero, zero};
        }
        case AimDeadZoneMode::Custom:
        {
            const int deg = std::clamp(customDeg, kAimDeadZoneMinDeg, kAimDeadZoneMaxDeg);
            const float rad = static_cast<float>(deg) * (3.14159265358979f / 180.0f);
            return {std::max(-rad, aiLimit.min), std::min(rad, aiLimit.max)};
        }
        case AimDeadZoneMode::Original:
        default:
            return config;
    }
}

} // namespace Poseidon
