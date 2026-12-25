// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <gtest/gtest.h>

#include <cstddef>
#include <string>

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
    // The handgun has a slot: of as many kits as there are slots, one is left.
    Player player = Carrying();
    std::string kits;
    for (std::size_t slot = 0; slot < sandbox::kStartSlots; ++slot) {
        kits += "first_aid,";
    }
    EXPECT_EQ(sandbox::GiveItems(player, kits), "first_aid");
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

TEST(PlayerItemsTest, TheInventoryStartsAsThreeRowsOfThreeAndAPouchAddsARow) {
    // Nine slots by default (ADR-0184), and what a pouch adds keeps the rows whole up to the most.
    EXPECT_EQ(sandbox::kStartSlots, 9U);
    EXPECT_EQ(sandbox::kStartSlots % sandbox::kPouchSlots, 0U);
    EXPECT_EQ((sandbox::kMostSlots - sandbox::kStartSlots) % sandbox::kPouchSlots, 0U);
    Player player = Carrying();
    EXPECT_EQ(sandbox::GiveItems(player, "pouch"), "");
    EXPECT_EQ(player.inventory->Capacity(), sandbox::kStartSlots + sandbox::kPouchSlots);
    // The setting gives no more pouches than the inventory may grow by.
    EXPECT_EQ(sandbox::GiveItems(player, "pouch pouch pouch pouch"), "");
    EXPECT_EQ(player.inventory->Capacity(), sandbox::kMostSlots);
    // What it held is where it was.
    EXPECT_EQ(player.inventory->Slots()[0].id, "handgun");
}

TEST(PlayerItemsTest, AGameSavedWithSixSlotsIsReadWithWholeRows) {
    // Six slots, and two more by pouch, as games were saved before ADR-0184.
    EXPECT_EQ(sandbox::SavedSlots(6), 9U);
    EXPECT_EQ(sandbox::SavedSlots(8), 9U);
    EXPECT_EQ(sandbox::SavedSlots(10), 12U);
    EXPECT_EQ(sandbox::SavedSlots(12), 12U);
    // And as they are saved now.
    EXPECT_EQ(sandbox::SavedSlots(9), 9U);
    EXPECT_EQ(sandbox::SavedSlots(15), 15U);
}

TEST(PlayerItemsTest, KillingThemAllEndsTheFactoryAndNotTheManor) {
    Player player;
    EXPECT_FALSE(sandbox::IsCleared(player, true)) << "A level without zombies is not done as it starts";
    player.zombieCount = 2;
    player.kills = 1;
    EXPECT_FALSE(sandbox::IsCleared(player, true));
    player.kills = 2;
    EXPECT_TRUE(sandbox::IsCleared(player, true));
    EXPECT_FALSE(sandbox::IsCleared(player, false)) << "The story ends the manor, not a count";
    player.escaped = true;
    EXPECT_TRUE(sandbox::IsCleared(player, false));
}
