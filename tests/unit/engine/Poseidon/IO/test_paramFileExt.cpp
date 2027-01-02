// Regression: mission description.ext entries like `sound[] = {"sound/s01r01.ogg", ...}`
// resolved to `sound\sound/s01r01.ogg` (doubled prefix) and failed in FileCache.
// Without the fix, GetSoundName/GetPictureName below produce "sound\sound/..." /
// "data\pic.paa" -> "data\data\pic.paa". Tolerances are exact-string equality.

#include <catch2/catch_test_macros.hpp>
#include <Poseidon/AI/EnvironmentSoundScope.hpp>
#include <Poseidon/IO/ParamFileExt.hpp>
#include <Poseidon/IO/SoundNameScope.hpp>
#include <string.h>
#include <Poseidon/Foundation/Strings/RString.hpp>

TEST_CASE("GetDefaultName preserves an existing dir prefix", "[io][paramFileExt]")
{
    SECTION("bare name gets the default dir prepended")
    {
        RString r = GetDefaultName("s01r01", "sound\\", ".wss");
        REQUIRE(strcmp((const char*)r, "sound\\s01r01.wss") == 0);
    }

    SECTION("name with matching forward-slash dir prefix is left alone")
    {
        RString r = GetDefaultName("sound/s01r01.ogg", "sound\\", ".wss");
        REQUIRE(strcmp((const char*)r, "sound/s01r01.ogg") == 0);
    }

    SECTION("name with matching backslash dir prefix is left alone")
    {
        RString r = GetDefaultName("sound\\s01r01.ogg", "sound\\", ".wss");
        REQUIRE(strcmp((const char*)r, "sound\\s01r01.ogg") == 0);
    }

    SECTION("matching prefix is detected case-insensitively")
    {
        RString r = GetDefaultName("SOUND/s01r01.ogg", "sound\\", ".wss");
        REQUIRE(strcmp((const char*)r, "sound/s01r01.ogg") == 0);
    }

    SECTION("leading slash strips and skips the dir prefix")
    {
        RString r = GetDefaultName("\\anim\\walk.rtm", "anim\\", ".rtm");
        REQUIRE(strcmp((const char*)r, "anim\\walk.rtm") == 0);
    }

    SECTION("missing extension is appended")
    {
        RString r = GetDefaultName("walk", "anim\\", ".rtm");
        REQUIRE(strcmp((const char*)r, "anim\\walk.rtm") == 0);
    }

    SECTION("works for the data\\ picture dir too")
    {
        RString r = GetDefaultName("data/pic.paa", "data\\", ".paa");
        REQUIRE(strcmp((const char*)r, "data/pic.paa") == 0);
    }
}

TEST_CASE("Scoped sound names reuse a result and track changes to the input bytes", "[io][paramFileExt]")
{
    RString name("FX/SHOT");
    char* spelling = name.MutableData();
    const Poseidon::SoundNameScope scope;

    const auto first = GetSoundName(name);
    CHECK(first == RString("sound\\fx/shot.wss"));
    CHECK(GetSoundName(name).Data() == first.Data());

    spelling[4] = 'L';
    const auto changed = GetSoundName(name);
    CHECK(changed == RString("sound\\fx/slot.wss"));
    CHECK(first == RString("sound\\fx/shot.wss"));
    CHECK(GetSoundName(name).Data() == changed.Data());
}

TEST_CASE("GetSoundName accepts mission-relative sound/ paths", "[io][paramFileExt]")
{
    // Real-world case: Missions/01TakeTheCar.ABEL/description.ext writes
    //   sound[] = {"sound/s01r01.ogg", db-10, 1.0};
    // Pre-fix this resolved to "sound\\sound/s01r01.ogg".
    RString r = GetSoundName("sound/s01r01.ogg");
    REQUIRE(strcmp((const char*)r, "sound/s01r01.ogg") == 0);
}

TEST_CASE("SelectMenuInitWorld falls back to demo world when configured init terrain is absent", "[io][paramFileExt]")
{
    SECTION("full package keeps initWorld when its terrain exists")
    {
        RString r = SelectMenuInitWorld("Intro", "Demo", false, true, true);
        REQUIRE(strcmp((const char*)r, "Intro") == 0);
    }

    SECTION("full binary on stripped demo package falls back to demoWorld")
    {
        RString r = SelectMenuInitWorld("Intro", "Demo", false, false, true);
        REQUIRE(strcmp((const char*)r, "Demo") == 0);
    }

    SECTION("demo binary still explicitly prefers demoWorld")
    {
        RString r = SelectMenuInitWorld("Intro", "Demo", true, true, true);
        REQUIRE(strcmp((const char*)r, "Demo") == 0);
    }

    SECTION("missing demoWorld keeps the configured initWorld")
    {
        RString r = SelectMenuInitWorld("Intro", "", false, false, false);
        REQUIRE(strcmp((const char*)r, "Intro") == 0);
    }
}

TEST_CASE("Environment sound preloading shares literal lists from the active config", "[io][paramFileExt]")
{
    using Poseidon::EnvironmentSoundScope;
    const char text[] = R"CFG(
        class Base {
            class Sounds {
                Ground[] = {{"sound/steps.ogg", 0.5, 1}};
            };
        };
        class Inherits : Base {};
    )CFG";
    ParamFile config;
    QIStream stream(text, sizeof(text) - 1);
    config.Parse(stream);
    const auto& original = config >> "Base" >> "Sounds";
    const auto& inherited = config >> "Inherits" >> "Sounds";

    const auto uncached = EnvironmentSoundScope::Load(original);
    REQUIRE(uncached.NotNull());
    Ref<const Poseidon::EnvironmentSoundSet> retained;
    {
        const EnvironmentSoundScope scope(config);
        retained = EnvironmentSoundScope::Load(original);
        REQUIRE(retained.NotNull());
        CHECK(EnvironmentSoundScope::Load(original).GetRef() == retained.GetRef());
        CHECK(EnvironmentSoundScope::Load(inherited).GetRef() == retained.GetRef());
    }

    CHECK(retained.GetRef() != uncached.GetRef());
    REQUIRE(retained->Find("GROUND"));
    REQUIRE(uncached->Find("Ground"));
    const auto& saved = retained->Find("GROUND")->pars[0];
    const auto& expected = uncached->Find("Ground")->pars[0];
    CHECK(strcmp(saved.name, expected.name) == 0);
    CHECK(strcmp(saved.name, "sound/steps.ogg") == 0);
    CHECK(saved.vol == expected.vol);
    CHECK(saved.freq == expected.freq);
    CHECK(saved.volRnd == expected.volRnd);
    CHECK(saved.freqRnd == expected.freqRnd);
    CHECK(retained->Find("missing") == nullptr);
    CHECK(EnvironmentSoundScope::Load(original).GetRef() != retained.GetRef());
}

TEST_CASE("Environment sound preloading decodes expressions and foreign configs on each load", "[io][paramFileExt]")
{
    using Poseidon::EnvironmentSoundScope;
    const char text[] = R"CFG(
        class DynamicSounds { Ground[] = {{"step", "0.5 + 0.25", 1}}; };
        class LiteralSounds { Ground[] = {{"step", 0.5, 1}}; };
    )CFG";
    ParamFile config;
    QIStream first(text, sizeof(text) - 1);
    config.Parse(first);
    ParamFile foreign;
    QIStream second(text, sizeof(text) - 1);
    foreign.Parse(second);

    struct CountingEvaluator : Poseidon::EvaluatorFunctions
    {
        int calls = 0;
        float EvaluateFloat(const char*, GameVarSpace*) override { return 0.25f * ++calls; }
    } evaluator;
    struct RestoreEvaluator
    {
        Poseidon::EvaluatorFunctions* previous = ParamFile::DefaultEvalFunctions();
        ~RestoreEvaluator() { ParamFile::SetDefaultEvalFunctions(previous); }
    } restore;
    ParamFile::SetDefaultEvalFunctions(&evaluator);

    const EnvironmentSoundScope scope(config);
    const auto& dynamic = config >> "DynamicSounds";
    const auto a = EnvironmentSoundScope::Load(dynamic);
    const auto b = EnvironmentSoundScope::Load(dynamic);
    REQUIRE(a.NotNull());
    REQUIRE(b.NotNull());
    CHECK(a.GetRef() != b.GetRef());
    CHECK(a->entries[0].pars[0].vol == 0.25f);
    CHECK(b->entries[0].pars[0].vol == 0.5f);
    CHECK(evaluator.calls == 2);

    const auto& literalFromForeign = foreign >> "LiteralSounds";
    const auto x = EnvironmentSoundScope::Load(literalFromForeign);
    const auto y = EnvironmentSoundScope::Load(literalFromForeign);
    REQUIRE(x.NotNull());
    REQUIRE(y.NotNull());
    CHECK(x.GetRef() != y.GetRef());
    CHECK(x->entries[0].pars[0].freq == 1.0f);
}
