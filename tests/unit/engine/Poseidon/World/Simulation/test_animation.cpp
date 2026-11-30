#include <catch2/catch_test_macros.hpp>
#include <Poseidon/World/Simulation/Animation/Animation.hpp>
#include <Poseidon/World/Simulation/Animation/RtAnimation.hpp>

#include <initializer_list>
#include <set>
#include <string>

TEST_CASE("animation.hpp - compile check", "[simulation][animation]")
{
    SUCCEED("animation.hpp included successfully");
}

TEST_CASE("rtAnimation.hpp - compile check", "[simulation][rtAnimation]")
{
    SUCCEED("rtAnimation.hpp included successfully");
}

namespace
{
// One-vertex shape with one named selection per entry of `selectionWeights`,
// each holding the vertex at that 0-255 weight.
void AddWeightedSelections(Poseidon::Shape& shape, std::initializer_list<int> selectionWeights)
{
    shape.Init(1);
    int i = 0;
    for (int weight : selectionWeights)
    {
        const Poseidon::SelInfo point(0, static_cast<unsigned char>(weight));
        const std::string name = "bone" + std::to_string(i++);
        shape.AddNamedSel(Poseidon::NamedSelection(name.c_str(), &point, 1, nullptr, 0));
    }
}

std::set<int> BonesOfVertex(const Poseidon::AnimationRTWeights& weights)
{
    std::set<int> bones;
    for (int i = 0; i < weights[0].Size(); i++)
        bones.insert(weights[0][i].GetSel());
    return bones;
}
} // namespace

TEST_CASE("A fifth stronger bone replaces the weakest of four, including the first one",
          "[simulation][rtAnimation][weights]")
{
    Poseidon::Shape shape;
    AddWeightedSelections(shape, {40, 200, 180, 160, 220});

    Poseidon::AnimationRTWeights weights(&shape);
    for (int sel = 0; sel < 5; sel++)
        weights.AddSelection(&shape, sel, sel);

    REQUIRE(weights[0].Size() == 4);
    CHECK(BonesOfVertex(weights) == std::set<int>{1, 2, 3, 4});
}

TEST_CASE("A fifth stronger bone replaces the weakest of four in any slot", "[simulation][rtAnimation][weights]")
{
    Poseidon::Shape shape;
    AddWeightedSelections(shape, {200, 180, 40, 160, 220});

    Poseidon::AnimationRTWeights weights(&shape);
    for (int sel = 0; sel < 5; sel++)
        weights.AddSelection(&shape, sel, sel);

    REQUIRE(weights[0].Size() == 4);
    CHECK(BonesOfVertex(weights) == std::set<int>{0, 1, 3, 4});
}

TEST_CASE("A fifth weaker bone leaves the four stored bones", "[simulation][rtAnimation][weights]")
{
    Poseidon::Shape shape;
    AddWeightedSelections(shape, {200, 180, 160, 140, 40});

    Poseidon::AnimationRTWeights weights(&shape);
    for (int sel = 0; sel < 5; sel++)
        weights.AddSelection(&shape, sel, sel);

    REQUIRE(weights[0].Size() == 4);
    CHECK(BonesOfVertex(weights) == std::set<int>{0, 1, 2, 3});
}
