#include <Poseidon/World/Entities/Vehicles/VehicleTypeLookupScope.hpp>
#include <Poseidon/AI/AI.hpp>
#include <Poseidon/IO/ParamFile/ParamLookupScope.hpp>
#include <Poseidon/World/Entities/Vehicles/Transport.hpp>
#include <catch2/catch_test_macros.hpp>
#include <cstring>

TEST_CASE("transport header compiles", "[Vehicles][compile]")
{
    SUCCEED();
}

TEST_CASE("Vehicle type lookup preserves the first matching type and sees appended types", "[Vehicles][TypeBank]")
{
    Poseidon::VehicleTypeBank bank;
    const auto append = [&](const char* name)
    {
        auto* type = new Poseidon::EntityType(nullptr);
        type->_className = name;
        bank.Add(type);
        return type;
    };

    auto* first = append("SampleType");
    auto* duplicate = append("sampletype");
    REQUIRE(first != duplicate);

    const Poseidon::VehicleTypeLookupScope lookup(bank);
    CHECK(bank.New("SAMPLETYPE") == first);

    auto* appended = append("AnotherType");
    CHECK(bank.New("anothertype") == appended);

    bank.Clear();
    auto* third = append("AnotherType");
    auto* replacement = append("SAMPLETYPE");
    auto* another = append("SampleType");
    REQUIRE(replacement != another);
    CHECK(bank.New("sampletype") == replacement);
    CHECK(bank.New("anothertype") == third);
}

TEST_CASE("Vehicle view lookup reuses inherited literals and preserves text fallback", "[Vehicles][TypeBank]")
{
    using namespace Poseidon;
    constexpr std::string_view data = R"(
        class Base {
            initAngleY = 2; minAngleY = -45; maxAngleY = 45;
            initAngleX = -2; minAngleX = -30; maxAngleX = 25;
            initFov = 0.75; minFov = 1.0; maxFov = 0.5;
        };
        class Derived : Base { initAngleY = 15; };
        class TextValue : Base { initFov = "1.25"; };
    )";
    auto params = ParamFile::PrepareTyped("vehicle-view.cpp", data);
    auto foreign = ParamFile::PrepareTyped("foreign-view.cpp", data);
    REQUIRE(params.NotNull());
    REQUIRE(foreign.NotNull());

    VehicleTypeBank bank;
    const VehicleTypeLookupScope lookup(bank, params);
    const auto& derived = (*params) >> "Derived";
    const auto* cached = VehicleTypeLookupScope::FindView(derived);
    REQUIRE(cached != nullptr);
    CHECK(VehicleTypeLookupScope::FindView(derived) == cached);
    CHECK(VehicleTypeLookupScope::FindView((*foreign) >> "Derived") == nullptr);
    CHECK(cached->_initAngleY == 15);
    CHECK(cached->_minAngleX == -30);
    CHECK(cached->_minFov == 0.75f);
    CHECK(cached->_maxFov == 0.75f);

    const auto& text = (*params) >> "TextValue";
    REQUIRE((text >> "initFov").IsTextValue());
    CHECK(VehicleTypeLookupScope::FindView(text) == nullptr);
    ViewPars regular;
    regular.Load(text);
    CHECK(regular._initFov == 1.25f);
    CHECK(regular._maxFov == 1.25f);
}

TEST_CASE("Vehicle type reads optional roadway support once", "[Vehicles][TypeBank]")
{
    using namespace Poseidon;
    struct ObservedConfig : ParamClass
    {
        mutable int roadwayReads = 0;

        ParamEntry* FindEntry(const RStringB& name, IParamVisibleTest& access = DefaultAccess) const override
        {
            if (std::strcmp(name, "useRoadwayForVehicles") == 0)
            {
                ++roadwayReads;
            }
            return ParamClass::FindEntry(name, access);
        }
    } config;

    config.Add("model", RStringB(""));
    config.Add("simulation", RStringB(""));
    config.Add("useRoadwayForVehicles", 1);
    config.roadwayReads = 0;
    EntityType entity(&config);
    entity.Load(config);
    CHECK(entity.GetUseRoadwayForVehicles());
    CHECK(config.roadwayReads == 1);
}

TEST_CASE("Entity config projection preserves inheritance and evaluates values per load", "[Vehicles][TypeBank]")
{
    using namespace Poseidon;
    constexpr std::string_view text = R"(
        class Base {
            armor = 80; armorStructural = 2; formationTime = 1;
            maxSpeed = "fixtureSpeed";
            transportFuel = 16; transportMaxWeapons = 2;
            extCameraPosition[] = {0, 0, 0}; threat[] = {0, 0, 0};
            class TransportWeapons {}; class TransportMagazines {};
            weapons[] = {}; magazines[] = {};
        };
        class Derived : Base { armor = 120; };
    )";
    const auto config = ParamFile::PrepareTyped("vehicle-projection.cpp", text);
    REQUIRE(config.NotNull());
    const auto* entry = config->GetClass("Derived");
    REQUIRE(entry != nullptr);
    REQUIRE(entry->GetFile() == &*config);
    REQUIRE(((*entry) >> "maxSpeed").IsTextValue());

    struct SpeedEvaluator : EvaluatorFunctions
    {
        int calls = 0;
        float EvaluateFloat(const char* expression, GameVarSpace*) override
        {
            if (std::strcmp(expression, "fixtureSpeed") == 0)
                return 30.0f * ++calls;
            return 0;
        }
    } evaluator;
    struct RestoreEvaluator
    {
        EvaluatorFunctions* previous = ParamFile::DefaultEvalFunctions();
        ~RestoreEvaluator() { ParamFile::SetDefaultEvalFunctions(previous); }
    } restore;
    ParamFile::SetDefaultEvalFunctions(&evaluator);

    EntityAIType regular(entry);
    regular.Load(*entry);
    CHECK(regular.GetMaxSpeed() == 30);

    const ParamLookupScope lookup(*config);
    EntityAIType indexed(entry);
    indexed.Load(*entry);
    CHECK(indexed.GetArmor() == 120);
    CHECK(indexed.GetArmor() == regular.GetArmor());
    CHECK(indexed.GetMaxFuelCargo() == 16);
    CHECK(indexed.GetMaxWeaponsCargo() == 2);
    CHECK_FALSE(indexed.GetUseRoadwayForVehicles());
    CHECK(indexed.GetMaxSpeed() == 60);
    indexed.Load(*entry);
    CHECK(indexed.GetMaxSpeed() == 90);
    CHECK(evaluator.calls == 3);
}
