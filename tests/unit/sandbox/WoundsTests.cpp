// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <glm/geometric.hpp>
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
    EXPECT_EQ(sandbox::ZoneOfBone("clavicle_l"), BodyZone::Torso) << "It lies in the chest";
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

TEST(WoundsTest, AShotFindsTheWeakPointThatFacesIt) {
    // ADR-0165: a body standing at the origin, facing -z, with a sac on its chest, one on its back and one on its
    // right shoulder, each facing out of the body.
    using sandbox::WeakPoint;
    const glm::vec3 north{0.0f, 0.0f, -1.0f};
    const glm::vec3 south{0.0f, 0.0f, 1.0f};
    const glm::vec3 east{1.0f, 0.0f, 0.0f};
    const std::array points{WeakPoint{.middle = {0.0f, 1.5f, -0.3f}, .radius = 0.24f, .out = north},
                            WeakPoint{.middle = {0.0f, 1.6f, 0.3f}, .radius = 0.24f, .out = south},
                            WeakPoint{.middle = {0.45f, 1.9f, 0.0f}, .radius = 0.24f, .out = east}};
    // From the front, the chest; the back's sac is on the shot's way too, but it faces away.
    EXPECT_EQ(sandbox::WeakPointShot(points, {0.0f, 1.5f, -5.0f}, south), 0U);
    EXPECT_EQ(sandbox::WeakPointShot(points, {0.2f, 1.5f, -5.0f}, south), 0U);
    // From behind, the back.
    EXPECT_EQ(sandbox::WeakPointShot(points, {0.0f, 1.6f, 5.0f}, north), 1U);
    // The shoulder from the front, from behind and from its own side, not through the body from the other.
    EXPECT_EQ(sandbox::WeakPointShot(points, {0.45f, 1.9f, -5.0f}, south), 2U);
    EXPECT_EQ(sandbox::WeakPointShot(points, {0.45f, 1.9f, 5.0f}, north), 2U);
    EXPECT_EQ(sandbox::WeakPointShot(points, {5.0f, 1.9f, 0.0f}, -east), 2U);
    EXPECT_FALSE(sandbox::WeakPointShot(points, {-5.0f, 1.9f, 0.0f}, east).has_value());
    // The chest from the side, and from a little behind the side, not from well behind.
    EXPECT_EQ(sandbox::WeakPointShot(points, {5.0f, 1.5f, -0.3f}, -east), 0U);
    const glm::vec3 slanted = glm::normalize(glm::vec3(-1.0f, 0.0f, -0.3f));
    EXPECT_EQ(sandbox::WeakPointShot(points, glm::vec3(0.0f, 1.5f, -0.3f) - (slanted * 5.0f), slanted), 0U);
    const glm::vec3 behind = glm::normalize(glm::vec3(-0.6f, 0.0f, -1.0f));
    EXPECT_FALSE(
        sandbox::WeakPointShot(std::span(points).first(1), glm::vec3(0.0f, 1.5f, -0.3f) - (behind * 5.0f), behind)
            .has_value());
    // A shot that passes too far from them all, and one fired away from them.
    EXPECT_FALSE(sandbox::WeakPointShot(points, {-0.5f, 1.0f, -5.0f}, south).has_value());
    EXPECT_FALSE(sandbox::WeakPointShot(points, {0.0f, 1.5f, -5.0f}, north).has_value());
    // With only his back's sac left, no shot from the front finds one.
    const std::array left{WeakPoint{}, points[1], WeakPoint{}};
    EXPECT_FALSE(sandbox::WeakPointShot(left, {0.0f, 1.6f, -5.0f}, south).has_value());
    EXPECT_EQ(sandbox::WeakPointShot(left, {0.0f, 1.6f, 5.0f}, north), 1U);
    EXPECT_FALSE(sandbox::WeakPointShot({}, {0.0f, 1.6f, 5.0f}, north).has_value());
    // One that faces no way is found from every side.
    const std::array round{WeakPoint{.middle = {0.0f, 1.0f, 0.0f}, .radius = 0.2f}};
    EXPECT_EQ(sandbox::WeakPointShot(round, {0.0f, 1.0f, -5.0f}, south), 0U);
    EXPECT_EQ(sandbox::WeakPointShot(round, {0.0f, 1.0f, 5.0f}, north), 0U);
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

TEST(WoundsTest, ACutEndIsReadFromItsMeshsName) {
    using enum sandbox::BodyPart;
    EXPECT_EQ(sandbox::CutEndOf("Guest.body.upperarm_l|forearm_l"),
              (sandbox::CutEnd{.part = UpperArmLeft, .beyond = ForearmLeft}));
    EXPECT_EQ(sandbox::CutEndOf("Guest.shirt.torso|head"), (sandbox::CutEnd{.part = std::nullopt, .beyond = Head}));
    EXPECT_FALSE(sandbox::CutEndOf("Guest.body.upperarm_l").has_value());
    EXPECT_FALSE(sandbox::CutEndOf("Guest.body.upperarm_l|tail").has_value());
    EXPECT_FALSE(sandbox::CutEndOf("a|b").has_value());
}

TEST(WoundsTest, ACutEndShowsOnceWhatWasBeyondItIsGone) {
    using enum sandbox::BodyPart;
    const sandbox::CutEnd stump{.part = UpperArmLeft, .beyond = ForearmLeft};
    const sandbox::CutEnd other{.part = ForearmLeft, .beyond = UpperArmLeft};
    const sandbox::CutEnd shoulder{.part = std::nullopt, .beyond = UpperArmLeft};
    std::array<bool, sandbox::kBodyParts> body{};
    body.fill(true);
    EXPECT_FALSE(sandbox::ShowsCutEnd(stump, true, body));
    EXPECT_FALSE(sandbox::ShowsCutEnd(shoulder, true, body));
    // Without its forearm: the stump on the body, the other end on what fell.
    body[static_cast<std::size_t>(ForearmLeft)] = false;
    EXPECT_TRUE(sandbox::ShowsCutEnd(stump, true, body));
    EXPECT_FALSE(sandbox::ShowsCutEnd(other, true, body));
    std::array<bool, sandbox::kBodyParts> piece{};
    piece[static_cast<std::size_t>(ForearmLeft)] = true;
    EXPECT_TRUE(sandbox::ShowsCutEnd(other, false, piece));
    EXPECT_FALSE(sandbox::ShowsCutEnd(stump, false, piece));
    // And without the whole arm, the shoulder's alone.
    body[static_cast<std::size_t>(UpperArmLeft)] = false;
    EXPECT_FALSE(sandbox::ShowsCutEnd(stump, true, body));
    EXPECT_TRUE(sandbox::ShowsCutEnd(shoulder, true, body));
}

TEST(WoundsTest, AShotFindsTheJointItGoesThrough) {
    // One who walks bent, the head held 25 cm before the chest, shot from in front: the outline is met before both.
    const std::array joints{glm::vec3(0.0f, 1.45f, 0.25f), glm::vec3(0.0f, 1.2f, 0.0f), glm::vec3(0.0f, 0.9f, 0.0f),
                            glm::vec3(0.25f, 1.1f, 0.05f)};
    const glm::vec3 along(0.0f, 0.0f, -1.0f);
    const glm::vec3 met(0.0f, 1.25f, 0.4f);
    EXPECT_EQ(sandbox::NearestJoint(joints, met), 0) << "Nearest where the shot meets it, the head";
    EXPECT_EQ(sandbox::JointShot(joints, met, along), 1);
    EXPECT_EQ(sandbox::JointShot(joints, glm::vec3(0.02f, 1.47f, 0.4f), along), 0);
    EXPECT_EQ(sandbox::JointShot(joints, glm::vec3(0.0f, 0.8f, 0.4f), along), 2);
    // Across the body, the arm that is in the way, not what is behind it at the same height.
    EXPECT_EQ(sandbox::JointShot(joints, glm::vec3(0.4f, 1.13f, 0.03f), glm::vec3(-1.0f, 0.0f, 0.0f)), 3);
    EXPECT_EQ(sandbox::JointShot({}, met, along), -1);
}

TEST(WoundsTest, ANeckBleedsWithAHeartThatFails) {
    // The burst's own beat is the hardest, and between beats the jet stops (ADR-0232).
    EXPECT_FLOAT_EQ(sandbox::NeckJet(0.0f), 1.0f);
    EXPECT_FLOAT_EQ(sandbox::NeckJet(0.5f), 0.0f);
    std::vector<float> beats;
    std::vector<float> peaks;
    float before = 0.0f;
    for (int step = 0; step <= 600; ++step) {
        const float since = static_cast<float>(step) / 60.0f;
        const float jet = sandbox::NeckJet(since);
        EXPECT_GE(jet, 0.0f);
        EXPECT_LE(jet, 1.0f);
        if (before <= 0.0f && jet > 0.0f) {
            beats.push_back(since);
            peaks.push_back(jet);
        }
        before = jet;
    }
    ASSERT_GE(beats.size(), 5U);
    for (std::size_t beat = 2; beat < beats.size(); ++beat) {
        EXPECT_GT(beats[beat] - beats[beat - 1], beats[beat - 1] - beats[beat - 2]) << "The heart slows";
        EXPECT_LT(peaks[beat], peaks[beat - 1]) << "and weakens";
    }
    EXPECT_FLOAT_EQ(sandbox::NeckJet(sandbox::kNeckBleeds), 0.0f);
    EXPECT_FLOAT_EQ(sandbox::NeckJet(-1.0f), 0.0f);
}
