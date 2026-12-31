#include <Poseidon/World/World.hpp>
#include <Poseidon/World/Entities/Vehicles/Ground/TankNetworkStabilization.hpp>
#include <Poseidon/World/WorldChatInput.hpp>
#include <Poseidon/World/SimulateAndCompact.hpp>
#include <catch2/catch_test_macros.hpp>
#include <map>
#include <string>
#include <vector>

namespace
{
struct TestFrame
{
    int value = 0;

    TestFrame operator*(const TestFrame& other) const { return {value * 10 + other.value}; }
};

struct TestTransform
{
    TestFrame frame;
    TestFrame Orientation() const { return frame; }
};

struct QuarterTurnFrame
{
    int turns = 0;

    QuarterTurnFrame operator*(const QuarterTurnFrame& other) const { return {NormalizeTurns(turns + other.turns)}; }

    int RotateForwardToHeading() const { return NormalizeTurns(turns); }

    static int NormalizeTurns(int value)
    {
        value %= 4;
        return value < 0 ? value + 4 : value;
    }
};

struct QuarterTurnTransform
{
    QuarterTurnFrame frame;
    QuarterTurnFrame Orientation() const { return frame; }
};

struct CompactLog
{
    std::vector<std::string> events;
    std::map<std::string, int> addRefs;
    std::map<std::string, int> releases;
};

struct CompactItem
{
    CompactLog& log;
    std::string name;
    bool expires;
    mutable int refs = 0;

    int AddRef() const
    {
        ++log.addRefs[name];
        return ++refs;
    }
    int Release() const
    {
        ++log.releases[name];
        const int left = --refs;
        if (left == 0)
        {
            log.events.push_back("release " + name);
            delete this;
        }
        return left;
    }
};

using CompactList = Poseidon::Foundation::RefArray<CompactItem>;

void AddCompactItem(CompactList& list, CompactLog& log, const char* name, bool expires)
{
    list.Add(new CompactItem{log, name, expires});
}

std::vector<std::string> CompactNames(const CompactList& list)
{
    std::vector<std::string> names;
    for (int i = 0; i < list.Size(); i++)
    {
        names.push_back(list[i]->name);
    }
    return names;
}

auto CompactStep(CompactLog& log)
{
    return [&log](CompactItem* item)
    {
        log.events.push_back("step " + item->name);
        return item->expires;
    };
}
} // namespace

TEST_CASE("world compiles", "[world]")
{
    REQUIRE(sizeof(World) > 0);
}

TEST_CASE("multiplayer chat shortcuts are suppressed while chat input is active", "[world][chat][network]")
{
    REQUIRE(Poseidon::ShouldHandleMultiplayerChatShortcut(false));
    REQUIRE_FALSE(Poseidon::ShouldHandleMultiplayerChatShortcut(true));
}

TEST_CASE("chat line submits on both the main and numpad Enter", "[world][chat]")
{
    REQUIRE(Poseidon::IsChatSubmitKey(SDLK_RETURN));
    REQUIRE(Poseidon::IsChatSubmitKey(SDLK_KP_ENTER));
    REQUIRE_FALSE(Poseidon::IsChatSubmitKey(SDLK_ESCAPE));
    REQUIRE_FALSE(Poseidon::IsChatSubmitKey(SDLK_SPACE));
    REQUIRE_FALSE(Poseidon::IsChatSubmitKey(SDLK_A));
}

TEST_CASE("chat line swallows its own control keys but lets typing through", "[world][chat]")
{
    // Consumed so they never leak into game controls (e.g. numpad Enter used to
    // fall through and toggle PersonView) — must match OnKeyUp's handled set.
    REQUIRE(Poseidon::IsChatConsumedKey(SDLK_RETURN));
    REQUIRE(Poseidon::IsChatConsumedKey(SDLK_KP_ENTER));
    REQUIRE(Poseidon::IsChatConsumedKey(SDLK_ESCAPE));
    REQUIRE_FALSE(Poseidon::IsChatConsumedKey(SDLK_UP));
    REQUIRE_FALSE(Poseidon::IsChatConsumedKey(SDLK_DOWN));
    REQUIRE_FALSE(Poseidon::IsChatConsumedKey(SDLK_PAGEUP));
    REQUIRE_FALSE(Poseidon::IsChatConsumedKey(SDLK_PAGEDOWN));

    // Printable keys must pass through so the player can actually type.
    REQUIRE_FALSE(Poseidon::IsChatConsumedKey(SDLK_A));
    REQUIRE_FALSE(Poseidon::IsChatConsumedKey(SDLK_SPACE));
    REQUIRE_FALSE(Poseidon::IsChatConsumedKey(SDLK_1));
}

TEST_CASE("voice chat route setup only uses explicit unit targets for targeted non-direct channels",
          "[world][chat][network]")
{
    constexpr int globalChannel = 0;
    constexpr int directChannel = 5;
    constexpr int groupChannel = 2;

    REQUIRE_FALSE(Poseidon::ShouldUseExplicitMultiplayerVoiceTargets(globalChannel, 3, globalChannel, directChannel));
    REQUIRE_FALSE(Poseidon::ShouldUseExplicitMultiplayerVoiceTargets(directChannel, 3, globalChannel, directChannel));
    REQUIRE_FALSE(Poseidon::ShouldUseExplicitMultiplayerVoiceTargets(groupChannel, 0, globalChannel, directChannel));
    REQUIRE(Poseidon::ShouldUseExplicitMultiplayerVoiceTargets(groupChannel, 3, globalChannel, directChannel));
}

TEST_CASE("tank network turret updates preserve local crew-controlled turrets", "[world][tank][network]")
{
    REQUIRE(Poseidon::ShouldTransferNetworkTankTurretState(true, true));
    REQUIRE(Poseidon::ShouldTransferNetworkTankTurretState(true, false));
    REQUIRE_FALSE(Poseidon::ShouldTransferNetworkTankTurretState(false, true));
    REQUIRE(Poseidon::ShouldTransferNetworkTankTurretState(false, false));
}

TEST_CASE("commander tank turret stabilization uses main turret frame when mounted on it", "[world][tank][network]")
{
    const TestFrame oldBody{3};
    const TestFrame oldMainTurret{9};
    const TestFrame body{2};
    const TestTransform mainTurret{{7}};

    REQUIRE(Poseidon::SelectCommanderTankTurretOldStabilizationFrame(true, oldBody, oldMainTurret).value == 9);
    REQUIRE(Poseidon::BuildCommanderTankTurretStabilizationFrame(true, body, mainTurret).value == 27);
    REQUIRE(Poseidon::SelectCommanderTankTurretOldStabilizationFrame(false, oldBody, oldMainTurret).value == 3);
    REQUIRE(Poseidon::BuildCommanderTankTurretStabilizationFrame(false, body, mainTurret).value == 2);
}

TEST_CASE("tank camera stabilization separates gunner and mounted commander moving frames", "[world][tank][network]")
{
    const QuarterTurnFrame bodyAfterHullTurn{1};
    const QuarterTurnTransform mainTurretCounterTurn{{-1}};

    const QuarterTurnFrame mountedCommanderFrame =
        Poseidon::BuildCommanderTankTurretStabilizationFrame(true, bodyAfterHullTurn, mainTurretCounterTurn);
    const QuarterTurnFrame gunnerOrHullCommanderFrame =
        Poseidon::BuildCommanderTankTurretStabilizationFrame(false, bodyAfterHullTurn, mainTurretCounterTurn);

    REQUIRE(mountedCommanderFrame.RotateForwardToHeading() == 0);
    REQUIRE(gunnerOrHullCommanderFrame.RotateForwardToHeading() == 1);
}

TEST_CASE("compacting steps every item in order and releases expired ones right after their step", "[world]")
{
    CompactLog log;
    {
        CompactList list;
        AddCompactItem(list, log, "E0", false);
        AddCompactItem(list, log, "E1", true);
        AddCompactItem(list, log, "E2", true);
        AddCompactItem(list, log, "E3", false);
        AddCompactItem(list, log, "E4", true);
        AddCompactItem(list, log, "E5", false);

        Poseidon::SimulateAndCompact(list, CompactStep(log));

        REQUIRE(log.events == std::vector<std::string>{"step E0", "step E1", "release E1", "step E2", "release E2",
                                                       "step E3", "step E4", "release E4", "step E5"});
        REQUIRE(CompactNames(list) == std::vector<std::string>{"E0", "E3", "E5"});
    }
    REQUIRE(log.addRefs == log.releases);
}

TEST_CASE("compacting moves survivors without touching their reference counts", "[world]")
{
    CompactLog log;
    CompactList list;
    AddCompactItem(list, log, "E0", true);
    AddCompactItem(list, log, "E1", false);
    AddCompactItem(list, log, "E2", false);
    log.addRefs.clear();
    log.releases.clear();

    Poseidon::SimulateAndCompact(list, CompactStep(log));

    REQUIRE(log.addRefs.empty());
    REQUIRE(log.releases == std::map<std::string, int>{{"E0", 1}});
    REQUIRE(CompactNames(list) == std::vector<std::string>{"E1", "E2"});
}

TEST_CASE("compacting keeps a list without expired items unchanged", "[world]")
{
    CompactLog log;
    CompactList list;
    AddCompactItem(list, log, "E0", false);
    AddCompactItem(list, log, "E1", false);
    log.addRefs.clear();
    log.releases.clear();

    Poseidon::SimulateAndCompact(list, CompactStep(log));

    REQUIRE(log.events == std::vector<std::string>{"step E0", "step E1"});
    REQUIRE(log.addRefs.empty());
    REQUIRE(log.releases.empty());
    REQUIRE(CompactNames(list) == std::vector<std::string>{"E0", "E1"});
}

TEST_CASE("compacting empties a list whose items all expire", "[world]")
{
    CompactLog log;
    CompactList list;
    AddCompactItem(list, log, "E0", true);
    AddCompactItem(list, log, "E1", true);

    Poseidon::SimulateAndCompact(list, CompactStep(log));

    REQUIRE(log.events == std::vector<std::string>{"step E0", "release E0", "step E1", "release E1"});
    REQUIRE(list.Size() == 0);
}

TEST_CASE("compacting steps items appended while the list grows", "[world]")
{
    CompactLog log;
    CompactList list;
    list.Realloc(4);
    AddCompactItem(list, log, "E0", true);
    AddCompactItem(list, log, "E1", false);
    AddCompactItem(list, log, "E2", true);
    AddCompactItem(list, log, "E3", false);
    REQUIRE(list.Size() == list.MaxSize());
    log.addRefs.clear();
    log.releases.clear();

    auto step = CompactStep(log);
    Poseidon::SimulateAndCompact(list,
                                 [&](CompactItem* item)
                                 {
                                     if (item->name == "E2")
                                     {
                                         AddCompactItem(list, log, "E4", false);
                                     }
                                     return step(item);
                                 });

    REQUIRE(list.MaxSize() > 4);
    REQUIRE(log.events == std::vector<std::string>{"step E0", "release E0", "step E1", "step E2", "release E2",
                                                   "step E3", "step E4"});
    REQUIRE(CompactNames(list) == std::vector<std::string>{"E1", "E3", "E4"});
    REQUIRE(log.addRefs.count("E1") == 0);
    REQUIRE(log.addRefs.count("E3") == 0);
    REQUIRE(log.releases.count("E1") == 0);
    REQUIRE(log.releases.count("E3") == 0);
}
