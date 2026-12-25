// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Ragdolls.hpp>
#include <daidalos/scene/Reactions.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

using namespace daidalos;
using namespace daidalos::scene;

namespace {

constexpr float kStep = 1.0f / 60.0f;

constexpr std::string_view kFile = R"({
  "mass": 60,
  "parts": [
    {"bone": "Hips", "shape": "box", "size": [0.3, 0.18, 0.2], "mass": 0.3},
    {"bone": "Chest", "shape": "box", "size": [0.34, 0.4, 0.2], "center": [0, 0.2, 0], "mass": 0.35,
     "swing": [40, 40], "limits": [-30, 30]},
    {"bone": "Arm", "shape": "capsule", "size": [0.1, 0.5, 0.1], "center": [0, 0.25, 0], "mass": 0.08,
     "swing": [100, 100], "limits": [-60, 60]},
    {"bone": "Leg", "shape": "capsule", "size": [0.14, 0.8, 0.14], "center": [0, 0.4, 0], "mass": 0.2,
     "swing": [70, 35], "limits": [-25, 25]}
  ]
})";

enum Bone : std::uint8_t { kHips, kSpine, kChest, kArm, kLeg };

const glm::vec3 kX(1.0f, 0.0f, 0.0f);
const glm::vec3 kY(0.0f, 1.0f, 0.0f);
const glm::vec3 kZ(0.0f, 0.0f, 1.0f);

/// A body of five bones: an arm held out sideways, a leg, and a spine between the hips and the chest that no part
/// moves. Its clips stand it, and lay it on its back and on its front.
class LivingBody : public ::testing::Test {
protected:
    void SetUp() override {
        const core::Result<RagdollFile> file = ParseRagdoll(kFile);
        ASSERT_TRUE(file.has_value()) << core::Format(file.error());
        m_file = *file;
        m_model = m_world.Create();
        ecs::LocalTransform placed;
        placed.translation = glm::vec3(3.0f, 0.0f, -2.0f);
        placed.rotation = glm::angleAxis(0.7f, kY);
        m_world.Add<ecs::LocalTransform>(m_model, placed);
        const glm::quat none(1.0f, 0.0f, 0.0f, 0.0f);
        Add("Hips", -1, glm::vec3(0.0f, 0.95f, 0.0f), none);
        Add("Spine", kHips, glm::vec3(0.0f, 0.1f, 0.0f), none);
        Add("Chest", kSpine, glm::vec3(0.0f, 0.1f, 0.0f), none);
        Add("Arm", kChest, glm::vec3(0.2f, 0.35f, 0.0f), glm::angleAxis(glm::radians(-90.0f), kZ));
        Add("Leg", kHips, glm::vec3(0.1f, -0.05f, 0.0f), glm::angleAxis(glm::radians(180.0f), kX));

        auto clips = std::make_shared<animation::ClipSet>();
        clips->restPose = m_rest;
        clips->parents = {-1, kHips, kSpine, kChest, kHips};
        clips->names = {"Hips", "Spine", "Chest", "Arm", "Leg"};
        clips->clips.push_back(Clip("stand", glm::vec3(0.0f, 0.95f, 0.0f), none));
        // The body's front is its -Z.
        clips->clips.push_back(Clip("up_back", glm::vec3(0.0f, 0.1f, 0.0f), glm::angleAxis(glm::radians(90.0f), kX)));
        clips->clips.push_back(Clip("up_front", glm::vec3(0.0f, 0.1f, 0.0f), glm::angleAxis(glm::radians(-90.0f), kX)));
        m_world.Add<animation::Animator>(m_model, std::move(clips), m_bones);
        Animator().Play("stand", {.fade = 0.0f});
        Draw(0.0f);
    }

    static animation::Clip Clip(const char* name, const glm::vec3& at, const glm::quat& turned) {
        animation::Clip clip;
        clip.name = name;
        clip.duration = 1.0f;
        clip.channels.push_back({.node = kHips,
                                 .path = resources::AnimationPath::Translation,
                                 .times = {0.0f, 1.0f},
                                 .values = {glm::vec4(at, 0.0f), glm::vec4(at, 0.0f)}});
        const glm::vec4 value(turned.x, turned.y, turned.z, turned.w);
        clip.channels.push_back({.node = kHips,
                                 .path = resources::AnimationPath::Rotation,
                                 .times = {0.0f, 1.0f},
                                 .values = {value, value}});
        // Clips move every bone, as a character's do: those that stay in their place too.
        clip.targets = {kHips, kSpine, kChest, kArm, kLeg};
        return clip;
    }

    void Add(const char* name, int parent, const glm::vec3& at, const glm::quat& rotation) {
        const ecs::Entity bone = m_world.Create();
        ecs::LocalTransform local;
        local.translation = at;
        local.rotation = rotation;
        m_world.Add<ecs::LocalTransform>(bone, local);
        m_world.Add<NodeName>(bone, name);
        ASSERT_TRUE(m_world.SetParent(bone, parent < 0 ? m_model : m_bones[static_cast<std::size_t>(parent)]));
        m_bones.push_back(bone);
        m_rest.push_back(local);
    }

    void Draw(float delta) {
        ShowReactions(m_world, 1.0f);
        animation::UpdateAnimators(m_world, delta);
        ecs::PropagateTransforms(m_world);
    }

    void Run(float seconds) {
        for (float time = 0.0f; time < seconds; time += kStep) {
            DriveReactions(m_world, m_physics, kStep);
            m_physics.Step(kStep);
            ReadReactions(m_world, m_physics, kStep);
            UpdateRagdolls(m_world, m_physics, kStep);
            Draw(kStep);
        }
    }

    [[nodiscard]] animation::Animator& Animator() { return m_world.Get<animation::Animator>(m_model); }
    [[nodiscard]] glm::mat4 Placed(Bone bone) { return m_world.Get<ecs::WorldTransform>(m_bones[bone]).matrix; }
    [[nodiscard]] glm::vec3 At(Bone bone) { return Placed(bone)[3]; }
    /// The way a bone points, its length away from its start.
    [[nodiscard]] glm::vec3 Points(Bone bone) { return glm::normalize(glm::vec3(Placed(bone)[1])); }
    [[nodiscard]] glm::vec3 InWorld(const glm::vec3& direction) {
        return m_world.Get<ecs::LocalTransform>(m_model).rotation * direction;
    }

    ecs::World m_world;
    physics::PhysicsWorld m_physics;
    RagdollFile m_file;
    ecs::Entity m_model;
    std::vector<ecs::Entity> m_bones;
    std::vector<math::Transform> m_rest;
};

float Degrees(const glm::vec3& a, const glm::vec3& b) {
    return glm::degrees(std::acos(std::clamp(glm::dot(a, b), -1.0f, 1.0f)));
}

} // namespace

TEST_F(LivingBody, ABlowBendsItWhereItLandsAndItsClipsTakeItBack) {
    const glm::vec3 upright = Points(kChest);
    const glm::vec3 leg = Points(kLeg);
    const glm::vec3 hips = At(kHips);
    const glm::vec3 back = InWorld(kZ);
    ASSERT_TRUE(Strike(m_world, m_physics, m_model, m_file, At(kChest) + (kY * 0.3f), back * 20.0f).has_value());
    float most = 0.0f;
    for (int step = 0; step < 20; ++step) {
        Run(kStep * 0.5f);
        if (Degrees(Points(kChest), upright) > most) {
            most = Degrees(Points(kChest), upright);
            EXPECT_GT(glm::dot(Points(kChest), back), 0.0f) << "It bends the way the blow goes";
        }
        // What carries it keeps to its clip.
        EXPECT_LT(Degrees(Points(kLeg), leg), 0.1f);
        EXPECT_LT(glm::distance(At(kHips), hips), 1e-3f);
    }
    EXPECT_GT(most, 5.0f);
    EXPECT_LT(most, 45.0f);
    Run(1.0f);
    EXPECT_FALSE(m_world.Has<Reaction>(m_model));
    EXPECT_EQ(m_physics.RagdollCount(), 0u);
    EXPECT_LT(Degrees(Points(kChest), upright), 0.1f);
}

TEST_F(LivingBody, ABlowOnALegThrowsTheRestTheOtherWay) {
    const glm::vec3 back = InWorld(kZ);
    ASSERT_TRUE(Strike(m_world, m_physics, m_model, m_file, At(kLeg) - (kY * 0.05f), back * 20.0f).has_value());
    Run(0.15f);
    EXPECT_LT(glm::dot(Points(kChest), back), -0.03f);
    // And one whose legs are said to give, on that leg.
    StopReacting(m_world, m_physics, m_model);
    Draw(0.0f);
    const glm::vec3 leg = Points(kLeg);
    ASSERT_TRUE(Strike(m_world, m_physics, m_model, m_file, At(kLeg) - (kY * 0.5f), back * 20.0f, {.gives = {"Leg"}}));
    Run(0.15f);
    EXPECT_GT(Degrees(Points(kLeg), leg), 2.0f);
}

TEST_F(LivingBody, NothingInTheWorldMeetsWhatReactsInABody) {
    ASSERT_TRUE(Strike(m_world, m_physics, m_model, m_file, At(kChest), InWorld(kZ)).has_value());
    ASSERT_EQ(m_physics.RagdollCount(), 1u);
    EXPECT_FALSE(m_physics.CastRay(At(kChest) + glm::vec3(0.0f, 0.2f, 3.0f), -kZ, 6.0f).has_value());
    // Another body in the same place, and a loose object: none of them moves another.
    const core::Result<physics::BodyId> box =
        m_physics.AddDynamicBox(glm::vec3(0.1f), 5.0f, {.translation = At(kChest) + (kY * 0.2f)});
    ASSERT_TRUE(box.has_value());
    m_physics.Step(kStep);
    EXPECT_TRUE(m_physics.Contacts().empty());
    EXPECT_LT(std::abs(m_physics.BodyPosition(*box).x - At(kChest).x), 1e-4f);
}

TEST_F(LivingBody, ALimbThatHangsStaysSoAndTheRestIsTheClips) {
    const glm::vec3 upright = Points(kChest);
    EXPECT_LT(std::abs(Points(kArm).y), 0.01f) << "Held out sideways";
    ASSERT_TRUE(LetHang(m_world, m_physics, m_model, m_file, "Arm").has_value());
    Run(2.5f);
    ASSERT_TRUE(m_world.Has<Reaction>(m_model));
    EXPECT_LT(Points(kArm).y, -0.8f) << "It hangs";
    EXPECT_LT(Degrees(Points(kChest), upright), 0.1f);
    // Still, after a blow.
    ASSERT_TRUE(Strike(m_world, m_physics, m_model, m_file, At(kChest) + (kY * 0.3f), InWorld(kZ) * 20.0f));
    Run(2.5f);
    ASSERT_TRUE(m_world.Has<Reaction>(m_model));
    EXPECT_LT(Points(kArm).y, -0.8f);
    EXPECT_EQ(LetHang(m_world, m_physics, m_model, m_file, "Tail").error().code, core::ErrorCode::NotFound);
}

TEST_F(LivingBody, OneThatFallsReactsNoMore) {
    ASSERT_TRUE(Strike(m_world, m_physics, m_model, m_file, At(kChest), InWorld(kZ) * 20.0f).has_value());
    Run(0.1f);
    const glm::vec3 bent = Points(kChest);
    ASSERT_TRUE(StartRagdoll(m_world, m_physics, m_model, m_file).has_value());
    EXPECT_FALSE(m_world.Has<Reaction>(m_model));
    EXPECT_EQ(m_physics.RagdollCount(), 1u);
    // It falls from how the blow had bent it.
    UpdateRagdolls(m_world, m_physics, 0.0f);
    ecs::PropagateTransforms(m_world);
    EXPECT_LT(Degrees(Points(kChest), bent), 0.5f);
}

TEST_F(LivingBody, ItGetsUpFromWhereItLiesOnItsBackOrItsFront) {
    constexpr std::array<std::string_view, 3> kClips{"up_back", "up_front", "up_side"};
    EXPECT_FALSE(FindWayUp(m_world, m_model, kClips).has_value()) << "It stands";
    EXPECT_FALSE(RaiseRagdoll(m_world, m_physics, m_model, {}, 0.3f).has_value());
    const std::array<glm::vec3, 4> floor{glm::vec3(-20.0f, 0.0f, -20.0f), glm::vec3(-20.0f, 0.0f, 20.0f),
                                         glm::vec3(20.0f, 0.0f, 20.0f), glm::vec3(20.0f, 0.0f, -20.0f)};
    const std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
    ASSERT_TRUE(m_physics.AddStaticMesh(floor, indices).has_value());
    for (const float way : {1.0f, -1.0f}) {
        ASSERT_TRUE(StartRagdoll(m_world, m_physics, m_model, m_file, InWorld(kZ) * way * 3.0f).has_value());
        const physics::RagdollHandle fallen = m_world.Get<Ragdoll>(m_model).handle;
        for (const physics::BodyId part : m_physics.RagdollParts(fallen)) {
            m_physics.SetBodyVelocity(part, InWorld(kZ) * way * 1.5f, InWorld(kX) * way * 2.5f);
        }
        Run(3.0f);
        const bool onItsBack = Placed(kChest)[2].y < 0.0f;
        const std::optional<WayUp> up = FindWayUp(m_world, m_model, kClips);
        ASSERT_TRUE(up.has_value());
        EXPECT_EQ(up->clip, onItsBack ? "up_back" : "up_front");
        EXPECT_LT(up->error, 0.35f);
        EXPECT_NEAR(glm::length(glm::vec3(up->place.rotation * kY) - kY), 0.0f, 1e-4f) << "Turned about up only";
        // Raised, its bones are where they lay, though its model stands elsewhere.
        const std::array<glm::vec3, 3> lay{At(kHips), At(kChest), At(kArm)};
        ASSERT_TRUE(RaiseRagdoll(m_world, m_physics, m_model, up->place, 0.4f).has_value());
        static_cast<math::Transform&>(m_world.Get<ecs::LocalTransform>(m_model)) = up->place;
        EXPECT_FALSE(m_world.Has<Ragdoll>(m_model));
        ASSERT_TRUE(Animator().Play(up->clip, {.loop = false, .fade = 0.0f, .restart = true}));
        Draw(0.0f);
        EXPECT_LT(glm::distance(At(kHips), lay[0]), 1e-3f);
        EXPECT_LT(glm::distance(At(kChest), lay[1]), 1e-3f);
        EXPECT_LT(glm::distance(At(kArm), lay[2]), 1e-3f);
        // And then its clip's.
        Run(0.6f);
        const glm::vec3 begins = glm::vec3(math::ToMatrix(up->place) * glm::vec4(0.0f, 0.1f, 0.0f, 1.0f));
        EXPECT_LT(glm::distance(At(kHips), begins), 1e-3f);
        ASSERT_TRUE(Animator().Play("stand", {.fade = 0.0f}));
        Draw(0.0f);
    }
}
