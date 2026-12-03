// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/Result.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Level.hpp>
#include <daidalos/scene/Text.hpp>

#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include <array>
#include <charconv>
#include <cstddef>
#include <filesystem>
#include <format>
#include <limits>
#include <map>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Balance.hpp"
#include "Breeds.hpp"
#include "Map.hpp"

using namespace daidalos;

// The scripted playthroughs of the manor (ADR-0167): the house as its level file has it, walked room by room in an
// order written here, by players who shoot and are struck as a model says (sandbox::PlayThrough). They check that
// the house can be finished with what it holds, on both difficulties; how it feels is for someone who plays it.

namespace {

const std::filesystem::path kManor = std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Manor";

// Every room, in an order the keys allow: the west wing, the east wing and the garden, the upper floor, the
// cellars, the chapel and the way out.
constexpr std::array<std::string_view, 29> kThorough{"Front court",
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
                                                     "Cellar workshop",
                                                     "Boiler room",
                                                     "Chapel",
                                                     "Tunnel",
                                                     "Boathouse"};

// Only what the way out needs: the clock's note and the clock, the valve's handle, the gauge sheet and the valves,
// the house's master, the boat.
constexpr std::array<std::string_view, 16> kShort{"Front court", "Entrance hall", "Drawing room",    "East corridor",
                                                  "Library",     "Study",         "Conservatory",    "Garden",
                                                  "Kennels",     "Garden stairs", "Cellar corridor", "Cellar workshop",
                                                  "Boiler room", "Chapel",        "Tunnel",          "Boathouse"};

// Rooms that open into each other without a door: the nursery's stairs to the attic.
constexpr std::array<std::pair<std::string_view, std::string_view>, 1> kOpenWays{{{"Nursery", "Attic"}}};

// The players. The steady one is the model's own; the marksman seldom misses, aims for heads and is seldom caught;
// the poor shot misses nearly half, never finds a head and is caught often.
constexpr sandbox::PlayStyle kSteady{};
constexpr sandbox::PlayStyle kMarksman{.accuracy = 0.9f, .heads = 0.5f, .weakPoints = 0.9f, .blows = 0.15f};
constexpr sandbox::PlayStyle kPoor{.accuracy = 0.55f, .heads = 0.0f, .weakPoints = 0.4f, .blows = 0.6f};

// Who leaves one of the dead in two alone.
constexpr sandbox::PlayStyle Avoiding(sandbox::PlayStyle style) {
    style.fought = 0.5f;
    return style;
}

struct Door {
    std::string a;
    std::string b;
    std::string key;
};

struct Puzzle {
    std::string id;
    std::string room;
    // Where its hint is read, what its dials need, and the key it gives.
    std::string hintRoom;
    std::string needs;
    std::string gives;
};

// The house as its level has it.
struct House {
    std::vector<sandbox::MapRoom> rooms;
    std::vector<Door> doors;
    std::vector<Puzzle> puzzles;
    // The keys found in each room: lying there, or on who dies there.
    std::map<std::string, std::vector<std::string>, std::less<>> keys;
    // What each room holds, on the normal difficulty and on the hard one.
    std::array<std::map<std::string, sandbox::RoomStock, std::less<>>, 2> stock;
    std::string exitRoom;

    // The room a place is in: the smallest whose box holds it; or, for what lies against a wall, the smallest
    // whose box holds it with its walls a little out.
    [[nodiscard]] std::string RoomOf(const glm::vec3& place) const {
        for (const float margin : {0.0f, 0.25f}) {
            const sandbox::MapRoom* found = nullptr;
            float smallest = std::numeric_limits<float>::max();
            for (const sandbox::MapRoom& room : rooms) {
                const glm::vec3 size = room.high - room.low;
                if (sandbox::Inside(room, place, margin) && size.x * size.z < smallest) {
                    smallest = size.x * size.z;
                    found = &room;
                }
            }
            if (found != nullptr) {
                return found->id;
            }
        }
        return {};
    }
};

std::string_view WithoutPrefix(std::string_view text, std::string_view prefix) {
    return text.starts_with(prefix) ? text.substr(prefix.size()) : text;
}

// "x,y,z".
std::optional<glm::vec3> Place(std::string_view text) {
    glm::vec3 place{0.0f};
    for (int axis = 0; axis < 3; ++axis) {
        const std::size_t end = text.find(',');
        const std::string_view number = text.substr(0, end);
        if (std::from_chars(number.data(), number.data() + number.size(), place[axis]).ec != std::errc{}) {
            return std::nullopt;
        }
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    }
    return place;
}

House TheHouse() {
    House house;
    core::Result<scene::Level> loaded = scene::LoadLevelFile(kManor / "Manor.level.json");
    if (!loaded) {
        ADD_FAILURE() << core::Format(loaded.error());
        return house;
    }
    const scene::Level& level = *loaded;
    // The rooms first: everything else is somewhere in them.
    for (const scene::LevelEntity& entity : level.entities) {
        if (entity.game && entity.game->kind == "map_room") {
            const glm::vec3 half = entity.transform.scale * 0.5f;
            house.rooms.push_back({.id = std::string(WithoutPrefix(entity.name, "Cell ")),
                                   .low = entity.transform.translation - half,
                                   .high = entity.transform.translation + half});
        }
    }
    // Who drops what when it dies: the key is found where it died.
    std::map<std::string, std::string, std::less<>> dropped;
    std::map<std::string, std::string, std::less<>> hints;
    std::map<std::string, std::string, std::less<>> needs;
    for (const scene::LevelEntity& entity : level.entities) {
        if (entity.trigger && entity.trigger->sequence.ends_with("escape.sequence.json")) {
            house.exitRoom = house.RoomOf(entity.transform.translation);
        }
        if (!entity.game) {
            continue;
        }
        const scene::Tags& tags = *entity.game;
        const std::string room = house.RoomOf(entity.transform.translation);
        if (tags.kind == "door") {
            const std::string_view name = WithoutPrefix(entity.name, "Door ");
            const std::size_t dash = name.find(" - ");
            EXPECT_NE(dash, std::string_view::npos) << entity.name;
            if (dash != std::string_view::npos) {
                house.doors.push_back({.a = std::string(name.substr(0, dash)),
                                       .b = std::string(name.substr(dash + 3)),
                                       .key = std::string(tags.Value("key"))});
            }
        } else if (tags.kind == "puzzle") {
            house.puzzles.push_back({.id = std::string(tags.Value("id")),
                                     .room = room,
                                     .hintRoom = {},
                                     .needs = {},
                                     .gives = std::string(tags.Has("gives") ? WithoutPrefix(tags.Value("gives"), "key.")
                                                                            : tags.Value("unlocks"))});
        } else if (tags.kind == "puzzle_dial" && tags.Has("needs")) {
            needs[std::string(tags.Value("puzzle"))] = std::string(WithoutPrefix(tags.Value("needs"), "key."));
        } else if (tags.kind == "examine" && tags.Value("text").starts_with("message.hint.")) {
            hints[std::string(WithoutPrefix(tags.Value("text"), "message.hint."))] = room;
        } else if (tags.kind == "zombie") {
            const std::optional<glm::vec3> wakesAt =
                tags.Has("wakes_at") ? Place(tags.Value("wakes_at")) : std::nullopt;
            const std::string where = wakesAt ? house.RoomOf(*wakesAt) : room;
            EXPECT_FALSE(where.empty()) << entity.name << " is in no room";
            const sandbox::Breed& breed = sandbox::BreedOf(tags.Value("creature"));
            int health = breed.health;
            if (const std::string_view text = tags.Value("health"); !text.empty()) {
                std::from_chars(text.data(), text.data() + text.size(), health);
            }
            for (auto& stock : house.stock) {
                sandbox::RoomStock& here = stock[where];
                here.creatures.push_back({.breed = &breed, .health = health});
                // Its room is made for its fight: what lies there is taken first.
                here.suppliesFirst = here.suppliesFirst || breed.weakDamage > 0.0f;
            }
            if (tags.Has("drops")) {
                dropped[std::string(tags.Value("drops"))] = where;
            }
        }
    }
    for (const scene::LevelEntity& entity : level.entities) {
        if (!entity.game) {
            continue;
        }
        const scene::Tags& tags = *entity.game;
        const std::string_view kind = tags.kind;
        if (kind == "key") {
            const auto drop = dropped.find(entity.name);
            const std::string room = drop != dropped.end() ? drop->second : house.RoomOf(entity.transform.translation);
            EXPECT_FALSE(room.empty()) << entity.name << " is in no room";
            house.keys[room].emplace_back(tags.Value("key"));
            continue;
        }
        if (kind != "handgun_ammo" && kind != "rifle_ammo" && kind != "health" && kind != "rifle") {
            continue;
        }
        const std::string room = house.RoomOf(entity.transform.translation);
        EXPECT_FALSE(room.empty()) << entity.name << " is in no room";
        for (const bool hard : {false, true}) {
            if (!sandbox::OnDifficulty(tags.Value("difficulty"), hard)) {
                continue;
            }
            sandbox::RoomStock& here = house.stock[hard ? 1 : 0][room];
            here.handgunBoxes += kind == "handgun_ammo" ? 1 : 0;
            here.rifleBoxes += kind == "rifle_ammo" ? 1 : 0;
            here.firstAid += kind == "health" ? 1 : 0;
            here.rifle = here.rifle || kind == "rifle";
        }
    }
    for (Puzzle& puzzle : house.puzzles) {
        puzzle.hintRoom = hints[puzzle.id];
        puzzle.needs = needs[puzzle.id];
        EXPECT_FALSE(puzzle.hintRoom.empty()) << "The puzzle " << puzzle.id << " has no hint";
    }
    return house;
}

// The rooms of a script as a playthrough takes them, on a difficulty. Fails when the script asks for a room the
// keys held do not open yet, or does not end at the way out.
std::vector<sandbox::RoomStock> Walk(const House& house, std::span<const std::string_view> script, bool hard) {
    std::vector<sandbox::RoomStock> route;
    std::set<std::string, std::less<>> visited;
    std::set<std::string, std::less<>> held;
    for (const std::string_view room : script) {
        if (!visited.empty()) {
            bool open = false;
            bool shut = false;
            for (const Door& door : house.doors) {
                const bool leads =
                    (door.a == room && visited.contains(door.b)) || (door.b == room && visited.contains(door.a));
                open = open || (leads && (door.key.empty() || held.contains(door.key)));
                shut = shut || leads;
            }
            for (const auto& [a, b] : kOpenWays) {
                open = open || (a == room && visited.contains(b)) || (b == room && visited.contains(a));
            }
            EXPECT_TRUE(open) << (shut ? "No key yet for the " : "No way from the rooms walked to the ") << room;
        }
        visited.emplace(room);
        if (const auto keys = house.keys.find(room); keys != house.keys.end()) {
            held.insert(keys->second.begin(), keys->second.end());
        }
        // A puzzle in a room walked is solved once its hint is read and what its dials need is held.
        for (bool solved = true; solved;) {
            solved = false;
            for (const Puzzle& puzzle : house.puzzles) {
                if (!held.contains(puzzle.gives) && visited.contains(puzzle.room) &&
                    visited.contains(puzzle.hintRoom) && (puzzle.needs.empty() || held.contains(puzzle.needs))) {
                    held.insert(puzzle.gives);
                    solved = true;
                }
            }
        }
        const auto& stock = house.stock[hard ? 1 : 0];
        const auto found = stock.find(room);
        sandbox::RoomStock here = found != stock.end() ? found->second : sandbox::RoomStock{};
        here.room = std::string(room);
        route.push_back(std::move(here));
    }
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
    // hard. The creatures are the same: 23 of the dead, 6 hounds and the master.
    const House house = TheHouse();
    const Totals normal = TotalsOf(house, false);
    const Totals hard = TotalsOf(house, true);
    EXPECT_EQ(normal.handgunBoxes, 17);
    EXPECT_EQ(normal.rifleBoxes, 4);
    EXPECT_EQ(normal.firstAid, 7);
    EXPECT_EQ(hard.handgunBoxes, 12);
    EXPECT_EQ(hard.rifleBoxes, 4);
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
    const House house = TheHouse();
    ASSERT_FALSE(house.rooms.empty());
    EXPECT_EQ(house.exitRoom, "Boathouse");
    const std::vector<sandbox::RoomStock> thorough = Walk(house, kThorough, false);
    const std::vector<sandbox::RoomStock> shortWay = Walk(house, kShort, false);
    EXPECT_LT(shortWay.size(), thorough.size());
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
    const House house = TheHouse();
    for (const auto& [name, script] :
         {std::pair<const char*, std::span<const std::string_view>>{"every room", kThorough},
          std::pair<const char*, std::span<const std::string_view>>{"the short way", kShort}}) {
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
    const House house = TheHouse();
    for (const auto& [name, script] :
         {std::pair<const char*, std::span<const std::string_view>>{"every room", kThorough},
          std::pair<const char*, std::span<const std::string_view>>{"the short way", kShort}}) {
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
