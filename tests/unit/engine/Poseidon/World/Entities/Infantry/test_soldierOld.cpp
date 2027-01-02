#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <Poseidon/Dev/Diag/PerfTrace.hpp>
#include <Poseidon/IO/ParamFile/ParamFile.hpp>
#include <Poseidon/IO/ParamFile/ParamLookupScope.hpp>
#include <Poseidon/IO/Streams/QStream.hpp>
#include <Poseidon/World/Entities/Infantry/SoldierOld.hpp>
#include <Poseidon/World/Entities/Weapons/Weapons.hpp>
#include <Poseidon/World/Simulation/Animation/RtAnimation.hpp>
#include "../../../Support/test_fixtures.hpp"

#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace Poseidon;

void ManCleanUp();

namespace
{
ParamFile ParseConfig(const char* text)
{
    ParamFile pf;
    QIStream in(text, static_cast<int>(strlen(text)));
    pf.Parse(in);
    return pf;
}

WeaponType MakeWeapon(const ParamEntry& entry, int weaponType)
{
    WeaponType weapon;
    weapon._parClass = &entry;
    weapon._weaponType = weaponType;
    return weapon;
}

Ref<WeaponType> MakeWeaponRef(const ParamEntry& entry, int weaponType)
{
    Ref<WeaponType> weapon = new WeaponType();
    weapon->_parClass = &entry;
    weapon->_weaponType = weaponType;
    return weapon;
}

struct AnimationFixtureScope
{
    std::filesystem::path prior = std::filesystem::current_path();

    AnimationFixtureScope()
    {
        const auto actor = TestFixtures::ResolveFixturePath("rtm/actor_motion.rtm");
        REQUIRE(std::filesystem::is_regular_file(actor));
        const auto fixtures = actor.parent_path().parent_path();
        REQUIRE(std::filesystem::is_regular_file(fixtures / "rtm/marker_motion.rtm"));
        std::filesystem::current_path(fixtures);
    }

    ~AnimationFixtureScope()
    {
        ManCleanUp();
        std::filesystem::current_path(prior);
    }
};

ParamFile AnimationMovesConfig()
{
    return ParseConfig(R"(
        class EmptyActions {};
        class Moves {
            class States {
                class Actor { file = "/rtm/actor_motion"; Actions = "NoActions"; looped = 1; };
                class Alias : Actor { file = "/RTM/ACTOR_MOTION.rtm"; looped = 0; };
                class Marker : Actor { file = "/rtm/marker_motion.rtm"; };
            };
            class Actions { class NoActions {}; };
            class BlendAnims {};
            class Interpolations {};
            transitionsInterpolated[] = {};
            transitionsSimple[] = {};
            transitionsDisabled[] = {};
            vehicleActions = EmptyActions;
        };
    )");
}
} // namespace

TEST_CASE("soldierOld.hpp compiles", "[Infantry][soldierOld]")
{
    SUCCEED("header included successfully");
}

TEST_CASE("WeaponType::IsBinocular centralizes canonical binocular detection", "[Infantry][soldierOld][binocular]")
{
    ParamFile pf = ParseConfig("class Binocular {};\n"
                               "class CustomBinocular {};\n"
                               "class NVGoggles {};\n");

    const WeaponType binocular = MakeWeapon(pf >> "Binocular", MaskSlotBinocular);
    REQUIRE(binocular.IsBinocular());

    const WeaponType customBinocular = MakeWeapon(pf >> "CustomBinocular", MaskSlotBinocular);
    REQUIRE_FALSE(customBinocular.IsBinocular());

    const WeaponType nvgInBinocularSlot = MakeWeapon(pf >> "NVGoggles", MaskSlotBinocular);
    REQUIRE_FALSE(nvgInBinocularSlot.IsBinocular());

    const WeaponType binocularWithoutSlot = MakeWeapon(pf >> "Binocular", MaskSlotPrimary);
    REQUIRE_FALSE(binocularWithoutSlot.IsBinocular());
}

TEST_CASE("FindBinocularWeapon prefers the Binocular over other slot items", "[Infantry][soldierOld][binocular]")
{
    ParamFile pf = ParseConfig("class Binocular {};\n"
                               "class NVGoggles {};\n"
                               "class Phone {};\n"
                               "class M16 {};\n");

    Ref<WeaponType> nvg = MakeWeaponRef(pf >> "NVGoggles", MaskSlotBinocular);
    Ref<WeaponType> phone = MakeWeaponRef(pf >> "Phone", MaskSlotBinocular);
    Ref<WeaponType> binocular = MakeWeaponRef(pf >> "Binocular", MaskSlotBinocular);
    Ref<WeaponType> rifle = MakeWeaponRef(pf >> "M16", MaskSlotPrimary);

    RefArray<WeaponType> weapons;
    weapons.Add(nvg);
    weapons.Add(phone);
    weapons.Add(binocular);

    REQUIRE(FindBinocularWeapon(weapons) == binocular);

    RefArray<WeaponType> phoneOnly;
    phoneOnly.Add(rifle);
    phoneOnly.Add(phone);

    REQUIRE(FindBinocularWeapon(phoneOnly) == phone);

    RefArray<WeaponType> noSlotItems;
    noSlotItems.Add(rifle);

    REQUIRE(FindBinocularWeapon(noSlotItems) == nullptr);
}

TEST_CASE("stealth stance exposure tolerates soldiers without a group", "[Infantry][soldierOld]")
{
    REQUIRE(Poseidon::SoldierStealthStanceExposure(nullptr, false, 0, 0) == 0.0f);
    REQUIRE(Poseidon::SoldierStealthStanceExposure(nullptr, true, 0, 0) == 0.0f);
}

TEST_CASE("Man flare lookup validates the selected weapon slot", "[Infantry][soldierOld]")
{
    const std::filesystem::path source =
        std::filesystem::path(TESTS_ROOT_DIR).parent_path() / "engine/Poseidon/World/Entities/Infantry/SoldierOld.cpp";
    std::ifstream input(source);
    REQUIRE(input.is_open());

    std::stringstream stream;
    stream << input.rdbuf();
    const std::string body = stream.str();
    const std::size_t begin = body.find("bool Man::HasFlares");
    REQUIRE(begin != std::string::npos);
    const std::size_t end = body.find("Matrix4 Man::InsideCamera", begin);
    REQUIRE(end != std::string::npos);

    const std::string function = body.substr(begin, end - begin);
    CHECK(function.find("_currentWeapon >= 0") != std::string::npos);
    CHECK(function.find("_currentWeapon < NMagazineSlots()") != std::string::npos);
    CHECK(function.find("if (slot._muzzle)") != std::string::npos);
}

TEST_CASE("Movement action projection resolves inherited and overridden actions", "[Infantry][soldierOld][motion]")
{
    ParamFile pf = ParseConfig(R"(
class TestMoves {
    class States {
        class Idle { speed = 1; duty = 2; Actions = "NoActions"; };
        class Walk : Idle { speed = -0.5; };
    };
    class Actions { class NoActions {}; };
    class BlendAnims {};
    class Interpolations {};
    transitionsInterpolated[] = {};
    transitionsSimple[] = {};
    transitionsDisabled[] = {};
    vehicleActions = EmptyActions;
};
class BaseActions {
    Stop = "Idle";
    WalkF = "Idle";
};
class DerivedActions : BaseActions {
    sToP = "Walk";
    turnSpeed = 1;
    upDegree = 2;
    limitFast = 0;
};
)");
    pf.SetFile(&pf);
    const auto* config = pf.GetClass("DerivedActions");
    REQUIRE(config != nullptr);
    REQUIRE(config->GetFile() == &pf);
    MotionType motion;
    motion.Load(pf >> "TestMoves");
    const auto idle = motion.GetMoveId("Idle");
    const auto walk = motion.GetMoveId("Walk");
    REQUIRE(idle != walk);
    REQUIRE(idle != MoveIdNone);
    REQUIRE(walk != MoveIdNone);

    const auto& walkConfig = pf >> "TestMoves" >> "States" >> "Walk";
    const MoveInfo regular(&motion, walkConfig);
    CHECK(regular.GetSpeed() == 2);
    CHECK(regular.GetDuty() == 2);

    const std::string tracePath = TestFixtures::GetTempFilePath("motion-action-projection.jsonl");
    {
        struct DisableTrace
        {
            ~DisableTrace() { Dev::Perf::Trace::Disable(); }
        } trace;
        REQUIRE(Dev::Perf::Trace::Enable(tracePath.c_str()));
        const ParamLookupScope scope(pf);
        const ActionMap map({config, &motion});
        CHECK(map.GetAction(ManActStop) == walk);
        CHECK(map.GetAction(ManActWalkF) == idle);
        CHECK(map.GetAction(ManActTurnL) == MoveIdNone);
        const MoveInfo projected(&motion, walkConfig);
        CHECK(projected.GetSpeed() == regular.GetSpeed());
        CHECK(projected.GetDuty() == regular.GetDuty());
    }
    std::ifstream trace(tracePath);
    std::ostringstream events;
    events << trace.rdbuf();
    CHECK(events.str().find("\"name\":\"Project movement action fields\"") != std::string::npos);
    trace.close();
    std::filesystem::remove(tracePath);
}

TEST_CASE("MotionType rejects an out-of-range path destination", "[Infantry][soldierOld][motion]")
{
    ParamFile pf = ParseConfig("class EmptyActions {};\n"
                               "class TestMoves {\n"
                               "  class States {\n"
                               "    class Idle {};\n"
                               "    class Walk {};\n"
                               "  };\n"
                               "  class Interpolations {};\n"
                               "  transitionsInterpolated[] = {};\n"
                               "  transitionsSimple[] = {};\n"
                               "  transitionsDisabled[] = {};\n"
                               "  vehicleActions = EmptyActions;\n"
                               "};\n");
    MotionType motion;
    motion.Load(pf >> "TestMoves");
    MotionPath path;

    REQUIRE_FALSE(motion.FindPath(path, motion.GetMoveId("Idle"), MotionPathItem(static_cast<MoveId>(32758))));
    REQUIRE(path.Size() == 0);
}

TEST_CASE("MotionType ignores an out-of-range animation edge", "[Infantry][soldierOld][motion]")
{
    ParamFile pf = ParseConfig("class EmptyActions {};\n"
                               "class TestMoves {\n"
                               "  class States {\n"
                               "    class Idle {};\n"
                               "    class Walk {};\n"
                               "  };\n"
                               "  class Interpolations {};\n"
                               "  transitionsInterpolated[] = {};\n"
                               "  transitionsSimple[] = {};\n"
                               "  transitionsDisabled[] = {};\n"
                               "  vehicleActions = EmptyActions;\n"
                               "};\n");
    MotionType motion;
    motion.Load(pf >> "TestMoves");
    MoveId idle = motion.GetMoveId("Idle");
    MoveId walk = motion.GetMoveId("Walk");
    motion.AddEdge(idle, static_cast<MoveId>(32758), MEdgeSimple, 1.0f);
    MotionPath path;

    REQUIRE_FALSE(motion.FindPath(path, idle, MotionPathItem(walk)));
    REQUIRE(path.Size() == 0);
}

// The shipped moves config weights every transition into DeadState at 10, and AddEdge
// stores costs scaled by 50, so a real edge reaches 500.
static constexpr const char* kTwoStateMoves = "class EmptyActions {};\n"
                                              "class TestMoves {\n"
                                              "  class States {\n"
                                              "    class Idle {};\n"
                                              "    class Walk {};\n"
                                              "  };\n"
                                              "  class Interpolations {};\n"
                                              "  transitionsInterpolated[] = {};\n"
                                              "  transitionsSimple[] = {};\n"
                                              "  transitionsDisabled[] = {};\n"
                                              "  vehicleActions = EmptyActions;\n"
                                              "};\n";

TEST_CASE("MotionType keeps the authored cost of an expensive edge", "[Infantry][soldierOld][motion]")
{
    ParamFile pf = ParseConfig(kTwoStateMoves);
    MotionType motion;
    motion.Load(pf >> "TestMoves");
    MoveId idle = motion.GetMoveId("Idle");
    MoveId walk = motion.GetMoveId("Walk");

    motion.AddEdge(idle, walk, MEdgeSimple, 10.0f);

    const MotionEdge& edge = motion.Edge(idle, walk);
    REQUIRE(edge.cost == 500);
    REQUIRE(edge.GetCost() == Catch::Approx(10.0f));
}

TEST_CASE("MotionType saturates a cost outside the edge field", "[Infantry][soldierOld][motion]")
{
    ParamFile pf = ParseConfig(kTwoStateMoves);
    MotionType motion;
    motion.Load(pf >> "TestMoves");
    MoveId idle = motion.GetMoveId("Idle");
    MoveId walk = motion.GetMoveId("Walk");

    motion.AddEdge(idle, walk, MEdgeSimple, 100000.0f);
    CHECK(motion.Edge(idle, walk).cost == 32767);

    motion.AddEdge(idle, walk, MEdgeSimple, -100000.0f);
    CHECK(motion.Edge(idle, walk).cost == -32768);
}

TEST_CASE("Infantry animations reuse a resolved path only for the same skeleton", "[Infantry][soldierOld][animation]")
{
    const AnimationFixtureScope fixtures;
    const auto config = AnimationMovesConfig();
    const auto& moves = config >> "Moves";
    const auto& states = moves >> "States";
    MotionType motion;
    motion.Load(moves);
    MotionType otherMotion;
    otherMotion.Load(moves);
    motion.AssignSkeleton("animation-bank-first");
    otherMotion.AssignSkeleton("animation-bank-second");
    REQUIRE(motion.GetSkeleton() != otherMotion.GetSkeleton());

    const MoveInfo original(&motion, states >> "Actor");
    const MoveInfo alias(&motion, states >> "Alias");
    const MoveInfo otherPath(&motion, states >> "Marker");
    const MoveInfo otherSkeleton(&otherMotion, states >> "Actor");
    AnimationRT* actor = original;
    REQUIRE(actor != nullptr);
    REQUIRE(actor->GetKeyframeCount() == 2);
    REQUIRE(otherPath->GetKeyframeCount() == 2);
    CHECK(static_cast<AnimationRT*>(alias) == actor);
    CHECK(static_cast<AnimationRT*>(otherPath) != actor);
    CHECK(static_cast<AnimationRT*>(otherSkeleton) != actor);
    CHECK(otherSkeleton->GetSkeleton() == otherMotion.GetSkeleton());

    ManCleanUp();
    const MoveInfo reloaded(&motion, states >> "Actor");
    CHECK(static_cast<AnimationRT*>(reloaded) != actor);
}

TEST_CASE("Infantry move weights include bones from later animations", "[Infantry][soldierOld][animation]")
{
    const AnimationFixtureScope fixtures;
    const auto config = AnimationMovesConfig();
    MotionType motion;
    motion.Load(config >> "Moves");
    motion.AssignSkeleton("late-animation-bone");
    REQUIRE(motion.GetSkeleton()->NBones() == 0);

    Ref<Shape> shape = new Shape;
    shape->Init(2);
    const SelInfo root(0, 255);
    const SelInfo flag(1, 255);
    shape->AddNamedSel(NamedSelection("root", &root, 1, nullptr, 0));
    shape->AddNamedSel(NamedSelection("flag", &flag, 1, nullptr, 0));
    Ref<LODShapeWithShadow> lod = new LODShapeWithShadow;
    lod->AddShape(shape, 0);

    const MovesType moves({lod.GetRef(), &motion});
    const auto* actor = moves.GetAnimation(motion.GetMoveId("Actor"));
    const auto* marker = moves.GetAnimation(motion.GetMoveId("Marker"));
    REQUIRE(actor != nullptr);
    REQUIRE(marker != nullptr);
    REQUIRE(actor->GetKeyframeCount() == 2);
    REQUIRE(marker->GetKeyframeCount() == 2);
    CHECK_FALSE(actor->GetLooped());
    CHECK(marker->GetLooped());
    const auto& weights = moves.GetWeights()[0];
    REQUIRE(weights[0].Size() == 1);
    CHECK(weights[0][0].GetSel() == motion.GetSkeleton()->FindBone("root"));
    const int flagBone = motion.GetSkeleton()->FindBone("flag");
    REQUIRE(flagBone >= 0);
    REQUIRE(weights[1].Size() == 1);
    CHECK(weights[1][0].GetSel() == flagBone);
}
