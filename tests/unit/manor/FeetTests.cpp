// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/animation/Footwork.hpp>
#include <daidalos/core/Result.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/resources/ModelData.hpp>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Combat.hpp"

using namespace daidalos;

// The feet of the manor's dead (ADR-0214), on their own models and clips: what is drawn of a foot stays where it
// stands, at every pace they have.

namespace {

constexpr float kFrame = 1.0f / 60.0f;
constexpr std::array kPeople{"butler", "cook", "groundskeeper", "guest", "maid", "nurse", "master"};

std::shared_ptr<const animation::ClipSet> ClipsOf(const std::string& name) {
    const std::filesystem::path path =
        std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Manor" / "Characters" / name / (name + ".gltf");
    const core::Result<resources::ModelData> data = resources::LoadModelFile(path);
    if (!data) {
        ADD_FAILURE() << core::Format(data.error());
        return nullptr;
    }
    std::vector<math::Transform> rest;
    std::vector<std::int32_t> parents;
    std::vector<std::string> names;
    for (const resources::ModelNode& node : data->nodes) {
        rest.push_back(node.local);
        parents.push_back(node.parent ? static_cast<std::int32_t>(*node.parent) : animation::kNoParent);
        names.push_back(node.name);
    }
    return std::make_shared<const animation::ClipSet>(
        animation::MakeClipSet(data->animations, std::move(rest), std::move(parents), std::move(names)));
}

/// One of them on an empty floor, and the most a foot slid while it stood.
class Walker {
public:
    Walker(std::shared_ptr<const animation::ClipSet> clips) : m_clips(std::move(clips)) {
        std::vector<ecs::Entity> nodes;
        for (const math::Transform& rest : m_clips->restPose) {
            const ecs::Entity node = m_world.Create();
            m_world.Add<ecs::LocalTransform>(node, ecs::LocalTransform{rest});
            nodes.push_back(node);
        }
        m_root = m_world.Create();
        m_world.Add<ecs::LocalTransform>(m_root);
        animation::Animator animator(m_clips, nodes);
        made = animator.SetRootMotion("Root") && animator.SetFootwork(sandbox::FeetOfPeople());
        for (std::size_t side = 0; side < 2; ++side) {
            const auto found = std::ranges::find(m_clips->names, side == 0 ? "ball_l" : "ball_r");
            m_balls[side] = static_cast<std::size_t>(found - m_clips->names.begin());
        }
        m_world.Add<animation::Animator>(m_root, std::move(animator));
    }

    void Go(float speed, float turning, float seconds, const char* clip) {
        for (int frame = 0; frame < static_cast<int>(seconds / kFrame); ++frame) {
            m_yaw += turning * kFrame;
            auto& place = m_world.Get<ecs::LocalTransform>(m_root);
            place.rotation = glm::angleAxis(m_yaw, glm::vec3(0.0f, 1.0f, 0.0f));
            place.translation += place.rotation * glm::vec3(0.0f, 0.0f, -speed * kFrame);
            auto& animator = m_world.Get<animation::Animator>(m_root);
            animator.Play(clip, {.fade = 0.25f});
            animation::UpdateAnimators(m_world, kFrame);
            for (std::size_t side = 0; side < 2; ++side) {
                const bool down = animator.Feet()->Prints()[side].down;
                const glm::vec3 ball(math::ToMatrix(place) * animator.ModelPose()[m_balls[side]][3]);
                if (down && !m_down[side]) {
                    m_put[side] = ball;
                    ++steps;
                }
                if (down) {
                    slid = std::max(slid,
                                    glm::distance(glm::vec2(ball.x, ball.z), glm::vec2(m_put[side].x, m_put[side].z)));
                }
                if (m_seen) {
                    fastest = std::max(fastest, glm::distance(ball, m_before[side]) / kFrame);
                }
                m_before[side] = ball;
                m_down[side] = down;
            }
            m_seen = true;
        }
    }

    bool made = false;
    float slid = 0.0f;
    int steps = 0;
    /// Meters a second a foot went at most.
    float fastest = 0.0f;

private:
    std::shared_ptr<const animation::ClipSet> m_clips;
    ecs::World m_world;
    ecs::Entity m_root;
    float m_yaw = 0.0f;
    std::array<std::size_t, 2> m_balls{};
    std::array<bool, 2> m_down{};
    std::array<glm::vec3, 2> m_put{};
    std::array<glm::vec3, 2> m_before{};
    bool m_seen = false;
};

} // namespace

TEST(ManorFeetTest, TheDeadDoNotSlideAtAnyPace) {
    for (const char* name : kPeople) {
        const auto clips = ClipsOf(name);
        ASSERT_NE(clips, nullptr);
        // The master goes at 2.2 when it rages.
        for (const float speed : {0.5f, 0.9f, 1.3f, 2.2f}) {
            if (speed > 2.0f && std::string_view(name) != "master") {
                continue;
            }
            Walker walker(clips);
            ASSERT_TRUE(walker.made) << name;
            walker.Go(0.0f, 0.0f, 0.5f, "wait");
            walker.Go(speed, 0.0f, 5.0f, "walk");
            walker.Go(speed, 1.2f, 3.0f, "walk");
            walker.Go(0.0f, 0.0f, 1.5f, "wait");
            EXPECT_LT(walker.slid, 0.02f) << name << " at " << speed << " m/s";
            EXPECT_GT(walker.steps, 8) << name << " at " << speed << " m/s";
        }
    }
}

TEST(ManorFeetTest, NoFootIsThrownAsTheyStartAndStop) {
    for (const char* name : kPeople) {
        const auto clips = ClipsOf(name);
        ASSERT_NE(clips, nullptr);
        Walker walker(clips);
        ASSERT_TRUE(walker.made) << name;
        // Stopped at another moment of its walk each time, with a foot in the air or not.
        for (int time = 0; time < 7; ++time) {
            walker.Go(0.0f, 0.0f, 1.0f, "wait");
            walker.Go(1.0f, 0.0f, 1.0f + (0.2f * static_cast<float>(time)), "walk");
        }
        EXPECT_LT(walker.slid, 0.02f) << name;
        EXPECT_LT(walker.fastest, 6.0f) << name;
    }
}

TEST(ManorFeetTest, TheDeadTurnOnTheSpotByStepping) {
    for (const char* name : kPeople) {
        const auto clips = ClipsOf(name);
        ASSERT_NE(clips, nullptr);
        Walker walker(clips);
        ASSERT_TRUE(walker.made) << name;
        walker.Go(0.0f, 0.0f, 0.5f, "wait");
        const int before = walker.steps;
        walker.Go(0.0f, 1.5f, 2.0f, "wait");
        EXPECT_GE(walker.steps - before, 4) << name;
        EXPECT_LT(walker.slid, 0.02f) << name;
    }
}
