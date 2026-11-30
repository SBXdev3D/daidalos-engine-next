// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <gtest/gtest.h>

#include <array>
#include <vector>

#include "Wounds.hpp"

using sandbox::BodyZone;

TEST(WoundsTest, BonesOfBothRigsFallInTheirZones) {
    // The hazmat zombie's Mixamo rig, and the Unreal mannequin's names of the manor's people (ADR-0146).
    EXPECT_EQ(sandbox::ZoneOfBone("mixamorig:Head_06"), BodyZone::Head);
    EXPECT_EQ(sandbox::ZoneOfBone("mixamorig:Neck_05"), BodyZone::Head);
    EXPECT_EQ(sandbox::ZoneOfBone("mixamorig:LeftForeArm_08"), BodyZone::Arm);
    EXPECT_EQ(sandbox::ZoneOfBone("mixamorig:RightHandIndex2_30"), BodyZone::Arm);
    EXPECT_EQ(sandbox::ZoneOfBone("mixamorig:LeftUpLeg_55"), BodyZone::Leg);
    EXPECT_EQ(sandbox::ZoneOfBone("mixamorig:Spine1_03"), BodyZone::Torso);
    EXPECT_EQ(sandbox::ZoneOfBone("head"), BodyZone::Head);
    EXPECT_EQ(sandbox::ZoneOfBone("clavicle_l"), BodyZone::Arm);
    EXPECT_EQ(sandbox::ZoneOfBone("calf_r"), BodyZone::Leg);
    EXPECT_EQ(sandbox::ZoneOfBone("ball_l"), BodyZone::Leg);
    EXPECT_EQ(sandbox::ZoneOfBone("pelvis"), BodyZone::Torso);
}

TEST(WoundsTest, TheHeadTakesMostAndTheLimbsLess) {
    EXPECT_GT(sandbox::ZoneDamage(BodyZone::Head), sandbox::ZoneDamage(BodyZone::Torso));
    EXPECT_LT(sandbox::ZoneDamage(BodyZone::Arm), sandbox::ZoneDamage(BodyZone::Torso));
    EXPECT_LT(sandbox::ZoneDamage(BodyZone::Leg), sandbox::ZoneDamage(BodyZone::Torso));
    EXPECT_GT(sandbox::ZoneFlinch(BodyZone::Head), sandbox::ZoneFlinch(BodyZone::Arm));
}

TEST(WoundsTest, TheNearestJointIsFound) {
    const std::array joints{glm::vec3(0.0f, 1.7f, 0.0f), glm::vec3(0.0f, 1.2f, 0.0f), glm::vec3(0.1f, 0.5f, 0.0f)};
    EXPECT_EQ(sandbox::NearestJoint(joints, {0.05f, 1.65f, 0.1f}), 0);
    EXPECT_EQ(sandbox::NearestJoint(joints, {0.2f, 0.6f, 0.0f}), 2);
    EXPECT_EQ(sandbox::NearestJoint({}, {0.0f, 0.0f, 0.0f}), -1);
}

TEST(WoundsTest, BonesBelongToThePartsTheCuttingScriptMakes) {
    // ADR-0147: the same parts as make_character_in_blender.py's, for both rigs' names.
    EXPECT_EQ(sandbox::PartOfBone("head"), sandbox::BodyPart::Head);
    EXPECT_EQ(sandbox::PartOfBone("lowerarm_l"), sandbox::BodyPart::ForearmLeft);
    EXPECT_EQ(sandbox::PartOfBone("index_02_r"), sandbox::BodyPart::ForearmRight);
    EXPECT_EQ(sandbox::PartOfBone("upperarm_r"), sandbox::BodyPart::UpperArmRight);
    EXPECT_EQ(sandbox::PartOfBone("thigh_l"), sandbox::BodyPart::ThighLeft);
    EXPECT_EQ(sandbox::PartOfBone("calf_r"), sandbox::BodyPart::ShinRight);
    EXPECT_EQ(sandbox::PartOfBone("mixamorig:LeftForeArm_08"), sandbox::BodyPart::ForearmLeft);
    EXPECT_EQ(sandbox::PartOfBone("mixamorig:RightUpLeg_60"), sandbox::BodyPart::ThighRight);
    EXPECT_FALSE(sandbox::PartOfBone("spine_02").has_value());
    EXPECT_FALSE(sandbox::PartOfBone("clavicle_l").has_value());
    EXPECT_EQ(sandbox::PartName(sandbox::BodyPart::ShinLeft), "shin_l");
}

TEST(WoundsTest, APartTakesWhatHangsFromIt) {
    EXPECT_EQ(sandbox::PartsFrom(sandbox::BodyPart::UpperArmLeft),
              (std::vector{sandbox::BodyPart::UpperArmLeft, sandbox::BodyPart::ForearmLeft}));
    EXPECT_EQ(sandbox::PartsFrom(sandbox::BodyPart::ShinRight), std::vector{sandbox::BodyPart::ShinRight});
    EXPECT_GT(sandbox::SeverDamage(sandbox::BodyPart::Head), sandbox::SeverDamage(sandbox::BodyPart::ForearmLeft));
}
