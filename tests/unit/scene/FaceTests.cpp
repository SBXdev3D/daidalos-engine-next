// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Face.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/scene/Components.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

using namespace daidalos;
using animation::Face;
using animation::FaceSet;

namespace {

constexpr float kFrame = 1.0f / 60.0f;

const std::vector<std::string> kTargets{"browDownLeft",    "browDownRight",    "jawOpen",       "mouthPucker",
                                        "eyeWideLeft",     "eyeBlinkLeft",     "eyeBlinkRight", "eyeBlinkHalf",
                                        "eyeLookDownLeft", "eyeLookDownRight", "eyeLookInLeft", "eyeLookInRight",
                                        "eyeLookOutLeft",  "eyeLookOutRight",  "eyeLookUpLeft", "eyeLookUpRight"};

constexpr std::string_view kFile = R"({
  "expressions": {"angry": {"units": {"browDown": 1, "jawOpen": 0.5, "noSuchUnit": 1}},
                  "wide": {"units": {"eyeWide": 1}, "blinks": 0}},
  "visemes": {"PP": {"units": {}, "holds": 1}, "U": {"units": {"mouthPucker": 0.8}}},
  "halves": {"eyeBlinkLeft": "eyeBlinkHalf"}, "gazeDegrees": 30, "downCloses": 0.25})";

struct Head {
    Face face;
    std::vector<float> weights = std::vector<float>(kTargets.size());

    explicit Head(std::uint32_t seed = 3) : face(*animation::ParseFace(kFile, "test"), kTargets, seed) {}

    float operator[](std::string_view name) const {
        return weights[static_cast<std::size_t>(std::ranges::find(kTargets, name) - kTargets.begin())];
    }
    void Go(float seconds, float frame = kFrame) {
        for (int n = 0; n < static_cast<int>(std::round(seconds / frame)); ++n) {
            face.Update(frame, weights);
        }
    }
};

} // namespace

TEST(Face, TurnsToAnExpressionAndBack) {
    Head head;
    head.face.Wear("angry", 0.3f);
    head.Go(kFrame);
    EXPECT_LT(head["browDownLeft"], 0.15f) << "it does not jump there";
    head.Go(1.0f);
    EXPECT_NEAR(head["browDownLeft"], 1.0f, 0.12f) << "a name without a side is both";
    EXPECT_NEAR(head["browDownRight"], 1.0f, 0.12f);
    EXPECT_NEAR(head["jawOpen"], 0.5f, 0.07f);
    EXPECT_TRUE(head.face.Knows("angry"));
    EXPECT_FALSE(head.face.Knows("happy"));
    head.face.Wear("happy", 0.3f);
    head.Go(1.5f);
    EXPECT_NEAR(head["browDownLeft"], 0.0f, 0.01f) << "one it does not know is its face at rest";
}

TEST(Face, IsNeverQuiteStill) {
    Head head;
    head.face.Wear("angry");
    head.Go(1.0f);
    float least = 2.0f;
    float most = 0.0f;
    for (int n = 0; n < 300; ++n) {
        head.Go(kFrame);
        least = std::min(least, head["browDownLeft"]);
        most = std::max(most, head["browDownLeft"]);
    }
    EXPECT_GT(most - least, 0.04f);
    EXPECT_LT(most - least, 0.25f);
}

TEST(Face, TheSameAtAnyFrameRate) {
    Head slow;
    Head fast;
    slow.face.Wear("angry", 0.5f);
    fast.face.Wear("angry", 0.5f);
    slow.Go(0.3f, 1.0f / 30.0f);
    fast.Go(0.3f, 1.0f / 120.0f);
    EXPECT_NEAR(slow["jawOpen"], fast["jawOpen"], 0.005f);
}

TEST(Face, BlinksByItselfAndNotWithEveryExpression) {
    Head head;
    float most = 0.0f;
    for (int n = 0; n < 60 * 60; ++n) {
        head.Go(kFrame);
        most = std::max(most, head["eyeBlinkLeft"]);
        EXPECT_NEAR(head["eyeBlinkHalf"], 4.0f * head["eyeBlinkLeft"] * (1.0f - head["eyeBlinkLeft"]), 1e-4f);
    }
    EXPECT_GE(head.face.Blinks(), 8);
    EXPECT_LE(head.face.Blinks(), 45);
    EXPECT_GT(most, 0.95f);

    Head stares;
    stares.face.Wear("wide");
    stares.Go(20.0f);
    EXPECT_LE(stares.face.Blinks(), 1);
    stares.face.Blink();
    stares.Go(0.09f);
    EXPECT_GT(stares["eyeBlinkLeft"], 0.95f);
    EXPECT_LT(stares["eyeWideLeft"], 0.05f) << "closed lids are not wide as well";
}

TEST(Face, ItsEyesGoWhereItLooksTogether) {
    Head head;
    head.face.LookAt({glm::radians(20.0f), glm::radians(-15.0f)});
    head.Go(0.3f);
    EXPECT_GT(head["eyeLookOutLeft"], 0.5f) << "to its left is outwards for the left eye";
    EXPECT_GT(head["eyeLookInRight"], 0.5f);
    EXPECT_EQ(head["eyeLookInLeft"], 0.0f);
    EXPECT_GT(head["eyeLookDownLeft"], 0.4f);
    EXPECT_EQ(head["eyeLookUpLeft"], 0.0f);
    head.face.LookAt({0.0f, glm::radians(-60.0f)});
    head.Go(0.5f);
    EXPECT_LE(head["eyeLookDownLeft"], 1.0f);
    head.face.Blink();
    head.Go(0.09f);
    EXPECT_NEAR(head["eyeBlinkLeft"], 0.75f, 0.02f) << "the look down has closed the rest";
}

TEST(Face, SaysALineAndComesBackToItsExpression) {
    const core::Result<animation::LipTrack> lips =
        animation::ParseLips(R"([[0.0, "sil", 1], [0.2, "U", 1], [0.5, "PP", 1], [0.7, "sil", 1]])", "test");
    ASSERT_TRUE(lips.has_value()) << core::Format(lips.error());
    Head head;
    head.face.Wear("angry", 0.2f);
    head.Go(1.0f);
    head.face.Say(std::make_shared<const animation::LipTrack>(*lips));
    EXPECT_TRUE(head.face.Speaks());
    head.Go(0.2f);
    EXPECT_NEAR(head["mouthPucker"], 0.8f, 0.05f);
    EXPECT_NEAR(head["browDownLeft"], 1.0f, 0.12f) << "the brows say nothing";
    head.Go(0.3f);
    EXPECT_NEAR(head["jawOpen"], 0.0f, 0.03f) << "lips that close, close";
    head.Go(1.0f);
    EXPECT_FALSE(head.face.Speaks());
    EXPECT_NEAR(head["mouthPucker"], 0.0f, 0.01f);
    EXPECT_NEAR(head["jawOpen"], 0.5f, 0.07f);
}

TEST(Face, ShapesTheModelItIsOn) {
    ecs::World world;
    const ecs::Entity model = world.Create();
    const FaceSet set = *animation::ParseFace(kFile, "test");
    EXPECT_FALSE(animation::GiveFace(world, model, set));
    world.Add<scene::MorphWeights>(model, scene::MorphWeights{.names = kTargets, .now = {}, .before = {}});
    world.Get<scene::MorphWeights>(model).now.resize(kTargets.size());
    ASSERT_TRUE(animation::GiveFace(world, model, set));
    world.Get<Face>(model).Wear("angry", 0.1f);
    for (int n = 0; n < 60; ++n) {
        animation::UpdateFaces(world, kFrame);
    }
    EXPECT_GT(world.Get<scene::MorphWeights>(model).now[0], 0.8f);
}

TEST(Face, FilesThatAreWrongSayWhere) {
    const auto fails = [](std::string_view json, std::string_view says) {
        const core::Result<FaceSet> face = animation::ParseFace(json, "her.face.json");
        ASSERT_FALSE(face.has_value());
        EXPECT_NE(core::Format(face.error()).find(says), std::string::npos) << core::Format(face.error());
    };
    fails("{", "her.face.json");
    fails("[]", "must be an object");
    fails(R"({"moods": {}})", "\"moods\" is not a known key");
    fails(R"({"expressions": {"angry": {"units": {"jawOpen": "much"}}}})", "\"angry\": \"jawOpen\" must be a number");
    fails(R"({"halves": {"a": 1}})", "must be the name of a target");
    EXPECT_FALSE(animation::ParseLips(R"([[1, "U", 1], [0, "U", 1]])", "line").has_value());
    EXPECT_FALSE(animation::ParseLips(R"([[1, "U"]])", "line").has_value());
    EXPECT_FALSE(animation::ParseLips(R"({})", "line").has_value());
}
