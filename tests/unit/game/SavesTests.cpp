// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/world/Saves.hpp>
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

using namespace daidalos;

namespace {

core::Result<scene::SaveData> Open(const std::string& text) {
    const std::filesystem::path file = std::filesystem::path(DAI_TEST_OUTPUT_DIR) / "daidalos-open-save-test.save";
    std::ofstream(file, std::ios::binary) << text;
    core::Result<scene::SaveData> opened = game::OpenSave(file, {.level = "House.level.json", .changes = {}});
    std::stringstream after;
    after << std::ifstream(file, std::ios::binary).rdbuf();
    EXPECT_EQ(after.str(), text) << "Opening a save changed its file";
    std::filesystem::remove(file);
    return opened;
}

} // namespace

TEST(SavesTest, AWeaponIsInHandAsItWasBeforeItCouldBePutAway) {
    // Before ADR-0188 a save said nothing of it: in hand. Before ADR-0191 one put away was held.
    const auto first = Open("daidalos-save 1\nplayer.health = 80\n");
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->Flag("player.holstered"), false);
    EXPECT_EQ(first->Flag("player.weapon_held"), false);
    const auto second = Open("daidalos-save 1\nplayer.holstered = true\n");
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(second->Flag("player.weapon_held"), true);
    const auto third = Open("daidalos-save 1\nplayer.holstered = true\nplayer.weapon_held = false\n");
    ASSERT_TRUE(third.has_value());
    EXPECT_EQ(third->Flag("player.weapon_held"), false);
}

TEST(SavesTest, ASaveThatCannotGoOnSaysWhyToThePlayer) {
    const auto text = [](const core::Result<scene::SaveData>& refused) {
        EXPECT_FALSE(refused.has_value());
        return refused ? std::string_view{} : game::RefusalText(refused.error());
    };
    EXPECT_EQ(text(Open("daidalos-save 99\n")), "menu.save_newer");
    EXPECT_EQ(text(Open("daidalos-save 2\nsave.game = 99\n")), "menu.save_newer");
    EXPECT_EQ(text(Open("daidalos-save 2\nsave.level = \"House.level.json\"\nsave.level_revision = 3\n")),
              "menu.save_newer");
    EXPECT_EQ(text(Open("daidalos-save 2\nsave.level = \"Garden.level.json\"\n")), "menu.save_elsewhere");
    EXPECT_EQ(text(Open("not a save")), "menu.save_damaged");
}
