// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/Interface.hpp>
#include <gtest/gtest.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

using namespace daidalos;

namespace {

void Write(const std::filesystem::path& file, std::string_view json) {
    std::filesystem::create_directories(file.parent_path());
    std::ofstream(file, std::ios::binary) << json;
}

} // namespace

TEST(GameInterfaceTest, AGamesOwnTextGoesOverTheEnginesInEachLanguage) {
    const std::filesystem::path root = std::filesystem::temp_directory_path() / "daidalos-game-text";
    std::filesystem::remove_all(root);
    Write(root / "Text" / "en.json", R"({"language.name": "English", "menu.title": "DAIDALOS", "menu.quit": "Quit"})");
    Write(root / "Text" / "fr.json",
          R"({"language.name": "Français", "menu.title": "DAIDALOS", "menu.quit": "Quitter"})");
    Write(root / "Game" / "Text" / "en.json", R"({"menu.title": "THE GAME"})");
    Write(root / "Game" / "Text" / "fr.json", R"({"menu.title": "LE JEU"})");

    const scene::TextTable english = game::LoadText(root, "en", "Game");
    EXPECT_EQ(english.Get("menu.title"), "THE GAME");
    EXPECT_EQ(english.Get("menu.quit"), "Quit");
    const scene::TextTable french = game::LoadText(root, "fr", "Game");
    EXPECT_EQ(french.Get("menu.title"), "LE JEU");
    EXPECT_EQ(french.Get("menu.quit"), "Quitter");
    // Without a directory of its own, a game has the engine's text alone, as the factory does.
    EXPECT_EQ(game::LoadText(root, "fr", "").Get("menu.title"), "DAIDALOS");
    std::filesystem::remove_all(root);
}
