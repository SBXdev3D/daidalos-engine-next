// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/scene/SaveGame.hpp>

#include <game/world/Carrier.hpp>
#include <gtest/gtest.h>

#include <string>
#include <vector>

using namespace daidalos;

namespace {

// What the manor's 0.1.0 saved of its player, before the systems a player carries things with moved to this library
// (ADR-0202): lines of a real save, on the hard difficulty.
constexpr std::string_view kSave = R"(daidalos-save 1
player.armor = 0
player.battery = 1
player.box.slots = 48
player.feet = 0 -4.0978193e-08 18
player.file.0 = "letter"
player.flashlight = false
player.flashlight_on = false
player.health = 80
player.holstered = true
player.inventory.slot.0 = "handgun*1"
player.inventory.slot.1 = "first_aid*1"
player.inventory.slot.2 = "key.raven*1"
player.inventory.slot.3 = "key.moth*1"
player.inventory.slot.4 = "ink_ribbon*2"
player.inventory.slot.5 = "rifle*1"
player.inventory.slot.6 = "rifle_ammo*5"
player.inventory.slot.7 = "handgun_ammo*15"
player.inventory.slots = 12
player.items = 0
player.key.0 = "raven"
player.key.1 = "moth"
player.kills = 0
player.map.0 = 0
player.map.1 = 1
player.pitch = 0
player.room.0 = "hall"
player.room.1 = "library"
player.room.2 = "front_court"
player.weapon = 0
player.weapon_held = true
player.weapons.0.magazine = 15
player.weapons.0.owned = true
player.weapons.0.reserve = 15
player.weapons.1.magazine = 0
player.weapons.1.owned = true
player.weapons.1.reserve = 5
player.yaw = 0
save.difficulty = "hard"
save.room = "front_court"
save.when = "2026-12-23 11:52"
)";

} // namespace

TEST(CarrierTest, ASaveFromBeforeTheMoveIsReadWhole) {
    const core::Result<scene::SaveData> saved = scene::SaveData::Parse(kSave);
    ASSERT_TRUE(saved.has_value());
    game::Carrier carrier;
    carrier.inventory.emplace(game::kStartSlots); // As a game with one starts.
    EXPECT_TRUE(game::LoadCarrier(carrier, *saved));
    ASSERT_TRUE(carrier.inventory.has_value());
    EXPECT_EQ(carrier.inventory->Capacity(), 12U);
    EXPECT_EQ(carrier.inventory->Count("handgun_ammo"), 15);
    EXPECT_EQ(carrier.inventory->Count("ink_ribbon"), 2);
    EXPECT_EQ(carrier.box.Capacity(), game::kBoxSlots);
    EXPECT_EQ(carrier.keys, (std::vector<std::string>{"raven", "moth"}));
    EXPECT_EQ(carrier.visitedRooms, (std::vector<std::string>{"hall", "library", "front_court"}));
    EXPECT_EQ(carrier.maps, (std::vector<int>{0, 1}));
    EXPECT_EQ(carrier.files, (std::vector<std::string>{"letter"}));
}

TEST(CarrierTest, ItIsWrittenAgainAsItWas) {
    const core::Result<scene::SaveData> saved = scene::SaveData::Parse(kSave);
    ASSERT_TRUE(saved.has_value());
    game::Carrier carrier;
    carrier.inventory.emplace(game::kStartSlots); // As a game with one starts.
    ASSERT_TRUE(game::LoadCarrier(carrier, *saved));
    scene::SaveData again;
    game::SaveCarrier(carrier, again);
    // The rest of the player's lines are the game's own: their body, weapons and lamp.
    std::size_t lines = 0;
    for (const std::string_view group : {"player.items", "player.key.", "player.room.", "player.map.", "player.file.",
                                         "player.inventory.", "player.box."}) {
        const std::vector<std::string> keys = saved->Keys(group);
        EXPECT_EQ(again.Keys(group), keys);
        lines += keys.size();
    }
    EXPECT_EQ(again.Keys().size(), lines);
    const std::string before = saved->Write();
    std::string after = again.Write();
    for (std::size_t start = after.find('\n') + 1; start < after.size();) {
        const std::size_t end = after.find('\n', start);
        const std::string line = after.substr(start, end - start);
        EXPECT_NE(before.find("\n" + line + "\n"), std::string::npos) << line;
        start = end + 1;
    }
}

TEST(CarrierTest, WhatIsAskedForIsAnItemCarriedOrAFileRead) {
    game::Carrier carrier;
    carrier.inventory.emplace(game::kStartSlots);
    EXPECT_FALSE(game::Meets(carrier, "crest"));
    EXPECT_FALSE(game::Meets(carrier, "file:gauge_sheet"));
    static_cast<void>(carrier.inventory->Add("crest", 1));
    carrier.files.emplace_back("gauge_sheet");
    EXPECT_TRUE(game::Meets(carrier, "crest"));
    EXPECT_TRUE(game::Meets(carrier, "file:gauge_sheet"));
    EXPECT_FALSE(game::Meets(carrier, "file:clock_note"));
    EXPECT_EQ(game::LockItem("crest"), "crest");
    EXPECT_EQ(game::LockItem("raven"), "key.raven");
}

TEST(CarrierTest, ABoxTurnedOverGivesAllItHid) {
    game::Carrier carrier;
    carrier.inventory.emplace(game::kStartSlots);
    static_cast<void>(carrier.inventory->Add("old_box", 1));
    EXPECT_EQ(game::RevealHidden(carrier, 0), "message.revealed.crest");
    EXPECT_EQ(carrier.inventory->Slots()[0].id, "crest");
    EXPECT_TRUE(carrier.inventory->Has("key.wine_cellar"));
    EXPECT_TRUE(game::HasKey(carrier, "wine_cellar"));
    // What hides nothing stays as it is.
    EXPECT_EQ(game::RevealHidden(carrier, 0), "");
    EXPECT_EQ(carrier.inventory->Count("crest"), 1);
}

TEST(CarrierTest, WithNoRoomTheSecondThingGoesToTheItemBox) {
    game::Carrier carrier;
    carrier.inventory.emplace(game::kStartSlots);
    static_cast<void>(carrier.inventory->Add("old_box", 1));
    for (std::size_t slot = 1; slot < game::kStartSlots; ++slot) {
        static_cast<void>(carrier.inventory->Add("first_aid", 1));
    }
    ASSERT_TRUE(carrier.inventory->Full());
    EXPECT_EQ(game::RevealHidden(carrier, 0), "message.revealed.crest_to_box");
    EXPECT_TRUE(carrier.inventory->Has("crest"));
    EXPECT_FALSE(carrier.inventory->Has("key.wine_cellar"));
    EXPECT_TRUE(carrier.box.Has("key.wine_cellar"));
}
