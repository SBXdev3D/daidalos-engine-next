// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/resources/ModelData.hpp>

#include <glm/trigonometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <set>
#include <string>

#include "FirstPersonBody.hpp"

TEST(FirstPersonBodyTest, HerHipsTurnToWhereSheGoesAndSheStepsBackwards) {
    const manor::LegsGo ahead = manor::LegsFor({0.0f, 1.5f});
    EXPECT_NEAR(ahead.turn, 0.0f, 1e-4f);
    EXPECT_FALSE(ahead.backwards);
    // To the left and ahead: to the left by as much. Straight to the side: no more than hips go.
    EXPECT_NEAR(glm::degrees(manor::LegsFor({-1.0f, 1.0f}).turn), 45.0f, 0.1f);
    EXPECT_NEAR(glm::degrees(manor::LegsFor({1.0f, 1.0f}).turn), -45.0f, 0.1f);
    const manor::LegsGo side = manor::LegsFor({1.0f, 0.0f});
    EXPECT_LT(side.turn, glm::radians(-40.0f));
    EXPECT_GT(side.turn, glm::radians(-70.0f));
    EXPECT_FALSE(side.backwards);
    // Back and to the right: her hips to the left, as she steps backwards along them.
    const manor::LegsGo back = manor::LegsFor({1.0f, -1.0f});
    EXPECT_TRUE(back.backwards);
    EXPECT_NEAR(glm::degrees(back.turn), 45.0f, 0.1f);
    EXPECT_TRUE(manor::LegsFor({0.0f, -1.0f}).backwards);
    EXPECT_NEAR(manor::LegsFor({0.0f, 0.0f}).turn, 0.0f, 1e-4f);
}

TEST(FirstPersonBodyTest, HerClipsTakeStepsAsLongAsHers) {
    const std::array<glm::vec2, 4> clips{{{0.0f, 0.0f}, {1.0f, 1.4f}, {5.0f, 5.0f}, {7.5f, 5.3f}}};
    EXPECT_FLOAT_EQ(manor::SpeedOfStride(0.0f, clips), 0.0f);
    EXPECT_FLOAT_EQ(manor::SpeedOfStride(0.7f, clips), 0.5f);
    EXPECT_FLOAT_EQ(manor::SpeedOfStride(1.4f, clips), 1.0f);
    EXPECT_FLOAT_EQ(manor::SpeedOfStride(3.2f, clips), 3.0f);
    EXPECT_FLOAT_EQ(manor::SpeedOfStride(9.0f, clips), 7.5f);
    // Crouched there is but one walk.
    const std::array<glm::vec2, 4> crouched{{{0.0f, 0.0f}, {0.7f, 1.5f}, {0.7f, 1.5f}, {0.7f, 1.5f}}};
    EXPECT_FLOAT_EQ(manor::SpeedOfStride(3.0f, crouched), 0.7f);
}

// Her model (ADR-0244): what she sees of herself and what she does not are parts of their own, and
// her arms are those of the hands that she sees.
TEST(FirstPersonBodyTest, HerModelIsCutWhereSheSeesIt) {
    const std::filesystem::path assets = DAI_PROJECT_ASSET_DIR;
    const auto her = daidalos::resources::LoadModelFile(assets / "Manor/Characters/investigator/investigator.gltf");
    const auto hands =
        daidalos::resources::LoadModelFile(assets / "Manor/Characters/investigator/pistol_9mm_hands.gltf");
    ASSERT_TRUE(her.has_value());
    ASSERT_TRUE(hands.has_value());
    std::set<std::string> nodes;
    for (const auto& node : her->nodes) {
        nodes.insert(node.name);
    }
    for (const char* part : {"Investigator.body", "Investigator.arms", "Investigator.shirt", "Investigator.trousers",
                             "Investigator.shoes", "Investigator.hair"}) {
        EXPECT_TRUE(nodes.contains(part)) << part;
    }
    // Shadows have a plain shape of her (ADR-0244), and the rest of her casts none.
    std::size_t plain = 0;
    std::size_t detailed = 0;
    for (const auto& node : her->nodes) {
        std::size_t triangles = 0;
        for (const std::uint32_t primitive : node.primitives) {
            triangles += her->primitives[primitive].mesh.indices.size() / 3;
        }
        (node.shadowOnly ? plain : detailed) += triangles;
        if (node.shadowOnly) {
            EXPECT_TRUE(node.name.starts_with("Investigator.shadow")) << node.name;
        } else if (triangles > 0 && node.name != "Investigator.waist") {
            EXPECT_FALSE(node.castsShadows) << node.name;
        }
    }
    EXPECT_GT(plain, 1000U);
    EXPECT_LT(plain, 8000U);
    EXPECT_LT(detailed, 110000U);
    // Every joint of the hands is one of hers.
    ASSERT_EQ(hands->skins.size(), 1U);
    for (const std::uint32_t joint : hands->skins.front().joints) {
        EXPECT_TRUE(nodes.contains(hands->nodes[joint].name)) << hands->nodes[joint].name;
    }
}
