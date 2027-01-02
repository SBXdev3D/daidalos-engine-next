// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/animation/Pose.hpp>
#include <daidalos/ecs/Transform.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace daidalos;
using animation::kNoParent;
using resources::AnimationChannel;
using resources::AnimationData;
using resources::AnimationPath;

namespace {

constexpr float kTolerance = 1e-3f;

glm::vec3 PositionOf(const glm::mat4& matrix) {
    return glm::vec3(matrix[3]);
}

// An arm: a shoulder at the origin, an elbow 1 m along +X, a hand 1 m further.
struct Arm {
    std::vector<math::Transform> pose = std::vector<math::Transform>(3);
    std::vector<std::int32_t> parents{kNoParent, 0, 1};
    Arm() {
        pose[1].translation = {1.0f, 0.0f, 0.0f};
        pose[2].translation = {1.0f, 0.0f, 0.0f};
    }
    std::vector<glm::mat4> Model() const {
        std::vector<glm::mat4> model(pose.size());
        animation::ModelSpace(pose, parents, model);
        return model;
    }
};

float WeightOf(const std::vector<animation::BlendWeight>& weights, std::size_t point) {
    float total = 0.0f;
    for (const animation::BlendWeight& weight : weights) {
        if (weight.point == point) {
            total += weight.weight;
        }
    }
    return total;
}

AnimationChannel Move(std::uint32_t node, float seconds, glm::vec3 from, glm::vec3 to) {
    AnimationChannel channel;
    channel.node = node;
    channel.path = AnimationPath::Translation;
    channel.times = {0.0f, seconds};
    channel.values = {glm::vec4(from, 0.0f), glm::vec4(to, 0.0f)};
    return channel;
}

AnimationChannel Spin(std::uint32_t node, float degrees, float seconds) {
    AnimationChannel channel;
    channel.node = node;
    channel.path = AnimationPath::Rotation;
    channel.times = {0.0f, seconds};
    const glm::quat end = glm::angleAxis(glm::radians(degrees), glm::vec3(0.0f, 1.0f, 0.0f));
    channel.values = {{0.0f, 0.0f, 0.0f, 1.0f}, {end.x, end.y, end.z, end.w}};
    return channel;
}

} // namespace

TEST(PoseTest, ModelSpaceComposesThroughParents) {
    Arm arm;
    arm.pose[0].rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    const std::vector<glm::mat4> model = arm.Model();
    // Turned a quarter about Z, the arm points up.
    EXPECT_NEAR(PositionOf(model[2]).y, 2.0f, kTolerance);
    EXPECT_NEAR(PositionOf(model[2]).x, 0.0f, kTolerance);
}

TEST(BlendSpaceTest, OneDimensionBlendsTheTwoPointsAroundAndClampsAtTheEnds) {
    const animation::BlendSpace space =
        animation::MakeBlendSpace({{0, {0.0f, 0.0f}}, {1, {1.5f, 0.0f}}, {2, {5.0f, 0.0f}}});
    ASSERT_TRUE(space.OneDimensional());
    const auto walk = animation::BlendWeights(space, {0.75f, 0.0f});
    EXPECT_NEAR(WeightOf(walk, 0), 0.5f, kTolerance);
    EXPECT_NEAR(WeightOf(walk, 1), 0.5f, kTolerance);
    EXPECT_NEAR(WeightOf(animation::BlendWeights(space, {9.0f, 0.0f}), 2), 1.0f, kTolerance);
    EXPECT_NEAR(WeightOf(animation::BlendWeights(space, {-1.0f, 0.0f}), 0), 1.0f, kTolerance);
}

TEST(BlendSpaceTest, TwoDimensionsReproduceTheParameterInsideAndClampOutside) {
    // Standing in the middle, walking forward, back, left and right.
    const animation::BlendSpace space = animation::MakeBlendSpace(
        {{0, {0.0f, 0.0f}}, {1, {0.0f, 1.0f}}, {2, {0.0f, -1.0f}}, {3, {-1.0f, 0.0f}}, {4, {1.0f, 0.0f}}});
    ASSERT_FALSE(space.OneDimensional());
    EXPECT_EQ(space.triangles.size(), 4U);
    EXPECT_NEAR(WeightOf(animation::BlendWeights(space, {0.0f, 0.0f}), 0), 1.0f, kTolerance);
    // Inside, the weighted points are the parameter: forward and right at once.
    const glm::vec2 at{0.3f, 0.4f};
    const auto weights = animation::BlendWeights(space, at);
    glm::vec2 reproduced{0.0f};
    float total = 0.0f;
    for (const animation::BlendWeight& weight : weights) {
        reproduced += weight.weight * space.points[weight.point].position;
        total += weight.weight;
    }
    EXPECT_NEAR(total, 1.0f, kTolerance);
    EXPECT_NEAR(reproduced.x, at.x, kTolerance);
    EXPECT_NEAR(reproduced.y, at.y, kTolerance);
    // Outside, the nearest edge: far forward and right is between the forward and right points.
    const auto outside = animation::BlendWeights(space, {3.0f, 3.0f});
    EXPECT_NEAR(WeightOf(outside, 1) + WeightOf(outside, 4), 1.0f, kTolerance);
}

TEST(PoseTest, AMaskTakesTheNamedNodesAndWhatIsBelowThem) {
    // Hips, spine, arm under the spine, leg under the hips.
    const std::vector<std::int32_t> parents{kNoParent, 0, 1, 0};
    const std::vector<std::string> names{"hips", "spine", "arm", "leg"};
    const std::vector<std::string> roots{"spine"};
    const std::vector<float> mask = animation::MaskFrom(parents, names, roots);
    EXPECT_EQ(mask, (std::vector<float>{0.0f, 1.0f, 1.0f, 0.0f}));
}

TEST(PoseTest, AnAdditiveLayerAddsItsTurnOntoWhatPlaysBelow) {
    std::vector<math::Transform> base(1);
    base[0].rotation = glm::angleAxis(glm::radians(30.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    std::vector<math::Transform> reference(1);
    std::vector<math::Transform> layer(1);
    layer[0].rotation = glm::angleAxis(glm::radians(20.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    animation::AddOnto(base, layer, reference, {}, 0.5f);
    EXPECT_NEAR(glm::degrees(glm::angle(base[0].rotation)), 40.0f, 0.01f);
}

TEST(TwoBoneIkTest, TheHandReachesATargetInReachAndTheBonesKeepTheirLength) {
    Arm arm;
    const glm::vec3 target{1.2f, 0.9f, 0.3f};
    animation::SolveTwoBone(arm.pose, arm.parents, 0, 1, 2, target, {0.5f, 2.0f, 0.0f}, 1.0f);
    const std::vector<glm::mat4> model = arm.Model();
    EXPECT_NEAR(glm::distance(PositionOf(model[2]), target), 0.0f, kTolerance);
    EXPECT_NEAR(glm::distance(PositionOf(model[0]), PositionOf(model[1])), 1.0f, kTolerance);
    EXPECT_NEAR(glm::distance(PositionOf(model[1]), PositionOf(model[2])), 1.0f, kTolerance);
}

TEST(TwoBoneIkTest, TheElbowBendsTowardsThePole) {
    for (const float side : {1.0f, -1.0f}) {
        Arm arm;
        const glm::vec3 target{1.4f, 0.0f, 0.0f};
        const glm::vec3 pole{0.7f, 0.0f, side};
        animation::SolveTwoBone(arm.pose, arm.parents, 0, 1, 2, target, pole, 1.0f);
        const std::vector<glm::mat4> model = arm.Model();
        EXPECT_GT(PositionOf(model[1]).z * side, 0.5f) << "pole on side " << side;
        EXPECT_NEAR(glm::distance(PositionOf(model[2]), target), 0.0f, kTolerance);
    }
}

TEST(TwoBoneIkTest, AFarTargetStretchesTheArmTowardsItAndWeightZeroChangesNothing) {
    Arm arm;
    const std::vector<math::Transform> before = arm.pose;
    animation::SolveTwoBone(arm.pose, arm.parents, 0, 1, 2, {0.0f, 10.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, 0.0f);
    EXPECT_EQ(arm.pose[0].rotation, before[0].rotation);
    animation::SolveTwoBone(arm.pose, arm.parents, 0, 1, 2, {0.0f, 10.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, 1.0f);
    const glm::vec3 hand = PositionOf(arm.Model()[2]);
    EXPECT_GT(hand.y, 1.99f);
}

TEST(TwoBoneIkTest, AShoulderPutAtAPlaceTakesItsArmAlong) {
    Arm arm;
    const glm::vec3 shoulder = PositionOf(arm.Model()[0]);
    const glm::vec3 hand = PositionOf(arm.Model()[2]);
    const glm::vec3 goes(0.3f, -0.2f, 0.1f);
    animation::MoveNode(arm.pose, arm.parents, 0, shoulder + goes, 0.0f);
    EXPECT_NEAR(glm::distance(PositionOf(arm.Model()[0]), shoulder), 0.0f, kTolerance);
    animation::MoveNode(arm.pose, arm.parents, 0, shoulder + goes, 0.5f);
    EXPECT_NEAR(glm::distance(PositionOf(arm.Model()[0]), shoulder + (goes * 0.5f)), 0.0f, kTolerance);
    EXPECT_NEAR(glm::distance(PositionOf(arm.Model()[2]), hand + (goes * 0.5f)), 0.0f, kTolerance);
}

TEST(TwoBoneIkTest, AShoulderGoesAlongWithAnArmThatReachesFar) {
    Arm arm;
    const glm::vec3 shoulder = PositionOf(arm.Model()[0]);
    const float far = glm::distance(shoulder, PositionOf(arm.Model()[1])) * 2.0f + 0.2f;
    const glm::vec3 target = shoulder + glm::vec3(0.0f, far, 0.0f);
    animation::SolveTwoBone(arm.pose, arm.parents, 0, 1, 2, target, {1.0f, 0.0f, 0.0f}, 1.0f, 0.4f);
    EXPECT_NEAR(glm::distance(PositionOf(arm.Model()[2]), target), 0.0f, 0.01f);
    EXPECT_GT(PositionOf(arm.Model()[0]).y, shoulder.y + 0.19f);
    EXPECT_LT(PositionOf(arm.Model()[0]).y, shoulder.y + 0.41f);
}

TEST(LookAtTest, TheHeadTurnsTowardsTheTargetWithinItsLimit) {
    // A spine and a head above it, both looking along +Z.
    std::vector<math::Transform> pose(2);
    pose[1].translation = {0.0f, 0.5f, 0.0f};
    const std::vector<std::int32_t> parents{kNoParent, 0};
    const std::array<animation::LookJoint, 2> chain{{{0, 1.0f}, {1, 2.0f}}};
    const auto facing = [&] {
        std::vector<glm::mat4> model(2);
        animation::ModelSpace(pose, parents, model);
        return glm::normalize(glm::vec3(model[1] * glm::vec4(0.0f, 0.0f, 1.0f, 0.0f)));
    };
    // A target 45 degrees to the left at eye height: reached.
    animation::LookAt(pose, parents, chain, {0.0f, 0.0f, 1.0f}, {10.0f, 0.5f, 10.0f}, glm::radians(80.0f), 1.0f);
    EXPECT_NEAR(glm::degrees(std::acos(glm::dot(facing(), glm::normalize(glm::vec3(1.0f, 0.0f, 1.0f))))), 0.0f, 0.5f);
    // Behind: no further than the limit.
    pose = std::vector<math::Transform>(2);
    pose[1].translation = {0.0f, 0.5f, 0.0f};
    animation::LookAt(pose, parents, chain, {0.0f, 0.0f, 1.0f}, {0.0f, 0.5f, -10.0f}, glm::radians(60.0f), 1.0f);
    EXPECT_NEAR(glm::degrees(std::acos(glm::dot(facing(), glm::vec3(0.0f, 0.0f, 1.0f)))), 60.0f, 0.5f);
}

TEST(ClipEventTest, EventsArePassedOnceAndAcrossTheLoop) {
    const std::vector<animation::ClipEvent> events{{"left", 0.1f}, {"right", 0.6f}};
    std::vector<std::string> passed;
    animation::EventsPassed(events, 0.0f, 0.5f, false, passed);
    EXPECT_EQ(passed, std::vector<std::string>{"left"});
    passed.clear();
    animation::EventsPassed(events, 0.5f, 0.6f, false, passed);
    animation::EventsPassed(events, 0.6f, 0.7f, false, passed);
    EXPECT_EQ(passed, std::vector<std::string>{"right"});
    passed.clear();
    animation::EventsPassed(events, 0.9f, 0.2f, true, passed);
    EXPECT_EQ(passed, std::vector<std::string>{"left"});
}

namespace {

// A body: hips (root motion), a spine under them, an arm under the spine. Clips: "walk" moves the hips 2 m
// forward in 1 s, "run" 6 m in 0.5 s, "wave" turns the arm and the hips, "breathe" turns the spine.
class LayeredAnimatorTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::vector<AnimationData> clips(4);
        clips[0].name = "walk";
        clips[0].channels.push_back(Move(0, 1.0f, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 2.0f}));
        clips[1].name = "run";
        clips[1].channels.push_back(Move(0, 0.5f, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 3.0f}));
        clips[2].name = "wave";
        clips[2].channels.push_back(Spin(2, 90.0f, 1.0f));
        clips[2].channels.push_back(Spin(0, 90.0f, 1.0f));
        clips[3].name = "breathe";
        clips[3].channels.push_back(Spin(1, 10.0f, 1.0f));
        std::vector<math::Transform> rest(3);
        rest[0].translation = {0.0f, 1.0f, 0.0f};
        rest[1].translation = {0.0f, 0.5f, 0.0f};
        rest[2].translation = {0.5f, 0.0f, 0.0f};
        auto set = std::make_shared<const animation::ClipSet>(
            animation::MakeClipSet(clips, rest, {kNoParent, 0, 1}, {"hips", "spine", "arm"}));
        for (ecs::Entity& node : m_nodes) {
            node = m_world.Create();
            m_world.Add<ecs::LocalTransform>(node);
        }
        m_animator.emplace(set, std::vector<ecs::Entity>(m_nodes.begin(), m_nodes.end()));
    }

    const math::Transform& Node(std::size_t node) { return m_world.Get<ecs::LocalTransform>(m_nodes[node]); }

    void Step(float seconds) {
        m_animator->Advance(seconds);
        m_animator->Apply(m_world);
    }

    ecs::World m_world;
    std::array<ecs::Entity, 3> m_nodes;
    std::optional<animation::Animator> m_animator;
};

} // namespace

TEST_F(LayeredAnimatorTest, ABlendSpacePlaysItsClipsInStep) {
    auto space = std::make_shared<const animation::BlendSpace>(
        animation::MakeBlendSpace({{0, {1.0f, 0.0f}}, {1, {3.0f, 0.0f}}}));
    ASSERT_TRUE(m_animator->PlayBlend(space));
    m_animator->SetParameter({2.0f, 0.0f});
    // Halfway: the cycle lasts (1 + 0.5) / 2 = 0.75 s; a third of it in, each clip is a third of its way.
    Step(0.25f);
    EXPECT_NEAR(Node(0).translation.z, 0.5f * ((2.0f / 3.0f) + 1.0f), kTolerance);
}

TEST_F(LayeredAnimatorTest, AWalkIsPutWhereItsStepsAre) {
    m_animator->Play("walk", {.speed = 0.0f, .fade = 0.0f});
    m_animator->SetPhase(1.25f);
    Step(0.1f);
    EXPECT_NEAR(Node(0).translation.z, 0.5f, kTolerance);
    m_animator->SetPhase(-0.25f);
    Step(0.1f);
    EXPECT_NEAR(Node(0).translation.z, 1.5f, kTolerance);
    // The same share of each clip of a space.
    ASSERT_TRUE(m_animator->PlayBlend(std::make_shared<const animation::BlendSpace>(
                                          animation::MakeBlendSpace({{0, {1.0f, 0.0f}}, {1, {3.0f, 0.0f}}})),
                                      {.speed = 0.0f, .fade = 0.0f}));
    m_animator->SetParameter({1.0f, 0.0f});
    m_animator->SetPhase(0.5f);
    Step(0.1f);
    EXPECT_NEAR(Node(0).translation.z, 1.0f, kTolerance);
    m_animator->SetPhase(0.5f, 7); // No such layer: nothing.
}

TEST_F(LayeredAnimatorTest, NodesAreTurnedOnTopOfTheClipsAndPosedInTheirPlace) {
    m_animator->Play("wave", {.loop = false, .fade = 0.0f});
    const glm::quat left = glm::angleAxis(glm::radians(30.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    m_animator->SetAdded({{.node = 1, .turn = left}, {.node = 99, .turn = left}});
    Step(1.0f);
    // About the model's own axis, whatever the hips under it have turned by.
    const auto turned = [&](std::size_t node) { return glm::quat_cast(glm::mat3(m_animator->ModelPose()[node])); };
    EXPECT_NEAR(glm::degrees(glm::angle(turned(1) * glm::inverse(left * turned(0)))), 0.0f, 0.1f);
    // A node that no clip moves, half way to a pose of its own.
    m_animator->SetAdded({});
    m_animator->SetPosed({{.node = 1, .rotation = left, .weight = 0.5f}});
    Step(0.0f);
    EXPECT_NEAR(glm::degrees(glm::angle(Node(1).rotation)), 15.0f, 0.1f);
    m_animator->SetPosed({});
    Step(0.0f);
}

TEST_F(LayeredAnimatorTest, ALayerPlaysOnlyWithinItsMaskAndFadesByItsWeight) {
    m_animator->Play("walk");
    const std::size_t upper = m_animator->AddLayer({.roots = {"spine"}});
    ASSERT_TRUE(m_animator->Play("wave", {.loop = false, .fade = 0.0f}, upper));
    Step(1.0f);
    // The arm turns, the hips don't: they are below the mask's root.
    EXPECT_NEAR(glm::degrees(glm::angle(Node(2).rotation)), 90.0f, 0.01f);
    EXPECT_NEAR(glm::degrees(glm::angle(Node(0).rotation)), 0.0f, 0.01f);
    m_animator->SetLayerWeight(upper, 0.0f, 1.0f);
    Step(0.5f);
    EXPECT_NEAR(glm::degrees(glm::angle(Node(2).rotation)), 45.0f, 0.5f);
}

TEST_F(LayeredAnimatorTest, AnAdditiveLayerAddsOntoTheBase) {
    const std::size_t breath = m_animator->AddLayer({.additive = true});
    m_animator->Play("wave", {.loop = false, .fade = 0.0f});
    m_animator->Play("breathe", {.loop = false, .fade = 0.0f}, breath);
    Step(1.0f);
    EXPECT_NEAR(glm::degrees(glm::angle(Node(1).rotation)), 10.0f, 0.01f);
    EXPECT_NEAR(glm::degrees(glm::angle(Node(2).rotation)), 90.0f, 0.01f);
}

TEST_F(LayeredAnimatorTest, RootMotionPlaysInPlaceAndIsTakenByTheGame) {
    ASSERT_TRUE(m_animator->SetRootMotion("hips"));
    m_animator->Play("walk");
    Step(0.5f);
    EXPECT_NEAR(m_animator->TakeRootMotion().translation.z, 1.0f, kTolerance);
    EXPECT_NEAR(Node(0).translation.z, 0.0f, kTolerance);
    EXPECT_NEAR(Node(0).translation.y, 1.0f, kTolerance);
    // Across the loop, the cycle's travel is kept: 0.5 s more, then 0.25 into the next cycle.
    Step(0.75f);
    EXPECT_NEAR(m_animator->TakeRootMotion().translation.z, 1.5f, kTolerance);
    EXPECT_NEAR(m_animator->TakeRootMotion().translation.z, 0.0f, kTolerance);
}

TEST_F(LayeredAnimatorTest, EventsAreTakenAsTheClipPassesThem) {
    m_animator->SetEvents("walk", {{"right_foot", 0.75f}, {"left_foot", 0.25f}});
    m_animator->Play("walk");
    Step(0.5f);
    EXPECT_EQ(m_animator->TakeEvents(), std::vector<std::string>{"left_foot"});
    // On to 0.3 s into the next cycle: the right foot, then the left again.
    Step(0.8f);
    EXPECT_EQ(m_animator->TakeEvents(), (std::vector<std::string>{"right_foot", "left_foot"}));
    EXPECT_TRUE(m_animator->TakeEvents().empty());
}

TEST_F(LayeredAnimatorTest, TwoBoneIkReachesATargetInTheWorld) {
    // The model stands 10 m along X in the world. The chain is hips, spine, arm: the arm's end is the "hand".
    m_animator->Play("breathe", {.speed = 0.0f});
    const std::optional<std::size_t> chain = m_animator->AddTwoBoneIk("hips", "spine", "arm");
    ASSERT_TRUE(chain.has_value());
    const glm::mat4 placed = glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 0.0f, 0.0f));
    const glm::vec3 target{10.6f, 1.6f, 0.2f};
    m_animator->SetIkTarget(*chain, target, {10.0f, 1.3f, 2.0f}, 1.0f);
    m_animator->Advance(0.0f);
    m_animator->Apply(m_world, placed);
    const glm::vec3 hand = glm::vec3(placed * m_animator->ModelPose()[2][3]);
    EXPECT_NEAR(glm::distance(hand, target), 0.0f, kTolerance);
}

TEST_F(LayeredAnimatorTest, TheAnimatedPoseIsWhereTheClipsPutTheNodesBeforeIk) {
    // ADR-0144: a game that aims IK from the bent pose chases its own result; the pose before IK stays put.
    m_animator->Play("breathe", {.speed = 0.0f});
    const std::optional<std::size_t> chain = m_animator->AddTwoBoneIk("hips", "spine", "arm");
    ASSERT_TRUE(chain.has_value());
    m_animator->SetIkTarget(*chain, {0.3f, 1.8f, 0.3f}, {0.0f, 1.5f, 2.0f}, 1.0f);
    for (int frame = 0; frame < 3; ++frame) {
        m_animator->Advance(0.0f);
        m_animator->Apply(m_world);
        EXPECT_NEAR(glm::distance(glm::vec3(m_animator->AnimatedModelPose()[2][3]), glm::vec3(0.5f, 1.5f, 0.0f)), 0.0f,
                    kTolerance);
        EXPECT_NEAR(glm::distance(glm::vec3(m_animator->ModelPose()[2][3]), glm::vec3(0.3f, 1.8f, 0.3f)), 0.0f,
                    kTolerance);
    }
}

TEST_F(LayeredAnimatorTest, ABoneTakesAShareOfTheRollOfTheOneBelowIt) {
    // A forearm turns with its hand: the hand is as it was told and where it was, the roll between the two is less.
    m_animator->Play("breathe", {.speed = 0.0f});
    m_animator->Advance(0.0f);
    m_animator->Apply(m_world);
    const auto facing = [this](std::size_t node) { return glm::quat_cast(glm::mat3(m_animator->ModelPose()[node])); };
    const auto between = [&facing] { return glm::inverse(facing(1)) * facing(2); };
    const glm::quat rest = between();
    const glm::vec3 place(m_animator->ModelPose()[2][3]);
    const glm::vec3 along = glm::normalize(place - glm::vec3(m_animator->ModelPose()[1][3]));
    const glm::quat asked = glm::angleAxis(1.2f, along) * facing(2);
    for (const float shares : {0.0f, 0.5f}) {
        m_animator->SetTurned(
            {{.node = 2, .against = 0, .rotation = glm::inverse(facing(0)) * asked, .weight = 1.0f, .shares = shares}});
        m_animator->Advance(0.0f);
        m_animator->Apply(m_world);
        EXPECT_NEAR(std::abs(glm::dot(facing(2), asked)), 1.0f, kTolerance);
        EXPECT_NEAR(glm::distance(glm::vec3(m_animator->ModelPose()[2][3]), place), 0.0f, kTolerance);
        EXPECT_NEAR(glm::angle(glm::normalize(between() * glm::inverse(rest))), 1.2f * (1.0f - shares), 0.01f);
    }
}
