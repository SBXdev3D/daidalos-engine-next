// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/scene/Level.hpp>
#include <daidalos/scene/SaveMigration.hpp>

#include <game/world/Interactables.hpp>
#include <game/world/Saves.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

using namespace daidalos;

// A save made in the manor must go on in every later manor (ADR-0204). What a save can know of the house is listed for
// each revision of the level, under tests/assets/saves, and the changes in Manor.saves.json must lead from every list
// to the house as it is.

namespace {

const std::filesystem::path kAssets = DAI_PROJECT_ASSET_DIR;
const std::filesystem::path kSaves = DAI_TEST_SAVES_DIR;
constexpr std::string_view kLevel = "Manor/Manor.level.json";

constexpr std::string_view kHowTo =
    "A thing that saves know was renamed, removed or added in the manor. Say what became of it in a new change of "
    "assets/Manor/Manor.saves.json (ADR-0204), then keep the new list, which this test wrote, in tests/assets/saves.";

scene::LevelSaves TheChanges() {
    core::Result<scene::LevelSaves> changes = scene::LoadLevelSaves(kAssets, kLevel);
    EXPECT_TRUE(changes.has_value()) << (changes ? "" : core::Format(changes.error()));
    return changes.value_or(scene::LevelSaves{});
}

// What a save says of the house's things whatever is played: a key for each, as the game names them (SaveNames), and
// for each light, trigger, wet place and loose object, which the engine knows by its id, its name.
std::set<std::string> KnownToSaves() {
    const core::Result<scene::Level> level = scene::LoadLevelFile(kAssets / kLevel);
    EXPECT_TRUE(level.has_value());
    std::set<std::string> known;
    std::map<std::string, int> counts;
    for (const scene::LevelEntity& entity : level->entities) {
        if (entity.light || entity.trigger || entity.wet || (entity.body && entity.body->mass > 0.0f)) {
            known.insert(std::format("entity.{} {}", entity.id, entity.name));
        }
        if (!entity.game) {
            continue;
        }
        const std::string& kind = entity.game->kind;
        const std::string_view key = kind == "door" || kind == "door_leaf" ? "door"
                                     : kind == "search"                    ? "search"
                                     : kind == "puzzle"                    ? "puzzle"
                                     : kind == "puzzle_dial"               ? "dial"
                                     : kind == "zombie"                    ? "zombie"
                                     : kind == "fuse_box"                  ? "fuses"
                                     : game::PickupOf(kind).has_value()    ? "pickup"
                                                                           : "";
        if (!key.empty()) {
            known.insert(std::format("{}.{}#{}", key, entity.name, counts[entity.name]++));
        }
    }
    return known;
}

std::set<std::string> ReadList(const std::filesystem::path& file) {
    std::set<std::string> lines;
    std::ifstream stream(file);
    for (std::string line; std::getline(stream, line);) {
        lines.insert(line);
    }
    return lines;
}

std::filesystem::path ListOf(std::size_t revision) {
    return kSaves / std::format("manor-revision-{}.txt", revision);
}

// A line of a list as a key of a save: "entity.42 Lamp" is known by "entity.42".
std::string KeyOf(const std::string& line) {
    return line.starts_with("entity.") ? line.substr(0, line.find(' ')) : line;
}

} // namespace

TEST(ManorSavesTest, TheListOfWhatSavesKnowIsTheHouses) {
    const std::set<std::string> known = KnownToSaves();
    const std::filesystem::path file = ListOf(TheChanges().Revision());
    const std::set<std::string> listed = ReadList(file);
    if (known == listed) {
        return;
    }
    const std::filesystem::path written = std::filesystem::path(DAI_TEST_OUTPUT_DIR) / file.filename();
    std::ofstream stream(written, std::ios::binary);
    for (const std::string& line : known) {
        stream << line << '\n';
    }
    std::string differences;
    for (const std::string& line : known) {
        differences += listed.contains(line) ? "" : "\n  new:  " + line;
    }
    for (const std::string& line : listed) {
        differences += known.contains(line) ? "" : "\n  gone: " + line;
    }
    ADD_FAILURE() << kHowTo << "\nWritten to " << written.string() << differences;
}

TEST(ManorSavesTest, EveryRevisionLeadsToTheHouseAsItIs) {
    const scene::LevelSaves changes = TheChanges();
    std::set<std::string> now;
    for (const std::string& line : KnownToSaves()) {
        now.insert(KeyOf(line));
    }
    for (std::size_t revision = 0; revision <= changes.Revision(); ++revision) {
        const std::set<std::string> listed = ReadList(ListOf(revision));
        ASSERT_FALSE(listed.empty()) << ListOf(revision);
        scene::SaveData save;
        for (const std::string& line : listed) {
            save.Put(KeyOf(line), true);
        }
        save.Put("save.level_revision", static_cast<double>(revision));
        ASSERT_TRUE(scene::MigrateToLevel(save, changes).has_value());
        for (const std::string& key : save.Keys()) {
            EXPECT_TRUE(key.starts_with("save.") || now.contains(key))
                << "Revision " << revision << " knows '" << key << "', which has no place now. " << kHowTo;
        }
        for (const std::string& key : now) {
            // What the save did not know: a pickup must be said to be new, or it counts as taken.
            EXPECT_TRUE(save.Has(key) || !key.starts_with("pickup.") || save.IsNew(key.substr(key.find('.') + 1)))
                << "'" << key << "' is new since revision " << revision << ", and no change says so. " << kHowTo;
        }
    }
}

TEST(ManorSavesTest, ARealSaveOf010HasAPlaceForEverythingItKnows) {
    core::Result<scene::SaveData> save = game::OpenSave(kSaves / "manor-0.1.0.save", TheChanges());
    ASSERT_TRUE(save.has_value()) << core::Format(save.error());
    EXPECT_EQ(save->Format(), 1);
    const core::Result<scene::Level> level = scene::LoadLevelFile(kAssets / kLevel);
    ASSERT_TRUE(level.has_value());
    std::set<std::string> names;
    std::set<std::string> ids;
    for (const std::string& line : KnownToSaves()) {
        const std::string key = KeyOf(line);
        (line.starts_with("entity.") ? ids : names).insert(key);
    }
    std::size_t found = 0;
    for (const std::string& key : save->Keys()) {
        for (const std::string_view kind : {"door.", "search.", "puzzle.", "dial.", "zombie.", "pickup."}) {
            if (!key.starts_with(kind)) {
                continue;
            }
            // The name ends with its count: "#0", then what is kept of it.
            const std::string name = key.substr(0, key.find('.', key.rfind('#')));
            EXPECT_TRUE(names.contains(name)) << name;
            ++found;
        }
        for (const std::string_view kept : {".light", ".fired", ".wetness"}) {
            if (key.starts_with("entity.") && key.ends_with(kept)) {
                EXPECT_TRUE(ids.contains(key.substr(0, key.size() - kept.size()))) << key;
                ++found;
            }
        }
    }
    EXPECT_GT(found, 300U);
    EXPECT_EQ(save->Number("save.game"), game::kGameSaveVersion);
    EXPECT_EQ(save->Flag("player.weapon_held"), true);
}
