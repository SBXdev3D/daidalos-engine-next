// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/Result.hpp>
#include <daidalos/renderer/SceneView.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Level.hpp>
#include <daidalos/scene/LightAnimation.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <utility>

using namespace daidalos;

// The manor's electric light (ADR-0183), as its level file has it: the switches on its walls and the lights they
// cut, the rooms that are dark as the game starts, and that no switch puts out a flame.

namespace {

const std::filesystem::path kManor = std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Manor";

scene::Level TheHouse() {
    core::Result<scene::Level> level = scene::LoadLevelFile(kManor / "Manor.level.json");
    if (!level) {
        ADD_FAILURE() << core::Format(level.error());
        return {};
    }
    return std::move(*level);
}

bool IsSwitch(const scene::LevelEntity& entity) {
    return entity.game.has_value() && entity.game->kind == "switch";
}

} // namespace

TEST(ManorLightsTest, EverySwitchHasItsLightsAndEveryWiredLightItsSwitch) {
    const scene::Level level = TheHouse();
    std::set<std::string> switched;
    std::set<std::string> lit;
    for (const scene::LevelEntity& entity : level.entities) {
        if (IsSwitch(entity)) {
            EXPECT_FALSE(entity.game->Value("circuit").empty()) << entity.name;
            switched.emplace(entity.game->Value("circuit"));
        }
        if (entity.light && !entity.light->animation.circuit.empty()) {
            lit.insert(entity.light->animation.circuit);
        }
    }
    // The state rooms, the kitchen, the office and the corridors between them.
    EXPECT_GE(switched.size(), 8U);
    // A switch that cuts nothing would click for nothing, and a light on a circuit without one could not be put out.
    EXPECT_EQ(switched, lit);
}

TEST(ManorLightsTest, NoSwitchPutsOutAFlame) {
    // The owner asked for switches for the rooms' lights, "not the candles": a flame's light flickers, and none
    // that flickers is on a circuit.
    const scene::Level level = TheHouse();
    std::size_t flames = 0;
    for (const scene::LevelEntity& entity : level.entities) {
        if (!entity.light) {
            continue;
        }
        if (entity.light->animation.pattern == scene::LightPattern::Flicker) {
            ++flames;
            EXPECT_TRUE(entity.light->animation.circuit.empty()) << entity.name;
        }
    }
    // The candles, the oil lamps, the lanterns and the fires are still most of the house's light.
    EXPECT_GE(flames, 60U);
}

TEST(ManorLightsTest, SomeRoomsAreDarkAsTheGameStartsAndTheHallIsLit) {
    const scene::Level level = TheHouse();
    std::map<std::string, bool> on;
    for (const scene::LevelEntity& entity : level.entities) {
        if (!IsSwitch(entity)) {
            continue;
        }
        // The switches of one circuit agree on how it stands.
        const bool stands = entity.game->Value("on") != "false";
        const auto [found, added] = on.emplace(entity.game->Value("circuit"), stands);
        EXPECT_EQ(found->second, stands) << entity.name;
    }
    const auto dark =
        static_cast<std::size_t>(std::ranges::count_if(on, [](const auto& circuit) { return !circuit.second; }));
    EXPECT_GE(dark, 3U);
    EXPECT_LT(dark, on.size());
    ASSERT_TRUE(on.contains("entrance_hall"));
    EXPECT_TRUE(on.at("entrance_hall"));
}

TEST(ManorLightsTest, NoLampIsAsStrongAsTheHallsWere) {
    // The owner found the house too bright. Its strongest lamps were the hall's chandeliers, 13 cd each.
    const scene::Level level = TheHouse();
    for (const scene::LevelEntity& entity : level.entities) {
        if (entity.light && entity.light->type == renderer::LightType::Point) {
            EXPECT_LE(entity.light->intensity, 8.0f) << entity.name;
        }
    }
}
