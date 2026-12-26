// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/Result.hpp>
#include <daidalos/scene/Level.hpp>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <filesystem>
#include <string>
#include <vector>

using namespace daidalos;

// How the house's dead look (ADR-0227): six people, each with three looks.

namespace {

const std::filesystem::path kManor = std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Manor";
constexpr std::array kPeople{"butler", "cook", "groundskeeper", "guest", "maid", "nurse"};

} // namespace

TEST(ManorLooksTest, EachOfTheDeadHasThreeLooksThatCanFall) {
    for (const std::string person : kPeople) {
        for (const char* const look : {"", "_b", "_c"}) {
            const std::filesystem::path model = kManor / "Characters" / person / (person + look);
            EXPECT_TRUE(std::filesystem::exists(model.string() + ".gltf")) << model;
            EXPECT_TRUE(std::filesystem::exists(model.string() + ".ragdoll.json")) << model;
        }
    }
}

TEST(ManorLooksTest, NoTwoAlikeAreMetNearEachOther) {
    constexpr float kNear = 15.0f;
    const core::Result<scene::Level> level = scene::LoadLevelFile(kManor / "Manor.level.json");
    ASSERT_TRUE(level) << core::Format(level.error());

    std::vector<const scene::LevelEntity*> dead;
    for (const scene::LevelEntity& entity : level->entities) {
        for (const std::string person : kPeople) {
            if (entity.game && entity.game->kind == "zombie" &&
                (entity.model.find("/" + person + "/") != std::string::npos)) {
                dead.push_back(&entity);
            }
        }
    }
    EXPECT_GE(dead.size(), 20U);
    for (std::size_t first = 0; first < dead.size(); ++first) {
        for (std::size_t second = first + 1; second < dead.size(); ++second) {
            const float apart = glm::distance(dead[first]->transform.translation, dead[second]->transform.translation);
            EXPECT_TRUE(dead[first]->model != dead[second]->model || apart > kNear)
                << dead[first]->name << " and " << dead[second]->name << ", " << apart << " m apart";
        }
    }
}
