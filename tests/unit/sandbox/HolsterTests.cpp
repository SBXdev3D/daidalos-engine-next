// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <gtest/gtest.h>

#include "Combat.hpp"
#include "Factory.hpp"

TEST(HolsterTest, AWeaponPutAwayIsDrawnWhenAsked) {
    // ADR-0188: the weapon comes up once asked for.
    sandbox::Player player;
    player.holstered = true;
    sandbox::DrawWeapon(player);
    EXPECT_TRUE(player.drawWanted);
    EXPECT_TRUE(player.message.empty());
}

TEST(HolsterTest, AWeaponInHandIsNotDrawnAgain) {
    sandbox::Player player;
    sandbox::DrawWeapon(player);
    EXPECT_FALSE(player.drawWanted);
}

TEST(HolsterTest, AWeaponHeldStaysPutAwayAndThePlayerSaysWhyUntilTheGameLetsItGo) {
    // ADR-0191: at the manor's door, the player cannot draw before the first of the dead shows.
    sandbox::Player player;
    player.holstered = true;
    player.weaponHeld = true;
    sandbox::DrawWeapon(player);
    EXPECT_FALSE(player.drawWanted);
    EXPECT_EQ(player.message, "message.weapon_held");
    EXPECT_GT(player.messageTime, 0.0f);

    sandbox::FreeWeapon(player);
    EXPECT_FALSE(player.weaponHeld);
    EXPECT_TRUE(player.drawWanted) << "let go, it comes up at once";
}

TEST(HolsterTest, LettingGoAWeaponInHandChangesNothing) {
    sandbox::Player player;
    sandbox::FreeWeapon(player);
    EXPECT_FALSE(player.drawWanted);
    EXPECT_FALSE(player.weaponHeld);
}
