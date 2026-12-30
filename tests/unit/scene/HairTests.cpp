// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Hair.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <vector>

using namespace daidalos;
using namespace daidalos::scene;

namespace {

constexpr float kFrame = 1.0f / 60.0f;
constexpr float kLink = 0.08f;
constexpr float kSkull = 0.1f;

// A head 1.6 m up, a ball in it, and a lock of four links that leaves its back and lies out behind it at rest.
class HairOnAHead : public ::testing::Test {
protected:
    void SetUp() override {
        m_model = Node("Model", {}, glm::vec3(0.0f));
        m_head = Node("head", m_model, glm::vec3(0.0f, 1.6f, 0.0f));
        std::vector<ecs::Entity> nodes{m_model, m_head};
        nodes.push_back(Node("hair_ball_0", m_head, glm::vec3(0.0f)));
        m_world.Get<ecs::LocalTransform>(nodes.back()).scale = glm::vec3(kSkull);
        ecs::Entity above = m_head;
        for (int link = 0; link < 5; ++link) {
            above = Node("hair_0_" + std::to_string(link), above, glm::vec3(0.0f, 0.0f, link == 0 ? kSkull : kLink));
            nodes.push_back(above);
            m_lock.push_back(above);
        }
        AddHair(m_world, m_model, nodes);
    }

    ecs::Entity Node(const std::string& name, ecs::Entity parent, const glm::vec3& at) {
        const ecs::Entity node = m_world.Create();
        ecs::LocalTransform transform;
        transform.translation = at;
        m_world.Add<ecs::LocalTransform>(node, transform);
        m_world.Add<NodeName>(node, name);
        if (!parent.IsNull()) {
            EXPECT_TRUE(m_world.SetParent(node, parent).has_value());
        }
        return node;
    }

    void Run(float seconds, const animation::GroundProbe& probe = {}) {
        for (int frame = 0; frame < static_cast<int>(std::lround(seconds / kFrame)); ++frame) {
            MoveHair(m_world, kFrame, probe);
        }
    }

    // Where the bones, and not the simulation, put the links.
    std::vector<glm::vec3> Links() const {
        std::vector<glm::vec3> links;
        for (const ecs::Entity node : m_lock) {
            glm::mat4 matrix(1.0f);
            for (ecs::Entity at = node; !at.IsNull(); at = m_world.Parent(at)) {
                matrix = math::ToMatrix(m_world.Get<ecs::LocalTransform>(at)) * matrix;
            }
            links.emplace_back(matrix[3]);
        }
        return links;
    }

    ecs::World m_world;
    ecs::Entity m_model;
    ecs::Entity m_head;
    std::vector<ecs::Entity> m_lock;
};

} // namespace

TEST_F(HairOnAHead, HangsDownFromTheScalpAtItsLengthAndOutOfTheSkull) {
    Run(2.0f);
    const std::vector<glm::vec3> links = Links();
    EXPECT_NEAR(glm::distance(links[0], glm::vec3(0.0f, 1.6f, kSkull)), 0.0f, 1e-4f);
    for (std::size_t link = 1; link < links.size(); ++link) {
        EXPECT_NEAR(glm::distance(links[link], links[link - 1]), kLink, 1e-4f) << link;
        EXPECT_GE(glm::distance(links[link], glm::vec3(0.0f, 1.6f, 0.0f)), kSkull - 1e-3f) << link;
    }
    EXPECT_LT(links.back().y, links.front().y - 0.2f) << "It lay straight out";
}

TEST_F(HairOnAHead, FallsTheOtherWayOnAHeadHeldUpsideDown) {
    m_world.Get<ecs::LocalTransform>(m_head).rotation = glm::angleAxis(glm::radians(180.0f), glm::vec3(0, 0, 1));
    Run(2.0f);
    const std::vector<glm::vec3> links = Links();
    EXPECT_LT(links.back().y, links.front().y - 0.2f);
}

TEST_F(HairOnAHead, ComesAfterTheHeadAndSwingsPastIt) {
    Run(2.0f);
    const float hung = Links().back().x;
    float behind = 0.0f;
    float past = 0.0f;
    ecs::LocalTransform& model = m_world.Get<ecs::LocalTransform>(m_model);
    for (int frame = 0; frame < 90; ++frame) {
        if (frame < 15) {
            model.translation.x += 2.0f * kFrame;
        }
        MoveHair(m_world, kFrame);
        const float tip = Links().back().x - hung - model.translation.x;
        behind = std::min(behind, tip);
        past = std::max(past, tip);
    }
    EXPECT_LT(behind, -0.05f);
    EXPECT_GT(past, 0.01f);
    Run(2.0f);
    EXPECT_NEAR(Links().back().x - hung, model.translation.x, 0.03f);
}

TEST_F(HairOnAHead, DoesNotFoldBackOnItselfWhenThrownAbout) {
    Run(1.0f);
    ecs::LocalTransform& head = m_world.Get<ecs::LocalTransform>(m_head);
    float sharpest = 1.0f;
    for (int frame = 0; frame < 120; ++frame) {
        const float side = frame % 24 < 12 ? 1.0f : -1.0f;
        head.rotation = glm::angleAxis(glm::radians(80.0f) * side, glm::vec3(1.0f, 0.0f, 0.0f));
        MoveHair(m_world, kFrame);
        const std::vector<glm::vec3> links = Links();
        for (std::size_t link = 2; link < links.size(); ++link) {
            sharpest = std::min(sharpest, glm::dot(glm::normalize(links[link] - links[link - 1]),
                                                   glm::normalize(links[link - 1] - links[link - 2])));
        }
    }
    EXPECT_GT(sharpest, std::cos(glm::radians(45.0f)));
}

TEST_F(HairOnAHead, LiesOnTheFloor) {
    m_world.Get<ecs::LocalTransform>(m_head).translation.y = kSkull;
    Run(2.0f, [](const glm::vec3&, float) { return std::optional(animation::Ground{.height = 0.0f}); });
    for (const glm::vec3& link : Links()) {
        EXPECT_GE(link.y, -1e-3f);
    }
    EXPECT_LT(Links().back().y, 0.03f);
}

TEST_F(HairOnAHead, IsLeftAloneOnceStillAndStartsAgainWithTheHead) {
    Run(6.0f);
    EXPECT_GE(m_world.Get<Hair>(m_model).still, 0.5f);
    const std::vector<glm::vec3> before = Links();
    Run(1.0f);
    EXPECT_EQ(Links(), before);
    m_world.Get<ecs::LocalTransform>(m_head).rotation = glm::angleAxis(0.4f, glm::vec3(0, 1, 0));
    MoveHair(m_world, kFrame);
    EXPECT_EQ(m_world.Get<Hair>(m_model).still, 0.0f);
    // Somewhere else at once, as from a saved game: it hangs there, and was not dragged along.
    m_world.Get<ecs::LocalTransform>(m_model).translation = glm::vec3(30.0f, 0.0f, 0.0f);
    MoveHair(m_world, kFrame);
    EXPECT_NEAR(glm::distance(Links().back(), Links().front()), 0.0f, 4.0f * kLink + 1e-3f);
    EXPECT_NEAR(Links().back().x, 30.0f, 0.2f);
}

TEST_F(HairOnAHead, KeepsItsLengthWhateverTheFrameTime) {
    ecs::LocalTransform& head = m_world.Get<ecs::LocalTransform>(m_head);
    float turn = 0.0f;
    for (const float delta : {0.001f, 0.1f, 0.5f, 0.004f, 0.033f, 0.25f, 0.016f, 0.016f}) {
        turn += 1.3f;
        head.rotation = glm::angleAxis(turn, glm::normalize(glm::vec3(1.0f, 2.0f, 0.5f)));
        MoveHair(m_world, delta);
        const std::vector<glm::vec3> links = Links();
        for (std::size_t link = 1; link < links.size(); ++link) {
            EXPECT_NEAR(glm::distance(links[link], links[link - 1]), kLink, 1e-4f) << delta;
        }
    }
}

TEST_F(HairOnAHead, OfAHeadCutOffPassesWhereTheBodyWas) {
    const ecs::Entity chest = Node("chest", m_model, glm::vec3(0.0f, 1.42f, 0.22f));
    const ecs::Entity ball = Node("hair_ball_1", chest, glm::vec3(0.0f));
    m_world.Get<ecs::LocalTransform>(ball).scale = glm::vec3(0.12f);
    std::vector<ecs::Entity> nodes{m_model, m_head, chest, m_world.FirstChild(m_head), ball};
    nodes.insert(nodes.end(), m_lock.begin(), m_lock.end());
    m_world.Remove<Hair>(m_model);
    AddHair(m_world, m_model, nodes);
    const auto nearest = [&] {
        float far = 1.0f;
        for (const glm::vec3& link : Links()) {
            far = std::min(far, glm::distance(link, glm::vec3(0.0f, 1.42f, 0.22f)));
        }
        return far;
    };
    Run(2.0f);
    EXPECT_GE(nearest(), 0.11f);
    KeepHairOfHead(m_world, m_model);
    m_world.Get<Hair>(m_model).still = 0.0f;
    Run(2.0f);
    EXPECT_LT(nearest(), 0.11f);
}

TEST(HairTest, AModelWithoutHairHasNone) {
    ecs::World world;
    const ecs::Entity model = world.Create();
    world.Add<ecs::LocalTransform>(model);
    AddHair(world, model, std::vector<ecs::Entity>{model});
    EXPECT_FALSE(world.Has<Hair>(model));
}
