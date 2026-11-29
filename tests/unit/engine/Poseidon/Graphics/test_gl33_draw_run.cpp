#include <catch2/catch_test_macros.hpp>

#include <PoseidonGL33/GL33DrawRun.hpp>

#include <cstdint>
#include <vector>

namespace
{
struct FakeTexture
{
};

const std::uint16_t kQuad[6] = {0, 1, 2, 0, 2, 3};
} // namespace

TEST_CASE("GL33 draw run keeps alternating textures as separate draws in order", "[Graphics][GL33][DrawRun]")
{
    FakeTexture frameA;
    FakeTexture frameB;
    Poseidon::GL33DrawRun<FakeTexture> run;

    for (int i = 0; i < 100; i++)
        run.Add(i % 2 ? &frameB : &frameA, 0, 0, 0, Poseidon::PassId::Transparent, kQuad, 6);

    const auto& draws = run.Draws();
    REQUIRE(draws.size() == 100);
    REQUIRE(run.Indices().size() == 600);
    for (int i = 0; i < 100; i++)
    {
        CAPTURE(i);
        CHECK(draws[i].texture == (i % 2 ? &frameB : &frameA));
        CHECK(draws[i].firstIndex == i * 6);
        CHECK(draws[i].indexCount == 6);
    }
}

TEST_CASE("GL33 draw run merges neighbours with the same texture, flags and pass", "[Graphics][GL33][DrawRun]")
{
    FakeTexture frameA;
    FakeTexture frameB;
    Poseidon::GL33DrawRun<FakeTexture> run;

    run.Add(&frameA, 0, 2, 7, Poseidon::PassId::Transparent, kQuad, 6);
    run.Add(&frameA, 0, 1, 7, Poseidon::PassId::Transparent, kQuad, 6);
    run.Add(&frameA, 0, 1, 8, Poseidon::PassId::Transparent, kQuad, 6);
    run.Add(&frameA, 0, 1, 8, Poseidon::PassId::ScreenSpace, kQuad, 6);
    run.Add(&frameB, 0, 1, 8, Poseidon::PassId::ScreenSpace, kQuad, 6);
    run.Add(&frameA, 0, 1, 8, Poseidon::PassId::ScreenSpace, kQuad, 6);

    const auto& draws = run.Draws();
    REQUIRE(draws.size() == 5);
    CHECK(draws[0].indexCount == 12);
    CHECK(draws[0].level == 1);
    CHECK(draws[1].firstIndex == 12);
    CHECK(draws[4].texture == &frameA);
    CHECK(draws[4].firstIndex == 30);
}

TEST_CASE("GL33 draw run reports when a batch no longer fits the index buffer", "[Graphics][GL33][DrawRun]")
{
    FakeTexture frame;
    Poseidon::GL33DrawRun<FakeTexture> run;

    CHECK(run.Fits(12, 12));
    run.Add(&frame, 0, 0, 0, Poseidon::PassId::Transparent, kQuad, 6);
    CHECK(run.Fits(6, 12));
    CHECK_FALSE(run.Fits(7, 12));

    run.Clear();
    CHECK(run.Empty());
    CHECK(run.Indices().empty());
}

TEST_CASE("GL33 draw run merges decal frames that share an array texture", "[Graphics][GL33][DrawRun]")
{
    FakeTexture firstFrame;
    Poseidon::GL33DrawRun<FakeTexture> run;

    for (int i = 0; i < 100; i++)
        run.Add(&firstFrame, 42, 0, 0, Poseidon::PassId::Transparent, kQuad, 6);
    run.Add(&firstFrame, 0, 0, 0, Poseidon::PassId::Transparent, kQuad, 6);

    const auto& draws = run.Draws();
    REQUIRE(draws.size() == 2);
    CHECK(draws[0].arrayTexture == 42);
    CHECK(draws[0].indexCount == 600);
    CHECK(draws[1].arrayTexture == 0);
    CHECK(draws[1].firstIndex == 600);
}

TEST_CASE("GL33 draw run merges different textures that share an array texture", "[Graphics][GL33][DrawRun]")
{
    FakeTexture tree;
    FakeTexture bush;
    Poseidon::GL33DrawRun<FakeTexture> run;

    run.Add(&tree, 7, 0, 0, Poseidon::PassId::Transparent, kQuad, 6);
    run.Add(&bush, 7, 0, 0, Poseidon::PassId::Transparent, kQuad, 6);
    run.Add(&bush, 0, 0, 0, Poseidon::PassId::Transparent, kQuad, 6);
    run.Add(&bush, 0, 0, 0, Poseidon::PassId::Transparent, kQuad, 6);

    const auto& draws = run.Draws();
    REQUIRE(draws.size() == 2);
    CHECK(draws[0].arrayTexture == 7);
    CHECK(draws[0].indexCount == 12);
    CHECK(draws[1].texture == &bush);
    CHECK(draws[1].indexCount == 12);
}
