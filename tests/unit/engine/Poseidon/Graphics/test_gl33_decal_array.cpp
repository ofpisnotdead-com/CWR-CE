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

TEST_CASE("Registered textures group into stacks of equal shape", "[Graphics][GL33][DecalArray]")
{
    auto shapes = Frames(5);
    shapes[1].width = shapes[1].height = 32;
    shapes[3].width = shapes[3].height = 32;
    shapes[4].format = 9;

    const auto groups = Poseidon::GroupStackableTextures(shapes, 256);
    REQUIRE(groups.size() == 2);
    CHECK(groups[0] == std::vector<int>{0, 2});
    CHECK(groups[1] == std::vector<int>{1, 3});
}

TEST_CASE("A texture without an equal partner stays out of every stack", "[Graphics][GL33][DecalArray]")
{
    auto shapes = Frames(3);
    shapes[1].levels = 3;
    shapes[2].levels = 2;
    CHECK(Poseidon::GroupStackableTextures(shapes, 256).empty());
}

TEST_CASE("Texture stacks respect the layer limit", "[Graphics][GL33][DecalArray]")
{
    const auto groups = Poseidon::GroupStackableTextures(Frames(5), 2);
    REQUIRE(groups.size() == 2);
    CHECK(groups[0] == std::vector<int>{0, 1});
    CHECK(groups[1] == std::vector<int>{2, 3});
}
