#include <catch2/catch_test_macros.hpp>

#include <PoseidonGL33/GL33DecalArray.hpp>

#include <vector>

namespace
{
std::vector<Poseidon::DecalFrameShape> Frames(int count)
{
    Poseidon::DecalFrameShape smoke;
    smoke.width = 64;
    smoke.height = 64;
    smoke.levels = 6;
    smoke.format = 3;
    return std::vector<Poseidon::DecalFrameShape>(count, smoke);
}
} // namespace

TEST_CASE("Decal frames of one size, format and mip count stack", "[Graphics][GL33][DecalArray]")
{
    const auto frames = Frames(11);
    CHECK(Poseidon::CanStackDecalFrames(frames.data(), 11, 256));
}

TEST_CASE("Decal frames that differ in any stacked property stay separate", "[Graphics][GL33][DecalArray]")
{
    auto frames = Frames(11);
    SECTION("width")
    {
        frames[5].width = 32;
    }
    SECTION("height")
    {
        frames[5].height = 128;
    }
    SECTION("mip count")
    {
        frames[5].levels = 5;
    }
    SECTION("format")
    {
        frames[5].format = 4;
    }
    SECTION("interpolated frame")
    {
        frames[5].interpolated = true;
    }
    CHECK_FALSE(Poseidon::CanStackDecalFrames(frames.data(), 11, 256));
}

TEST_CASE("Decal frame stacks respect the layer and texel limits", "[Graphics][GL33][DecalArray]")
{
    auto frames = Frames(11);
    CHECK_FALSE(Poseidon::CanStackDecalFrames(frames.data(), 1, 256));
    CHECK_FALSE(Poseidon::CanStackDecalFrames(frames.data(), 11, 10));

    for (auto& f : frames)
        f.width = f.height = 1024;
    CHECK_FALSE(Poseidon::CanStackDecalFrames(frames.data(), 11, 256));
    CHECK(Poseidon::CanStackDecalFrames(frames.data(), 4, 256));
}
