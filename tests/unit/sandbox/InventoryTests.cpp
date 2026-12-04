// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <gtest/gtest.h>

#include <filesystem>
#include <string_view>

#include "Inventory.hpp"

using sandbox::Inventory;
using sandbox::ItemUse;

TEST(InventoryTest, ItemsFillTheirStacksBeforeEmptySlots) {
    Inventory bag(3);
    EXPECT_EQ(bag.Add("handgun_ammo", 50), 0);
    EXPECT_EQ(bag.Add("handgun_ammo", 30), 0);
    // 60 in the first slot, 20 in the second.
    EXPECT_EQ(bag.Slots()[0].count, 60);
    EXPECT_EQ(bag.Slots()[1].count, 20);
    EXPECT_TRUE(bag.Slots()[2].Empty());
    EXPECT_EQ(bag.Count("handgun_ammo"), 80);
}

TEST(InventoryTest, WhatDoesNotFitIsLeft) {
    Inventory bag(2);
    EXPECT_EQ(bag.Add("first_aid", 1), 0);
    EXPECT_EQ(bag.Add("handgun", 1), 0);
    EXPECT_TRUE(bag.Full());
    EXPECT_EQ(bag.Room("first_aid"), 0);
    EXPECT_EQ(bag.Add("first_aid", 1), 1);
    bag.Grow(2);
    EXPECT_EQ(bag.Capacity(), 4U);
    EXPECT_EQ(bag.Room("rifle_ammo"), 40);
    EXPECT_EQ(bag.Add("first_aid", 1), 0);
}

TEST(InventoryTest, TakingEmptiesTheLeastFullSlotsFirst) {
    Inventory bag(3);
    bag.Add("handgun_ammo", 70);
    EXPECT_EQ(bag.Take("handgun_ammo", 12), 12);
    // The 10 went, and 2 of the 60: one slot left.
    EXPECT_EQ(bag.Count("handgun_ammo"), 58);
    EXPECT_TRUE(bag.Slots()[1].Empty());
    EXPECT_EQ(bag.Take("handgun_ammo", 100), 58);
    EXPECT_FALSE(bag.Has("handgun_ammo"));
}

TEST(InventoryTest, KeysAreItemsByTheirName) {
    Inventory bag(4);
    bag.Add("key.raven", 1);
    bag.Add("handgun", 1);
    bag.Add("key.moth", 1);
    ASSERT_NE(sandbox::FindItem("key.raven"), nullptr);
    EXPECT_EQ(sandbox::FindItem("key.raven")->use, ItemUse::Key);
    EXPECT_EQ(sandbox::ItemName("key.raven"), "item.key.raven");
    EXPECT_EQ(sandbox::ItemName("first_aid"), "item.first_aid");
    EXPECT_EQ(bag.Keys(), (std::vector<std::string>{"raven", "moth"}));
    EXPECT_EQ(sandbox::FindItem("nothing"), nullptr);
}

TEST(InventoryTest, EveryItemHasItsModel) {
    // The valve's handle is a key with a model of its own (ADR-0181).
    EXPECT_NE(sandbox::FindItem("key.valve")->model, sandbox::FindItem("key.raven")->model);
    EXPECT_EQ(sandbox::FindItem("key.valve")->use, ItemUse::Key);
    EXPECT_EQ(sandbox::ItemName("key.valve"), "item.key.valve");
    for (const std::string_view id : {"handgun", "rifle", "handgun_ammo", "rifle_ammo", "first_aid", "old_box", "crest",
                                      "ink_ribbon", "key.raven", "key.valve"}) {
        const sandbox::ItemDef* item = sandbox::FindItem(id);
        ASSERT_NE(item, nullptr) << id;
        EXPECT_TRUE(std::filesystem::exists(std::filesystem::path(DAI_PROJECT_ASSET_DIR) / item->model))
            << id << ": " << item->model;
    }
}

TEST(InventoryTest, ASlotIsTakenWholeAndPutBack) {
    Inventory bag(2);
    Inventory box(8);
    bag.Add("rifle_ammo", 15);
    sandbox::ItemStack moved = bag.TakeSlot(0);
    EXPECT_EQ(moved.count, 15);
    EXPECT_FALSE(bag.Has("rifle_ammo"));
    EXPECT_EQ(box.Add(moved.id, moved.count), 0);
    EXPECT_EQ(box.Count("rifle_ammo"), 15);
    bag.Set(1, {.id = "first_aid", .count = 1});
    EXPECT_EQ(bag.Slots()[1].id, "first_aid");
}

TEST(InventoryTest, AHiddenSideShowsOnlyTurnedToTheEye) {
    const sandbox::ItemDef* box = sandbox::FindItem("old_box");
    ASSERT_NE(box, nullptr);
    ASSERT_TRUE(box->reveal.has_value());
    // Its underside faces down at first; its front tipped up a quarter turn about X, it faces the eye, and tipped
    // down, away.
    EXPECT_FALSE(sandbox::Revealed(*box, glm::quat(1.0f, 0.0f, 0.0f, 0.0f)));
    EXPECT_TRUE(sandbox::Revealed(*box, glm::angleAxis(glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f))));
    EXPECT_FALSE(sandbox::Revealed(*box, glm::angleAxis(glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f))));
    EXPECT_FALSE(sandbox::Revealed(*sandbox::FindItem("first_aid"), glm::quat(1.0f, 0.0f, 0.0f, 0.0f)));
}
