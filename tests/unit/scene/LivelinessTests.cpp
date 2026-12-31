// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/animation/Liveliness.hpp>

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

using namespace daidalos;
using animation::kNoParent;
using animation::Liveliness;

namespace {

constexpr float kFrame = 1.0f / 60.0f;

enum Node : std::uint32_t {
    Pelvis,
    Spine,
    Neck,
    Head,
    ClavicleL,
    UpperL,
    LowerL,
    HandL,
    ClavicleR,
    UpperR,
    LowerR,
    HandR
};

/// An upright body that faces -Z, its arms hanging.
animation::ClipSet Upright() {
    std::vector<math::Transform> rest(HandR + 1);
    const auto at = [&rest](std::uint32_t node, glm::vec3 place) { rest[node].translation = place; };
    at(Pelvis, {0.0f, 0.95f, 0.0f});
    at(Spine, {0.0f, 0.2f, 0.0f});
    at(Neck, {0.0f, 0.35f, 0.0f});
    at(Head, {0.0f, 0.1f, 0.0f});
    for (const auto& [first, side] : {std::pair{ClavicleL, -1.0f}, std::pair{ClavicleR, 1.0f}}) {
        at(first, {0.05f * side, 0.3f, 0.0f});
        at(first + 1, {0.15f * side, 0.0f, 0.0f});
        at(first + 2, {0.0f, -0.3f, 0.0f});
        at(first + 3, {0.0f, -0.27f, 0.0f});
    }
    return animation::MakeClipSet(
        {}, rest, {kNoParent, Pelvis, Spine, Neck, Spine, ClavicleL, UpperL, LowerL, Spine, ClavicleR, UpperR, LowerR},
        {"pelvis", "spine", "neck", "head", "clavicle_l", "upper_l", "lower_l", "hand_l", "clavicle_r", "upper_r",
         "lower_r", "hand_r"});
}

animation::LivelinessOptions Options(std::uint32_t seed = 5) {
    return {.chest = {"spine"},
            .neck = "neck",
            .head = "head",
            .arms = {{{"clavicle_l", "upper_l", "lower_l", "hand_l"}, {"clavicle_r", "upper_r", "lower_r", "hand_r"}}},
            .uneven = {"walk"},
            .seed = seed};
}

struct Body {
    animation::ClipSet clips = Upright();
    Liveliness life;
    glm::vec3 at{0.0f};
    float yaw = 0.0f;

    explicit Body(std::uint32_t seed = 5) : life(*Liveliness::Make(clips, Options(seed))) {}

    void Go(float speed, float turning, float seconds, float frame = kFrame) {
        for (int n = 0; n < static_cast<int>(std::round(seconds / frame)); ++n) {
            yaw += turning * frame;
            at += glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::vec3(0.0f, 0.0f, -speed * frame);
            life.Follow(glm::rotate(glm::translate(glm::mat4(1.0f), at), yaw, glm::vec3(0.0f, 1.0f, 0.0f)), frame);
        }
    }
    [[nodiscard]] std::vector<glm::mat4> Pose() const {
        std::vector<math::Transform> pose = clips.restPose;
        std::vector<std::uint8_t> moved(pose.size(), 0);
        life.Apply(pose, clips.parents, moved);
        std::vector<glm::mat4> model(pose.size());
        animation::ModelSpace(pose, clips.parents, model);
        return model;
    }
    [[nodiscard]] glm::vec3 Place(std::uint32_t node) const { return {Pose()[node][3]}; }
};

} // namespace

TEST(LivelinessTest, AModelWithoutTheNodesHasNone) {
    animation::LivelinessOptions options = Options();
    options.arms[1].hand = "paw";
    EXPECT_FALSE(Liveliness::Make(Upright(), options).has_value());
}

TEST(LivelinessTest, ItBreathesAtRestAndFasterAfterAChase) {
    const auto breaths = [](float effort) {
        Body body;
        body.life.SetWeights({.effort = effort});
        int count = 0;
        bool full = false;
        for (int n = 0; n < 3600; ++n) {
            body.Go(0.0f, 0.0f, kFrame);
            const float breath = body.life.Breath();
            EXPECT_GE(breath, 0.0f);
            EXPECT_LE(breath, 1.0f);
            count += !full && breath > 0.3f ? 1 : 0;
            full = breath > 0.3f || (full && breath > 0.1f);
        }
        return count;
    };
    const int rest = breaths(0.0f);
    EXPECT_GE(rest, 10);
    EXPECT_LE(rest, 20);
    EXPECT_GE(breaths(1.0f), rest * 3 / 2);
}

TEST(LivelinessTest, ItTwitchesNowAndThenAndNoTwoAlike) {
    Body one(5);
    Body same(5);
    Body other(6);
    float apart = 0.0f;
    for (int n = 0; n < 3600; ++n) {
        for (Body* body : {&one, &same, &other}) {
            body->Go(0.0f, 0.0f, kFrame);
        }
        EXPECT_EQ(one.Place(HandL), same.Place(HandL));
        apart = std::max(apart, glm::distance(one.Place(HandL), other.Place(HandL)));
        // It stays a body: nothing is thrown about.
        for (const std::uint32_t node : {Head, HandL, HandR}) {
            ASSERT_LT(glm::distance(one.Place(node), glm::vec3(Body().Place(node))), 0.35f);
        }
    }
    EXPECT_GE(one.life.Twitches(), 5);
    EXPECT_LE(one.life.Twitches(), 40);
    EXPECT_GT(apart, 0.02f);
}

TEST(LivelinessTest, TheHeadFallsBackAndTheArmsTrailAsItSetsOff) {
    Body still;
    Body goes;
    still.Go(0.0f, 0.0f, 1.0f);
    goes.Go(0.0f, 0.0f, 1.0f);
    still.Go(0.0f, 0.0f, 0.15f);
    goes.Go(1.3f, 0.0f, 0.15f);
    // It faces and goes to -Z: behind is +Z.
    EXPECT_GT(goes.Place(HandL).z - still.Place(HandL).z, 0.03f);
    EXPECT_GT(goes.Place(HandR).z - still.Place(HandR).z, 0.03f);
    const auto top = [](const Body& body) { return glm::vec3(body.Pose()[Head] * glm::vec4(0.0f, 0.2f, 0.0f, 1.0f)); };
    EXPECT_GT(top(goes).z - top(still).z, 0.01f);
    // And all of it comes to rest at a steady pace.
    still.Go(0.0f, 0.0f, 6.0f);
    goes.Go(1.3f, 0.0f, 6.0f);
    EXPECT_LT(glm::length(goes.life.Head().angle), 0.01f);
}

TEST(LivelinessTest, TheHeadTurnsAfterTheBody) {
    Body body;
    body.Go(0.0f, 0.0f, 0.5f);
    body.Go(0.0f, 2.0f, 0.15f);
    EXPECT_LT(body.life.Head().angle.y, -0.05f);
}

TEST(LivelinessTest, ItIsTheSameAtAnyFrameRate) {
    const auto swung = [](float frame) {
        Body body;
        body.Go(0.0f, 0.0f, 0.5f, frame);
        body.Go(1.3f, 0.0f, 0.5f, frame);
        return body.life.Head().angle;
    };
    EXPECT_LT(glm::distance(swung(1.0f / 30.0f), swung(1.0f / 144.0f)), 0.04f);
}

TEST(LivelinessTest, PutElsewhereItDoesNotSwing) {
    Body body;
    body.Go(0.0f, 0.0f, 0.5f);
    body.at.x += 20.0f;
    body.Go(0.0f, 0.0f, kFrame);
    EXPECT_EQ(glm::length(body.life.Head().angle), 0.0f);
}

TEST(LivelinessTest, WithNoWeightThePoseIsTheClips) {
    Body body;
    body.life.SetWeights({.body = 0.0f, .arms = 0.0f});
    body.Go(1.3f, 1.0f, 4.0f);
    std::vector<math::Transform> pose = body.clips.restPose;
    std::vector<std::uint8_t> moved(pose.size(), 0);
    body.life.Apply(pose, body.clips.parents, moved);
    EXPECT_TRUE(std::ranges::all_of(moved, [](std::uint8_t node) { return node == 0; }));
}

TEST(LivelinessTest, OnlyClipsTheGameDoesNotTimeAreUneven) {
    Body body;
    float least = 1.0f;
    float most = 1.0f;
    for (int n = 0; n < 1800; ++n) {
        body.Go(0.0f, 0.0f, kFrame);
        least = std::min(least, body.life.RateOf("walk"));
        most = std::max(most, body.life.RateOf("walk"));
        EXPECT_EQ(body.life.RateOf("attack"), 1.0f);
    }
    EXPECT_LT(least, 0.97f);
    EXPECT_GT(most, 1.03f);
    EXPECT_GT(least, 0.89f);
    EXPECT_LT(most, 1.11f);
}
