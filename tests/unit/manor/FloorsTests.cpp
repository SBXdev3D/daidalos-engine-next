// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/Result.hpp>
#include <daidalos/scene/Level.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <utility>

using namespace daidalos;

// The manor's loose boards (ADR-0213), as its level file has them: on the wooden floors of its upper storey, clear of
// what stands there.

namespace {

const std::filesystem::path kLevel = std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Manor" / "Manor.level.json";

bool AreLooseBoards(const scene::LevelEntity& entity) {
    return entity.game.has_value() && entity.game->kind == "creak";
}

/// Whether a box's floor plan, turned with its entity by quarters at most, holds a point.
bool Holds(const math::Transform& transform, const glm::vec3& size, const glm::vec3& point) {
    const glm::vec3 inside = glm::inverse(transform.rotation) * (point - transform.translation);
    return std::abs(inside.x) <= size.x * 0.5f && std::abs(inside.z) <= size.z * 0.5f;
}

} // namespace

TEST(ManorFloorsTest, LooseBoardsLieOnTheUpperFloorsWhereSheCanWalk) {
    const core::Result<scene::Level> level = scene::LoadLevelFile(kLevel);
    ASSERT_TRUE(level.has_value()) << core::Format(level.error());
    int boards = 0;
    for (const scene::LevelEntity& entity : level->entities) {
        if (!AreLooseBoards(entity)) {
            continue;
        }
        ++boards;
        const glm::vec3 place = entity.transform.translation;
        EXPECT_NEAR(place.y, 4.0f, 0.01f) << entity.name;
        // On wood, and nothing that stands on the floor over their middle. A block's place is under it.
        bool onWood = false;
        for (const scene::LevelEntity& other : level->entities) {
            if (other.block && std::abs(other.transform.translation.y + other.block->size.y - place.y) < 0.01f &&
                Holds(other.transform, other.block->size, place)) {
                onWood = onWood || other.block->surface == "wood";
            }
            if (other.body && std::abs(other.transform.translation.y - place.y) < 0.3f) {
                EXPECT_FALSE(Holds(other.transform, other.body->size, place)) << entity.name << ": " << other.name;
            }
        }
        EXPECT_TRUE(onWood) << entity.name;
    }
    EXPECT_GE(boards, 10);
}

TEST(ManorFloorsTest, TheHouseMakesTheBoardsCreak) {
    const core::Result<scene::Level> level = scene::LoadLevelFile(kLevel);
    ASSERT_TRUE(level.has_value()) << core::Format(level.error());
    const auto event = std::ranges::find_if(level->entities, [](const scene::LevelEntity& entity) {
        return entity.game.has_value() && entity.game->kind == "house" &&
               entity.game->Value("target") == "Loose boards *";
    });
    ASSERT_NE(event, level->entities.end());
    EXPECT_EQ(event->game->Value("event"), "sound");
    for (const scene::LevelEntity& entity : level->entities) {
        if (AreLooseBoards(entity)) {
            EXPECT_TRUE(entity.name.starts_with("Loose boards ")) << entity.name;
        }
    }
}
