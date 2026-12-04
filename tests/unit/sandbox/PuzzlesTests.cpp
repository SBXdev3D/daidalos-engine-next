// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>

#include <gtest/gtest.h>

#include <vector>

#include "Puzzles.hpp"

using namespace daidalos;
using sandbox::Player;
using sandbox::PuzzleDial;

namespace {

// Three valves that need the valve handle, solved at 2 3 1, opening the chapel's doors; and a player carrying it.
struct Boiler {
    ecs::World world;
    Player player;
    std::vector<ecs::Entity> valves;

    Boiler() {
        player.inventory.emplace(sandbox::kStartSlots);
        static_cast<void>(player.inventory->Add("key.valve", 1));
        sandbox::ReadInventory(player);
        world.Add<sandbox::Puzzle>(world.Create(), sandbox::Puzzle{.id = "valves",
                                                                   .solution = {2, 3, 1},
                                                                   .gives = "key.boathouse",
                                                                   .unlocks = "valves",
                                                                   .message = "message.solved.valves"});
        for (std::size_t index = 0; index < 3; ++index) {
            const ecs::Entity valve = world.Create();
            world.Add<ecs::LocalTransform>(valve);
            world.Add<PuzzleDial>(valve, PuzzleDial{.puzzle = "valves",
                                                    .index = index,
                                                    .positions = 4,
                                                    .names = {"low", "half", "high", "shut"},
                                                    .needs = "key.valve"});
            valves.push_back(valve);
        }
    }

    sandbox::DialTurn Turn(std::size_t valve, int times) {
        sandbox::DialTurn last;
        for (int time = 0; time < times; ++time) {
            last = sandbox::TurnDial(world, player, valves[valve]);
        }
        return last;
    }
};

} // namespace

TEST(PuzzlesTest, ADialTurnsAndSaysWhatItShows) {
    Boiler boiler;
    const sandbox::DialTurn turn = boiler.Turn(0, 1);
    EXPECT_TRUE(turn.turned);
    EXPECT_EQ(turn.said, "half");
    EXPECT_EQ(boiler.world.Get<PuzzleDial>(boiler.valves[0]).position, 1);
    // A quarter turn about the upright.
    const glm::quat rotation = boiler.world.Get<ecs::LocalTransform>(boiler.valves[0]).rotation;
    EXPECT_NEAR(glm::angle(rotation), glm::half_pi<float>(), 1e-4f);
    // Four turns come back round.
    boiler.Turn(0, 3);
    EXPECT_EQ(boiler.world.Get<PuzzleDial>(boiler.valves[0]).position, 0);
}

TEST(PuzzlesTest, ADialThatNeedsAnItemDoesNotTurnWithoutIt) {
    Boiler boiler;
    static_cast<void>(boiler.player.inventory->Take("key.valve", 1));
    const sandbox::DialTurn turn = boiler.Turn(1, 1);
    EXPECT_FALSE(turn.turned);
    EXPECT_EQ(turn.said, "message.needs.key.valve");
    EXPECT_EQ(boiler.world.Get<PuzzleDial>(boiler.valves[1]).position, 0);
}

TEST(PuzzlesTest, TheSolutionSolvesItOnceAndGivesWhatItGives) {
    Boiler boiler;
    EXPECT_FALSE(boiler.Turn(0, 2).solved);
    EXPECT_FALSE(boiler.Turn(1, 3).solved);
    const sandbox::DialTurn solved = boiler.Turn(2, 1);
    EXPECT_TRUE(solved.solved);
    EXPECT_EQ(solved.unlocks, "valves");
    EXPECT_EQ(solved.said, "message.solved.valves");
    // The handle stays on its valve; the boathouse key is carried.
    EXPECT_FALSE(boiler.player.inventory->Has("key.valve"));
    EXPECT_TRUE(boiler.player.inventory->Has("key.boathouse"));
    EXPECT_TRUE(sandbox::HasKey(boiler.player, "boathouse"));
    // Solved, the dials turn no more.
    const sandbox::DialTurn after = boiler.Turn(0, 1);
    EXPECT_FALSE(after.turned);
    EXPECT_EQ(after.said, "message.puzzle_done");
}

TEST(PuzzlesTest, AWrongOrderSolvesNothing) {
    Boiler boiler;
    boiler.Turn(0, 3);
    boiler.Turn(1, 2);
    EXPECT_FALSE(boiler.Turn(2, 1).solved);
    EXPECT_TRUE(boiler.player.inventory->Has("key.valve"));
}

TEST(PuzzlesTest, WhatDoesNotFitGoesToTheItemBox) {
    Boiler boiler;
    // A full inventory: the handle, and a first-aid kit in every other slot. The valves need nothing here, so that
    // the handle stays and no slot frees as the puzzle is solved.
    for (std::size_t slot = 1; slot < sandbox::kStartSlots; ++slot) {
        sandbox::GiveItems(boiler.player, "first_aid");
    }
    ASSERT_TRUE(boiler.player.inventory->Full());
    boiler.world.Get<PuzzleDial>(boiler.valves[0]).needs.clear();
    boiler.world.Get<PuzzleDial>(boiler.valves[1]).needs.clear();
    boiler.world.Get<PuzzleDial>(boiler.valves[2]).needs.clear();
    boiler.Turn(0, 2);
    boiler.Turn(1, 3);
    const sandbox::DialTurn solved = boiler.Turn(2, 1);
    EXPECT_TRUE(solved.solved);
    EXPECT_EQ(solved.said, "message.puzzle_to_box");
    EXPECT_TRUE(boiler.player.box.Has("key.boathouse"));
}
