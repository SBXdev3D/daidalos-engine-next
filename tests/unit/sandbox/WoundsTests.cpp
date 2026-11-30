// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <gtest/gtest.h>

#include <array>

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
