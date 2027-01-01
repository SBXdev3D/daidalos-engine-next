// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/scene/Text.hpp>

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <format>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Balance.hpp"
#include "House.hpp"

using namespace daidalos;
using house::House;

// The scripted playthroughs of the manor (ADR-0167): the house as its level file has it, walked room by room in an
// order written here, by players who shoot and are struck as a model says (sandbox::PlayThrough). They check that
// the house can be finished with what it holds, on both difficulties; how it feels is for someone who plays it.

namespace {

// Every room, in an order the keys allow (ADR-0208): the west wing, the upper floor, the east wing and the garden, the
// cellars, the chapel and the way out.
constexpr std::array<std::string_view, 31> kThorough{"Front court",
                                                     "Entrance hall",
                                                     "Dining room",
                                                     "Servants' corridor",
                                                     "Kitchen",
                                                     "Pantry",
                                                     "Groundskeeper's office",
                                                     "Portrait gallery",
                                                     "Upper corridor",
                                                     "Linen room",
                                                     "Master bedroom",
                                                     "Bathroom",
                                                     "Nursery",
                                                     "Attic",
                                                     "Drawing room",
                                                     "East corridor",
                                                     "Library",
                                                     "Hidden room",
                                                     "Study",
                                                     "Conservatory",
                                                     "Garden",
                                                     "Garden stairs",
                                                     "Kennels",
                                                     "Cellar stairs",
                                                     "Cellar corridor",
                                                     "Wine cellar",
                                                     "Cellar workshop",
                                                     "Boiler room",
                                                     "Chapel",
                                                     "Tunnel",
                                                     "Boathouse"};

// Only what the way out needs, which is every room but the cellars' workshop, and the other way round: the east wing
// and the garden before the upper floor.
constexpr std::array<std::string_view, 29> kEastFirst{"Front court",
                                                      "Entrance hall",
                                                      "Dining room",
                                                      "Servants' corridor",
                                                      "Kitchen",
                                                      "Pantry",
                                                      "Groundskeeper's office",
                                                      "Drawing room",
                                                      "East corridor",
                                                      "Library",
                                                      "Study",
                                                      "Conservatory",
                                                      "Garden",
                                                      "Garden stairs",
                                                      "Kennels",
                                                      "Portrait gallery",
                                                      "Upper corridor",
                                                      "Linen room",
                                                      "Master bedroom",
                                                      "Bathroom",
                                                      "Nursery",
                                                      "Attic",
                                                      "Cellar stairs",
                                                      "Cellar corridor",
                                                      "Wine cellar",
                                                      "Boiler room",
                                                      "Chapel",
                                                      "Tunnel",
                                                      "Boathouse"};

// The players. The steady one is the model's own; the marksman seldom misses, aims for heads and is seldom caught;
// the poor shot misses nearly half, never finds a head and is caught often.
constexpr sandbox::PlayStyle kSteady{};
constexpr sandbox::PlayStyle kMarksman{.accuracy = 0.9f, .heads = 0.5f, .weakPoints = 0.9f, .blows = 0.15f};
constexpr sandbox::PlayStyle kPoor{.accuracy = 0.55f, .heads = 0.0f, .weakPoints = 0.4f, .blows = 0.6f};

// Who leaves one of the dead in two alone, and spends some of the rounds it saves on stopping for good those she
// fells (ADR-0221).
constexpr sandbox::PlayStyle Avoiding(sandbox::PlayStyle style) {
    style.fought = 0.5f;
    style.finishes = 1.0f;
    return style;
}

// The rooms of a script as a playthrough takes them, on a difficulty. Fails when the script asks for a room the
// keys held do not open yet, or does not end at the way out.
std::vector<sandbox::RoomStock> Walk(const House& house, std::span<const std::string_view> script, bool hard) {
    std::vector<sandbox::RoomStock> route;
    house::Explorer explorer;
    // The dead that a puzzle got up are met on the way to the next room.
    std::vector<sandbox::RoomCreature> risen;
    for (const std::string_view room : script) {
        const house::Explorer::Way way = explorer.WayInto(house, room);
        EXPECT_TRUE(way.open) << (way.leads ? "No key yet for the " : "No way from the rooms walked to the ") << room;
        const auto& stock = house.stock[hard ? 1 : 0];
        const auto found = stock.find(room);
        sandbox::RoomStock here = found != stock.end() ? found->second : sandbox::RoomStock{};
        here.room = std::string(room);
        here.creatures.insert(here.creatures.end(), risen.begin(), risen.end());
        risen.clear();
        for (const std::string& woken : explorer.Enter(house, room)) {
            if (const auto dead = house.risen.find(woken); dead != house.risen.end()) {
                risen.insert(risen.end(), dead->second.begin(), dead->second.end());
            }
        }
        route.push_back(std::move(here));
    }
    EXPECT_TRUE(risen.empty());
    EXPECT_FALSE(script.empty());
    if (!script.empty()) {
        EXPECT_EQ(script.back(), house.exitRoom) << "The script does not end at the way out";
    }
    return route;
}

sandbox::Playthrough Play(const House& house, std::span<const std::string_view> script, const sandbox::PlayStyle& style,
                          bool hard) {
    const std::vector<sandbox::RoomStock> route = Walk(house, script, hard);
    return sandbox::PlayThrough(route, style, hard);
}

std::string Told(const sandbox::Playthrough& played) {
    const char* end = played.end == sandbox::Playthrough::End::Finished      ? "finished"
                      : played.end == sandbox::Playthrough::End::OutOfRounds ? "out of rounds in the "
                                                                             : "dead in the ";
    return std::string(end) + played.room + ": health " + std::to_string(played.health) + ", " +
           std::to_string(played.handgunRounds) + " handgun and " + std::to_string(played.rifleRounds) +
           " rifle rounds, " + std::to_string(played.firstAid) + " first aid; fired " +
           std::to_string(played.handgunShots) + " and " + std::to_string(played.rifleShots) + ", struck " +
           std::to_string(played.blows) + " times, fought " + std::to_string(played.fought) + ", walked round " +
           std::to_string(played.avoided) + ", never under " + std::to_string(played.fewestRounds) + " rounds";
}

struct Totals {
    int handgunBoxes = 0;
    int rifleBoxes = 0;
    int firstAid = 0;
    int creatures = 0;
};

Totals TotalsOf(const House& house, bool hard) {
    Totals totals;
    for (const auto& [room, stock] : house.stock[hard ? 1 : 0]) {
        totals.handgunBoxes += stock.handgunBoxes;
        totals.rifleBoxes += stock.rifleBoxes;
        totals.firstAid += stock.firstAid;
        totals.creatures += static_cast<int>(stock.creatures.size());
    }
    for (const auto& [name, creatures] : house.risen) {
        totals.creatures += static_cast<int>(creatures.size());
    }
    return totals;
}

} // namespace

TEST(ManorBalanceTest, EachDifficultyHasItsNameAndItsLineInEveryLanguage) {
    // The menu builds these keys from the difficulties' names (game::DrawDifficultyMenu), where no check of the
    // sources finds them. A key a table lacks comes back as itself.
    const std::filesystem::path assets = DAI_PROJECT_ASSET_DIR;
    for (const std::string& language : scene::TextTable::Languages(assets)) {
        const scene::TextTable text = scene::TextTable::Load(assets, language);
        for (const std::string_view difficulty : {sandbox::kNormal, sandbox::kHard}) {
            for (const std::string& key :
                 {std::format("difficulty.{}", difficulty), std::format("difficulty.{}.about", difficulty)}) {
                EXPECT_NE(text.Get(key), key) << language;
            }
        }
        for (const char* key :
             {"difficulty.title", "menu.continue", "menu.start_over", "menu.last_save", "menu.summary_difficulty"}) {
            EXPECT_NE(text.Get(key), key) << language;
        }
    }
}

TEST(ManorBalanceTest, TheHouseHoldsLessOnHardAndNothingMore) {
    // ADR-0167's table: 17 boxes of handgun rounds, 4 of rifle rounds and 7 first aid on normal; 12, 4 and 5 on
    // hard. The creatures are the same: 23 of the dead, 6 hounds and the master. And in the hidden room (ADR-0239) a
    // box of rifle rounds, and first aid on normal.
    const House house = house::Load();
    const Totals normal = TotalsOf(house, false);
    const Totals hard = TotalsOf(house, true);
    EXPECT_EQ(normal.handgunBoxes, 17);
    EXPECT_EQ(normal.rifleBoxes, 5);
    EXPECT_EQ(normal.firstAid, 8);
    EXPECT_EQ(hard.handgunBoxes, 12);
    EXPECT_EQ(hard.rifleBoxes, 5);
    EXPECT_EQ(hard.firstAid, 5);
    EXPECT_EQ(normal.creatures, 30);
    EXPECT_EQ(hard.creatures, 30);
    for (const auto& [room, stock] : house.stock[1]) {
        const auto found = house.stock[0].find(room);
        ASSERT_NE(found, house.stock[0].end()) << room;
        EXPECT_LE(stock.handgunBoxes, found->second.handgunBoxes) << room;
        EXPECT_LE(stock.rifleBoxes, found->second.rifleBoxes) << room;
        EXPECT_LE(stock.firstAid, found->second.firstAid) << room;
        EXPECT_EQ(stock.rifle, found->second.rifle) << room;
    }
}

TEST(ManorBalanceTest, TheScriptsWalkTheHouseAsItsKeysAllow) {
    // Each room of a script is behind a door the keys held open by then; the thorough one walks every room that
    // holds something.
    const House house = house::Load();
    ASSERT_FALSE(house.rooms.empty());
    EXPECT_EQ(house.exitRoom, "Boathouse");
    const std::vector<sandbox::RoomStock> thorough = Walk(house, kThorough, false);
    const std::vector<sandbox::RoomStock> eastFirst = Walk(house, kEastFirst, false);
    EXPECT_LT(eastFirst.size(), thorough.size());
    std::set<std::string_view> walked(kThorough.begin(), kThorough.end());
    EXPECT_EQ(walked.size(), kThorough.size());
    for (const auto& [room, stock] : house.stock[0]) {
        EXPECT_TRUE(walked.contains(room)) << "Nobody walks the " << room;
    }
    // The master is fought with what his chapel holds in hand.
    bool master = false;
    for (const sandbox::RoomStock& room : thorough) {
        if (room.suppliesFirst) {
            master = true;
            EXPECT_EQ(room.room, "Chapel");
            EXPECT_GT(room.rifleBoxes + room.handgunBoxes, 0);
            EXPECT_GT(room.firstAid, 0);
        }
    }
    EXPECT_TRUE(master);
}

TEST(ManorBalanceTest, OnNormalAHouseSearchedOrCrossedCanBeFinished) {
    const House house = house::Load();
    for (const auto& [name, script] :
         {std::pair<const char*, std::span<const std::string_view>>{"every room", kThorough},
          std::pair<const char*, std::span<const std::string_view>>{"the east wing first", kEastFirst}}) {
        // Who shoots steadily and fights everything; who shoots well; who shoots poorly, and leaves one of the dead
        // in two alone.
        const sandbox::Playthrough steady = Play(house, script, kSteady, false);
        EXPECT_TRUE(steady.Finished()) << name << ", steady: " << Told(steady);
        const sandbox::Playthrough marksman = Play(house, script, kMarksman, false);
        EXPECT_TRUE(marksman.Finished()) << name << ", marksman: " << Told(marksman);
        const sandbox::Playthrough poor = Play(house, script, Avoiding(kPoor), false);
        EXPECT_TRUE(poor.Finished()) << name << ", poor and avoiding: " << Told(poor);
        // The steady one is never down to her last rounds.
        EXPECT_GE(steady.fewestRounds, 6) << name << ": " << Told(steady);
        RecordProperty(std::string("normal, ") + name + ", steady", Told(steady));
        RecordProperty(std::string("normal, ") + name + ", marksman", Told(marksman));
        RecordProperty(std::string("normal, ") + name + ", poor and avoiding", Told(poor));
    }
    // And the house is not a store: who searched it all leaves with less than six boxes.
    const sandbox::Playthrough steady = Play(house, kThorough, kSteady, false);
    EXPECT_LT(steady.handgunRounds, 6 * sandbox::kHandgunAmmoBonus) << Told(steady);
    // The poor shot who fights everything runs dry: it is said here so that a richer house is a choice.
    const sandbox::Playthrough poor = Play(house, kThorough, kPoor, false);
    EXPECT_EQ(poor.end, sandbox::Playthrough::End::OutOfRounds) << Told(poor);
    RecordProperty("normal, every room, poor", Told(poor));
}

TEST(ManorBalanceTest, OnHardItCanBeFinishedButNotByShootingEverything) {
    const House house = house::Load();
    for (const auto& [name, script] :
         {std::pair<const char*, std::span<const std::string_view>>{"every room", kThorough},
          std::pair<const char*, std::span<const std::string_view>>{"the east wing first", kEastFirst}}) {
        const sandbox::Playthrough marksman = Play(house, script, kMarksman, true);
        EXPECT_TRUE(marksman.Finished()) << name << ", marksman: " << Told(marksman);
        const sandbox::Playthrough avoiding = Play(house, script, Avoiding(kSteady), true);
        EXPECT_TRUE(avoiding.Finished()) << name << ", steady and avoiding: " << Told(avoiding);
        RecordProperty(std::string("hard, ") + name + ", marksman", Told(marksman));
        RecordProperty(std::string("hard, ") + name + ", steady and avoiding", Told(avoiding));
        // The same player has less left than on normal.
        const sandbox::Playthrough normal = Play(house, script, kMarksman, false);
        EXPECT_LT(marksman.handgunRounds, normal.handgunRounds) << name;
        EXPECT_LE(marksman.firstAid, normal.firstAid) << name;
    }
    // Who fights everything in every room runs dry, steady or not: on hard, some of the dead are left alone.
    const sandbox::Playthrough steady = Play(house, kThorough, kSteady, true);
    EXPECT_EQ(steady.end, sandbox::Playthrough::End::OutOfRounds) << Told(steady);
    RecordProperty("hard, every room, steady", Told(steady));
    const sandbox::Playthrough poor = Play(house, kThorough, Avoiding(kPoor), true);
    EXPECT_FALSE(poor.Finished()) << Told(poor);
    RecordProperty("hard, every room, poor and avoiding", Told(poor));
}
