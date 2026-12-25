// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/math/Transform.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>

#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <vector>

using namespace daidalos;
using namespace daidalos::physics;

namespace {

constexpr float kStep = 1.0f / 60.0f;

struct Box {
    std::vector<glm::vec3> corners;
    std::vector<std::uint32_t> indices{0, 2, 1, 1, 2, 3, 4, 5, 6, 5, 7, 6, 0, 1, 4, 1, 5, 4,
                                       2, 6, 3, 3, 6, 7, 0, 4, 2, 2, 4, 6, 1, 3, 5, 3, 7, 5};
    Box(const glm::vec3& low, const glm::vec3& high) {
        for (int corner = 0; corner < 8; ++corner) {
            corners.emplace_back((corner & 1) != 0 ? high.x : low.x, (corner & 2) != 0 ? high.y : low.y,
                                 (corner & 4) != 0 ? high.z : low.z);
        }
    }
};

/// A floor whose top is at 0, and a slab of 2 by 2 meters, 20 cm thick, that moves: of triangles, as a level's.
class Crushing : public ::testing::Test {
protected:
    void SetUp() override {
        Wall({-10.0f, -1.0f, -10.0f}, {10.0f, 0.0f, 10.0f});
        const Box slab({-1.0f, -0.1f, -1.0f}, {1.0f, 0.1f, 1.0f});
        core::Result<BodyId> body = m_physics.AddKinematicMesh(slab.corners, slab.indices);
        ASSERT_TRUE(body.has_value());
        m_slab = *body;
    }
    void Wall(const glm::vec3& low, const glm::vec3& high) {
        const Box box(low, high);
        ASSERT_TRUE(m_physics.AddStaticMesh(box.corners, box.indices).has_value());
    }
    void Put(const glm::vec3& at) { m_physics.SetBodyTransform(m_slab, m_at = at, m_turn); }
    void Rest(int steps = 60) {
        for (int step = 0; step < steps; ++step) {
            m_physics.MoveKinematic(m_slab, m_at, m_turn, kStep);
            for (const CharacterHandle someone : m_people) {
                m_physics.MoveCharacter(someone, {0.0f, m_physics.IsOnGround(someone) ? 0.0f : -1.0f, 0.0f}, kStep);
            }
            m_physics.Step(kStep);
        }
    }
    CharacterHandle Stand(const glm::vec3& at) {
        m_people.push_back(m_physics.AddCharacter({}, at + glm::vec3(0.0f, 0.03f, 0.0f)));
        return m_people.back();
    }
    BodyId Crate(const glm::vec3& middle, float half = 0.25f) {
        core::Result<BodyId> crate = m_physics.AddDynamicBox(glm::vec3(half), 20.0f, {.translation = middle});
        EXPECT_TRUE(crate.has_value());
        return *crate;
    }
    [[nodiscard]] BodyId Crushed(const glm::vec3& by) const {
        const std::array move{KinematicMove{m_slab, m_at + by, m_turn}};
        return m_physics.Crushed(move);
    }
    /// How far it goes at this speed before it would crush something, up to a distance; or -1 if it goes all the way.
    float Goes(const glm::vec3& velocity, float distance) {
        const glm::vec3 by = velocity * kStep;
        for (float gone = 0.0f; gone < distance; gone += glm::length(by)) {
            if (Crushed(by).IsValid()) {
                return gone;
            }
            m_at += by;
            Rest(1);
        }
        return -1.0f;
    }

    PhysicsWorld m_physics;
    BodyId m_slab;
    glm::vec3 m_at{0.0f};
    glm::quat m_turn{1.0f, 0.0f, 0.0f, 0.0f};
    std::vector<CharacterHandle> m_people;
};

} // namespace

TEST_F(Crushing, WhoIsUnderItStopsIt) {
    for (const float speed : {0.05f, 1.5f}) {
        Put({0.0f, 3.0f, 0.0f});
        const CharacterHandle someone = Stand({0.3f, 0.0f, 0.0f});
        Rest();
        // Her head is at 1.85 m, and the slab's bottom starts at 2.9.
        const float gone = Goes({0.0f, -speed, 0.0f}, 2.0f);
        EXPECT_NEAR(gone, 1.05f, 0.06f) << speed;
        EXPECT_NEAR(m_physics.CharacterPosition(someone).y, 0.02f, 0.03f);
        m_physics.RemoveCharacter(someone);
        m_people.clear();
    }
}

TEST_F(Crushing, WhoRidesItDoesNotUnlessTheCeilingIsNear) {
    Put({0.0f, 0.5f, 0.0f});
    Stand({0.0f, 0.6f, 0.0f});
    const BodyId crate = Crate({0.6f, 0.86f, 0.6f});
    Rest();
    EXPECT_LT(Goes({0.0f, 1.5f, 0.0f}, 2.0f), 0.0f);
    EXPECT_LT(Goes({0.0f, -1.5f, 0.0f}, 1.5f), 0.0f);
    EXPECT_LT(Goes({1.5f, 0.0f, 0.0f}, 1.0f), 0.0f);
    EXPECT_NEAR(m_physics.BodyPosition(crate).y, m_at.y + 0.35f, 0.03f);
    // A ceiling 2.5 m over it now: her head has 65 cm.
    const float top = m_at.y + 0.1f;
    Wall({-10.0f, top + 2.5f, -10.0f}, {10.0f, top + 3.0f, 10.0f});
    EXPECT_NEAR(Goes({0.0f, 1.0f, 0.0f}, 2.0f), 0.62f, 0.05f);
}

TEST_F(Crushing, ACrateUnderItStopsItAndSoDoesAPile) {
    Put({0.0f, 2.0f, 0.0f});
    const BodyId crate = Crate({0.0f, 0.26f, 0.0f});
    Rest();
    EXPECT_NEAR(Goes({0.0f, -1.0f, 0.0f}, 1.8f), 1.4f, 0.03f);
    EXPECT_NEAR(m_physics.BodyPosition(crate).y, 0.25f, 0.02f);
    Put({0.0f, 2.0f, 0.0f});
    Crate({0.0f, 0.76f, 0.0f});
    Rest();
    EXPECT_NEAR(Goes({0.0f, -1.0f, 0.0f}, 1.8f), 0.9f, 0.03f);
}

TEST_F(Crushing, WhatHasRoomIsPushedAndAWallTakesIt) {
    Wall({4.0f, 0.0f, -10.0f}, {5.0f, 3.0f, 10.0f});
    Put({0.0f, 0.3f, 0.0f});
    const CharacterHandle someone = Stand({1.5f, 0.0f, 0.0f});
    Rest();
    const float gone = Goes({1.0f, 0.0f, 0.0f}, 3.5f);
    // From 1 to the wall at 4, less her width.
    EXPECT_NEAR(gone, 2.3f, 0.06f);
    EXPECT_NEAR(m_physics.CharacterPosition(someone).x, 3.65f, 0.06f);
}

TEST_F(Crushing, TheLevelIsNotInItsWay) {
    // In a shaft that touches it, and into its floor.
    Wall({1.0f, 0.0f, -10.0f}, {1.5f, 3.0f, 10.0f});
    Put({0.0f, 1.0f, 0.0f});
    EXPECT_LT(Goes({0.0f, -1.0f, 0.0f}, 0.95f), 0.0f);
}

TEST_F(Crushing, WhatTurnsCrushesWhereItComesDown) {
    // A bridge let down about its edge, over someone and over nobody.
    Put({0.0f, 2.0f, 0.0f});
    m_turn = glm::angleAxis(1.2f, glm::vec3(0.0f, 0.0f, 1.0f));
    Put(m_at);
    const CharacterHandle under = Stand({-0.6f, 0.0f, 0.0f});
    Rest();
    const auto turns = [&] {
        for (int step = 0; step < 200; ++step) {
            const glm::quat next = glm::angleAxis(-0.01f, glm::vec3(0.0f, 0.0f, 1.0f)) * m_turn;
            const std::array move{KinematicMove{m_slab, m_at, next}};
            if (m_physics.Crushed(move).IsValid()) {
                return step;
            }
            m_turn = next;
            Rest(1);
        }
        return -1;
    };
    m_turn = glm::angleAxis(-0.6f, glm::vec3(0.0f, 0.0f, 1.0f));
    Put(m_at);
    EXPECT_EQ(turns(), -1) << "her side goes up";
    m_turn = glm::angleAxis(0.6f, glm::vec3(0.0f, 0.0f, 1.0f));
    Put({0.0f, 2.3f, 0.0f});
    m_physics.SetCharacterPosition(under, {0.7f, 0.03f, 0.0f});
    Rest();
    EXPECT_GT(turns(), 0) << "her side comes down";
}

TEST_F(Crushing, WhatGoesTogetherIsNotInItsOwnWay) {
    Put({0.0f, 0.5f, 0.0f});
    core::Result<BodyId> roof = m_physics.AddKinematicBox({1.0f, 0.1f, 1.0f}, {}, {.translation = {0.0f, 2.6f, 0.0f}});
    ASSERT_TRUE(roof.has_value());
    Stand({0.0f, 0.6f, 0.0f});
    Rest();
    const glm::vec3 by(0.0f, 0.1f, 0.0f);
    const std::array both{KinematicMove{m_slab, m_at + by, m_turn}, KinematicMove{*roof, glm::vec3(0.0f, 2.7f, 0.0f)}};
    EXPECT_FALSE(m_physics.Crushed(both).IsValid());
    EXPECT_TRUE(Crushed(by).IsValid()) << "the floor alone, under a roof that stays 5 cm over her";
}
