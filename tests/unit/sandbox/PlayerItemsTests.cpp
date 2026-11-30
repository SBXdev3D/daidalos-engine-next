// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <gtest/gtest.h>

#include "Factory.hpp"

using sandbox::Player;
using sandbox::WeaponKind;

namespace {

Player Carrying() {
    Player player;
    player.inventory.emplace(sandbox::kStartSlots);
    static_cast<void>(player.inventory->Add("handgun", 1));
    sandbox::ReadInventory(player);
    return player;
}

} // namespace

TEST(PlayerItemsTest, RoundsCarriedAreTheReserveAndAReloadTakesThem) {
    Player player = Carrying();
    EXPECT_EQ(sandbox::GiveItems(player, "handgun_ammo:30"), "");
    EXPECT_EQ(player.weapons[0].reserve, 30);
    // A reload moves 12 from the reserve into the magazine: they leave the inventory.
    player.weapons[0].reserve -= 12;
    sandbox::SyncInventory(player);
    EXPECT_EQ(player.inventory->Count("handgun_ammo"), 18);
    // Put in the box by hand: the reserve follows.
    static_cast<void>(player.inventory->Take("handgun_ammo", 18));
    sandbox::ReadInventory(player);
    EXPECT_EQ(player.weapons[0].reserve, 0);
}

TEST(PlayerItemsTest, AWeaponIsOwnedWhileCarried) {
    Player player = Carrying();
    EXPECT_TRUE(player.weapons[0].owned);
    EXPECT_FALSE(player.weapons[1].owned);
    sandbox::GiveItems(player, "rifle,rifle_ammo:5");
    EXPECT_TRUE(player.weapons[1].owned);
    EXPECT_EQ(player.weapons[1].reserve, 5);
    // The rifle taken up, then the handgun put away: the rifle stays in hand.
    ASSERT_TRUE(sandbox::UseItem(player, 1));
    EXPECT_EQ(player.weapon, WeaponKind::Rifle);
    static_cast<void>(player.inventory->Take("handgun", 1));
    sandbox::ReadInventory(player);
    EXPECT_FALSE(player.weapons[0].owned);
    EXPECT_EQ(player.weapon, WeaponKind::Rifle);
}

TEST(PlayerItemsTest, KeysCarriedOpenDoors) {
    Player player = Carrying();
    sandbox::GiveItems(player, "key.raven");
    EXPECT_TRUE(sandbox::HasKey(player, "raven"));
    EXPECT_FALSE(sandbox::HasKey(player, "moth"));
}

TEST(PlayerItemsTest, AFirstAidKitHealsOnlyTheHurt) {
    Player player = Carrying();
    sandbox::GiveItems(player, "first_aid");
    player.health = 100;
    EXPECT_FALSE(sandbox::UseItem(player, 1));
    EXPECT_TRUE(player.inventory->Has("first_aid"));
    player.health = 30;
    EXPECT_TRUE(sandbox::UseItem(player, 1));
    EXPECT_EQ(player.health, 80);
    EXPECT_FALSE(player.inventory->Has("first_aid"));
}

TEST(PlayerItemsTest, WhatDoesNotFitIsSaid) {
    Player player = Carrying();
    EXPECT_EQ(sandbox::GiveItems(player, "first_aid,first_aid,first_aid,first_aid,first_aid,first_aid"), "first_aid");
    // Without an inventory, nothing is carried.
    Player factory;
    EXPECT_EQ(sandbox::GiveItems(factory, "first_aid"), "first_aid");
}

TEST(PlayerItemsTest, ASaveRoomIsSafeAndNoOtherRoom) {
    // ADR-0152: the rooms tagged safe shelter the player from the zombies.
    Player player = Carrying();
    player.mapRooms = {
        {.id = "office", .floors = {0}, .low = {0.0f, 0.0f, 0.0f}, .high = {4.0f, 3.0f, 4.0f}, .safe = true},
        {.id = "hall", .floors = {0}, .low = {4.0f, 0.0f, 0.0f}, .high = {10.0f, 3.0f, 4.0f}},
    };
    EXPECT_TRUE(sandbox::InSafeRoom(player, {2.0f, 0.5f, 2.0f}));
    EXPECT_FALSE(sandbox::InSafeRoom(player, {6.0f, 0.5f, 2.0f}));
    EXPECT_FALSE(sandbox::InSafeRoom(player, {20.0f, 0.5f, 2.0f}));
}

TEST(PlayerItemsTest, AMissingSaveHasNoSummary) {
    EXPECT_FALSE(sandbox::ReadSaveSummary("no/such/slot.save").has_value());
}
