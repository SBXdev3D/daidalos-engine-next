// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/scene/Text.hpp>

#include <game/world/Carrier.hpp>
#include <game/world/Inventory.hpp>
#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "House.hpp"

using namespace daidalos;
using house::House;

// The way through the manor (ADR-0208): the owner wants every room walked before the master. These read the level, so
// that it stays true as the house changes.

namespace {

const std::filesystem::path kManor = std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Manor";
constexpr std::string_view kMastersRoom = "Chapel";
// A safe room beside the way, needed for nothing: the owner dropped the seal that would have asked for it.
constexpr std::string_view kPassed = "Cellar workshop";
// Found by who looks behind the library's bookcase (ADR-0239): no one has to.
constexpr std::string_view kHidden = "Hidden room";

// The rooms after the master's.
bool After(std::string_view room) {
    return room == "Tunnel" || room == "Boathouse";
}

} // namespace

TEST(ManorProgressionTest, TheHouseCanBeWalkedWhole) {
    const House house = house::Load();
    ASSERT_EQ(house.rooms.size(), 31U);
    const std::set<std::string, std::less<>> reached = house::Reached(house);
    for (const game::MapRoom& room : house.rooms) {
        EXPECT_TRUE(reached.contains(room.id)) << "No way to the " << room.id;
    }
}

TEST(ManorProgressionTest, EveryRoomIsNeededBeforeTheMaster) {
    const House house = house::Load();
    ASSERT_TRUE(house::Reached(house).contains(kMastersRoom));
    std::size_t needed = 0;
    for (const game::MapRoom& room : house.rooms) {
        if (room.id == "Front court" || room.id == kMastersRoom || After(room.id)) {
            continue;
        }
        const bool without = house::Reached(house, room.id).contains(kMastersRoom);
        if (room.id == kPassed || room.id == kHidden) {
            EXPECT_TRUE(without) << "The " << room.id << " is needed now: say so here";
            continue;
        }
        EXPECT_FALSE(without) << "The master is reached without the " << room.id;
        ++needed;
    }
    EXPECT_EQ(needed, 25U);
}

TEST(ManorProgressionTest, TheGardenStairsAreAShortcutOnceBothBoltsAreDrawn) {
    // The lower door is bolted from the cellars, or the west wing and the upper floor could be passed by; the upper one
    // from the garden, or the east wing could be, up from the cellars.
    const House house = house::Load();
    const auto opens = [&house](std::string_view from, std::string_view to) {
        house::Explorer explorer;
        static_cast<void>(explorer.Enter(house, from));
        const house::Explorer::Way way = explorer.WayInto(house, to);
        EXPECT_TRUE(way.leads) << from << " to " << to;
        return way.open;
    };
    EXPECT_TRUE(opens("Garden", "Garden stairs"));
    EXPECT_FALSE(opens("Garden stairs", "Cellar corridor"));
    EXPECT_TRUE(opens("Cellar corridor", "Garden stairs"));
    EXPECT_FALSE(opens("Garden stairs", "Garden"));
}

TEST(ManorProgressionTest, WhatTheHouseGivesOpensSomethingAndWhatItAsksForIsGiven) {
    const House house = house::Load();
    std::set<std::string, std::less<>> asked;
    for (const house::Door& door : house.doors) {
        asked.insert(door.locks.begin(), door.locks.end());
    }
    for (const house::Puzzle& puzzle : house.puzzles) {
        EXPECT_FALSE(puzzle.needs.empty()) << puzzle.id << " can be guessed: its hint need not be found";
        asked.insert(puzzle.needs.begin(), puzzle.needs.end());
    }
    std::set<std::string, std::less<>> given;
    for (const auto& [room, things] : house.things) {
        for (const std::string& thing : things) {
            EXPECT_TRUE(given.insert(thing).second) << thing << " is there twice";
            EXPECT_TRUE(thing.starts_with("file:") || asked.contains(thing)) << thing << " is for nothing";
        }
    }
    for (const house::Puzzle& puzzle : house.puzzles) {
        given.insert(puzzle.gives);
        EXPECT_TRUE(asked.contains(puzzle.gives)) << puzzle.gives << " is for nothing";
    }
    for (const std::string& thing : asked) {
        EXPECT_TRUE(given.contains(thing)) << "Nothing gives " << thing;
    }
}

TEST(ManorProgressionTest, WhatIsMissingIsSaidInBothLanguages) {
    const House house = house::Load();
    const scene::TextTable english = scene::TextTable::Load(kManor, "en");
    const scene::TextTable french = scene::TextTable::Load(kManor, "fr");
    std::set<std::string> texts{"message.bolted", "message.bolt_drawn"};
    for (const house::Door& door : house.doors) {
        for (const std::string& lock : door.locks) {
            const std::string_view key = game::KeyName(lock);
            const std::string name(key.empty() ? std::string_view(lock) : key);
            texts.insert("message.locked." + name);
            texts.insert(game::ItemName(lock));
            // The boiler's lock is opened by its puzzle: there is nothing to throw away.
            if (name != "valves") {
                texts.insert("message.key_discarded." + name);
            }
        }
    }
    for (const house::Puzzle& puzzle : house.puzzles) {
        for (const std::string& need : puzzle.needs) {
            std::string text = "message.needs." + need;
            std::ranges::replace(text, ':', '.');
            texts.insert(text);
        }
    }
    for (const auto& [room, things] : house.things) {
        for (const std::string& thing : things) {
            if (const std::string_view key = game::KeyName(thing); !key.empty()) {
                texts.insert("message.key." + std::string(key));
                texts.insert(game::ItemName(thing));
            }
        }
    }
    const game::ItemDef* box = game::FindItem("old_box");
    ASSERT_TRUE(box != nullptr && box->reveal.has_value());
    texts.emplace(box->reveal->message);
    texts.emplace(box->reveal->messageToBox);
    for (const std::string& text : texts) {
        EXPECT_NE(english.Get(text), text);
        EXPECT_NE(french.Get(text), text);
        EXPECT_NE(french.Get(text), english.Get(text)) << text;
    }
}

TEST(ManorProgressionTest, DialsAreNumberedFromTheLeftAsSheSeesThem) {
    // The portraits were numbered from the right, and the photograph read from the left (ADR-0208).
    const House house = house::Load();
    std::size_t rows = 0;
    for (const house::Puzzle& puzzle : house.puzzles) {
        if (puzzle.dials.size() < 2) {
            continue;
        }
        ++rows;
        const auto room = std::ranges::find(house.rooms, puzzle.room, &game::MapRoom::id);
        ASSERT_NE(room, house.rooms.end()) << puzzle.id;
        const glm::vec3 first = puzzle.dials.begin()->second;
        const glm::vec3 row = puzzle.dials.rbegin()->second - first;
        // She stands on the room's side of the row, and looks across it.
        glm::vec3 looks = glm::normalize(glm::cross(row, glm::vec3(0.0f, 1.0f, 0.0f)));
        if (glm::dot(first - ((room->low + room->high) * 0.5f), looks) < 0.0f) {
            looks = -looks;
        }
        const glm::vec3 right = glm::cross(looks, glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::vec3* before = nullptr;
        for (const auto& [index, place] : puzzle.dials) {
            if (before != nullptr) {
                EXPECT_GT(glm::dot(place - *before, right), 0.1f) << puzzle.id << ", dial " << index;
            }
            before = &place;
        }
    }
    EXPECT_EQ(rows, 2U);
}
