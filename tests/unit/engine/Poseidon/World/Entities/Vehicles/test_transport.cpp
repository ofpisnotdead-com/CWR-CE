#include <Poseidon/World/Entities/Vehicles/VehicleTypeLookupScope.hpp>
#include <Poseidon/AI/AI.hpp>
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
