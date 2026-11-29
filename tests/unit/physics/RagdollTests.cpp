// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/physics/PhysicsWorld.hpp>

#include <glm/ext/scalar_constants.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

using namespace daidalos;
using namespace daidalos::physics;

namespace {

constexpr float kStep = 1.0f / 60.0f;

void AddFloor(PhysicsWorld& physics) {
    const std::array<glm::vec3, 4> positions{glm::vec3(-20.0f, 0.0f, -20.0f), glm::vec3(-20.0f, 0.0f, 20.0f),
                                             glm::vec3(20.0f, 0.0f, 20.0f), glm::vec3(20.0f, 0.0f, -20.0f)};
    const std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
    ASSERT_TRUE(physics.AddStaticMesh(positions, indices).has_value());
}

/// Ten steps of 0.25 m up and 0.3 m along +Z, from y = 0 at z = 0.
void AddStairs(PhysicsWorld& physics) {
    for (int step = 0; step < 10; ++step) {
        const float top = 2.5f - 0.25f * static_cast<float>(step);
        const float from = 0.3f * static_cast<float>(step);
        const std::array<glm::vec3, 8> corners{glm::vec3(-2.0f, 0.0f, from),        glm::vec3(2.0f, 0.0f, from),
                                               glm::vec3(-2.0f, top, from),         glm::vec3(2.0f, top, from),
                                               glm::vec3(-2.0f, 0.0f, from + 0.3f), glm::vec3(2.0f, 0.0f, from + 0.3f),
                                               glm::vec3(-2.0f, top, from + 0.3f),  glm::vec3(2.0f, top, from + 0.3f)};
        const std::array<std::uint32_t, 36> box{0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4,
                                                2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5};
        ASSERT_TRUE(physics.AddStaticMesh(corners, box).has_value());
    }
    AddFloor(physics);
}

RagdollPart Capsule(int parent, float length, float radius, float mass) {
    RagdollPart part;
    part.parent = parent;
    part.shape.kind = ShapeKind::Capsule;
    part.shape.size = glm::vec3(radius * 2.0f, length, radius * 2.0f);
    part.shape.center = glm::vec3(0.0f, length * 0.5f, 0.0f);
    part.mass = mass;
    return part;
}

/// Two capsules one above the other, the second turning against the first with this joint, both at rest as they
/// stand.
struct Pair {
    RagdollDesc desc;
    std::vector<RagdollPartPose> rest;
};

Pair MakePair(const RagdollPart& joint) {
    Pair pair;
    // Heavy, so that spinning the second part barely turns it.
    pair.desc.parts.push_back(Capsule(-1, 0.5f, 0.1f, 1000.0f));
    RagdollPart second = joint;
    second.parent = 0;
    second.shape = Capsule(0, 0.5f, 0.1f, 5.0f).shape;
    second.mass = 5.0f;
    pair.desc.parts.push_back(second);
    const glm::quat up(1.0f, 0.0f, 0.0f, 0.0f);
    pair.rest = {{glm::vec3(0.0f, 10.0f, 0.0f), up}, {glm::vec3(0.0f, 10.5f, 0.0f), up}};
    return pair;
}

/// How the second part is turned against the first.
glm::quat Relative(const PhysicsWorld& physics, RagdollHandle ragdoll) {
    std::array<RagdollPartPose, 2> pose{};
    physics.RagdollPose(ragdoll, pose);
    return glm::inverse(pose[0].rotation) * pose[1].rotation;
}

/// The second part spun hard about an axis of its own for a while, and the furthest it turned about that axis.
float SpinTo(const RagdollPart& joint, const glm::vec3& spin) {
    PhysicsWorld physics;
    const Pair pair = MakePair(joint);
    const core::Result<RagdollHandle> ragdoll = physics.AddRagdoll(pair.desc, pair.rest, pair.rest);
    EXPECT_TRUE(ragdoll.has_value());
    const BodyId second = physics.RagdollParts(*ragdoll)[1];
    float reached = 0.0f;
    for (int step = 0; step < 60; ++step) {
        physics.SetBodyVelocity(second, physics.BodyVelocity(second),
                                physics.BodyRotation(physics.RagdollParts(*ragdoll)[0]) * spin * 3.0f);
        physics.Step(kStep);
        const glm::quat relative = Relative(physics, *ragdoll);
        const glm::vec3 axis = glm::normalize(spin);
        const float sign = relative.w < 0.0f ? -1.0f : 1.0f;
        reached =
            std::max(reached, 2.0f * std::atan2(sign * glm::dot(glm::vec3(relative.x, relative.y, relative.z), axis),
                                                std::abs(relative.w)));
    }
    return reached;
}

/// A body of twelve parts as it stands, feet at y = 0 before it is lifted.
struct Body {
    RagdollDesc desc;
    std::vector<RagdollPartPose> rest;
};

Body MakeBody(const glm::vec3& at) {
    Body body;
    const glm::quat up(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::quat down = glm::angleAxis(glm::pi<float>(), glm::vec3(0.0f, 0.0f, 1.0f));
    const auto add = [&body, at](RagdollPart part, const glm::vec3& position, const glm::quat& rotation) {
        body.desc.parts.push_back(part);
        body.rest.push_back({at + position, rotation});
        return static_cast<int>(body.desc.parts.size()) - 1;
    };
    RagdollPart hips;
    hips.shape.kind = ShapeKind::Box;
    hips.shape.size = glm::vec3(0.32f, 0.18f, 0.2f);
    hips.mass = 12.0f;
    const int pelvis = add(hips, glm::vec3(0.0f, 1.0f, 0.0f), up);
    RagdollPart spine = Capsule(pelvis, 0.22f, 0.12f, 10.0f);
    spine.swing = glm::vec2(0.4f, 0.3f);
    spine.lowest = -0.3f;
    spine.highest = 0.3f;
    spine.friction = 20.0f;
    const int lower = add(spine, glm::vec3(0.0f, 1.08f, 0.0f), up);
    RagdollPart chest;
    chest.parent = lower;
    chest.shape.kind = ShapeKind::Box;
    chest.shape.size = glm::vec3(0.36f, 0.3f, 0.22f);
    chest.shape.center = glm::vec3(0.0f, 0.15f, 0.0f);
    chest.mass = 16.0f;
    chest.swing = glm::vec2(0.3f, 0.2f);
    chest.lowest = -0.3f;
    chest.highest = 0.3f;
    chest.friction = 20.0f;
    const int torso = add(chest, glm::vec3(0.0f, 1.3f, 0.0f), up);
    RagdollPart head = Capsule(torso, 0.25f, 0.1f, 5.0f);
    head.jointPosition = glm::vec3(0.0f);
    head.swing = glm::vec2(0.6f, 0.4f);
    head.lowest = -0.8f;
    head.highest = 0.8f;
    head.friction = 5.0f;
    add(head, glm::vec3(0.0f, 1.6f, 0.0f), up);
    for (const float side : {-1.0f, 1.0f}) {
        RagdollPart upper = Capsule(torso, 0.28f, 0.05f, 2.5f);
        upper.swing = glm::vec2(1.4f, 1.4f);
        upper.lowest = -1.0f;
        upper.highest = 1.0f;
        upper.friction = 3.0f;
        const int arm = add(upper, glm::vec3(0.24f * side, 1.55f, 0.0f), down);
        RagdollPart fore = Capsule(arm, 0.28f, 0.045f, 1.5f);
        fore.joint = RagdollJointKind::Hinge;
        fore.axis = glm::vec3(1.0f, 0.0f, 0.0f);
        fore.across = glm::vec3(0.0f, 1.0f, 0.0f);
        fore.lowest = 0.0f;
        fore.highest = 2.4f;
        fore.friction = 2.0f;
        add(fore, glm::vec3(0.24f * side, 1.27f, 0.0f), down);
        RagdollPart thigh = Capsule(pelvis, 0.45f, 0.08f, 8.0f);
        thigh.swing = glm::vec2(1.2f, 0.6f);
        thigh.lowest = -0.4f;
        thigh.highest = 0.4f;
        thigh.friction = 8.0f;
        const int leg = add(thigh, glm::vec3(0.1f * side, 0.95f, 0.0f), down);
        RagdollPart shin = Capsule(leg, 0.45f, 0.06f, 4.0f);
        shin.joint = RagdollJointKind::Hinge;
        shin.axis = glm::vec3(1.0f, 0.0f, 0.0f);
        shin.across = glm::vec3(0.0f, 1.0f, 0.0f);
        shin.lowest = -2.4f;
        shin.highest = 0.0f;
        shin.friction = 4.0f;
        add(shin, glm::vec3(0.1f * side, 0.5f, 0.0f), down);
    }
    return body;
}

/// Steps until the ragdoll sleeps, at most for seconds; how many steps it took.
int Settle(PhysicsWorld& physics, RagdollHandle ragdoll, float seconds) {
    const int most = static_cast<int>(seconds / kStep);
    for (int step = 0; step < most; ++step) {
        physics.Step(kStep);
        if (physics.IsRagdollSleeping(ragdoll)) {
            return step + 1;
        }
    }
    return most;
}

bool Finite(const RagdollPartPose& pose) {
    return std::isfinite(pose.position.x) && std::isfinite(pose.position.y) && std::isfinite(pose.position.z) &&
           std::isfinite(pose.rotation.w) && std::isfinite(pose.rotation.x);
}

} // namespace

TEST(Ragdoll, RefusesWhatCannotBeBuilt) {
    PhysicsWorld physics;
    EXPECT_FALSE(physics.AddRagdoll({}, {}, {}).has_value());
    Pair pair = MakePair({});
    EXPECT_FALSE(physics.AddRagdoll(pair.desc, pair.rest, std::span(pair.rest).first(1)).has_value());
    pair.desc.parts[1].parent = 1;
    EXPECT_FALSE(physics.AddRagdoll(pair.desc, pair.rest, pair.rest).has_value());
    pair.desc.parts[1].parent = -1;
    EXPECT_FALSE(physics.AddRagdoll(pair.desc, pair.rest, pair.rest).has_value());
    EXPECT_EQ(physics.BodyCount(), 0u);
}

TEST(Ragdoll, StartsWhereItIsPutAndGoesWithItsBodies) {
    PhysicsWorld physics;
    const Body body = MakeBody({});
    std::vector<RagdollPartPose> pose = body.rest;
    // As it stood when it died: turned, and further along.
    const glm::quat turn = glm::angleAxis(0.7f, glm::vec3(0.0f, 1.0f, 0.0f));
    for (RagdollPartPose& part : pose) {
        part.position = turn * part.position + glm::vec3(3.0f, 0.5f, -2.0f);
        part.rotation = turn * part.rotation;
    }
    const core::Result<RagdollHandle> ragdoll = physics.AddRagdoll(body.desc, body.rest, pose);
    ASSERT_TRUE(ragdoll.has_value());
    EXPECT_EQ(physics.RagdollCount(), 1u);
    EXPECT_EQ(physics.BodyCount(), 12u);
    std::vector<RagdollPartPose> read(12);
    physics.RagdollPose(*ragdoll, read);
    for (std::size_t part = 0; part < read.size(); ++part) {
        EXPECT_LT(glm::length(read[part].position - pose[part].position), 1e-4f) << part;
        EXPECT_GT(std::abs(glm::dot(read[part].rotation, pose[part].rotation)), 0.9999f) << part;
    }
    for (const BodyId part : physics.RagdollParts(*ragdoll)) {
        EXPECT_TRUE(physics.IsDynamic(part));
    }
    // Blasts find its parts as other bodies.
    EXPECT_EQ(physics.DynamicBodiesInSphere(glm::vec3(3.0f, 1.5f, -2.0f), 3.0f).size(), 12u);
    physics.RemoveRagdoll(*ragdoll);
    EXPECT_EQ(physics.RagdollCount(), 0u);
    EXPECT_EQ(physics.BodyCount(), 0u);
    EXPECT_TRUE(physics.RagdollParts(*ragdoll).empty());
}

TEST(Ragdoll, AHingeBendsOneWayWithinItsLimits) {
    RagdollPart knee;
    knee.joint = RagdollJointKind::Hinge;
    knee.axis = glm::vec3(1.0f, 0.0f, 0.0f);
    knee.across = glm::vec3(0.0f, 1.0f, 0.0f);
    knee.lowest = -0.2f;
    knee.highest = 1.0f;
    EXPECT_NEAR(SpinTo(knee, glm::vec3(1.0f, 0.0f, 0.0f)), 1.0f, 0.08f);
    EXPECT_NEAR(SpinTo(knee, glm::vec3(-1.0f, 0.0f, 0.0f)), 0.2f, 0.08f);
    // It does not turn about another axis.
    EXPECT_NEAR(SpinTo(knee, glm::vec3(0.0f, 0.0f, 1.0f)), 0.0f, 0.08f);
}

TEST(Ragdoll, ASwingTwistJointKeepsItsCone) {
    RagdollPart shoulder;
    shoulder.axis = glm::vec3(0.0f, 1.0f, 0.0f);
    shoulder.across = glm::vec3(1.0f, 0.0f, 0.0f);
    shoulder.swing = glm::vec2(0.3f, 1.2f);
    shoulder.lowest = -0.1f;
    shoulder.highest = 0.8f;
    // Swing.x about the axis across, swing.y about the third.
    EXPECT_NEAR(std::abs(SpinTo(shoulder, glm::vec3(1.0f, 0.0f, 0.0f))), 0.3f, 0.08f);
    EXPECT_NEAR(std::abs(SpinTo(shoulder, glm::vec3(0.0f, 0.0f, 1.0f))), 1.2f, 0.08f);
    // And twists from lowest to highest about the axis.
    EXPECT_NEAR(SpinTo(shoulder, glm::vec3(0.0f, 1.0f, 0.0f)), 0.8f, 0.08f);
    EXPECT_NEAR(SpinTo(shoulder, glm::vec3(0.0f, -1.0f, 0.0f)), 0.1f, 0.08f);
}

TEST(Ragdoll, ABodyDroppedOnAFloorComesToRestOnIt) {
    PhysicsWorld physics;
    AddFloor(physics);
    const Body body = MakeBody({});
    std::vector<RagdollPartPose> pose = body.rest;
    // Falling forward from half a meter up, tilted.
    const glm::quat tilt = glm::angleAxis(0.4f, glm::vec3(1.0f, 0.0f, 0.0f));
    for (RagdollPartPose& part : pose) {
        part.position = tilt * part.position + glm::vec3(0.0f, 0.5f, 0.0f);
        part.rotation = tilt * part.rotation;
    }
    const core::Result<RagdollHandle> ragdoll = physics.AddRagdoll(body.desc, body.rest, pose);
    ASSERT_TRUE(ragdoll.has_value());
    physics.SetRagdollVelocity(*ragdoll, glm::vec3(0.0f, 0.0f, 1.5f));
    const int steps = Settle(physics, *ragdoll, 15.0f);
    EXPECT_TRUE(physics.IsRagdollSleeping(*ragdoll)) << steps;
    std::vector<RagdollPartPose> rested(12);
    physics.RagdollPose(*ragdoll, rested);
    for (std::size_t part = 0; part < rested.size(); ++part) {
        ASSERT_TRUE(Finite(rested[part])) << part;
        // Nothing went through the floor, and it lies down.
        EXPECT_GT(rested[part].position.y, -0.01f) << part;
        EXPECT_LT(rested[part].position.y, 0.6f) << part;
    }
    // Knees and elbows stayed within their limits.
    for (const std::size_t limb : {5u, 7u, 9u, 11u}) {
        const RagdollPart& part = body.desc.parts[limb];
        const auto parent = static_cast<std::size_t>(part.parent);
        const glm::quat rest = glm::inverse(body.rest[parent].rotation) * body.rest[limb].rotation;
        const glm::quat now = glm::inverse(rested[parent].rotation) * rested[limb].rotation;
        const glm::quat bend = glm::inverse(rest) * now;
        const float angle = 2.0f * std::atan2(bend.x, bend.w);
        EXPECT_GT(angle, part.lowest - 0.1f) << limb;
        EXPECT_LT(angle, part.highest + 0.1f) << limb;
    }
}

TEST(Ragdoll, ABodyDroppedOnStairsEndsLower) {
    PhysicsWorld physics;
    AddStairs(physics);
    // On the top step, falling down the stairs.
    const Body body = MakeBody(glm::vec3(0.0f, 2.55f, 0.15f));
    const core::Result<RagdollHandle> ragdoll = physics.AddRagdoll(body.desc, body.rest, body.rest);
    ASSERT_TRUE(ragdoll.has_value());
    physics.SetRagdollVelocity(*ragdoll, glm::vec3(0.0f, 0.0f, 2.5f));
    Settle(physics, *ragdoll, 15.0f);
    std::vector<RagdollPartPose> rested(12);
    physics.RagdollPose(*ragdoll, rested);
    ASSERT_TRUE(Finite(rested[0]));
    EXPECT_LT(rested[0].position.y, 2.55f + 1.0f - 0.75f);
    EXPECT_GT(rested[0].position.z, 0.6f);
}

TEST(Ragdoll, TheSameFallEndsTheSameTwice) {
    const auto fall = [] {
        PhysicsWorld physics;
        AddFloor(physics);
        const Body body = MakeBody(glm::vec3(0.0f, 0.3f, 0.0f));
        const core::Result<RagdollHandle> ragdoll = physics.AddRagdoll(body.desc, body.rest, body.rest);
        EXPECT_TRUE(ragdoll.has_value());
        physics.SetRagdollVelocity(*ragdoll, glm::vec3(1.0f, 0.0f, 0.5f), glm::vec3(0.0f, 1.0f, 0.0f));
        for (int step = 0; step < 240; ++step) {
            physics.Step(kStep);
        }
        std::vector<RagdollPartPose> pose(12);
        physics.RagdollPose(*ragdoll, pose);
        return pose;
    };
    EXPECT_EQ(fall(), fall());
}

TEST(Ragdoll, ItsPartsCollideWithEachOtherButNotWithTheirNeighbours) {
    PhysicsWorld physics;
    AddFloor(physics);
    const Body body = MakeBody({});
    const core::Result<RagdollHandle> ragdoll = physics.AddRagdoll(body.desc, body.rest, body.rest);
    ASSERT_TRUE(ragdoll.has_value());
    // Stood up, neighbours overlap where they meet: none of them is pushed apart at the first step.
    physics.Step(kStep);
    const std::span<const BodyId> parts = physics.RagdollParts(*ragdoll);
    for (const Contact& contact : physics.Contacts()) {
        const bool first = std::ranges::find(parts, contact.first) != parts.end();
        const bool second = std::ranges::find(parts, contact.second) != parts.end();
        EXPECT_FALSE(first && second) << contact.first.value << " " << contact.second.value;
    }
}

TEST(Ragdoll, MotorsPullItTowardAPoseUntilLetGo) {
    RagdollPart knee;
    knee.joint = RagdollJointKind::Hinge;
    knee.axis = glm::vec3(1.0f, 0.0f, 0.0f);
    knee.across = glm::vec3(0.0f, 1.0f, 0.0f);
    knee.lowest = -0.2f;
    knee.highest = 1.5f;
    PhysicsWorld physics;
    const Pair pair = MakePair(knee);
    const core::Result<RagdollHandle> ragdoll = physics.AddRagdoll(pair.desc, pair.rest, pair.rest);
    ASSERT_TRUE(ragdoll.has_value());
    // Bent by 0.8 rad about X: the motor turns it there.
    std::vector<RagdollPartPose> target = pair.rest;
    target[1].rotation = glm::angleAxis(0.8f, glm::vec3(1.0f, 0.0f, 0.0f));
    for (int step = 0; step < 60; ++step) {
        physics.DriveRagdoll(*ragdoll, target, 500.0f);
        physics.Step(kStep);
    }
    const glm::quat bent = Relative(physics, *ragdoll);
    EXPECT_NEAR(2.0f * std::atan2(bent.x, bent.w), 0.8f, 0.1f);
    // Let go, it no longer holds the pose against a push.
    physics.DriveRagdoll(*ragdoll, target, 0.0f);
    const BodyId second = physics.RagdollParts(*ragdoll)[1];
    for (int step = 0; step < 20; ++step) {
        physics.SetBodyVelocity(second, physics.BodyVelocity(second),
                                physics.BodyRotation(physics.RagdollParts(*ragdoll)[0]) * glm::vec3(-3.0f, 0.0f, 0.0f));
        physics.Step(kStep);
    }
    const glm::quat pushed = Relative(physics, *ragdoll);
    EXPECT_LT(2.0f * std::atan2(pushed.x, pushed.w), 0.4f);
}
