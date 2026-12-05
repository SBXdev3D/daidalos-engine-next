// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/Interface.hpp>
#include <glm/vec2.hpp>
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

TEST(GameInterfaceTest, TheMenusPictureFillsTheScreenAndKeepsItsShape) {
    // ADR-0191: a 16:9 picture on a 16:9 screen is shown whole.
    ui::Rect source = game::CoverSource({2560, 1440}, {1920.0f, 1080.0f});
    EXPECT_EQ(source.position, glm::vec2(0.0f));
    EXPECT_EQ(source.size, glm::vec2(1.0f));
    // On a 16:10 screen, the sides go, as much on each.
    source = game::CoverSource({2560, 1440}, {1920.0f, 1200.0f});
    EXPECT_FLOAT_EQ(source.size.y, 1.0f);
    EXPECT_FLOAT_EQ(source.size.x, (16.0f / 10.0f) / (16.0f / 9.0f));
    EXPECT_FLOAT_EQ(source.position.x * 2.0f + source.size.x, 1.0f) << "centred";
    // On an ultrawide screen, the top and the bottom.
    source = game::CoverSource({2560, 1440}, {3440.0f, 1440.0f});
    EXPECT_FLOAT_EQ(source.size.x, 1.0f);
    EXPECT_FLOAT_EQ(source.size.y, (2560.0f / 1440.0f) / (3440.0f / 1440.0f));
    EXPECT_FLOAT_EQ(source.position.y * 2.0f + source.size.y, 1.0f) << "centred";
    // A picture that did not load has no size, and nothing is shown of it.
    EXPECT_EQ(game::CoverSource({0, 0}, {1920.0f, 1080.0f}).size, glm::vec2(0.0f));
}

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

TEST(GameInterfaceTest, TheManorsTextHasTheSameKeysInEveryLanguage) {
    // ADR-0141: the manor's own text (its title, keys and locks) is in English and French alike.
    const std::filesystem::path root = DAI_PROJECT_ASSET_DIR;
    const scene::TextTable english = game::LoadText(root, "en", "Manor");
    const scene::TextTable french = game::LoadText(root, "fr", "Manor");
    for (const std::string_view key : {"menu.title", "message.key.raven", "message.locked.serpent", "message.key.valve",
                                       "message.locked.boathouse", "subtitle.manor.escape"}) {
        EXPECT_NE(english.Get(key), key) << key;
        EXPECT_NE(french.Get(key), key) << key;
        EXPECT_NE(french.Get(key), english.Get(key)) << key;
    }
}
