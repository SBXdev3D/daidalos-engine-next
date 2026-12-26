// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <gtest/gtest.h>

#include <string_view>

#include "Breeds.hpp"
#include "Wounds.hpp"

using sandbox::BodyZone;
using sandbox::Breed;

TEST(BreedsTest, AnythingButADogIsOneOfTheDead) {
    const Breed& dead = sandbox::BreedOf("");
    EXPECT_EQ(&sandbox::BreedOf("zombie"), &dead);
    EXPECT_NE(&sandbox::BreedOf("dog"), &dead);
    // The dead as they were before breeds (ADR-0149): the factory's zombies did not change.
    EXPECT_FLOAT_EQ(dead.walkSpeed, 1.3f);
    EXPECT_FLOAT_EQ(dead.reach, 1.4f);
    EXPECT_EQ(dead.damage, 12);
    EXPECT_EQ(dead.health, 50);
    EXPECT_FLOAT_EQ(dead.runSpeed, 0.0f);
    EXPECT_TRUE(dead.cunning);
}

TEST(BreedsTest, TheDeadLungeAndTakeHold) {
    const Breed& dead = sandbox::BreedOf("");
    ASSERT_TRUE(dead.grabs);
    // It springs from beyond its arms' reach, and gets to whom it springs at within their reach.
    EXPECT_GT(dead.leapRange, dead.reach);
    EXPECT_GE(dead.chargeFrom, dead.reach);
    EXPECT_LT(dead.chargeFrom, dead.leapRange);
    const float flies = dead.leapSpeed * dead.leapTime * (dead.leapLands - dead.leapSprings);
    EXPECT_LT(dead.leapRange - flies, dead.reach);
    // It is seen coming, and does not do it over and over.
    EXPECT_GT(dead.leapTime * dead.leapSprings, 0.3f);
    EXPECT_GE(dead.leapRest, 3.0f);
    // Neither the hounds nor the house's others hold on.
    EXPECT_FALSE(sandbox::BreedOf("dog").grabs);
}

TEST(BreedsTest, OneWithoutALegCrawls) {
    const Breed& dead = sandbox::BreedOf("");
    ASSERT_NE(dead.legless, nullptr);
    const Breed& crawler = *dead.legless;
    EXPECT_TRUE(crawler.prone);
    EXPECT_LT(crawler.height, dead.height * 0.5f);
    EXPECT_LT(crawler.walkSpeed, dead.walkSpeed * 0.5f);
    EXPECT_LT(crawler.damage, dead.damage);
    // It neither lunges, holds, bangs on doors nor becomes anything else.
    EXPECT_FLOAT_EQ(crawler.leapRange, 0.0f);
    EXPECT_FALSE(crawler.grabs);
    EXPECT_FALSE(crawler.bangs);
    EXPECT_EQ(crawler.legless, nullptr);
    EXPECT_EQ(sandbox::BreedOf("dog").legless, nullptr);
}

TEST(BreedsTest, DogsOutrunTheInvestigatorAndAreWeaker) {
    const Breed& dog = sandbox::BreedOf("dog");
    const Breed& dead = sandbox::BreedOf("");
    // The manor's investigator runs at 1.2 m/s times 3.6.
    EXPECT_GT(dog.runSpeed, 1.2f * 3.6f);
    EXPECT_LT(dog.health, dead.health);
    EXPECT_LT(dog.height, dead.height);
    EXPECT_GT(dog.leapRange, dog.reach);
    EXPECT_FALSE(dog.cunning);
}

TEST(BreedsTest, ALeapFliesOnlyBetweenItsSpringAndItsLanding) {
    const Breed& dog = sandbox::BreedOf("dog");
    EXPECT_FLOAT_EQ(sandbox::LeapPush(dog, 0.0f), 0.0f);
    EXPECT_FLOAT_EQ(sandbox::LeapPush(dog, 0.5f), 1.0f);
    EXPECT_FLOAT_EQ(sandbox::LeapPush(dog, 0.9f), 0.0f);
    // The bite lands while it flies, near the end.
    EXPECT_FLOAT_EQ(sandbox::LeapPush(dog, dog.leapBiteAt), 1.0f);
    // What crawls does not leap.
    EXPECT_FLOAT_EQ(sandbox::LeapPush(*sandbox::BreedOf("").legless, 0.5f), 0.0f);
}

TEST(BreedsTest, ADogsBonesFallInTheirZones) {
    // The hound's rig (ADR-0149): its front legs count as arms, its hind legs and paws as legs.
    EXPECT_EQ(sandbox::ZoneOfBone("Bone_WH_Head_14"), BodyZone::Head);
    EXPECT_EQ(sandbox::ZoneOfBone("Bone_WH_Neck2_13"), BodyZone::Head);
    EXPECT_EQ(sandbox::ZoneOfBone("Bone_WH_ForeArm_L_7"), BodyZone::Arm);
    EXPECT_EQ(sandbox::ZoneOfBone("Bone_WH_Wrist_R_76"), BodyZone::Arm);
    EXPECT_EQ(sandbox::ZoneOfBone("Bone_WH_Ankle_L_90"), BodyZone::Leg);
    EXPECT_EQ(sandbox::ZoneOfBone("Bone_WH_Thigh_R_99"), BodyZone::Leg);
    EXPECT_EQ(sandbox::ZoneOfBone("Bone_WH_Spine2_3"), BodyZone::Torso);
    EXPECT_EQ(sandbox::ZoneOfBone("Bone_WH_Tail_2_96"), BodyZone::Torso);
    // The dead's jaws are bones of their own (ADR-0226).
    EXPECT_EQ(sandbox::ZoneOfBone("jaw"), BodyZone::Head);
}

TEST(BreedsTest, TheBossIsThreeBreedsOneAfterTheOther) {
    // ADR-0165: he walks, then also charges, then strides and charges more often.
    const Breed& first = sandbox::BreedOf("boss");
    ASSERT_NE(first.turnsInto, nullptr);
    const Breed& second = *first.turnsInto;
    ASSERT_NE(second.turnsInto, nullptr);
    const Breed& third = *second.turnsInto;
    EXPECT_EQ(third.turnsInto, nullptr);

    EXPECT_EQ(&sandbox::BreedAt(first, first.health), &first);
    EXPECT_EQ(&sandbox::BreedAt(first, first.turnsAt + 1), &first);
    EXPECT_EQ(&sandbox::BreedAt(first, first.turnsAt), &second);
    EXPECT_EQ(&sandbox::BreedAt(first, second.turnsAt + 1), &second);
    // A save can find him two changes on.
    EXPECT_EQ(&sandbox::BreedAt(first, second.turnsAt), &third);
    EXPECT_EQ(&sandbox::BreedAt(second, 1), &third);
    EXPECT_EQ(&sandbox::BreedAt(third, 1), &third);
    EXPECT_EQ(sandbox::ChangesBetween(first, first), 0);
    EXPECT_EQ(sandbox::ChangesBetween(first, second), 1);
    EXPECT_EQ(sandbox::ChangesBetween(first, third), 2);
    EXPECT_EQ(sandbox::ChangesBetween(second, first), 0);

    // His thirds are thirds of his health, and each change stops him for a while.
    EXPECT_GT(first.turnsAt, second.turnsAt);
    EXPECT_LT(first.turnsAt, first.health);
    EXPECT_GT(second.turnsAt, 0);
    EXPECT_GT(first.turning, 0.0f);
    EXPECT_GT(second.turning, 0.0f);

    EXPECT_FALSE(first.charges);
    EXPECT_FLOAT_EQ(first.leapRange, 0.0f);
    EXPECT_TRUE(second.charges);
    EXPECT_TRUE(third.charges);
    EXPECT_GT(third.walkSpeed, second.walkSpeed);
    EXPECT_LT(third.leapRest, second.leapRest);
    EXPECT_LT(third.winded, second.winded);
    for (const Breed* breed : {&first, &second, &third}) {
        // The same body through all three, that a wound does not stop and that stays in the chapel.
        EXPECT_FLOAT_EQ(breed->radius, first.radius);
        EXPECT_FLOAT_EQ(breed->height, first.height);
        EXPECT_EQ(breed->health, first.health);
        EXPECT_FALSE(breed->flinches);
        EXPECT_TRUE(breed->nightSight);
        EXPECT_FALSE(breed->cunning);
        EXPECT_GT(breed->leash, 0.0f);
        // His hide takes most of a shot; a weak point takes it whole and more, several times what the hide lets
        // through. Not so much more that the rifle's 50 ends the fight in a few shots: at 3 times, four did.
        EXPECT_LT(breed->hide, 0.5f);
        EXPECT_GT(breed->weakDamage, 1.0f);
        EXPECT_GT(breed->weakDamage, breed->hide * 3.0f);
        EXPECT_GE(static_cast<float>(breed->health) / (50.0f * breed->weakDamage), 6.0f);
        EXPECT_GT(breed->weakRadius, 0.0f);
    }
}

TEST(BreedsTest, TheBossIsOutrunAndHisChargeIsSeenComing) {
    // The manor's investigator walks at 1.2 m/s and runs at 3.6 times that.
    constexpr float kWalk = 1.2f;
    constexpr float kRun = 1.2f * 3.6f;
    for (const Breed* breed = &sandbox::BreedOf("boss"); breed != nullptr; breed = breed->turnsInto) {
        EXPECT_GT(breed->walkSpeed, kWalk);
        EXPECT_LT(breed->walkSpeed, kRun);
        EXPECT_FLOAT_EQ(breed->runSpeed, 0.0f);
        if (!breed->charges) {
            continue;
        }
        EXPECT_GT(breed->leapSpeed, kRun);
        // He gathers himself for more than half a second: who runs is well out of his way by then.
        const float gathers = breed->leapTime * breed->leapSprings;
        EXPECT_GT(gathers, 0.5f);
        EXPECT_GT(gathers * kRun, breed->reach);
        EXPECT_FLOAT_EQ(sandbox::LeapPush(*breed, breed->leapSprings * 0.5f), 0.0f);
        EXPECT_FLOAT_EQ(sandbox::LeapPush(*breed, (breed->leapSprings + breed->leapLands) * 0.5f), 1.0f);
        EXPECT_FLOAT_EQ(sandbox::LeapPush(*breed, (breed->leapLands + 1.0f) * 0.5f), 0.0f);
        // He does not charge who stands in reach of his arm, and a charge ends inside the chapel's 16 m.
        EXPECT_GT(breed->chargeFrom, breed->reach);
        EXPECT_LT(breed->chargeFrom, breed->leapRange);
        EXPECT_LT(breed->leapSpeed * breed->leapTime * (breed->leapLands - breed->leapSprings), 9.0f);
        EXPECT_GT(breed->winded, 1.0f);
    }
}

TEST(BreedsTest, TheHousesOthersHaveNoHideAndDoNotChange) {
    for (const std::string_view creature : {"", "dog"}) {
        const Breed& breed = sandbox::BreedOf(creature);
        EXPECT_FLOAT_EQ(breed.hide, 1.0f);
        EXPECT_FLOAT_EQ(breed.weakDamage, 0.0f);
        EXPECT_TRUE(breed.flinches);
        EXPECT_FALSE(breed.nightSight);
        EXPECT_FALSE(breed.charges);
        EXPECT_FLOAT_EQ(breed.leash, 0.0f);
        EXPECT_EQ(&sandbox::BreedAt(breed, 1), &breed);
        EXPECT_EQ(sandbox::ChangesBetween(breed, breed), 0);
    }
}
