// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/math/Transform.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

using namespace daidalos;
using namespace daidalos::physics;

namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr float kGravity = 9.8f;
constexpr float kThick = 0.1f;

/// A platform of 4 by 4 meters, whose top is at its height, and who and what is on it. Each step goes as a scene's does
/// (ADR-0217): what carries is given its place, the characters move, and the world steps.
class Riding : public ::testing::Test {
protected:
    void SetUp() override {
        core::Result<BodyId> body = m_physics.AddKinematicBox({2.0f, kThick, 2.0f}, {0.0f, -kThick, 0.0f}, m_at);
        ASSERT_TRUE(body.has_value());
        m_platform = *body;
    }

    void Move(const glm::vec3& walk = glm::vec3(0.0f)) {
        m_physics.MoveKinematic(m_platform, m_at.translation, m_at.rotation, kStep);
        if (!m_rider.IsNull()) {
            // As a game has it: nothing on the ground, and gravity in the air.
            if (m_physics.IsOnGround(m_rider) && m_vertical <= 0.0f) {
                m_vertical = 0.0f;
            } else {
                m_vertical = std::min(m_vertical, m_physics.CharacterVelocity(m_rider).y) - (kGravity * kStep);
            }
            m_vertical = std::max(m_vertical, std::exchange(m_jump, -100.0f));
            m_physics.MoveCharacter(m_rider, walk + glm::vec3(0.0f, m_vertical, 0.0f), kStep);
        }
        m_physics.Step(kStep);
    }

    /// Someone who stands on it, settled.
    void Board(const glm::vec3& at = glm::vec3(0.0f)) {
        m_rider = m_physics.AddCharacter({}, m_at.translation + at + glm::vec3(0.0f, 0.05f, 0.0f));
        for (int step = 0; step < 30; ++step) {
            Move();
        }
        ASSERT_TRUE(m_physics.IsOnGround(m_rider));
    }

    [[nodiscard]] glm::vec3 Feet() const { return m_physics.CharacterPosition(m_rider); }

    /// The speed of a ride of so many meters at 1.5 m/s that starts and stops at 1 m/s², so long after its start.
    static float Eased(float seconds, float distance) {
        constexpr float kTop = 1.5f;
        const float total = (distance / kTop) + kTop;
        return std::clamp(std::min(seconds, total - seconds), 0.0f, kTop);
    }

    PhysicsWorld m_physics;
    math::Transform m_at;
    BodyId m_platform;
    CharacterHandle m_rider;
    float m_vertical = 0.0f;
    float m_jump = -100.0f;
};

} // namespace

TEST_F(Riding, NeitherSinksNorFloatsUpAndDownTenMeters) {
    Board();
    const float rest = Feet().y - m_at.translation.y;
    float lowest = rest;
    float highest = rest;
    float fastest = 0.0f;
    for (const float way : {1.0f, -1.0f}) {
        for (int step = 0; step < 540; ++step) {
            m_at.translation.y += way * Eased(static_cast<float>(step) * kStep, 10.0f) * kStep;
            Move();
            const float over = Feet().y - m_at.translation.y;
            lowest = std::min(lowest, over);
            highest = std::max(highest, over);
            fastest = std::max(fastest, glm::length(m_physics.CharacterVelocity(m_rider)));
            ASSERT_TRUE(m_physics.IsOnGround(m_rider)) << step;
        }
        EXPECT_NEAR(m_at.translation.y, way > 0.0f ? 10.0f : 0.0f, 0.1f);
    }
    EXPECT_GT(lowest, rest - 0.002f);
    EXPECT_LT(highest, rest + 0.002f);
    // Standing still, whatever carries her.
    EXPECT_LT(fastest, 0.05f);
}

TEST_F(Riding, IsCarriedAcross) {
    Board();
    const glm::vec3 from = Feet() - m_at.translation;
    for (int step = 0; step < 300; ++step) {
        m_at.translation.x += Eased(static_cast<float>(step) * kStep, 5.0f) * kStep;
        Move();
        EXPECT_LT(glm::distance(Feet() - m_at.translation, from), 0.002f) << step;
    }
    EXPECT_GT(m_at.translation.x, 4.5f);
}

TEST_F(Riding, WalksOnItAtHerOwnSpeed) {
    Board({-1.0f, 0.0f, 0.0f});
    const glm::vec3 from = Feet() - m_at.translation;
    for (int step = 0; step < 60; ++step) {
        m_at.translation += glm::vec3(0.0f, 1.0f, 1.0f) * kStep;
        Move({1.5f, 0.0f, 0.0f});
        if (step > 0) {
            EXPECT_LT(glm::distance(m_physics.CharacterVelocity(m_rider), glm::vec3(1.5f, 0.0f, 0.0f)), 0.05f) << step;
        }
    }
    const glm::vec3 walked = Feet() - m_at.translation - from;
    EXPECT_LT(glm::distance(walked, glm::vec3(1.5f, 0.0f, 0.0f)), 0.03f);
}

TEST_F(Riding, WalksOnItAsItGoesDown) {
    m_at.translation.y = 5.0f;
    Board({-1.0f, 0.0f, 0.0f});
    const glm::vec3 from = Feet() - m_at.translation;
    for (int step = 0; step < 60; ++step) {
        m_at.translation.y -= 1.5f * kStep;
        Move({1.5f, 0.0f, 0.0f});
        ASSERT_TRUE(m_physics.IsOnGround(m_rider)) << step;
        EXPECT_NEAR(Feet().y - m_at.translation.y, from.y, 0.002f) << step;
    }
    EXPECT_NEAR(Feet().x, from.x + 1.5f, 0.03f);
}

TEST_F(Riding, ALandingHoldsWhoStandsOnItsEdge) {
    // Her capsule reaches over the landing, level with the platform: it goes down without her.
    core::Result<BodyId> landing = m_physics.AddKinematicBox({2.0f, kThick, 2.0f}, {2.4f, 5.0f - kThick, 0.0f}, {});
    ASSERT_TRUE(landing.has_value());
    m_at.translation.y = 5.0f;
    Board({0.45f, 0.0f, 0.0f});
    for (int step = 0; step < 60; ++step) {
        m_at.translation.y -= 1.0f * kStep;
        Move();
    }
    EXPECT_NEAR(Feet().y, 5.0f, 0.03f);
}

TEST_F(Riding, GoesRoundWithWhatTurns) {
    Board({1.2f, 0.0f, 0.0f});
    const float rest = Feet().y;
    const float turn = 0.5f * kStep;
    for (int step = 0; step < 360; ++step) {
        m_at.rotation = glm::normalize(glm::angleAxis(turn, glm::vec3(0.0f, 1.0f, 0.0f)) * m_at.rotation);
        Move();
    }
    const glm::vec3 should = m_at.rotation * glm::vec3(1.2f, rest, 0.0f);
    EXPECT_LT(glm::distance(Feet(), should), 0.01f);
}

TEST_F(Riding, KeepsItsSpeedInTheAirUntilSheLands) {
    Board();
    for (int step = 0; step < 60; ++step) {
        m_at.translation += glm::vec3(1.0f, 1.0f, 0.0f) * kStep;
        Move();
    }
    const glm::vec3 from = Feet() - m_at.translation;
    m_jump = 3.0f;
    float highest = 0.0f;
    for (int step = 0; step < 60; ++step) {
        m_at.translation += glm::vec3(1.0f, 1.0f, 0.0f) * kStep;
        Move();
        highest = std::max(highest, Feet().y - m_at.translation.y - from.y);
    }
    // As high as on a floor that stands, and down where she left it.
    EXPECT_NEAR(highest, 3.0f * 3.0f / (2.0f * kGravity), 0.04f);
    EXPECT_LT(glm::distance(Feet() - m_at.translation, from), 0.01f);
    EXPECT_TRUE(m_physics.IsOnGround(m_rider));
}

TEST_F(Riding, StepsOffOntoALanding) {
    core::Result<BodyId> landing = m_physics.AddKinematicBox({2.0f, kThick, 2.0f}, {4.0f, 2.0f - kThick, 0.0f}, {});
    ASSERT_TRUE(landing.has_value());
    Board({1.2f, 0.0f, 0.0f});
    // She walks off as it comes level with the landing, still going up.
    for (int step = 0; step < 480; ++step) {
        m_at.translation.y += 0.5f * kStep;
        Move(m_at.translation.y > 1.95f ? glm::vec3(1.5f, 0.0f, 0.0f) : glm::vec3(0.0f));
        if (Feet().x > 2.6f) {
            break;
        }
    }
    ASSERT_GT(Feet().x, 2.6f);
    const float left = m_at.translation.y;
    for (int step = 0; step < 60; ++step) {
        m_at.translation.y += 0.5f * kStep;
        Move();
    }
    EXPECT_GT(m_at.translation.y, left + 0.4f);
    EXPECT_NEAR(Feet().y, 2.0f, 0.05f);
    EXPECT_LT(glm::length(m_physics.CharacterVelocity(m_rider)), 0.01f);
}

TEST_F(Riding, AWallTakesWhatCarriedHer) {
    core::Result<BodyId> wall = m_physics.AddKinematicBox({0.1f, 5.0f, 5.0f}, {2.6f, 0.0f, 0.0f}, {});
    ASSERT_TRUE(wall.has_value());
    Board({1.0f, 0.0f, 0.0f});
    m_jump = 4.0f;
    for (int step = 0; step < 40; ++step) {
        m_at.translation.x += (step < 1 ? 3.0f : 0.0f) * kStep;
        Move();
    }
    EXPECT_FALSE(m_physics.IsOnGround(m_rider));
    // Against the wall, she no more goes back from it than on.
    EXPECT_LT(std::abs(m_physics.CharacterVelocity(m_rider).x), 0.05f);
    EXPECT_LT(glm::length(m_physics.CharacterCarry(m_rider) * glm::vec3(1.0f, 0.0f, 1.0f)), 0.05f);
}

TEST_F(Riding, WhoIsPutElsewhereIsNotCarried) {
    Board();
    for (int step = 0; step < 30; ++step) {
        m_at.translation.x += 2.0f * kStep;
        Move();
    }
    m_physics.SetCharacterPosition(m_rider, {0.0f, 20.0f, 0.0f});
    m_at.translation.x += 2.0f * kStep;
    Move();
    EXPECT_NEAR(Feet().x, 0.0f, 0.001f);
}

TEST_F(Riding, ThingsAndTheFallenStayOnIt) {
    DynamicBodyDesc crate;
    crate.shape.kind = ShapeKind::Box;
    crate.shape.size = glm::vec3(0.5f);
    crate.mass = 20.0f;
    DynamicBodyDesc bottle;
    bottle.shape.kind = ShapeKind::Cylinder;
    bottle.shape.size = glm::vec3(0.08f, 0.3f, 0.08f);
    bottle.mass = 0.8f;
    math::Transform there;
    there.translation = {-1.0f, 0.26f, 0.0f};
    const core::Result<BodyId> box = m_physics.AddDynamicBody(crate, there);
    there.translation = {1.0f, 0.16f, 0.5f};
    const core::Result<BodyId> glass = m_physics.AddDynamicBody(bottle, there);
    ASSERT_TRUE(box.has_value() && glass.has_value());

    // Two limbs, one hung from the other, that fall over.
    RagdollDesc body;
    RagdollPart part;
    part.shape.kind = ShapeKind::Capsule;
    part.shape.size = glm::vec3(0.2f, 0.5f, 0.2f);
    part.shape.center = glm::vec3(0.0f, 0.25f, 0.0f);
    part.mass = 10.0f;
    body.parts = {part, part};
    body.parts[1].parent = 0;
    body.parts[1].swing = glm::vec2(1.0f);
    const glm::quat up(1.0f, 0.0f, 0.0f, 0.0f);
    const std::vector<RagdollPartPose> rest{{{0.0f, 0.1f, -1.0f}, up}, {{0.05f, 0.6f, -1.0f}, up}};
    const core::Result<RagdollHandle> fallen = m_physics.AddRagdoll(body, rest, rest);
    ASSERT_TRUE(fallen.has_value());
    for (int step = 0; step < 240; ++step) {
        Move();
    }

    std::vector<BodyId> riders{*box, *glass};
    for (const BodyId limb : m_physics.RagdollParts(*fallen)) {
        riders.push_back(limb);
    }
    std::vector<glm::vec3> from;
    for (const BodyId rider : riders) {
        from.push_back(m_physics.BodyPosition(rider) - m_at.translation);
    }
    for (const float way : {1.0f, -1.0f}) {
        for (int step = 0; step < 540; ++step) {
            m_at.translation.y += way * Eased(static_cast<float>(step) * kStep, 10.0f) * kStep;
            Move();
            for (std::size_t index = 0; index < riders.size(); ++index) {
                const glm::vec3 now = m_physics.BodyPosition(riders[index]) - m_at.translation;
                ASSERT_NEAR(now.y, from[index].y, 0.03f) << "rider " << index << ", step " << step;
            }
        }
    }
    // The limbs are round, and roll a little.
    for (std::size_t index = 0; index < riders.size(); ++index) {
        EXPECT_LT(glm::distance(m_physics.BodyPosition(riders[index]) - m_at.translation, from[index]),
                  index < 2 ? 0.02f : 0.3f)
            << index;
    }
}
