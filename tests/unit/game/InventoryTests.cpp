// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/world/Inventory.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include <filesystem>
#include <string_view>

using game::Inventory;
using game::ItemUse;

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
    ASSERT_NE(game::FindItem("key.raven"), nullptr);
    EXPECT_EQ(game::FindItem("key.raven")->use, ItemUse::Key);
    EXPECT_EQ(game::ItemName("key.raven"), "item.key.raven");
    EXPECT_EQ(game::ItemName("first_aid"), "item.first_aid");
    EXPECT_EQ(bag.Keys(), (std::vector<std::string>{"raven", "moth"}));
    EXPECT_EQ(game::FindItem("nothing"), nullptr);
}

TEST(InventoryTest, EveryItemHasItsModel) {
    // The valve's handle is a key with a model of its own (ADR-0181).
    EXPECT_NE(game::FindItem("key.valve")->model, game::FindItem("key.raven")->model);
    EXPECT_EQ(game::FindItem("key.valve")->use, ItemUse::Key);
    // What the way on needs cannot be thrown away (ADR-0208).
    EXPECT_TRUE(game::FindItem("old_box")->kept);
    // What frees her from a grab (ADR-0222).
    EXPECT_EQ(game::FindItem("knife")->use, ItemUse::Defend);
    EXPECT_EQ(game::FindItem("flash_grenade")->use, ItemUse::Defend);
    EXPECT_TRUE(game::FindItem("crest")->kept);
    EXPECT_FALSE(game::FindItem("first_aid")->kept);
    EXPECT_EQ(game::ItemName("key.valve"), "item.key.valve");
    for (const std::string_view id :
         {"handgun", "rifle", "handgun_ammo", "rifle_ammo", "first_aid", "old_box", "crest", "ink_ribbon", "key.raven",
          "key.valve", "key.winding", "key.nursery", "key.kennel", "key.wine_cellar"}) {
        const game::ItemDef* item = game::FindItem(id);
        ASSERT_NE(item, nullptr) << id;
        EXPECT_TRUE(std::filesystem::exists(std::filesystem::path(DAI_PROJECT_ASSET_DIR) / item->model))
            << id << ": " << item->model;
    }
}

TEST(InventoryTest, ASlotIsTakenWholeAndPutBack) {
    Inventory bag(2);
    Inventory box(8);
    bag.Add("rifle_ammo", 15);
    game::ItemStack moved = bag.TakeSlot(0);
    EXPECT_EQ(moved.count, 15);
    EXPECT_FALSE(bag.Has("rifle_ammo"));
    EXPECT_EQ(box.Add(moved.id, moved.count), 0);
    EXPECT_EQ(box.Count("rifle_ammo"), 15);
    bag.Set(1, {.id = "first_aid", .count = 1});
    EXPECT_EQ(bag.Slots()[1].id, "first_aid");
}

TEST(InventoryTest, AHiddenSideShowsOnlyTurnedToTheEye) {
    const game::ItemDef* box = game::FindItem("old_box");
    ASSERT_NE(box, nullptr);
    ASSERT_TRUE(box->reveal.has_value());
    // Its underside faces down at first; its front tipped up a quarter turn about X, it faces the eye, and tipped
    // down, away.
    EXPECT_FALSE(game::Revealed(*box, glm::quat(1.0f, 0.0f, 0.0f, 0.0f)));
    EXPECT_TRUE(game::Revealed(*box, glm::angleAxis(glm::radians(-90.0f), glm::vec3(1.0f, 0.0f, 0.0f))));
    EXPECT_FALSE(game::Revealed(*box, glm::angleAxis(glm::radians(90.0f), glm::vec3(1.0f, 0.0f, 0.0f))));
    EXPECT_FALSE(game::Revealed(*game::FindItem("first_aid"), glm::quat(1.0f, 0.0f, 0.0f, 0.0f)));
}

TEST(InventoryTest, WhatIsSaidOfAnItemIsNamedAfterItsName) {
    EXPECT_EQ(game::ItemAbout("first_aid"), "item.first_aid.about");
    // A key's is its own, as its name is.
    EXPECT_EQ(game::ItemAbout("key.valve"), "item.key.valve.about");
    EXPECT_EQ(game::ItemAbout("key.raven"), "item.key.raven.about");
}

TEST(InventoryTest, NineSlotsAreThreeRowsOfThreeCellsOfTheMostSize) {
    const game::SlotGrid grid = game::LayOutSlots(9, {100.0f, 200.0f}, 760.0f, 208.0f, 12.0f);
    EXPECT_EQ(grid.columns, 3U);
    EXPECT_EQ(grid.rows, 3U);
    EXPECT_FLOAT_EQ(grid.cell, 208.0f);
    EXPECT_EQ(grid.Corner(0), glm::vec2(100.0f, 200.0f));
    // The fifth is the middle one: a cell and a gap along and down.
    EXPECT_EQ(grid.Corner(4), glm::vec2(320.0f, 420.0f));
    EXPECT_EQ(grid.Middle(4), glm::vec2(424.0f, 524.0f));
    // The last is the end of the third row.
    EXPECT_EQ(grid.Corner(8), glm::vec2(540.0f, 640.0f));
    EXPECT_EQ(grid.Size(), glm::vec2(648.0f, 648.0f));
}

TEST(InventoryTest, MoreRowsThanFitMakeTheCellsSmallerAndTheGridNoHigher) {
    // Fifteen slots are five rows: they share the height.
    const game::SlotGrid grid = game::LayOutSlots(15, {0.0f, 0.0f}, 760.0f, 208.0f, 12.0f);
    EXPECT_EQ(grid.rows, 5U);
    EXPECT_FLOAT_EQ(grid.cell, (760.0f - 48.0f) / 5.0f);
    EXPECT_FLOAT_EQ(grid.Size().y, 760.0f);
    EXPECT_LT(grid.Size().x, grid.Size().y);
    // A row that is not full is still a row, and no slots are no rows.
    EXPECT_EQ(game::LayOutSlots(10, {}, 760.0f, 208.0f, 12.0f).rows, 4U);
    EXPECT_EQ(game::LayOutSlots(0, {}, 760.0f, 208.0f, 12.0f).rows, 0U);
    EXPECT_FLOAT_EQ(game::LayOutSlots(0, {}, 760.0f, 208.0f, 12.0f).Size().y, 0.0f);
}

TEST(InventoryTest, AnItemInItsSlotIsSeenFromAboveItsFrontAndTurnsAboutItsOwnUp) {
    const game::ItemDef* kit = game::FindItem("first_aid");
    ASSERT_NE(kit, nullptr);
    // Its top, which a model has up, is tipped toward the eye, which is along +Z, and stays up.
    const glm::vec3 top = game::SlotTurn(*kit, 0.0f) * glm::vec3(0.0f, 1.0f, 0.0f);
    EXPECT_GT(top.z, 0.5f);
    EXPECT_GT(top.y, 0.3f);
    // Looked at, it turns about that top: the top does not move, and its long side does.
    const glm::vec3 later = game::SlotTurn(*kit, 3.0f) * glm::vec3(0.0f, 1.0f, 0.0f);
    EXPECT_NEAR(glm::length(later - top), 0.0f, 1e-5f);
    const glm::vec3 side = game::SlotTurn(*kit, 0.0f) * glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 sideLater = game::SlotTurn(*kit, 3.0f) * glm::vec3(1.0f, 0.0f, 0.0f);
    EXPECT_GT(glm::length(sideLater - side), 0.5f);
    // A weapon is modelled along its barrel, seen from its side: it is hardly tipped.
    const game::ItemDef* handgun = game::FindItem("handgun");
    ASSERT_NE(handgun, nullptr);
    EXPECT_GT((game::SlotTurn(*handgun, 0.0f) * glm::vec3(0.0f, 1.0f, 0.0f)).y, 0.9f);
}
