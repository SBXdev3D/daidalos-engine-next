// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/world/Puzzles.hpp>
#include <game/world/Walker.hpp>
#include <gtest/gtest.h>

using namespace daidalos;
using game::Usable;
using game::UseKind;

// What the bot that walks a level has left to do (ADR-0209). The walk itself is played by the manor.smoke.bot test.

namespace {

struct Hall {
    ecs::World world;
    game::Carrier carrier;

    Hall() { carrier.inventory.emplace(game::kStartSlots); }

    ecs::Entity Door(game::Door door) {
        const ecs::Entity entity = world.Create();
        world.Add<game::Door>(entity, std::move(door));
        return entity;
    }
    [[nodiscard]] bool Opens(ecs::Entity door, const glm::vec3& eye = {0.0f, 1.5f, 1.0f}) {
        return game::ToBeUsed(world, carrier, {.kind = UseKind::Open, .entity = door}, eye);
    }
    [[nodiscard]] std::string Keeps(ecs::Entity door) {
        return game::WhatKeeps(world, carrier, {.kind = UseKind::Open, .entity = door});
    }
};

} // namespace

TEST(WalkerTest, ADoorIsOpenedOnceItCanBe) {
    Hall hall;
    EXPECT_TRUE(hall.Opens(hall.Door({})));
    EXPECT_FALSE(hall.Opens(hall.Door({.open = true})));
    EXPECT_FALSE(hall.Opens(hall.Door({.sealed = true})));
    const ecs::Entity locked = hall.Door({.locked = true, .keys = {"raven", "crest"}, .locks = {"raven", "crest"}});
    EXPECT_FALSE(hall.Opens(locked));
    EXPECT_NE(hall.Keeps(locked).find("raven"), std::string::npos);
    static_cast<void>(hall.carrier.inventory->Add("key.raven", 1));
    hall.carrier.keys = hall.carrier.inventory->Keys();
    EXPECT_FALSE(hall.Opens(locked));
    EXPECT_NE(hall.Keeps(locked).find("crest"), std::string::npos);
    static_cast<void>(hall.carrier.inventory->Add("crest", 1));
    EXPECT_TRUE(hall.Opens(locked));
    EXPECT_EQ(hall.Keeps(locked), "");
}

TEST(WalkerTest, ABoltIsDrawnFromItsSide) {
    Hall hall;
    const ecs::Entity bolted = hall.Door({.locked = true, .boltedFrom = glm::vec3(0.0f, 0.0f, -2.0f)});
    EXPECT_FALSE(hall.Opens(bolted, {0.0f, 1.5f, 1.0f}));
    EXPECT_TRUE(hall.Opens(bolted, {0.0f, 1.5f, -1.0f}));
    EXPECT_FALSE(hall.Keeps(bolted).empty());
}

TEST(WalkerTest, ADoorTheHouseShutsAgainWasOpened) {
    Hall hall;
    const ecs::Entity used = hall.Door({.open = true});
    const ecs::Entity never = hall.Door({});
    game::OpenedDoors opened;
    opened.Look(hall.world);
    hall.world.Get<game::Door>(used).open = false;
    opened.Look(hall.world);
    EXPECT_TRUE(opened.Contains(used));
    EXPECT_FALSE(opened.Contains(never));
}

TEST(WalkerTest, ADialIsTurnedToItsSolutionOnceItsHintIsRead) {
    Hall hall;
    hall.world.Add<game::Puzzle>(hall.world.Create(), game::Puzzle{.id = "clock", .solution = {2}});
    const ecs::Entity entity = hall.world.Create();
    hall.world.Add<game::PuzzleDial>(entity, game::PuzzleDial{.puzzle = "clock", .needs = {"file:note"}});
    const Usable dial{.kind = UseKind::Turn, .entity = entity};
    EXPECT_FALSE(game::ToBeUsed(hall.world, hall.carrier, dial, {}));
    EXPECT_NE(game::WhatKeeps(hall.world, hall.carrier, dial).find("file:note"), std::string::npos);
    hall.carrier.files.emplace_back("note");
    EXPECT_TRUE(game::ToBeUsed(hall.world, hall.carrier, dial, {}));
    hall.world.Get<game::PuzzleDial>(entity).position = 2;
    EXPECT_FALSE(game::ToBeUsed(hall.world, hall.carrier, dial, {}));
}

TEST(WalkerTest, AFileIsReadOnceAndASwitchIsLeftAlone) {
    Hall hall;
    const ecs::Entity entity = hall.world.Create();
    hall.world.Add<game::Examine>(entity, game::Examine{.text = {}, .file = "note"});
    const Usable file{.kind = UseKind::Read, .entity = entity};
    EXPECT_TRUE(game::ToBeUsed(hall.world, hall.carrier, file, {}));
    hall.carrier.files.emplace_back("note");
    EXPECT_FALSE(game::ToBeUsed(hall.world, hall.carrier, file, {}));
    EXPECT_FALSE(game::ToBeUsed(hall.world, hall.carrier, {.kind = UseKind::SwitchOn}, {}));
}

TEST(WalkerTest, ABodyThatStaysIsNoticed) {
    game::StillWatch watch;
    EXPECT_EQ(watch.Update(5.0f, 0.5f), 0.0f);
    // Held against a wall, it trembles, and steps back and forth.
    EXPECT_FLOAT_EQ(watch.Update(4.95f, 0.5f), 0.5f);
    EXPECT_FLOAT_EQ(watch.Update(5.6f, 0.5f), 1.0f);
    EXPECT_EQ(watch.Update(4.7f, 0.5f), 0.0f);
    // A door was shut: the way round is another.
    EXPECT_EQ(watch.Update(20.0f, 0.5f), 0.0f);
}

TEST(WalkerTest, ItGoesRoundTheEndOfAnOpenLeaf) {
    const glm::vec3 hinge(0.0f);
    const glm::vec3 handle(0.0f, 1.0f, 0.9f);
    // The leaf stands across the way: past its end, beyond its shoulders.
    const glm::vec3 round = game::RoundLeaf({-1.0f, 0.0f, 0.5f}, {1.0f, 0.0f, 0.5f}, hinge, handle, 1.1f);
    EXPECT_NEAR(round.x, 0.0f, 1e-4f);
    EXPECT_GT(round.z, 1.1f + 0.35f);
    // From there the way is free, as it is beside the hinge and short of the leaf.
    EXPECT_EQ(game::RoundLeaf(round, {1.0f, 0.0f, 0.5f}, hinge, handle, 1.1f), glm::vec3(1.0f, 0.0f, 0.5f));
    EXPECT_EQ(game::RoundLeaf({-1.0f, 0.0f, -0.5f}, {1.0f, 0.0f, -0.5f}, hinge, handle, 1.1f),
              glm::vec3(1.0f, 0.0f, -0.5f));
    EXPECT_EQ(game::RoundLeaf({-1.0f, 0.0f, 0.5f}, {-0.5f, 0.0f, 0.5f}, hinge, handle, 1.1f),
              glm::vec3(-0.5f, 0.0f, 0.5f));
}
