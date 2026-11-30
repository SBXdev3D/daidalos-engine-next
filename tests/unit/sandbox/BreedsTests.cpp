// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <gtest/gtest.h>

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
    EXPECT_FLOAT_EQ(dead.leapRange, 0.0f);
    EXPECT_TRUE(dead.cunning);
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
    EXPECT_FLOAT_EQ(sandbox::LeapPush(sandbox::BreedOf(""), 0.5f), 0.0f);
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
}
