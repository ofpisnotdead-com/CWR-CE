#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <Poseidon/Input/AimDeadZone.hpp>

using namespace Poseidon;

namespace
{
constexpr float kDegToRad = 3.14159265358979f / 180.0f;
const GunTurnRange kManConfig{-5.0f * kDegToRad, 5.0f * kDegToRad};
const GunTurnRange kManAiLimit{-30.0f * kDegToRad, 30.0f * kDegToRad};

int Mode(AimDeadZoneMode mode)
{
    return static_cast<int>(mode);
}
} // namespace

TEST_CASE("Aim dead zone: Original returns the soldier config unchanged", "[Input][AimDeadZone]")
{
    const GunTurnRange asymmetric{-7.0f * kDegToRad, 3.0f * kDegToRad};
    const GunTurnRange r = ResolvePlayerGunTurn(Mode(AimDeadZoneMode::Original), 20, asymmetric, kManAiLimit);
    CHECK(r.min == asymmetric.min);
    CHECK(r.max == asymmetric.max);
}

TEST_CASE("Aim dead zone: Off collapses the range to zero", "[Input][AimDeadZone]")
{
    const GunTurnRange r = ResolvePlayerGunTurn(Mode(AimDeadZoneMode::Off), 20, kManConfig, kManAiLimit);
    CHECK(r.min == 0.0f);
    CHECK(r.max == 0.0f);
}

TEST_CASE("Aim dead zone: Custom is a symmetric range in radians", "[Input][AimDeadZone]")
{
    const GunTurnRange r = ResolvePlayerGunTurn(Mode(AimDeadZoneMode::Custom), 12, kManConfig, kManAiLimit);
    CHECK(r.min == Catch::Approx(-12.0f * kDegToRad));
    CHECK(r.max == Catch::Approx(12.0f * kDegToRad));
}

TEST_CASE("Aim dead zone: Custom degrees clamp to 1..30", "[Input][AimDeadZone]")
{
    const GunTurnRange wide{-90.0f * kDegToRad, 90.0f * kDegToRad};
    const GunTurnRange high = ResolvePlayerGunTurn(Mode(AimDeadZoneMode::Custom), 75, kManConfig, wide);
    CHECK(high.max == Catch::Approx(30.0f * kDegToRad));
    const GunTurnRange low = ResolvePlayerGunTurn(Mode(AimDeadZoneMode::Custom), 0, kManConfig, wide);
    CHECK(low.max == Catch::Approx(1.0f * kDegToRad));
}

TEST_CASE("Aim dead zone: Custom stays inside a narrower soldier AI limit", "[Input][AimDeadZone]")
{
    const GunTurnRange narrow{-10.0f * kDegToRad, 8.0f * kDegToRad};
    const GunTurnRange r = ResolvePlayerGunTurn(Mode(AimDeadZoneMode::Custom), 25, kManConfig, narrow);
    CHECK(r.min == Catch::Approx(narrow.min));
    CHECK(r.max == Catch::Approx(narrow.max));
}

TEST_CASE("Aim dead zone: an unknown mode falls back to Original", "[Input][AimDeadZone]")
{
    const GunTurnRange r = ResolvePlayerGunTurn(7, 20, kManConfig, kManAiLimit);
    CHECK(r.min == kManConfig.min);
    CHECK(r.max == kManConfig.max);
}
