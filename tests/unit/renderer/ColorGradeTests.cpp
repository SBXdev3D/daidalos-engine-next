// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/renderer/ColorGrade.hpp>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>

using namespace daidalos;
using renderer::ColorGrade;

namespace {

constexpr glm::vec3 kLuma{0.2126f, 0.7152f, 0.0722f};

float Chroma(const glm::vec3& color) {
    return std::max({color.r, color.g, color.b}) - std::min({color.r, color.g, color.b});
}

void ExpectNear(const glm::vec3& a, const glm::vec3& b, float tolerance) {
    EXPECT_NEAR(a.r, b.r, tolerance);
    EXPECT_NEAR(a.g, b.g, tolerance);
    EXPECT_NEAR(a.b, b.b, tolerance);
}

} // namespace

TEST(ColorGrade, TheDefaultChangesNothing) {
    EXPECT_FALSE(renderer::ChangesColor(ColorGrade{}));
    for (const glm::vec3 color : {glm::vec3(0.0f), glm::vec3(1.0f), glm::vec3(0.18f), glm::vec3(0.8f, 0.3f, 0.05f),
                                  glm::vec3(0.02f, 0.1f, 0.6f)}) {
        ExpectNear(renderer::Grade(color, ColorGrade{}), color, 1e-4f);
    }
}

TEST(ColorGrade, GrainAndVignetteAloneChangeNoColour) {
    EXPECT_FALSE(renderer::ChangesColor(ColorGrade{.grain = 2.0f, .vignette = 0.5f}));
    EXPECT_TRUE(renderer::ChangesColor(ColorGrade{.saturation = 0.5f}));
}

TEST(ColorGrade, NoSaturationIsGreyOfTheSameLuminance) {
    const glm::vec3 color{0.2f, 0.5f, 0.1f};
    const glm::vec3 graded = renderer::Grade(color, ColorGrade{.saturation = 0.0f});
    EXPECT_NEAR(Chroma(graded), 0.0f, 1e-4f);
    EXPECT_NEAR(glm::dot(graded, kLuma), glm::dot(color, kLuma), 1e-3f);
}

TEST(ColorGrade, KeepWarmSparesAFlameButNotTheWalls) {
    const ColorGrade cold{.temperature = 0.4f, .saturation = 0.3f, .keepWarm = 1.0f};
    const glm::vec3 flame{0.9f, 0.45f, 0.1f};
    const glm::vec3 wall{0.25f, 0.3f, 0.2f};
    const glm::vec3 sky{0.1f, 0.2f, 0.6f};
    const glm::vec3 flameGraded = renderer::Grade(flame, cold);
    ExpectNear(flameGraded, flame, 0.02f);
    EXPECT_LT(Chroma(renderer::Grade(wall, cold)), Chroma(wall));
    EXPECT_LT(Chroma(renderer::Grade(sky, cold)), Chroma(sky));
    // A wall the candle lights dimly is warm in hue but not bright: it goes cold with the room.
    const glm::vec3 candleLitWall{0.05f, 0.025f, 0.008f};
    EXPECT_LT(Chroma(renderer::Grade(candleLitWall, cold)), Chroma(candleLitWall) * 0.6f);
    // Without it, the flame loses its colour as the rest does.
    EXPECT_LT(Chroma(renderer::Grade(flame, ColorGrade{.temperature = 0.4f, .saturation = 0.3f})),
              Chroma(flame) * 0.6f);
}

TEST(ColorGrade, ColderIsBluerAtTheSameBrightness) {
    const glm::vec3 grey{0.3f};
    const glm::vec3 graded = renderer::Grade(grey, ColorGrade{.temperature = 0.5f});
    EXPECT_GT(graded.b, graded.r);
    EXPECT_NEAR(glm::dot(graded, kLuma), 0.3f, 0.01f);
}

TEST(ColorGrade, ShadowsAreTintedAndWhiteIsNot) {
    const ColorGrade green{.shadows = {0.8f, 1.0f, 0.85f}};
    const glm::vec3 dark = renderer::Grade(glm::vec3(0.01f), green);
    EXPECT_GT(dark.g, dark.r);
    ExpectNear(renderer::Grade(glm::vec3(1.0f), green), glm::vec3(1.0f), 1e-4f);
}

TEST(ColorGrade, TheBlackLevelLiftsBlackAndKeepsWhite) {
    const ColorGrade faded{.black = 0.03f};
    ExpectNear(renderer::Grade(glm::vec3(0.0f), faded), glm::vec3(0.03f), 1e-4f);
    ExpectNear(renderer::Grade(glm::vec3(1.0f), faded), glm::vec3(1.0f), 1e-4f);
}

TEST(ColorGrade, ContrastTurnsAboutMidGrey) {
    const ColorGrade harder{.contrast = 1.3f};
    EXPECT_NEAR(renderer::Grade(glm::vec3(0.18f), harder).g, 0.18f, 0.01f);
    EXPECT_LT(renderer::Grade(glm::vec3(0.05f), harder).g, 0.05f);
    EXPECT_GT(renderer::Grade(glm::vec3(0.6f), harder).g, 0.6f);
}

TEST(ColorGrade, LerpGoesFieldByField) {
    const ColorGrade a{.temperature = -0.2f, .gain = glm::vec3(1.0f), .saturation = 1.0f, .grain = 1.0f};
    const ColorGrade b{.temperature = 0.6f, .gain = glm::vec3(0.5f), .saturation = 0.0f, .grain = 3.0f};
    const ColorGrade half = renderer::Lerp(a, b, 0.5f);
    EXPECT_NEAR(half.temperature, 0.2f, 1e-6f);
    EXPECT_NEAR(half.gain.g, 0.75f, 1e-6f);
    EXPECT_NEAR(half.saturation, 0.5f, 1e-6f);
    EXPECT_NEAR(half.grain, 2.0f, 1e-6f);
    EXPECT_EQ(renderer::Lerp(a, b, 0.0f), a);
    EXPECT_EQ(renderer::Lerp(a, b, 1.0f), b);
}
