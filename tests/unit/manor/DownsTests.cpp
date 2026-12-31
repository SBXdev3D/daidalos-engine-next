// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/ecs/World.hpp>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Dead.hpp"

using namespace daidalos;

// How the manor's dead go down, lie, crawl and get up (ADR-0229), on their own models: a body comes to rest on the
// floor and not in it, no limb is thrown, and a clip ends where the next one begins.

namespace {

constexpr float kFrame = 1.0f / 30.0f;
constexpr std::array kDead{"butler", "butler_b", "cook", "cook_b", "groundskeeper", "groundskeeper_b",
                           "guest",  "guest_b",  "maid", "maid_b", "nurse",         "nurse_b"};
constexpr std::array kJoints{"pelvis", "spine_03", "head",   "lowerarm_l", "lowerarm_r", "hand_l",
                             "hand_r", "calf_l",   "calf_r", "foot_l",     "foot_r"};

using Pose = std::array<glm::vec3, kJoints.size()>;

/// Where the joints are at each frame of a clip, from its first to its last, over the place it has travelled to.
std::vector<Pose> PosesOf(const std::shared_ptr<const animation::ClipSet>& clips, std::string_view clip) {
    const auto found = clips->Find(clip);
    if (!found) {
        ADD_FAILURE() << "No clip " << clip;
        return {};
    }
    std::array<std::size_t, kJoints.size()> joints{};
    for (std::size_t joint = 0; joint < kJoints.size(); ++joint) {
        const auto at = std::ranges::find(clips->names, kJoints[joint]);
        if (at == clips->names.end()) {
            ADD_FAILURE() << "No joint " << kJoints[joint];
            return {};
        }
        joints[joint] = static_cast<std::size_t>(at - clips->names.begin());
    }
    const auto base = std::ranges::find(clips->names, "Root");
    if (base == clips->names.end()) {
        ADD_FAILURE() << "No root";
        return {};
    }
    const auto travels = static_cast<std::size_t>(base - clips->names.begin());
    ecs::World world;
    std::vector<ecs::Entity> nodes;
    for (const math::Transform& rest : clips->restPose) {
        nodes.push_back(world.Create());
        world.Add<ecs::LocalTransform>(nodes.back(), ecs::LocalTransform{rest});
    }
    const ecs::Entity root = world.Create();
    world.Add<ecs::LocalTransform>(root);
    animation::Animator animator(clips, nodes);
    animator.Play(clip, {.loop = false, .fade = 0.0f});
    world.Add<animation::Animator>(root, std::move(animator));

    const int frames = static_cast<int>(clips->clips[*found].duration / kFrame);
    std::vector<Pose> poses;
    for (int frame = 0; frame <= frames + 1; ++frame) {
        animation::UpdateAnimators(world, frame == 0 ? 0.0f : kFrame);
        const auto& posed = world.Get<animation::Animator>(root).ModelPose();
        const glm::vec3 over = glm::vec3(posed[travels][3]) * glm::vec3(1.0f, 0.0f, 1.0f);
        Pose pose{};
        for (std::size_t joint = 0; joint < joints.size(); ++joint) {
            pose[joint] = glm::vec3(posed[joints[joint]][3]) - over;
        }
        poses.push_back(pose);
    }
    return poses;
}

float Apart(const Pose& one, const Pose& other) {
    float most = 0.0f;
    for (std::size_t joint = 0; joint < one.size(); ++joint) {
        most = std::max(most, glm::distance(one[joint], other[joint]));
    }
    return most;
}

} // namespace

TEST(ManorDownsTest, NoLimbIsThrownOrInTheFloor) {
    for (const char* name : kDead) {
        const auto clips = manor_test::ClipsOf(name);
        ASSERT_NE(clips, nullptr);
        for (const char* clip : {"crawl", "crawl_wait", "fall_front", "get_up_front", "get_up"}) {
            const std::vector<Pose> poses = PosesOf(clips, clip);
            ASSERT_GT(poses.size(), 20u) << name << " " << clip;
            float fastest = 0.0f;
            float lowest = 1.0f;
            for (std::size_t frame = 0; frame < poses.size(); ++frame) {
                fastest = std::max(fastest, frame > 0 ? Apart(poses[frame], poses[frame - 1]) / kFrame : 0.0f);
                for (const glm::vec3& joint : poses[frame]) {
                    lowest = std::min(lowest, joint.y);
                }
            }
            EXPECT_LT(fastest, 5.0f) << name << " " << clip;
            EXPECT_GT(lowest, 0.0f) << name << " " << clip;
        }
    }
}

TEST(ManorDownsTest, AClipEndsWhereTheNextBegins) {
    for (const char* name : kDead) {
        const auto clips = manor_test::ClipsOf(name);
        ASSERT_NE(clips, nullptr);
        for (const auto& [clip, next] :
             {std::pair{"crawl", "crawl"}, std::pair{"crawl_wait", "crawl_wait"}, std::pair{"fall_front", "crawl_wait"},
              std::pair{"get_up_front", "wait"}, std::pair{"get_up", "wait"}}) {
            const std::vector<Pose> poses = PosesOf(clips, clip);
            const std::vector<Pose> after = PosesOf(clips, next);
            ASSERT_FALSE(poses.empty() || after.empty()) << name << " " << clip;
            // The groundskeeper's boots are 3 cm lower as he waits: the feet are set on the ground in the game.
            EXPECT_LT(Apart(poses.back(), after.front()), 0.04f) << name << " " << clip;
        }
    }
}

TEST(ManorDownsTest, TheyGoDownAndGetUp) {
    for (const char* name : kDead) {
        const auto clips = manor_test::ClipsOf(name);
        ASSERT_NE(clips, nullptr);
        // The height of the hips, at either end.
        const std::vector<Pose> down = PosesOf(clips, "fall_front");
        ASSERT_FALSE(down.empty()) << name;
        EXPECT_GT(down.front()[0].y, 0.65f) << name;
        EXPECT_LT(down.back()[0].y, 0.3f) << name;
        for (const char* clip : {"get_up_front", "get_up"}) {
            const std::vector<Pose> up = PosesOf(clips, clip);
            ASSERT_FALSE(up.empty()) << name;
            EXPECT_LT(up.front()[0].y, 0.3f) << name << " " << clip;
            EXPECT_GT(up.back()[0].y, 0.7f) << name << " " << clip;
        }
    }
}

TEST(ManorDownsTest, NoTwoOfTheDeadGoDownOrGetUpAlike) {
    for (const char* clip : {"crawl", "fall_front", "get_up_front", "get_up"}) {
        std::vector<std::pair<const char*, Pose>> halfway;
        for (const char* name : kDead) {
            const auto clips = manor_test::ClipsOf(name);
            ASSERT_NE(clips, nullptr);
            const std::vector<Pose> poses = PosesOf(clips, clip);
            ASSERT_FALSE(poses.empty()) << name;
            for (const auto& [other, pose] : halfway) {
                EXPECT_GT(Apart(poses[poses.size() / 2], pose), 0.1f) << name << " as " << other << ": " << clip;
            }
            halfway.emplace_back(name, poses[poses.size() / 2]);
        }
    }
}

// One that the level laid down is limp (ADR-0233): the first pose of its way up has its head and its hands in the air.
TEST(ManorDownsTest, TheyLieLimp) {
    for (const char* name : kDead) {
        const auto clips = manor_test::ClipsOf(name);
        ASSERT_NE(clips, nullptr);
        const bool onFront = clips->Find("lie_front").has_value();
        EXPECT_NE(onFront, clips->Find("lie").has_value()) << name;
        const std::vector<Pose> poses = PosesOf(clips, onFront ? "lie_front" : "lie");
        ASSERT_FALSE(poses.empty()) << name;
        EXPECT_LT(Apart(poses.front(), poses.back()), 0.001f) << name;
        for (std::size_t joint = 0; joint < kJoints.size(); ++joint) {
            const float high = poses.front()[joint].y;
            // The middles of its bones: a chest is some 20 cm over the floor on its front, a limb a few.
            EXPECT_GT(high, 0.0f) << name << " " << kJoints[joint];
            EXPECT_LT(high, kJoints[joint] == std::string_view("spine_03") ? 0.23f : 0.18f)
                << name << " " << kJoints[joint];
        }
        // It gets up from about where it lies, facing the same way.
        const std::vector<Pose> up = PosesOf(clips, onFront ? "get_up_front" : "get_up");
        ASSERT_FALSE(up.empty()) << name;
        EXPECT_LT(glm::distance(poses.front()[0], up.front()[0]), 0.15f) << name;
        // The second groundskeeper's way up begins with him half sitting.
        EXPECT_LT(glm::distance(poses.front()[2], up.front()[2]), 0.75f) << name;
    }
}
