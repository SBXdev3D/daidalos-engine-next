// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/animation/Climbing.hpp>
#include <daidalos/animation/Pose.hpp>
#include <daidalos/math/Axes.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

using namespace daidalos;
using animation::Climb;
using animation::Hold;
using animation::Limb;

namespace {

constexpr float kFrame = 1.0f / 60.0f;

/// A person of 1.65 m as the manor's are, facing -Z, their arms along their sides.
animation::ClipSet Person() {
    std::vector<math::Transform> rest;
    std::vector<std::int32_t> parents;
    std::vector<std::string> names;
    std::map<std::string, std::int32_t> nodes;
    std::map<std::string, glm::vec3> places;
    const auto add = [&](const std::string& name, const std::string& parent, const glm::vec3& at) {
        const glm::vec3 above = parent.empty() ? glm::vec3(0.0f) : places.at(parent);
        nodes[name] = static_cast<std::int32_t>(rest.size());
        places[name] = at;
        parents.push_back(parent.empty() ? animation::kNoParent : nodes.at(parent));
        names.push_back(name);
        rest.push_back({.translation = at - above});
    };
    add("Root", "", {0.0f, 0.0f, 0.0f});
    add("pelvis", "Root", {0.0f, 0.92f, 0.0f});
    add("spine_01", "pelvis", {0.0f, 1.0f, 0.0f});
    add("spine_02", "spine_01", {0.0f, 1.07f, 0.0f});
    add("spine_03", "spine_02", {0.0f, 1.17f, 0.0f});
    add("neck_01", "spine_03", {0.0f, 1.45f, 0.0f});
    add("head", "neck_01", {0.0f, 1.55f, 0.0f});
    for (const auto& [suffix, x] : {std::pair{"_l", -1.0f}, std::pair{"_r", 1.0f}}) {
        const std::string end = suffix;
        add("upperarm" + end, "spine_03", {0.17f * x, 1.4f, 0.0f});
        add("lowerarm" + end, "upperarm" + end, {0.2f * x, 1.145f, 0.0f});
        add("hand" + end, "lowerarm" + end, {0.22f * x, 0.915f, -0.02f});
        add("index_01" + end, "hand" + end, {0.22f * x, 0.815f, -0.05f});
        add("middle_01" + end, "hand" + end, {0.22f * x, 0.815f, -0.02f});
        add("pinky_01" + end, "hand" + end, {0.22f * x, 0.825f, 0.03f});
        add("thigh" + end, "pelvis", {0.1f * x, 0.91f, 0.0f});
        add("calf" + end, "thigh" + end, {0.1f * x, 0.49f, -0.01f});
        add("foot" + end, "calf" + end, {0.1f * x, 0.08f, 0.02f});
        add("ball" + end, "foot" + end, {0.1f * x, 0.02f, -0.1f});
    }
    return animation::MakeClipSet({}, std::move(rest), std::move(parents), std::move(names));
}

animation::LadderLine Wall() {
    return {.rungs = 14, .rails = 4.35f};
}
/// As the manor library's, against a shelf: it leans, and its rungs are close.
animation::LadderLine Leaning() {
    const float lean = glm::radians(11.0f);
    return {.foot = {2.0f, 0.5f, 1.0f},
            .along = {0.0f, std::cos(lean), -std::sin(lean)},
            .toward = {0.0f, std::sin(lean), std::cos(lean)},
            .width = 0.42f,
            .first = 0.28f,
            .spacing = 0.28f,
            .rungs = 10,
            .rails = 3.3f,
            .floor = 2.9f};
}
/// Its rungs far apart, turned, to a floor with rails over it.
animation::LadderLine Hatch() {
    return {.along = {0.0f, 1.0f, 0.0f},
            .toward = {1.0f, 0.0f, 0.0f},
            .width = 0.36f,
            .first = 0.41f,
            .spacing = 0.37f,
            .rungs = 9,
            .rails = 4.4f,
            .floor = 3.5f};
}

struct Body {
    animation::ClipSet clips = Person();
    animation::ClimberRig rig = *animation::ClimberRig::Make(clips);

    /// How far the worst of its hands and feet is from what it should hold.
    std::pair<float, std::string> Worst(animation::ClimbPose climb) const {
        climb.weight = 1.0f; // What it is put to, once the climb has all of it.
        std::vector<math::Transform> pose = clips.restPose;
        std::vector<std::uint8_t> moved(pose.size(), 0);
        rig.Apply(pose, clips.parents, climb, glm::mat4(1.0f), moved);
        std::vector<glm::mat4> model(pose.size());
        animation::ModelSpace(pose, clips.parents, model);
        float worst = 0.0f;
        std::string which = "none";
        for (std::size_t index = 0; index < animation::kLimbs; ++index) {
            const animation::Grip& grip = climb.limbs[index];
            if (grip.weight < 1.0f) {
                continue;
            }
            const float off = glm::distance(rig.Contact(model, static_cast<Limb>(index)), grip.at);
            if (off > worst) {
                worst = off;
                which = std::to_string(index);
            }
        }
        return {worst, which};
    }
};

animation::Standing Before(const animation::LadderLine& ladder, float across, float back) {
    const glm::vec3 level = glm::normalize(glm::vec3(ladder.toward.x, 0.0f, ladder.toward.z));
    return {ladder.foot + (level * back) + (glm::cross(math::kUp, level) * across), -level};
}

/// Climbs until it is over, or for so many seconds.
void Go(Climb& climb, float wanted, float seconds) {
    for (float time = 0.0f; time < seconds && climb.Where() != Climb::Phase::Done; time += kFrame) {
        climb.Advance(kFrame, wanted);
    }
}
/// Gets on, and rests.
void GetOn(Climb& climb) {
    for (int frame = 0; frame < 600 && !climb.Resting(); ++frame) {
        climb.Advance(kFrame, 0.0f);
    }
}

} // namespace

TEST(ClimbingTest, ABodyIsMeasuredFromItsRest) {
    const Body body;
    const animation::ClimberRig::Lengths& lengths = body.rig.Measures();
    EXPECT_NEAR(lengths.hips, 0.92f, 1e-3f);
    EXPECT_NEAR(lengths.leg, 0.83f, 0.01f);
    EXPECT_NEAR(lengths.arm, 0.488f, 0.01f);
    EXPECT_NEAR(lengths.ankleBack, 0.12f, 1e-3f);
    EXPECT_NEAR(lengths.halfShoulders, 0.17f, 1e-3f);
    animation::ClipSet none = Person();
    none.names[1] = "hips";
    EXPECT_FALSE(animation::ClimberRig::Make(none).has_value());
}

TEST(ClimbingTest, AtRestHandsAndFeetAreOnRungs) {
    const Body body;
    for (const animation::LadderLine& ladder : {Wall(), Leaning(), Hatch()}) {
        const Climb climb(ladder, body.rig.Measures(), Climb::End::Bottom, Before(ladder, 0.0f, 0.5f));
        EXPECT_GE(climb.HighestRung(), 2U);
        for (std::uint32_t rung = 0; rung <= climb.HighestRung(); ++rung) {
            const animation::ClimbPose rest = climb.RestAt(rung);
            const animation::Grip& left = rest.limbs[2];
            const animation::Grip& right = rest.limbs[3];
            EXPECT_EQ(std::min(left.rung, right.rung), rung);
            EXPECT_EQ(std::max(left.rung, right.rung), rung + 1);
            EXPECT_EQ(left.rung % 2, 0U) << "each foot has every other rung";
            for (const animation::Grip& grip : rest.limbs) {
                EXPECT_NE(grip.hold, Hold::None);
                if (grip.hold == Hold::Rung) {
                    EXPECT_LT(grip.rung, ladder.rungs);
                    // On the rung, between the rails.
                    const glm::vec3 off = grip.at - ladder.Rung(static_cast<float>(grip.rung));
                    EXPECT_LT(std::abs(glm::dot(off, glm::cross(ladder.along, ladder.toward))), 0.5f * ladder.width);
                    EXPECT_LT(glm::length(off - (glm::cross(ladder.along, ladder.toward) *
                                                 glm::dot(off, glm::cross(ladder.along, ladder.toward)))),
                              0.03f);
                }
            }
            const auto [worst, which] = body.Worst(rest);
            EXPECT_LT(worst, 0.01f) << "rung " << rung << ", limb " << which << ", spacing " << ladder.spacing;
        }
    }
}

TEST(ClimbingTest, AStepRisesByOneRungAndEndsAtRest) {
    const Body body;
    for (const animation::LadderLine& ladder : {Wall(), Leaning(), Hatch()}) {
        Climb climb(ladder, body.rig.Measures(), Climb::End::Bottom, Before(ladder, 0.0f, 0.5f));
        GetOn(climb);
        ASSERT_TRUE(climb.Resting());
        ASSERT_EQ(climb.Rung(), 0U);
        static_cast<void>(climb.TakeContacts());
        const glm::vec3 before = climb.Pose().pelvis;
        // Asked for a moment only, it finishes the step.
        climb.Advance(kFrame, 0.5f);
        EXPECT_FALSE(climb.Resting());
        GetOn(climb);
        EXPECT_EQ(climb.Rung(), 1U);
        EXPECT_NEAR(glm::distance(climb.Pose().pelvis, before + (ladder.along * ladder.spacing)), 0.0f, 1e-4f);
        const std::vector<animation::ClimbContact> contacts = climb.TakeContacts();
        ASSERT_EQ(contacts.size(), 2U);
        EXPECT_EQ(contacts[0].limb, Limb::LeftFoot);
        EXPECT_EQ(contacts[0].rung, 2U);
        EXPECT_EQ(contacts[1].limb, Limb::RightHand);
        // And back down.
        climb.Advance(kFrame, -0.5f);
        GetOn(climb);
        EXPECT_EQ(climb.Rung(), 0U);
        EXPECT_NEAR(glm::distance(climb.Pose().pelvis, before), 0.0f, 1e-4f);
        const std::vector<animation::ClimbContact> down = climb.TakeContacts();
        ASSERT_EQ(down.size(), 2U);
        EXPECT_EQ(down[0].limb, Limb::RightHand);
        EXPECT_EQ(down[1].limb, Limb::LeftFoot);
        EXPECT_EQ(down[1].rung, 0U);
    }
}

// What holds on to a foot from below has the one that stays (ADR-0243).
TEST(ClimbingTest, TheFootThatStandsDoesNotLeaveItsRung) {
    const Body body;
    for (const animation::LadderLine& ladder : {Wall(), Leaning(), Hatch()}) {
        Climb climb(ladder, body.rig.Measures(), Climb::End::Bottom, Before(ladder, 0.0f, 0.5f));
        GetOn(climb);
        const auto at = [&climb](Limb limb) { return climb.Pose().limbs[static_cast<std::size_t>(limb)]; };
        EXPECT_EQ(at(climb.StandingFoot()).rung, climb.Rung()) << "the lower one, at rest";
        for (const float way : {1.0f, -1.0f}) {
            climb.Advance(kFrame, way);
            ASSERT_FALSE(climb.Resting());
            const Limb stands = climb.StandingFoot();
            const glm::vec3 before = at(stands).at;
            for (int frame = 0; frame < 600 && !climb.Resting(); ++frame) {
                climb.Advance(kFrame, 0.0f);
                EXPECT_LT(glm::distance(at(stands).at, before), 1e-3f);
            }
        }
    }
}

TEST(ClimbingTest, TheWholeWayItReachesWhatItHoldsAndNeverJumps) {
    const Body body;
    for (const animation::LadderLine& ladder : {Leaning(), Hatch()}) {
        for (const Climb::End from : {Climb::End::Bottom, Climb::End::Top}) {
            const Climb probe(ladder, body.rig.Measures(), from, Before(ladder, 0.0f, 0.5f));
            animation::Standing start = probe.StandingAt(from);
            start.feet += glm::vec3(0.15f, 0.0f, 0.1f);
            if (from == Climb::End::Top) {
                start.facing = -start.facing; // It comes to the edge, and turns.
            }
            Climb climb(ladder, body.rig.Measures(), from, start);
            animation::ClimbPose last = climb.Pose();
            float time = 0.0f;
            const float wanted = from == Climb::End::Bottom ? 0.5f : -0.5f;
            for (; time < 60.0f && climb.Where() != Climb::Phase::Done; time += kFrame) {
                climb.Advance(kFrame, wanted);
                const animation::ClimbPose& now = climb.Pose();
                EXPECT_LT(glm::distance(now.pelvis, last.pelvis), 0.05f) << "at " << time;
                EXPECT_GT(std::abs(glm::dot(now.turn, last.turn)), 0.99f) << "at " << time;
                const auto [worst, which] = body.Worst(now);
                EXPECT_LT(worst, 0.03f) << "limb " << which << " at " << time << " s, phase "
                                        << static_cast<int>(climb.Where()) << ", spacing " << ladder.spacing;
                for (std::size_t limb = 0; limb < animation::kLimbs; ++limb) {
                    EXPECT_LT(glm::distance(now.limbs[limb].at, last.limbs[limb].at), 0.12f)
                        << "limb " << limb << " at " << time;
                }
                last = now;
            }
            ASSERT_EQ(climb.Where(), Climb::Phase::Done);
            EXPECT_EQ(climb.At(), from == Climb::End::Bottom ? Climb::End::Top : Climb::End::Bottom);
            const animation::Standing end = climb.StandingAt(climb.At());
            EXPECT_NEAR(glm::distance(climb.Place().feet, end.feet), 0.0f, 1e-3f);
            EXPECT_EQ(climb.Pose().weight, 0.0f);
        }
    }
}

TEST(ClimbingTest, FromAnywhereWithinReachItGetsOnTheSameRungs) {
    const Body body;
    const animation::LadderLine ladder = Leaning();
    const animation::ClimbPose rest =
        Climb(ladder, body.rig.Measures(), Climb::End::Bottom, Before(ladder, 0.0f, 0.5f)).RestAt(0);
    for (const auto& [across, back, turned] : {std::tuple{0.0f, 0.5f, 0.0f}, std::tuple{0.5f, 0.6f, 0.5f},
                                               std::tuple{-0.4f, 1.1f, -0.7f}, std::tuple{0.1f, 0.3f, 3.1f}}) {
        animation::Standing start = Before(ladder, across, back);
        start.facing = glm::angleAxis(turned, math::kUp) * start.facing;
        Climb climb(ladder, body.rig.Measures(), Climb::End::Bottom, start);
        EXPECT_NEAR(glm::distance(climb.Place().feet, start.feet), 0.0f, 1e-3f) << "it starts from where it stands";
        GetOn(climb);
        ASSERT_TRUE(climb.Resting());
        for (std::size_t limb = 0; limb < animation::kLimbs; ++limb) {
            EXPECT_EQ(climb.Pose().limbs[limb].rung, rest.limbs[limb].rung);
            EXPECT_NEAR(glm::distance(climb.Pose().limbs[limb].at, rest.limbs[limb].at), 0.0f, 1e-4f);
        }
    }
}

TEST(ClimbingTest, WhatIsOverItStopsItOnARung) {
    const Body body;
    const animation::LadderLine ladder = Hatch();
    Climb climb(ladder, body.rig.Measures(), Climb::End::Bottom, Before(ladder, 0.0f, 0.5f));
    GetOn(climb);
    climb.Advance(0.2f, 0.5f);
    ASSERT_FALSE(climb.Resting());
    // Halfway up a step, it goes back to the rung it came from, and stays there.
    for (int frame = 0; frame < 120; ++frame) {
        climb.Advance(kFrame, 0.5f, true);
    }
    EXPECT_TRUE(climb.Resting());
    EXPECT_EQ(climb.Rung(), 0U);
    Go(climb, 0.5f, 30.0f);
    EXPECT_EQ(climb.At(), Climb::End::Top);
}

TEST(ClimbingTest, WithNoFloorAtItsTopItStaysOnTheLadder) {
    const Body body;
    const animation::LadderLine ladder = Wall();
    Climb climb(ladder, body.rig.Measures(), Climb::End::Bottom, Before(ladder, 0.0f, 0.5f));
    Go(climb, 0.8f, 30.0f);
    EXPECT_TRUE(climb.Resting());
    EXPECT_EQ(climb.Rung(), climb.HighestRung());
    Go(climb, -0.8f, 30.0f);
    EXPECT_EQ(climb.Where(), Climb::Phase::Done);
    EXPECT_EQ(climb.At(), Climb::End::Bottom);
}

TEST(ClimbingTest, ItClimbsAsFastAsAskedWhateverTheFrames) {
    const Body body;
    const animation::LadderLine ladder = Wall();
    std::vector<float> took;
    for (const float frame : {1.0f / 240.0f, 1.0f / 30.0f}) {
        Climb climb(ladder, body.rig.Measures(), Climb::End::Bottom, Before(ladder, 0.0f, 0.5f));
        GetOn(climb);
        float time = 0.0f;
        for (; climb.Rung() < 6 && time < 60.0f; time += frame) {
            climb.Advance(frame, 0.6f);
        }
        took.push_back(time);
        EXPECT_NEAR(time, 6.0f * ladder.spacing / 0.6f, 0.35f);
    }
    EXPECT_NEAR(took[0], took[1], 0.1f);
}

TEST(ClimbingTest, FlatTreadsAreClimbedByTheRails) {
    const Body body;
    animation::LadderLine ladder = Leaning();
    ladder.treads = true;
    Climb climb(ladder, body.rig.Measures(), Climb::End::Bottom, Before(ladder, 0.0f, 0.5f));
    GetOn(climb);
    climb.Advance(0.5f, 0.5f);
    Go(climb, 0.0f, 2.0f);
    ASSERT_TRUE(climb.Resting());
    const glm::vec3 right = climb.Place().facing;
    for (const Limb limb : {Limb::LeftHand, Limb::RightHand}) {
        const animation::Grip& grip = climb.Pose().limbs[static_cast<std::size_t>(limb)];
        EXPECT_EQ(grip.hold, Hold::Rail);
        EXPECT_GT(std::abs(glm::dot(grip.at - ladder.foot, glm::cross(right, math::kUp))), 0.5f * ladder.width);
    }
    EXPECT_EQ(climb.Pose().limbs[static_cast<std::size_t>(Limb::LeftFoot)].hold, Hold::Rung);
    // And to the floor at its top.
    Go(climb, 0.5f, 30.0f);
    EXPECT_EQ(climb.At(), Climb::End::Top);
}

TEST(ClimbingTest, ItSlidesDownTheRailsAndStands) {
    const Body body;
    for (const animation::LadderLine& ladder : {Wall(), Leaning(), Hatch()}) {
        Climb climb(ladder, body.rig.Measures(), Climb::End::Bottom, Before(ladder, 0.0f, 0.5f));
        EXPECT_FALSE(climb.Slide()) << "it is not on it yet";
        GetOn(climb);
        EXPECT_FALSE(climb.Slide()) << "it is at the bottom already";
        for (int frame = 0; frame < 3000 && climb.Rung() < 4; ++frame) {
            climb.Advance(kFrame, 0.6f);
        }
        ASSERT_TRUE(climb.Slide());
        EXPECT_FALSE(climb.MaySlide());
        float fastest = 0.0f;
        float time = 0.0f;
        animation::ClimbPose last = climb.Pose();
        for (; time < 10.0f && climb.Where() != Climb::Phase::Done; time += kFrame) {
            climb.Advance(kFrame, 1.0f);
            fastest = std::max(fastest, climb.SlideSpeed());
            // It never jumps, and its hands keep the rails on the way.
            EXPECT_LT(glm::distance(climb.Pose().pelvis, last.pelvis), 3.3f * kFrame) << time;
            if (climb.SlideSpeed() > 0.5f) {
                EXPECT_EQ(climb.Pose().limbs[0].hold, Hold::Rail);
                EXPECT_LT(body.Worst(climb.Pose()).first, 0.03f) << body.Worst(climb.Pose()).second;
            }
            last = climb.Pose();
        }
        EXPECT_EQ(climb.At(), Climb::End::Bottom);
        EXPECT_GT(fastest, 1.5f);
        EXPECT_LE(fastest, 3.0f);
        EXPECT_LT(time, 2.5f);
        EXPECT_NEAR(climb.Pose().pelvis.y, climb.StandingAt(Climb::End::Bottom).feet.y + body.rig.Measures().hips,
                    0.01f);
    }
}

// Rung after rung it goes on: it slows as a foot takes the weight, and never stops, nor jolts, until it is to rest.
TEST(ClimbingTest, ItGoesOnFromRungToRung) {
    const animation::LadderLine ladder{.rungs = 20, .rails = 6.3f};
    for (const float wanted : {0.5f, -0.5f}) {
        Climb climb(ladder, {}, Climb::End::Bottom, Before(ladder, 0.0f, 0.5f));
        GetOn(climb);
        if (wanted < 0.0f) {
            Go(climb, 0.8f, 5.0f);
            GetOn(climb);
        }
        Go(climb, wanted, 1.0f);
        float last = climb.Pose().pelvis.y;
        float before = 0.0f;
        for (int frame = 0; frame < 120; ++frame) {
            climb.Advance(kFrame, wanted);
            ASSERT_EQ(climb.Where(), Climb::Phase::Climbing);
            const float speed = (climb.Pose().pelvis.y - last) / (kFrame * wanted);
            last = climb.Pose().pelvis.y;
            EXPECT_GT(speed, 0.6f) << frame;
            EXPECT_LT(speed, 1.4f) << frame;
            if (frame > 0) {
                EXPECT_LT(std::abs(speed - before), 0.1f) << frame;
            }
            before = speed;
        }
    }
}
