// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "Factory.hpp"
#include "Hud.hpp"

using sandbox::Player;
using sandbox::WoundViewOf;

namespace {

// A player at full health, standing at the origin and looking along -Z, struck just now from a place.
Player StruckFrom(const glm::vec3& from) {
    Player player;
    player.health = 100;
    player.hurtTime = sandbox::kHurtFlash;
    player.hurtFrom = from;
    player.hurtFromKnown = true;
    player.hurtMarker = sandbox::kHurtMarker;
    return player;
}

} // namespace

TEST(WoundView, NothingShowsOnAPlayerWhoIsWell) {
    Player player;
    player.health = 100;
    const sandbox::WoundView view = WoundViewOf(player);
    EXPECT_EQ(view.edges, 0.0f);
    EXPECT_EQ(view.blot, 0.0f);
}

TEST(WoundView, ABlowBringsBloodToTheEdgesAndABlotOnItsSide) {
    const sandbox::WoundView ahead = WoundViewOf(StruckFrom({0.0f, 0.0f, -2.0f}));
    EXPECT_GT(ahead.edges, 0.5f);
    EXPECT_GT(ahead.blot, 0.9f);
    // Up the view is ahead; to the left is the left; behind is down the view.
    EXPECT_NEAR(glm::distance(ahead.toward, glm::vec2(0.0f, -1.0f)), 0.0f, 1e-5f);
    EXPECT_NEAR(glm::distance(WoundViewOf(StruckFrom({-2.0f, 0.0f, 0.0f})).toward, glm::vec2(-1.0f, 0.0f)), 0.0f,
                1e-5f);
    EXPECT_NEAR(glm::distance(WoundViewOf(StruckFrom({0.0f, 1.0f, 3.0f})).toward, glm::vec2(0.0f, 1.0f)), 0.0f, 1e-5f);
    // Turned a quarter to the left, a blow from the left comes from ahead.
    Player turned = StruckFrom({-2.0f, 0.0f, 0.0f});
    turned.yaw = glm::radians(90.0f);
    EXPECT_NEAR(glm::distance(WoundViewOf(turned).toward, glm::vec2(0.0f, -1.0f)), 0.0f, 1e-5f);
}

TEST(WoundView, ItEbbsAndIsGoneWhenTheBlowsSideIs) {
    Player player = StruckFrom({0.0f, 0.0f, -2.0f});
    const sandbox::WoundView now = WoundViewOf(player);
    // The flash is over: some of the blood stays while the side shows.
    player.hurtTime = 0.0f;
    player.hurtMarker = sandbox::kHurtMarker * 0.5f;
    const sandbox::WoundView later = WoundViewOf(player);
    EXPECT_GT(later.edges, 0.0f);
    EXPECT_LT(later.edges, now.edges);
    EXPECT_GT(later.blot, 0.0f);
    player.hurtMarker = 0.0f;
    EXPECT_EQ(WoundViewOf(player).edges, 0.0f);
    EXPECT_EQ(WoundViewOf(player).blot, 0.0f);
    // A blow from nowhere known brings the edges and no blot.
    Player blind;
    blind.health = 100;
    blind.hurtTime = sandbox::kHurtFlash;
    EXPECT_GT(WoundViewOf(blind).edges, 0.5f);
    EXPECT_EQ(WoundViewOf(blind).blot, 0.0f);
}

TEST(WoundView, LowOnHealthTheEdgesStayAndInDeathTheyAreFull) {
    Player player;
    player.health = 40;
    EXPECT_EQ(WoundViewOf(player).edges, 0.0f);
    player.health = 25;
    const float hurt = WoundViewOf(player).edges;
    EXPECT_GT(hurt, 0.0f);
    player.health = 8;
    EXPECT_GT(WoundViewOf(player).edges, hurt);
    EXPECT_LE(WoundViewOf(player).edges, 0.6f);
    player.dead = true;
    EXPECT_EQ(WoundViewOf(player).edges, 1.0f);
    EXPECT_EQ(WoundViewOf(player).blot, 0.0f);
}
