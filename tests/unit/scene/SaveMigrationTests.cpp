// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/scene/SaveMigration.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace daidalos;

namespace {

scene::SaveData Read(std::string_view lines, int format = 2) {
    core::Result<scene::SaveData> data =
        scene::SaveData::Parse("daidalos-save " + std::to_string(format) + "\n" + std::string(lines));
    EXPECT_TRUE(data.has_value());
    return data.value_or(scene::SaveData{});
}

scene::LevelSaves LevelOf(std::string_view changes) {
    core::Result<std::vector<scene::LevelChange>> read = scene::ParseLevelChanges(changes);
    EXPECT_TRUE(read.has_value()) << (read ? "" : core::Format(read.error()));
    return {.level = "House/House.level.json", .changes = read.value_or(std::vector<scene::LevelChange>{})};
}

} // namespace

TEST(SaveMigrationTest, ASaveOfANewerFormatIsRefusedAndAnOlderOneSaysSo) {
    const core::Result<scene::SaveData> newer =
        scene::SaveData::Parse("daidalos-save " + std::to_string(scene::kSaveFormat + 1) + "\n");
    ASSERT_FALSE(newer.has_value());
    EXPECT_EQ(newer.error().code, core::ErrorCode::NotSupported);
    EXPECT_EQ(Read("a = 1\n", 1).Format(), 1);
    EXPECT_EQ(Read("a = 1\n").Format(), scene::kSaveFormat);
    for (const char* text : {"daidalos-save \n", "daidalos-save x\n", "daidalos-save 0\n", "daidalos-save 1 2\n"}) {
        const core::Result<scene::SaveData> broken = scene::SaveData::Parse(text);
        ASSERT_FALSE(broken.has_value()) << text;
        EXPECT_EQ(broken.error().code, core::ErrorCode::ParseError) << text;
    }
}

TEST(SaveMigrationTest, WhatIsRenamedMovedAndRemovedIsFollowed) {
    const scene::LevelSaves level = LevelOf(R"({"changes": [{
        "comment": "The cellar",
        "renamed": {"Cellar door#0": "Wine door#0", "42": "57", "A#0": "B#0", "B#0": "A#0"},
        "moved": ["7", "Dog 1#0"], "removed": ["Key#0", "9"]}]})");
    scene::SaveData data = Read("door.Cellar door#0.open = true\n"
                                "keyed.Cellar door#0.position = 1 2 3\n"
                                "door.Cellar door#01.open = false\n" // Another's name that starts the same.
                                "entity.42.light = false\n"
                                "entity.421.light = false\n"
                                "keyed.A#0.position = 1 1 1\n"
                                "keyed.B#0.position = 2 2 2\n"
                                "entity.7.position = 1 2 3\n"
                                "entity.7.light = false\n"
                                "zombie.Dog 1#0.feet = 1 2 3\n"
                                "zombie.Dog 1#0.health = 12\n"
                                "pickup.Key#0 = true\n"
                                "entity.9.light = true\n"
                                "player.items = 9\n");
    ASSERT_TRUE(scene::MigrateToLevel(data, level).has_value());
    scene::SaveData expected = Read("door.Wine door#0.open = true\n"
                                    "keyed.Wine door#0.position = 1 2 3\n"
                                    "door.Cellar door#01.open = false\n"
                                    "entity.57.light = false\n"
                                    "entity.421.light = false\n"
                                    "keyed.B#0.position = 1 1 1\n"
                                    "keyed.A#0.position = 2 2 2\n"
                                    "entity.7.light = false\n"
                                    "zombie.Dog 1#0.health = 12\n"
                                    "player.items = 9\n");
    scene::PutLevel(expected, level);
    EXPECT_EQ(data, expected) << data.Write();
}

TEST(SaveMigrationTest, ChangesApplyInOrderFromTheSavesOwnRevision) {
    const scene::LevelSaves level = LevelOf(R"({"changes": [
        {"renamed": {"A#0": "B#0"}, "added": ["Lamp#0"]},
        {"renamed": {"B#0": "C#0", "Lamp#0": "Torch#0"}, "added": ["Rope#0"]}]})");
    scene::SaveData first = Read("pickup.A#0 = true\n");
    ASSERT_TRUE(scene::MigrateToLevel(first, level).has_value());
    EXPECT_TRUE(first.Has("pickup.C#0"));
    EXPECT_TRUE(first.IsNew("Torch#0"));
    EXPECT_FALSE(first.IsNew("Lamp#0"));
    EXPECT_TRUE(first.IsNew("Rope#0"));

    // Saved after the first change: its B is not the A of before, and it knew the lamp.
    scene::SaveData second = Read("pickup.A#0 = true\npickup.B#0 = true\nsave.level_revision = 1\n");
    ASSERT_TRUE(scene::MigrateToLevel(second, level).has_value());
    EXPECT_TRUE(second.Has("pickup.A#0"));
    EXPECT_TRUE(second.Has("pickup.C#0"));
    EXPECT_FALSE(second.IsNew("Torch#0"));
    EXPECT_TRUE(second.IsNew("Rope#0"));

    // One made now is left alone.
    scene::SaveData now = Read("pickup.A#0 = true\n");
    scene::PutLevel(now, level);
    const scene::SaveData before = now;
    ASSERT_TRUE(scene::MigrateToLevel(now, level).has_value());
    EXPECT_EQ(now, before);
    EXPECT_FALSE(now.IsNew("Rope#0"));
}

TEST(SaveMigrationTest, ASaveOfANewerLevelOrOfAnotherIsRefusedAsItWas) {
    const scene::LevelSaves level = LevelOf(R"({"changes": [{"removed": ["A#0"]}]})");
    scene::SaveData newer = Read("pickup.A#0 = true\nsave.level_revision = 2\n");
    const scene::SaveData newerBefore = newer;
    const core::Result<void> refused = scene::MigrateToLevel(newer, level);
    ASSERT_FALSE(refused.has_value());
    EXPECT_EQ(refused.error().code, core::ErrorCode::NotSupported);
    EXPECT_EQ(newer, newerBefore);

    scene::SaveData elsewhere = Read("pickup.A#0 = true\nsave.level = \"Garden.level.json\"\n");
    const core::Result<void> other = scene::MigrateToLevel(elsewhere, level);
    ASSERT_FALSE(other.has_value());
    EXPECT_EQ(other.error().code, core::ErrorCode::InvalidState);
    EXPECT_TRUE(elsewhere.Has("pickup.A#0"));
}

TEST(SaveMigrationTest, AListThatIsWrongSaysWhere) {
    for (const char* text :
         {"[]", "{}", R"({"changes": {}})", R"({"changes": [], "more": 1})", R"({"changes": [1]})",
          R"({"changes": [{"renamd": {}}]})", R"({"changes": [{"moved": "A#0"}]})", R"({"changes": [{"added": [1]}]})",
          R"({"changes": [{"renamed": {"42": "Lamp#0"}}]})", R"({"changes": [{"renamed": {"A#0": ""}}]})"}) {
        EXPECT_FALSE(scene::ParseLevelChanges(text).has_value()) << text;
    }
    const auto second = scene::ParseLevelChanges(R"({"changes": [{}, {"moved": 3}]})");
    ASSERT_FALSE(second.has_value());
    EXPECT_NE(core::Format(second.error()).find("change 2"), std::string::npos);
}

TEST(SaveMigrationTest, TheListIsBesideTheLevelAndNoneMeansNoChange) {
    const std::filesystem::path root = std::filesystem::path(DAI_TEST_OUTPUT_DIR) / "daidalos-level-saves-test";
    std::filesystem::create_directories(root / "House");
    const auto none = scene::LoadLevelSaves(root, "House/House.level.json");
    ASSERT_TRUE(none.has_value());
    EXPECT_EQ(none->Revision(), 0U);
    std::ofstream(root / "House" / "House.saves.json") << R"({"changes": [{"added": ["A#0"]}]})";
    const auto one = scene::LoadLevelSaves(root, "House/House.level.json");
    ASSERT_TRUE(one.has_value());
    EXPECT_EQ(one->Revision(), 1U);
    EXPECT_EQ(one->level, "House/House.level.json");
    std::ofstream(root / "House" / "House.saves.json") << "{";
    EXPECT_FALSE(scene::LoadLevelSaves(root, "House/House.level.json").has_value());
    std::filesystem::remove_all(root);
}

TEST(SaveMigrationTest, WhatNothingAskedForIsKnown) {
    const scene::SaveData data = Read("a.one = 1\na.two = 2\nb = true\nc = \"x\"\n");
    EXPECT_EQ(data.Unread().size(), 4U);
    static_cast<void>(data.Number("a.one"));
    static_cast<void>(data.Flag("b"));
    static_cast<void>(data.Has("missing"));
    EXPECT_EQ(data.Unread(), (std::vector<std::string>{"a.two", "c"}));
}
