// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <gtest/gtest.h>

#include <array>
#include <vector>

#include "Balance.hpp"
#include "Breeds.hpp"
#include "Combat.hpp"
#include "Factory.hpp"

using sandbox::PlayStyle;
using sandbox::Playthrough;
using sandbox::RoomStock;

namespace {

// Who never misses, never finds a head, is never struck and leaves the dead as they fall: the plainest counting.
constexpr PlayStyle kSure{.accuracy = 1.0f, .heads = 0.0f, .weakPoints = 0.0f, .blows = 0.0f, .finishes = 0.0f};

RoomStock Room(int dead, int handgunBoxes = 0, int firstAid = 0) {
    RoomStock room;
    room.room = "a room";
    room.handgunBoxes = handgunBoxes;
    room.firstAid = firstAid;
    for (int index = 0; index < dead; ++index) {
        room.creatures.push_back({.breed = &sandbox::BreedOf(""), .health = sandbox::BreedOf("").health});
    }
    return room;
}

} // namespace

TEST(BalanceTest, WhatALevelTagsForADifficultyIsOnlyThereOnIt) {
    // ADR-0167: without a tag, on both; "normal" and "hard", each on its own.
    EXPECT_TRUE(sandbox::OnDifficulty("", false));
    EXPECT_TRUE(sandbox::OnDifficulty("", true));
    EXPECT_TRUE(sandbox::OnDifficulty("normal", false));
    EXPECT_FALSE(sandbox::OnDifficulty("normal", true));
    EXPECT_FALSE(sandbox::OnDifficulty("hard", false));
    EXPECT_TRUE(sandbox::OnDifficulty("hard", true));
    // A word it does not know hides nothing.
    EXPECT_TRUE(sandbox::OnDifficulty("easy", false));
    EXPECT_TRUE(sandbox::OnDifficulty("easy", true));
}

TEST(BalanceTest, ABlowTakesHalfAsMuchAgainOnHard) {
    EXPECT_EQ(sandbox::BlowTaken(12, false), 12);
    EXPECT_EQ(sandbox::BlowTaken(12, true), 18);
    // Rounded up: the hounds' 10 is 15, the master's 35 is 53.
    EXPECT_EQ(sandbox::BlowTaken(10, true), 15);
    EXPECT_EQ(sandbox::BlowTaken(35, true), 53);
    EXPECT_EQ(sandbox::BlowTaken(0, true), 0);
}

TEST(BalanceTest, APlaythroughStartsAsTheGameStartsThePlayerAndCountsItsShots) {
    const sandbox::Player start;
    const int loaded = start.weapons[0].magazine;
    const int handgun = sandbox::NumbersOf(sandbox::WeaponKind::Handgun).damage;
    ASSERT_GT(handgun, 0);
    EXPECT_EQ(sandbox::NumbersOf(sandbox::WeaponKind::Handgun).magazine, loaded);
    // Nothing to fight: she leaves as she came.
    const Playthrough empty = sandbox::PlayThrough({}, kSure, false);
    EXPECT_TRUE(empty.Finished());
    EXPECT_EQ(empty.health, start.health);
    EXPECT_EQ(empty.handgunRounds, loaded);
    EXPECT_EQ(empty.rifleRounds, 0);
    // One of the dead takes its health in shots that all land on the body, and the room's box is taken after.
    const std::array rooms{Room(1, 1)};
    const Playthrough one = sandbox::PlayThrough(rooms, kSure, false);
    const int shots = (sandbox::BreedOf("").health + handgun - 1) / handgun;
    EXPECT_TRUE(one.Finished());
    EXPECT_EQ(one.handgunShots, shots);
    EXPECT_EQ(one.fought, 1);
    EXPECT_EQ(one.handgunRounds, loaded - shots + sandbox::kHandgunAmmoBonus);
    EXPECT_EQ(one.fewestRounds, loaded - shots);
    // Shots to the head count three times: fewer are fired.
    PlayStyle heads = kSure;
    heads.heads = 1.0f;
    EXPECT_LT(sandbox::PlayThrough(rooms, heads, false).handgunShots, shots);
    // Half the shots missing, twice as many are fired.
    PlayStyle wild = kSure;
    wild.accuracy = 0.5f;
    EXPECT_EQ(sandbox::PlayThrough(rooms, wild, false).handgunShots, shots * 2);
}

TEST(BalanceTest, WithoutRoundsThePlaythroughStopsWhereItRanDry) {
    // A magazine of fifteen, five rounds to each of the dead: as many as it holds are finished, the next one is
    // not, and its room's box comes too late.
    const sandbox::WeaponNumbers handgun = sandbox::NumbersOf(sandbox::WeaponKind::Handgun);
    const int each = (sandbox::BreedOf("").health + handgun.damage - 1) / handgun.damage;
    const int finished = handgun.magazine / each;
    const std::array rooms{Room(finished), Room(1, 1)};
    const Playthrough played = sandbox::PlayThrough(rooms, kSure, false);
    EXPECT_EQ(played.end, Playthrough::End::OutOfRounds);
    EXPECT_FALSE(played.Finished());
    EXPECT_EQ(played.room, "a room");
    EXPECT_EQ(played.fought, finished + 1);
    EXPECT_EQ(played.handgunRounds, 0);
    // The rifle, once found, is used when the handgun is empty.
    std::array armed{Room(finished), Room(1, 1)};
    armed[0].rifle = true;
    const Playthrough saved = sandbox::PlayThrough(armed, kSure, false);
    EXPECT_TRUE(saved.Finished());
    EXPECT_EQ(saved.rifleShots, 1);
    EXPECT_EQ(saved.rifleRounds, sandbox::NumbersOf(sandbox::WeaponKind::Rifle).magazine - 1);
}

TEST(BalanceTest, BlowsAreHarderOnHardAndFirstAidIsUsedBeforeTheBlowThatKills) {
    // Struck once by each of the dead, with rounds enough.
    PlayStyle struck = kSure;
    struck.blows = 1.0f;
    struck.finishes = 1.0f;
    const sandbox::Player start;
    const int blow = sandbox::BreedOf("").damage;
    const std::array rooms{Room(2, 0, 0)};
    const Playthrough normal = sandbox::PlayThrough(rooms, struck, false);
    EXPECT_TRUE(normal.Finished());
    EXPECT_EQ(normal.blows, 2);
    EXPECT_EQ(normal.health, start.health - (2 * blow));
    const Playthrough hard = sandbox::PlayThrough(rooms, struck, true);
    EXPECT_EQ(hard.health, start.health - (2 * sandbox::BlowTaken(blow, true)));
    // Enough blows kill, and first aid found before them does not let them.
    std::vector<RoomStock> many;
    for (int index = 0; index < 8; ++index) {
        many.push_back(Room(1, 1));
    }
    const Playthrough dead = sandbox::PlayThrough(many, struck, false);
    EXPECT_EQ(dead.end, Playthrough::End::Dead);
    EXPECT_LE(dead.health, 0);
    for (RoomStock& room : many) {
        room.firstAid = 1;
    }
    const Playthrough healed = sandbox::PlayThrough(many, struck, false);
    EXPECT_TRUE(healed.Finished());
    EXPECT_GT(healed.health, 0);
    EXPECT_LE(healed.health, sandbox::kMaxHealth);
    EXPECT_LT(healed.firstAid, 8);
}

TEST(BalanceTest, TheDeadCanBeWalkedRoundButNotWhatRunsFasterOrHasAHide) {
    PlayStyle avoiding = kSure;
    avoiding.fought = 0.0f;
    const std::array dead{Room(3)};
    const Playthrough round = sandbox::PlayThrough(dead, avoiding, false);
    EXPECT_TRUE(round.Finished());
    EXPECT_EQ(round.avoided, 3);
    EXPECT_EQ(round.fought, 0);
    EXPECT_EQ(round.handgunShots, 0);
    // One in two.
    avoiding.fought = 0.5f;
    std::array four{Room(4, 1)};
    four[0].suppliesFirst = true;
    const Playthrough half = sandbox::PlayThrough(four, avoiding, false);
    EXPECT_EQ(half.avoided, 2);
    EXPECT_EQ(half.fought, 2);
    // A hound is faster than she runs; the master guards the way.
    avoiding.fought = 0.0f;
    RoomStock kennel;
    kennel.creatures.push_back({.breed = &sandbox::BreedOf("dog"), .health = sandbox::BreedOf("dog").health});
    const std::array hounds{kennel};
    const Playthrough bitten = sandbox::PlayThrough(hounds, avoiding, false);
    EXPECT_EQ(bitten.fought, 1);
    EXPECT_EQ(bitten.avoided, 0);
    RoomStock chapel;
    chapel.rifle = true;
    chapel.rifleBoxes = 4;
    chapel.suppliesFirst = true;
    chapel.creatures.push_back({.breed = &sandbox::BreedOf("boss"), .health = sandbox::BreedOf("boss").health});
    const std::array masters{chapel};
    // His hide lets little through: with every shot in a weak point he falls to far fewer.
    PlayStyle weak = kSure;
    weak.weakPoints = 1.0f;
    const Playthrough hide = sandbox::PlayThrough(masters, kSure, false);
    const Playthrough sacs = sandbox::PlayThrough(masters, weak, false);
    EXPECT_TRUE(hide.Finished());
    EXPECT_TRUE(sacs.Finished());
    EXPECT_EQ(sacs.fought, 1);
    EXPECT_GT(sacs.rifleShots, 0);
    EXPECT_LT(sacs.rifleShots * 2, hide.rifleShots + hide.handgunShots);
    // Without what his room holds taken first, there is nothing to fight him with but the handgun's first rounds.
    std::array late{chapel};
    late[0].suppliesFirst = false;
    EXPECT_EQ(sandbox::PlayThrough(late, weak, false).end, Playthrough::End::OutOfRounds);
}

TEST(BalanceTest, WhatFellWithItsHeadOnIsStoppedForGoodOrMetAgain) {
    const std::array rooms{Room(2, 4), Room(2, 0)};
    const Playthrough left = sandbox::PlayThrough(rooms, kSure, false);
    EXPECT_EQ(left.stopped, 0);
    // A shot to the head of each, or two, as it lies.
    PlayStyle finishing = kSure;
    finishing.finishes = 1.0f;
    const Playthrough stopped = sandbox::PlayThrough(rooms, finishing, false);
    EXPECT_EQ(stopped.stopped, 4);
    EXPECT_GE(stopped.handgunShots, left.handgunShots + 4);
    EXPECT_LE(stopped.handgunShots, left.handgunShots + 8);
    finishing.finishes = 0.5f;
    EXPECT_EQ(sandbox::PlayThrough(rooms, finishing, false).stopped, 2);
    // Those left get up in the way of who is struck at times, as those walked round are.
    PlayStyle struck = kSure;
    struck.blows = 1.0f;
    const Playthrough again = sandbox::PlayThrough(rooms, struck, false);
    struck.finishes = 1.0f;
    const Playthrough once = sandbox::PlayThrough(rooms, struck, false);
    EXPECT_EQ(once.blows, 4);
    EXPECT_EQ(again.blows, 6);
    // A head taken off in the fight leaves nothing to finish, and a hound does not get up.
    PlayStyle heads = finishing;
    heads.finishes = 1.0f;
    heads.heads = 1.0f;
    EXPECT_EQ(sandbox::PlayThrough(rooms, heads, false).stopped, 0);
    RoomStock kennel;
    kennel.creatures.push_back({.breed = &sandbox::BreedOf("dog"), .health = sandbox::BreedOf("dog").health});
    finishing.finishes = 1.0f;
    EXPECT_EQ(sandbox::PlayThrough(std::array{kennel}, finishing, false).stopped, 0);
}

// The inventory says how she is in a word (ADR-0193): danger where she limps, caution before it.
TEST(BalanceTest, HerConditionIsAWordNotANumber) {
    using sandbox::Condition;
    using sandbox::ConditionOf;
    EXPECT_EQ(ConditionOf(100), Condition::Fine);
    EXPECT_EQ(ConditionOf(71), Condition::Fine);
    EXPECT_EQ(ConditionOf(70), Condition::Caution);
    EXPECT_EQ(ConditionOf(36), Condition::Caution);
    EXPECT_EQ(ConditionOf(35), Condition::Danger);
    EXPECT_EQ(ConditionOf(1), Condition::Danger);
}
