#include <catch2/catch_test_macros.hpp>
#include <Poseidon/Core/TaskPool.hpp>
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

TEST_CASE("Repeating skeleton preparation preserves the one-thread weights", "[simulation][rtAnimation][weights]")
{
    using namespace Poseidon;

    Skeleton skeleton;
    for (int bone = 0; bone < 96; ++bone)
        skeleton.NewBone(("Bone" + std::to_string(bone)).c_str());

    LODShape lods;
    for (int level = 0; level < 4; ++level)
    {
        Ref<Shape> shape = new Shape;
        shape->Init(4);
        for (int bone = 0; bone < 96; ++bone)
        {
            const auto weight = static_cast<unsigned char>(20 + (bone + 11 * level) * 13 % 235);
            const SelInfo point((bone + level) % 4, weight);
            const std::string name = "bone" + std::to_string(bone);
            shape->AddNamedSel(NamedSelection(name.c_str(), &point, 1, nullptr, 0));
        }
        lods.AddShape(shape, static_cast<float>(level));
    }

    WeightInfo serial;
    REQUIRE(GetGlobalTaskPool() == nullptr);
    skeleton.Prepare(&lods, serial);

    struct TaskPoolReset
    {
        ~TaskPoolReset() { ShutdownGlobalTaskPool(); }
    } reset;
    InitGlobalTaskPool(4);
    REQUIRE(GetGlobalTaskPool()->ThreadCount() == 4);
    REQUIRE(lods.NLevels() == 4);
    REQUIRE(lods.Level(0)->NNamedSel() == 96);

    WeightInfo parallel;
    skeleton.Prepare(&lods, parallel);
    skeleton.Prepare(&lods, parallel);
    for (int level = 0; level < lods.NLevels(); ++level)
        for (int point = 0; point < lods.Level(level)->NPos(); ++point)
        {
            const auto& expected = serial[level][point];
            const auto& actual = parallel[level][point];
            REQUIRE(expected.Size() == 4);
            REQUIRE(actual.Size() == expected.Size());
            for (int slot = 0; slot < actual.Size(); ++slot)
            {
                CHECK(actual[slot].GetSel() == expected[slot].GetSel());
                CHECK(actual[slot].GetWeight() == expected[slot].GetWeight());
            }
        }
}

TEST_CASE("Indexed skeleton selections use the first case-insensitive match", "[simulation][rtAnimation][weights]")
{
    using namespace Poseidon;
    Skeleton skeleton;
    skeleton.NewBone("BONE");
    for (int i = 1; i < 16; ++i)
        skeleton.NewBone(("UnusedBone" + std::to_string(i)).c_str());

    Ref<Shape> shape = new Shape;
    shape->Init(2);
    const SelInfo first(0, 255);
    const SelInfo second(1, 255);
    shape->AddNamedSel(NamedSelection("bone", &first, 1, nullptr, 0));
    shape->AddNamedSel(NamedSelection("Bone", &second, 1, nullptr, 0));
    for (int i = 2; i < 32; ++i)
        shape->AddNamedSel(NamedSelection(("UnusedSelection" + std::to_string(i)).c_str(), &second, 1, nullptr, 0));

    LODShape lods;
    lods.AddShape(shape, 0);
    REQUIRE(shape->NNamedSel() == 32);
    REQUIRE(skeleton.NBones() == 16);
    REQUIRE(shape->FindNamedSel("BONE") == 0);

    WeightInfo weights;
    skeleton.Prepare(&lods, weights);
    REQUIRE(weights[0][0].Size() == 1);
    CHECK(weights[0][0][0].GetSel() == 0);
    CHECK(weights[0][0][0].GetWeight() == 1.0f);
    CHECK(weights[0][1].Size() == 0);
}
