// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/mat4x4.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include <cmath>
#include <optional>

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

// Without the HUD (ADR-0193), what the action button would be used on is marked where it is.
TEST(PromptMarks, AHandForWhatIsDoneAndAnEyeForWhatIsLookedAt) {
    using sandbox::MarkOf;
    using sandbox::PromptMark;
    using sandbox::UseKind;
    EXPECT_EQ(MarkOf(UseKind::Take), PromptMark::Hand);
    EXPECT_EQ(MarkOf(UseKind::Open), PromptMark::Hand);
    EXPECT_EQ(MarkOf(UseKind::Search), PromptMark::Hand);
    EXPECT_EQ(MarkOf(UseKind::Typewriter), PromptMark::Hand);
    EXPECT_EQ(MarkOf(UseKind::Examine), PromptMark::Eye);
    EXPECT_EQ(MarkOf(UseKind::Read), PromptMark::Eye);
    EXPECT_EQ(MarkOf(UseKind::Drop), PromptMark::None);
    EXPECT_EQ(MarkOf(UseKind::None), PromptMark::None);
}

TEST(PromptMarks, APointAheadShowsWhereTheCameraSeesIt) {
    const glm::vec2 canvas{1920.0f, 1080.0f};
    const float fov = glm::radians(60.0f);
    // A camera at 1.5 m looking along -Z: the point straight ahead is in the middle.
    glm::mat4 camera(1.0f);
    camera[3] = glm::vec4(0.0f, 1.5f, 0.0f, 1.0f);
    const std::optional<glm::vec2> ahead = sandbox::ToCanvas(camera, fov, canvas, {0.0f, 1.5f, -3.0f});
    ASSERT_TRUE(ahead.has_value());
    EXPECT_NEAR(ahead->x, 960.0f, 1e-3f);
    EXPECT_NEAR(ahead->y, 540.0f, 1e-3f);
    // At the top edge of the view: 30 degrees up.
    const std::optional<glm::vec2> top =
        sandbox::ToCanvas(camera, fov, canvas, {0.0f, 1.5f + (3.0f * std::tan(fov * 0.5f)), -3.0f});
    ASSERT_TRUE(top.has_value());
    EXPECT_NEAR(top->y, 0.0f, 1e-2f);
    // To the right shows to the right, below shows lower (y down).
    const std::optional<glm::vec2> right = sandbox::ToCanvas(camera, fov, canvas, {1.0f, 1.0f, -3.0f});
    ASSERT_TRUE(right.has_value());
    EXPECT_GT(right->x, 960.0f);
    EXPECT_GT(right->y, 540.0f);
    // Behind the camera, nowhere.
    EXPECT_FALSE(sandbox::ToCanvas(camera, fov, canvas, {0.0f, 1.5f, 3.0f}).has_value());
}

TEST(PromptMarks, TheCamerasTurnIsFollowed) {
    // Turned a quarter to the left, it looks along -X.
    const glm::mat4 camera = glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    const std::optional<glm::vec2> seen =
        sandbox::ToCanvas(camera, glm::radians(60.0f), {800.0f, 600.0f}, {-2.0f, 0.0f, 0.0f});
    ASSERT_TRUE(seen.has_value());
    EXPECT_NEAR(seen->x, 400.0f, 1e-3f);
    EXPECT_NEAR(seen->y, 300.0f, 1e-3f);
}

TEST(MessageAlpha, AMessageComesInAndGoesOut) {
    Player player;
    EXPECT_EQ(sandbox::MessageAlpha(player), 0.0f);
    game::Say(player, "message.no_power", 4.0f);
    EXPECT_EQ(sandbox::MessageAlpha(player), 0.0f);
    player.messageAge = 1.0f;
    player.messageTime = 3.0f;
    EXPECT_EQ(sandbox::MessageAlpha(player), 1.0f);
    // Said again while it shows, it stays; another comes in anew.
    game::Say(player, "message.no_power", 4.0f);
    EXPECT_EQ(sandbox::MessageAlpha(player), 1.0f);
    game::Say(player, "message.locked", 4.0f);
    EXPECT_EQ(sandbox::MessageAlpha(player), 0.0f);
    player.messageAge = 3.5f;
    player.messageTime = 0.5f;
    EXPECT_FLOAT_EQ(sandbox::MessageAlpha(player), 0.5f);
}
