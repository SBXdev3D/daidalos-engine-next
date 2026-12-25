// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "House.hpp"

#include <daidalos/core/Result.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Level.hpp>
#include <daidalos/scene/Sequence.hpp>

#include <game/world/Carrier.hpp>
#include <game/world/Inventory.hpp>
#include <game/world/TagValues.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <optional>
#include <utility>

#include "Breeds.hpp"

using namespace daidalos;

namespace house {

namespace {

const std::filesystem::path kAssets = DAI_PROJECT_ASSET_DIR;

// Rooms that open into each other without a door: the nursery's stairs to the attic.
constexpr std::array<std::pair<std::string_view, std::string_view>, 1> kOpenWays{{{"Nursery", "Attic"}}};

std::string_view WithoutPrefix(std::string_view text, std::string_view prefix) {
    return text.starts_with(prefix) ? text.substr(prefix.size()) : text;
}

// The name of those a sequence gets up, or empty.
std::string WokenBy(std::string_view path) {
    if (path.empty()) {
        return {};
    }
    std::ifstream file(kAssets / path, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    const core::Result<scene::Sequence> sequence = scene::ParseSequence(text, path);
    if (!sequence) {
        ADD_FAILURE() << core::Format(sequence.error());
        return {};
    }
    for (const scene::Cue& cue : sequence->cues) {
        if (cue.kind == scene::Cue::Kind::Event && cue.name.starts_with("wake ")) {
            return cue.name.substr(5);
        }
    }
    return {};
}

// What an item gives: itself, or what it hides, which she finds by turning it over.
std::vector<std::string> Found(std::string_view id) {
    const game::ItemDef* item = game::FindItem(id);
    EXPECT_NE(item, nullptr) << id;
    if (item == nullptr || !item->kept || id == "fuse") {
        return {}; // An ink ribbon, or a fuse: the way on does not need it.
    }
    if (!item->reveal.has_value()) {
        return {std::string(id)};
    }
    std::vector<std::string> found{std::string(item->reveal->becomes)};
    if (!item->reveal->also.empty()) {
        found.emplace_back(item->reveal->also);
    }
    return found;
}

} // namespace

std::string House::RoomOf(const glm::vec3& place) const {
    for (const float margin : {0.0f, 0.25f}) {
        const game::MapRoom* found = nullptr;
        float smallest = std::numeric_limits<float>::max();
        for (const game::MapRoom& room : rooms) {
            const glm::vec3 size = room.high - room.low;
            if (game::Inside(room, place, margin) && size.x * size.z < smallest) {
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

House Load() {
    House house;
    core::Result<scene::Level> loaded = scene::LoadLevelFile(kAssets / "Manor" / "Manor.level.json");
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
            if (dash == std::string_view::npos) {
                continue;
            }
            Door door{.a = std::string(name.substr(0, dash)), .b = std::string(name.substr(dash + 3))};
            for (const std::string& lock : game::Words(tags.Value("key"))) {
                door.locks.push_back(game::LockItem(lock));
            }
            if (tags.Has("bolted_from")) {
                door.boltedFrom = house.RoomOf(game::Vector(tags, "bolted_from"));
                EXPECT_TRUE(door.boltedFrom == door.a || door.boltedFrom == door.b)
                    << entity.name << " is bolted from '" << door.boltedFrom << "'";
            }
            house.doors.push_back(std::move(door));
        } else if (tags.kind == "puzzle") {
            house.puzzles.push_back(
                {.id = std::string(tags.Value("id")),
                 .room = room,
                 .gives = tags.Has("gives") ? std::string(tags.Value("gives")) : game::LockItem(tags.Value("unlocks")),
                 .wakes = WokenBy(tags.Value("sequence"))});
        } else if (tags.kind == "zombie") {
            const std::string where = tags.Has("wakes_at") ? house.RoomOf(game::Vector(tags, "wakes_at")) : room;
            EXPECT_FALSE(where.empty()) << entity.name << " is in no room";
            const sandbox::Breed& breed = sandbox::BreedOf(tags.Value("creature"));
            const sandbox::RoomCreature creature{.breed = &breed, .health = game::Number(tags, "health", breed.health)};
            if (tags.Value("lies") == "true" && !tags.Has("rises_within")) {
                house.risen[std::string(tags.Value("wakes"))].push_back(creature);
            } else {
                for (auto& stock : house.stock) {
                    sandbox::RoomStock& here = stock[where];
                    here.creatures.push_back(creature);
                    // Its room is made for its fight: what lies there is taken first.
                    here.suppliesFirst = here.suppliesFirst || breed.weakDamage > 0.0f;
                }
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
        const std::string room = house.RoomOf(entity.transform.translation);
        if (kind == "puzzle_dial") {
            const auto puzzle = std::ranges::find(house.puzzles, tags.Value("puzzle"), &Puzzle::id);
            EXPECT_NE(puzzle, house.puzzles.end()) << entity.name;
            if (puzzle != house.puzzles.end()) {
                puzzle->dials[game::Number(tags, "index", 0)] = entity.transform.translation;
                for (std::string& need : game::Words(tags.Value("needs"))) {
                    puzzle->needs.insert(std::move(need));
                }
            }
        } else if (kind == "examine" && tags.Has("file")) {
            EXPECT_FALSE(room.empty()) << entity.name << " is in no room";
            house.things[room].push_back("file:" + std::string(tags.Value("file")));
        } else if (kind == "item") {
            EXPECT_FALSE(room.empty()) << entity.name << " is in no room";
            for (std::string& found : Found(tags.Value("item"))) {
                house.things[room].push_back(std::move(found));
            }
        } else if (kind == "key") {
            const auto drop = dropped.find(entity.name);
            const std::string where = drop != dropped.end() ? drop->second : room;
            EXPECT_FALSE(where.empty()) << entity.name << " is in no room";
            house.things[where].push_back("key." + std::string(tags.Value("key")));
        } else if (kind == "handgun_ammo" || kind == "rifle_ammo" || kind == "health" || kind == "rifle") {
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
    }
    return house;
}

Explorer::Way Explorer::WayInto(const House& house, std::string_view room) const {
    Way way{.leads = visited.empty(), .open = visited.empty()};
    const auto joins = [&](std::string_view a, std::string_view b) {
        return (a == room && visited.contains(b)) || (b == room && visited.contains(a));
    };
    for (const Door& door : house.doors) {
        if (!joins(door.a, door.b)) {
            continue;
        }
        way.leads = true;
        // A bolt is drawn from its own side.
        way.open = way.open ||
                   (std::ranges::all_of(door.locks, [this](const std::string& lock) { return held.contains(lock); }) &&
                    (door.boltedFrom.empty() || visited.contains(door.boltedFrom)));
    }
    for (const auto& [a, b] : kOpenWays) {
        way.leads = way.leads || joins(a, b);
        way.open = way.open || joins(a, b);
    }
    return way;
}

std::vector<std::string> Explorer::Enter(const House& house, std::string_view room) {
    visited.emplace(room);
    if (const auto here = house.things.find(room); here != house.things.end()) {
        held.insert(here->second.begin(), here->second.end());
    }
    // A puzzle in a room walked is solved once what its dials need is held, its hint among it.
    std::vector<std::string> woken;
    for (bool more = true; more;) {
        more = false;
        for (const Puzzle& puzzle : house.puzzles) {
            if (!solved.contains(puzzle.id) && visited.contains(puzzle.room) &&
                std::ranges::includes(held, puzzle.needs)) {
                solved.insert(puzzle.id);
                held.insert(puzzle.gives);
                more = true;
                if (!puzzle.wakes.empty()) {
                    woken.push_back(puzzle.wakes);
                }
            }
        }
    }
    return woken;
}

std::set<std::string, std::less<>> Reached(const House& house, std::string_view without) {
    Explorer explorer;
    static_cast<void>(explorer.Enter(house, "Front court"));
    for (bool more = true; more;) {
        more = false;
        for (const game::MapRoom& room : house.rooms) {
            if (room.id != without && !explorer.visited.contains(room.id) && explorer.WayInto(house, room.id).open) {
                static_cast<void>(explorer.Enter(house, room.id));
                more = true;
            }
        }
    }
    return explorer.visited;
}

} // namespace house
