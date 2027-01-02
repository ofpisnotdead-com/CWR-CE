#include <catch2/catch_test_macros.hpp>
#include <Poseidon/Core/DynEnum.hpp>
#include <Poseidon/Core/IdString.hpp>
#include <Poseidon/Foundation/Strings/RString.hpp>
#include <string>

TEST_CASE("dynEnum: case-sensitive add and lookup", "[core][dynEnum]")
{
    Poseidon::DynEnumCS e;
    int v0 = e.AddValue("Alpha");
    int v1 = e.AddValue("Beta");
    e.Close();
    REQUIRE(v0 == 0);
    REQUIRE(v1 == 1);
    REQUIRE(e.GetValue("Alpha") == 0);
    REQUIRE(e.GetValue("Beta") == 1);
    REQUIRE(e.GetValue("Gamma") == -1);
    REQUIRE(e.GetName(0) == RStringB("Alpha"));
    REQUIRE(e.FirstInvalidValue() == 2);
}

TEST_CASE("dynEnum: case-insensitive add and lookup", "[core][dynEnum]")
{
    Poseidon::DynEnum e;
    int v0 = e.AddValue("Hello");
    int v1 = e.AddValue("World");
    REQUIRE(v0 == 0);
    REQUIRE(v1 == 1);
    REQUIRE(e.GetValue("hello") == 0);
    REQUIRE(e.GetValue("HELLO") == 0);
    REQUIRE(e.GetValue("World") == 1);
    REQUIRE(e.GetValue("missing") == -1);
}

TEST_CASE("dynEnum: reserved lookup preserves IDs and bounded names", "[core][dynEnum]")
{
    Poseidon::DynEnum e;
    e.Reserve(512);
    for (int i = 0; i < 512; ++i)
    {
        const std::string name = "State" + std::to_string(i);
        REQUIRE(e.AddValue(name.c_str()) == i);
    }

    e.Reserve(1024);
    const std::string longUpper = std::string(255, 'A') + "first";
    const std::string longLower = std::string(255, 'a') + "second";
    REQUIRE(e.AddValue(longUpper.c_str()) == 512);
    REQUIRE(e.AddValue(longLower.c_str()) == 512);
    e.Close();

    for (int i = 0; i < 512; ++i)
    {
        const std::string lookup = "STATE" + std::to_string(i);
        const std::string stored = "state" + std::to_string(i);
        REQUIRE(e.GetValue(lookup.c_str()) == i);
        REQUIRE(e.GetName(i) == RStringB(stored.c_str()));
    }
    REQUIRE(e.GetValue(longLower.c_str()) == 512);
    REQUIRE(e.GetName(512).GetLength() == 255);
    REQUIRE(e.FirstInvalidValue() == 513);

    e.Clear();
    e.Reserve(128);
    REQUIRE(e.GetValue(longUpper.c_str()) == -1);
    REQUIRE(e.AddValue("Ready") == 0);
}

TEST_CASE("idString: table construction and lookup", "[core][idString]")
{
    RStringB strings[] = {"foo", "bar", "baz"};
    Poseidon::IdStringTable table(strings, 3);
    REQUIRE(table.GetId("foo") == 0);
    REQUIRE(table.GetId("bar") == 1);
    REQUIRE(table.GetId("baz") == 2);
    REQUIRE(table.GetId("qux") == -1);
    REQUIRE(table.GetString(0) == RStringB("foo"));
}

TEST_CASE("idString: reverse lookup preserves table order", "[core][idString]")
{
    RStringB strings[] = {"objectId", "objectPosition", "objectCreator", "vehicle", "name", "id"};
    Poseidon::IdStringTable table(strings, 6);

    REQUIRE(table.GetId("name") == 4);
    REQUIRE(table.GetId("id") == 5);
    REQUIRE(table.GetString(4) == RStringB("name"));
    REQUIRE(table.GetString(5) == RStringB("id"));
    REQUIRE(table.GetString(6) == RStringB());
}

TEST_CASE("idString: GetIdString round-trip", "[core][idString]")
{
    RStringB strings[] = {"alpha", "beta"};
    Poseidon::IdStringTable table(strings, 2);
    Poseidon::IdString id = table.GetIdString("alpha");
    REQUIRE(id.GetID() == 0);
    REQUIRE(id.GetValue() == RStringB("alpha"));
    Poseidon::IdString unknown = table.GetIdString("unknown");
    REQUIRE(unknown.GetID() == -1);
    REQUIRE(unknown.GetValue() == RStringB("unknown"));
}
