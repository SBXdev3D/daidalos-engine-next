// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/audio/Audio.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/scene/Bodies.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Ragdolls.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

using namespace daidalos;
using namespace daidalos::scene;

namespace {

constexpr float kStep = 1.0f / 60.0f;

// Eight parts of a body whose bones are in centimeters under a node scaled by 0.01, as Mixamo's are. Lengths here
// are meters, in the model's frame.
constexpr std::string_view kFile = R"({
  "mass": 60,
  "friction": 0.9,
  "parts": [
    {"bone": "Hips", "shape": "box", "size": [0.3, 0.18, 0.2], "mass": 0.2},
    {"bone": "Spine", "shape": "capsule", "size": [0.22, 0.2, 0.22], "center": [0, 0.1, 0], "mass": 0.15,
     "swing": [25, 20], "limits": [-20, 20], "friction": 15},
    {"bone": "Chest", "shape": "box", "size": [0.34, 0.25, 0.2], "center": [0, 0.12, 0], "mass": 0.25,
     "swing": [15, 10], "limits": [-15, 15], "friction": 15},
    {"bone": "Head", "shape": "sphere", "size": [0.2, 0.2, 0.2], "center": [0, 0.1, 0], "mass": 0.08,
     "swing": [40, 30], "limits": [-50, 50], "friction": 4},
    {"bone": "LeftUpLeg", "shape": "capsule", "size": [0.14, 0.45, 0.14], "center": [0, 0.22, 0], "mass": 0.1,
     "swing": [70, 35], "limits": [-25, 25], "friction": 6},
    {"bone": "LeftLeg", "shape": "capsule", "size": [0.11, 0.45, 0.11], "center": [0, 0.22, 0], "mass": 0.06,
     "joint": "hinge", "axis": [1, 0, 0], "across": [0, 1, 0], "limits": [-140, 0], "friction": 3},
    {"bone": "RightUpLeg", "shape": "capsule", "size": [0.14, 0.45, 0.14], "center": [0, 0.22, 0], "mass": 0.1,
     "swing": [70, 35], "limits": [-25, 25], "friction": 6},
    {"bone": "RightLeg", "shape": "capsule", "size": [0.11, 0.45, 0.11], "center": [0, 0.22, 0], "mass": 0.06,
     "joint": "hinge", "axis": [1, 0, 0], "across": [0, 1, 0], "limits": [-140, 0], "friction": 3}
  ]
})";

/// A model like the zombie's: a root, an armature scaled to centimeters, and bones, one of them (Spine1) between
/// two parts with no part of its own.
class RagdollModel : public ::testing::Test {
protected:
    void SetUp() override {
        const core::Result<RagdollFile> file = ParseRagdoll(kFile, "test.ragdoll.json");
        ASSERT_TRUE(file.has_value()) << core::Format(file.error());
        m_file = *file;

        m_root = m_world.Create();
        ecs::LocalTransform placed;
        placed.translation = glm::vec3(2.0f, 0.0f, 1.0f);
        placed.rotation = glm::angleAxis(0.5f, glm::vec3(0.0f, 1.0f, 0.0f));
        m_world.Add<ecs::LocalTransform>(m_root, placed);

        const glm::quat down = glm::angleAxis(glm::pi<float>(), glm::vec3(0.0f, 0.0f, 1.0f));
        const glm::quat none(1.0f, 0.0f, 0.0f, 0.0f);
        Add("Armature", -1, glm::vec3(0.0f), none, glm::vec3(0.01f));
        Add("Hips", 0, glm::vec3(0.0f, 95.0f, 0.0f), none);
        Add("Spine", 1, glm::vec3(0.0f, 10.0f, 0.0f), none);
        Add("Spine1", 2, glm::vec3(0.0f, 12.0f, 0.0f), none);
        Add("Chest", 3, glm::vec3(0.0f, 10.0f, 0.0f), none);
        Add("Head", 4, glm::vec3(0.0f, 28.0f, 0.0f), none);
        Add("LeftUpLeg", 1, glm::vec3(10.0f, -5.0f, 0.0f), down);
        Add("LeftLeg", 6, glm::vec3(0.0f, 45.0f, 0.0f), none);
        Add("RightUpLeg", 1, glm::vec3(-10.0f, -5.0f, 0.0f), down);
        Add("RightLeg", 8, glm::vec3(0.0f, 45.0f, 0.0f), none);

        auto clips = std::make_shared<animation::ClipSet>();
        clips->restPose = m_rest;
        m_world.Add<animation::Animator>(m_root, std::move(clips), m_bones);

        // Floor at y = 0.
        const std::array<glm::vec3, 4> positions{glm::vec3(-20.0f, 0.0f, -20.0f), glm::vec3(-20.0f, 0.0f, 20.0f),
                                                 glm::vec3(20.0f, 0.0f, 20.0f), glm::vec3(20.0f, 0.0f, -20.0f)};
        const std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
        ASSERT_TRUE(m_physics.AddStaticMesh(positions, indices).has_value());
    }

    void Add(const char* name, int parent, const glm::vec3& at, const glm::quat& rotation,
             const glm::vec3& scale = glm::vec3(1.0f)) {
        const ecs::Entity bone = m_world.Create();
        ecs::LocalTransform local;
        local.translation = at;
        local.rotation = rotation;
        local.scale = scale;
        m_world.Add<ecs::LocalTransform>(bone, local);
        m_world.Add<NodeName>(bone, name);
        ASSERT_TRUE(
            m_world.SetParent(bone, parent < 0 ? m_root : m_bones[static_cast<std::size_t>(parent)]).has_value());
        m_bones.push_back(bone);
        m_rest.push_back(local);
    }

    [[nodiscard]] ecs::LocalTransform& Local(std::size_t bone) {
        return m_world.Get<ecs::LocalTransform>(m_bones[bone]);
    }

    [[nodiscard]] glm::vec3 WorldPosition(std::size_t bone) {
        ecs::PropagateTransforms(m_world);
        return glm::vec3(m_world.Get<ecs::WorldTransform>(m_bones[bone]).matrix[3]);
    }

    ecs::World m_world;
    physics::PhysicsWorld m_physics;
    RagdollFile m_file;
    ecs::Entity m_root;
    std::vector<ecs::Entity> m_bones;
    std::vector<math::Transform> m_rest;
};

void ExpectSame(const math::Transform& a, const math::Transform& b, const char* what) {
    EXPECT_LT(glm::length(a.translation - b.translation), 1e-3f) << what;
    EXPECT_GT(std::abs(glm::dot(a.rotation, b.rotation)), 0.9999f) << what;
    EXPECT_LT(glm::length(a.scale - b.scale), 1e-4f) << what;
}

std::string ErrorOf(std::string_view json) {
    const core::Result<RagdollFile> file = ParseRagdoll(json, "bad.ragdoll.json");
    return file.has_value() ? std::string("no error") : file.error().message;
}

} // namespace

TEST(RagdollFile, ReadsPartsInRadiansAndShares) {
    const core::Result<RagdollFile> file = ParseRagdoll(kFile);
    ASSERT_TRUE(file.has_value());
    EXPECT_EQ(file->mass, 60.0f);
    EXPECT_EQ(file->material.friction, 0.9f);
    ASSERT_EQ(file->parts.size(), 8u);
    const RagdollFilePart& knee = file->parts[5];
    EXPECT_EQ(knee.bone, "LeftLeg");
    EXPECT_EQ(knee.shape.kind, physics::ShapeKind::Capsule);
    EXPECT_EQ(knee.joint, physics::RagdollJointKind::Hinge);
    EXPECT_NEAR(knee.lowest, glm::radians(-140.0f), 1e-5f);
    EXPECT_EQ(knee.highest, 0.0f);
    EXPECT_NEAR(file->parts[1].swing.x, glm::radians(25.0f), 1e-5f);
    EXPECT_EQ(file->parts[1].shape.center, glm::vec3(0.0f, 0.1f, 0.0f));
}

TEST(RagdollFile, SaysWhatIsWrongAndWhere) {
    EXPECT_NE(ErrorOf("[").find("bad.ragdoll.json: not JSON"), std::string::npos);
    EXPECT_NE(ErrorOf(R"({"parts": []})").find("\"parts\" must be a list of parts"), std::string::npos);
    EXPECT_NE(ErrorOf(R"({"mass": 50})").find("\"parts\" is missing"), std::string::npos);
    EXPECT_NE(ErrorOf(R"({"parts": [{"size": [1, 1, 1]}]})").find("part 0: \"bone\" is missing"), std::string::npos);
    EXPECT_NE(ErrorOf(R"({"parts": [{"bone": "Hips"}]})").find("part 0: \"size\" is missing"), std::string::npos);
    EXPECT_NE(ErrorOf(R"({"parts": [{"bone": "Hips", "size": [1, 1, 1], "shape": "hull"}]})")
                  .find("part 0: \"shape\" must be box, sphere, cylinder or capsule"),
              std::string::npos);
    EXPECT_NE(ErrorOf(R"({"parts": [{"bone": "Hips", "size": [1, 1, 1]}, {"bone": "Leg", "size": [1, 1, 1],
                       "limits": [10, 20]}]})")
                  .find("part 1: \"limits\" must go from -180 to 0 degrees"),
              std::string::npos);
    EXPECT_NE(ErrorOf(R"({"parts": [{"bone": "Hips", "size": [1, 1, 1], "colour": 1}]})")
                  .find("part 0: \"colour\" is not a known key"),
              std::string::npos);
    EXPECT_NE(ErrorOf(R"({"parts": [{"bone": "Hips", "size": [1, 1, 1]}, {"bone": "Hips", "size": [1, 1, 1]}]})")
                  .find("parts 0 and 1 move the same bone"),
              std::string::npos);
    EXPECT_NE(ErrorOf(R"({"parts": [{"bone": "Hips", "size": [1, 0, 1]}]})").find("must be more than 0"),
              std::string::npos);
}

TEST_F(RagdollModel, NeedsAnAnimatorAndItsBones) {
    RagdollFile missing = m_file;
    missing.parts[3].bone = "Tail";
    const core::Result<void> noBone = StartRagdoll(m_world, m_physics, m_root, missing);
    ASSERT_FALSE(noBone.has_value());
    EXPECT_EQ(noBone.error().code, core::ErrorCode::NotFound);
    EXPECT_NE(noBone.error().message.find("\"Tail\""), std::string::npos);

    RagdollFile outOfOrder = m_file;
    std::swap(outOfOrder.parts[4], outOfOrder.parts[5]);
    EXPECT_FALSE(StartRagdoll(m_world, m_physics, m_root, outOfOrder).has_value());
    EXPECT_EQ(m_physics.RagdollCount(), 0u);

    m_world.Remove<animation::Animator>(m_root);
    EXPECT_EQ(StartRagdoll(m_world, m_physics, m_root, m_file).error().code, core::ErrorCode::InvalidArgument);
}

TEST_F(RagdollModel, ThePoseGoesToTheBodiesAndBack) {
    // Died with a knee bent and the chest turned, which the rest pose does not have.
    Local(7).rotation = glm::angleAxis(-0.8f, glm::vec3(1.0f, 0.0f, 0.0f));
    Local(4).rotation = glm::angleAxis(0.3f, glm::vec3(0.0f, 1.0f, 0.0f));
    std::vector<math::Transform> before;
    for (std::size_t bone = 0; bone < m_bones.size(); ++bone) {
        before.push_back(Local(bone));
    }
    ASSERT_TRUE(StartRagdoll(m_world, m_physics, m_root, m_file).has_value());
    EXPECT_FALSE(m_world.Has<animation::Animator>(m_root));
    ASSERT_TRUE(m_world.Has<Ragdoll>(m_root));
    EXPECT_EQ(m_physics.RagdollParts(m_world.Get<Ragdoll>(m_root).handle).size(), 8u);
    // Without a step, writing the bones back changes nothing, the scale of centimeters included.
    UpdateRagdolls(m_world, m_physics, 0.0f);
    for (std::size_t bone = 0; bone < m_bones.size(); ++bone) {
        ExpectSame(Local(bone), before[bone], m_world.Get<NodeName>(m_bones[bone]).value.c_str());
    }
    // The parts are sized in meters: the hips' box is 0.3 m wide where the hips are, 0.95 m up, turned as the
    // model is.
    const physics::BodyId hips = m_physics.RagdollParts(m_world.Get<Ragdoll>(m_root).handle)[0];
    EXPECT_LT(glm::length(m_physics.BodyPosition(hips) - WorldPosition(1)), 1e-3f);
    const glm::vec3 side = m_world.Get<ecs::LocalTransform>(m_root).rotation * glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 above = WorldPosition(1) + glm::vec3(0.0f, 0.06f, 0.0f);
    const std::optional<physics::RayHit> hit = m_physics.CastRay(above + side, -side, 2.0f);
    ASSERT_TRUE(hit.has_value());
    EXPECT_EQ(hit->body, hips);
    EXPECT_NEAR(hit->distance, 1.0f - 0.15f, 0.01f);
}

TEST_F(RagdollModel, FallsOnTheFloorAndFreezes) {
    ASSERT_TRUE(StartRagdoll(m_world, m_physics, m_root, m_file, glm::vec3(0.0f, 0.0f, 1.0f)).has_value());
    const math::Transform between = Local(3);
    int steps = 0;
    while (!m_world.Get<Ragdoll>(m_root).IsFrozen() && steps < 1000) {
        m_physics.Step(kStep);
        UpdateRagdolls(m_world, m_physics, kStep);
        ++steps;
    }
    ASSERT_TRUE(m_world.Get<Ragdoll>(m_root).IsFrozen());
    EXPECT_LT(static_cast<float>(steps) * kStep, kRagdollLongestFall);
    // Its bodies are gone; it lies on the floor, its head and hips near it.
    EXPECT_EQ(m_physics.RagdollCount(), 0u);
    EXPECT_EQ(m_physics.BodyCount(), 1u);
    for (const std::size_t bone : {1u, 5u, 7u}) {
        const glm::vec3 at = WorldPosition(bone);
        ASSERT_TRUE(std::isfinite(at.x) && std::isfinite(at.y) && std::isfinite(at.z));
        EXPECT_GT(at.y, -0.02f) << bone;
        EXPECT_LT(at.y, 0.4f) << bone;
    }
    // The bone between two parts kept its pose under its parent.
    ExpectSame(Local(3), between, "Spine1");
    // And nothing moves it any more.
    const math::Transform frozen = Local(1);
    UpdateRagdolls(m_world, m_physics, kStep);
    ExpectSame(Local(1), frozen, "Hips");
}

TEST_F(RagdollModel, FreezesWhereItIsWhenTakenOut) {
    ASSERT_TRUE(StartRagdoll(m_world, m_physics, m_root, m_file).has_value());
    for (int step = 0; step < 10; ++step) {
        m_physics.Step(kStep);
        UpdateRagdolls(m_world, m_physics, kStep);
    }
    FreezeRagdoll(m_world, m_physics, m_root);
    EXPECT_TRUE(m_world.Get<Ragdoll>(m_root).IsFrozen());
    EXPECT_EQ(m_physics.RagdollCount(), 0u);
}

TEST(RagdollFile, ReadsHowItFallsAndWhatItIsMadeOf) {
    const core::Result<RagdollFile> plain = ParseRagdoll(R"({"parts": [{"bone": "Hips", "size": [1, 1, 1]}]})");
    ASSERT_TRUE(plain.has_value());
    EXPECT_EQ(plain->surface, "flesh");
    EXPECT_FALSE(plain->drive.has_value());
    const core::Result<RagdollFile> driven = ParseRagdoll(R"({"surface": "plastic",
        "drive": {"clip": "die", "seconds": 0.4, "strength": 300},
        "parts": [{"bone": "Hips", "size": [1, 1, 1]}]})");
    ASSERT_TRUE(driven.has_value()) << core::Format(driven.error());
    EXPECT_EQ(driven->surface, "plastic");
    ASSERT_TRUE(driven->drive.has_value());
    EXPECT_EQ(driven->drive->clip, "die");
    EXPECT_FLOAT_EQ(driven->drive->seconds, 0.4f);
    EXPECT_FLOAT_EQ(driven->drive->strength, 300.0f);
    EXPECT_NE(ErrorOf(R"({"drive": {"speed": 1}, "parts": [{"bone": "Hips", "size": [1, 1, 1]}]})")
                  .find("\"speed\" is not a known key of \"drive\""),
              std::string::npos);
}

TEST_F(RagdollModel, ASavedCorpseLiesAsItLay) {
    ASSERT_TRUE(StartRagdoll(m_world, m_physics, m_root, m_file, glm::vec3(0.5f, 0.0f, 0.0f)).has_value());
    for (int step = 0; step < 30; ++step) {
        m_physics.Step(kStep);
        UpdateRagdolls(m_world, m_physics, kStep);
    }
    const std::vector<math::Transform> saved = RagdollBones(m_world, m_root);
    ASSERT_EQ(saved.size(), m_bones.size());
    std::vector<math::Transform> lying;
    for (std::size_t bone = 0; bone < m_bones.size(); ++bone) {
        lying.push_back(Local(bone));
    }

    // The same model made again, standing, then laid down as the save says.
    for (std::size_t bone = 0; bone < m_bones.size(); ++bone) {
        static_cast<math::Transform&>(Local(bone)) = m_rest[bone];
    }
    m_world.Remove<Ragdoll>(m_root);
    auto clips = std::make_shared<animation::ClipSet>();
    clips->restPose = m_rest;
    m_world.Add<animation::Animator>(m_root, std::move(clips), m_bones);
    std::vector<math::Transform> unscaled = saved;
    for (math::Transform& bone : unscaled) {
        bone.scale = glm::vec3(1.0f); // A save keeps positions and turns only.
    }
    ASSERT_TRUE(LayRagdoll(m_world, m_root, unscaled).has_value());
    EXPECT_FALSE(m_world.Has<animation::Animator>(m_root));
    EXPECT_TRUE(m_world.Get<Ragdoll>(m_root).IsFrozen());
    for (std::size_t bone = 0; bone < m_bones.size(); ++bone) {
        ExpectSame(Local(bone), lying[bone], m_world.Get<NodeName>(m_bones[bone]).value.c_str());
    }
    EXPECT_FALSE(LayRagdoll(m_world, m_root, unscaled).has_value()) << "No Animator any more";
}

TEST_F(RagdollModel, AFallingBodyIsHeardAsFlesh) {
    audio::SoundWorld sounds(nullptr, ".");
    PhysicsFeedback feedback;
    PhysicsSounds bank;
    // Only flesh has clips: a part heard as anything else plays nothing and counts no hit.
    bank.lightHits["flesh"] = {audio::ClipHandle{}};
    bank.heavyHits["flesh"] = {audio::ClipHandle{}};
    feedback.SetSounds(bank);
    // Dropped from half a meter.
    m_world.Get<ecs::LocalTransform>(m_root).translation.y += 0.5f;
    ASSERT_TRUE(StartRagdoll(m_world, m_physics, m_root, m_file, glm::vec3(0.0f, -1.0f, 1.0f)).has_value());
    for (int step = 0; step < 240 && !m_world.Get<Ragdoll>(m_root).IsFrozen(); ++step) {
        m_physics.Step(kStep);
        feedback.Update(m_world, m_physics, sounds, {}, kStep);
        UpdateRagdolls(m_world, m_physics, kStep);
    }
    EXPECT_GE(feedback.HitCount(), 1u);
}
