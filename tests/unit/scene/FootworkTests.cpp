// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/animation/Footwork.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/ecs/World.hpp>

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace daidalos;
using animation::Footwork;
using animation::kNoParent;
using resources::AnimationChannel;
using resources::AnimationData;
using resources::AnimationPath;

namespace {

constexpr float kFrame = 1.0f / 60.0f;
constexpr float kCycle = 1.2f;
constexpr float kStride = 1.2f; // Meters a cycle.
constexpr float kFarther = 0.08f;
constexpr float kPi = 3.14159265f;

enum Node : std::uint32_t { Root, Pelvis, ThighL, CalfL, FootL, BallL, ThighR, CalfR, FootR, BallR, Count };

/// A pair of legs 0.9 m long that walk a meter a second along -Z, their feet on the ground for 60% of the cycle; and
/// that stand. With more than one stride to the walk's clip, every other one comes down farther ahead.
std::shared_ptr<const animation::ClipSet> Walker(int strides = 1) {
    const float whole = kCycle * static_cast<float>(strides);
    std::vector<math::Transform> rest(Count);
    std::vector<std::int32_t> parents{kNoParent, Root, Pelvis, ThighL, CalfL, FootL, Pelvis, ThighR, CalfR, FootR};
    std::vector<std::string> names{"Root",   "pelvis",  "thigh_l", "calf_l", "foot_l",
                                   "ball_l", "thigh_r", "calf_r",  "foot_r", "ball_r"};
    rest[Pelvis].translation = {0.0f, 0.93f, 0.0f};
    for (const std::uint32_t side : {ThighL, ThighR}) {
        rest[side].translation = {side == ThighL ? -0.1f : 0.1f, 0.0f, 0.0f};
        rest[side + 1].translation = {0.0f, -0.45f, -0.03f};
        rest[side + 2].translation = {0.0f, -0.43f, 0.03f};
        rest[side + 3].translation = {0.0f, -0.05f, -0.12f};
    }
    AnimationData walk{.name = "walk"};
    AnimationChannel travel{.node = Root, .path = AnimationPath::Translation};
    travel.times = {0.0f, whole};
    travel.values = {glm::vec4(0.0f), glm::vec4(0.0f, 0.0f, -kStride * static_cast<float>(strides), 0.0f)};
    walk.channels.push_back(travel);
    // Walking, the hips are lower: the legs reach the ground before and behind.
    AnimationChannel hips{.node = Pelvis, .path = AnimationPath::Translation};
    hips.times = {0.0f, whole};
    hips.values = {glm::vec4(0.0f, 0.84f, 0.0f, 0.0f), glm::vec4(0.0f, 0.84f, 0.0f, 0.0f)};
    walk.channels.push_back(hips);
    // Each frame's legs bent by IK to where the feet are.
    std::array<std::array<AnimationChannel, 3>, 2> turns;
    constexpr int kKeys = 48;
    const auto farther = [&](int stride) { return stride % strides % 2 == 1 ? kFarther : 0.0f; };
    for (int key = 0; key <= kKeys * strides; ++key) {
        const float phase = static_cast<float>(key) / kKeys;
        std::vector<math::Transform> pose = rest;
        pose[Pelvis].translation.y = 0.84f;
        for (std::uint32_t side = 0; side < 2; ++side) {
            const std::uint32_t thigh = side == 0 ? ThighL : ThighR;
            float p = phase + (0.5f * static_cast<float>(side));
            const int stride = static_cast<int>(std::floor(p));
            p -= std::floor(p);
            const float reach = 0.3f * kStride;
            const float air = std::max((p - 0.6f) / 0.4f, 0.0f);
            const float along = (p < 0.6f ? reach - (p * kStride) : -reach + (air * 2.0f * reach)) +
                                glm::mix(farther(stride), farther(stride + 1), air);
            const float up = p < 0.6f ? 0.0f : 0.1f * std::sin((p - 0.6f) / 0.4f * kPi);
            const glm::vec3 foot(side == 0 ? -0.1f : 0.1f, 0.05f + up, -along);
            animation::SolveTwoBone(pose, parents, thigh, thigh + 1, thigh + 2, foot, {foot.x, 0.5f, -2.0f}, 1.0f);
            for (std::uint32_t joint = 0; joint < 3; ++joint) {
                AnimationChannel& channel = turns[side][joint];
                channel.node = thigh + joint;
                channel.path = AnimationPath::Rotation;
                // The foot stays flat, whatever the leg does.
                const glm::quat turn = joint < 2 ? pose[thigh + joint].rotation
                                                 : glm::inverse(pose[thigh].rotation * pose[thigh + 1].rotation);
                channel.times.push_back(phase * kCycle);
                channel.values.emplace_back(turn.x, turn.y, turn.z, turn.w);
            }
        }
    }
    for (const auto& side : turns) {
        walk.channels.insert(walk.channels.end(), side.begin(), side.end());
    }
    // The same, at half as much speed again.
    AnimationData hurry = walk;
    hurry.name = "hurry";
    for (AnimationChannel& channel : hurry.channels) {
        for (float& time : channel.times) {
            time /= 1.5f;
        }
    }
    AnimationData wait{.name = "wait"};
    AnimationData blow{.name = "blow"};
    for (AnimationData* still : {&wait, &blow}) {
        AnimationChannel hold{.node = Pelvis, .path = AnimationPath::Translation};
        hold.times = {0.0f, 1.0f};
        hold.values = {glm::vec4(0.0f, 0.93f, 0.0f, 0.0f), glm::vec4(0.0f, 0.93f, 0.0f, 0.0f)};
        still->channels.push_back(hold);
    }
    const std::array clips{walk, hurry, wait, blow};
    return std::make_shared<animation::ClipSet>(animation::MakeClipSet(clips, rest, parents, names));
}

const animation::FootworkOptions kOptions{
    .legs = {{{"thigh_l", "calf_l", "foot_l", "ball_l"}, {"thigh_r", "calf_r", "foot_r", "ball_r"}}},
    .pelvis = "pelvis",
    .walk = "walk",
    .hurry = "hurry",
    .stands = {"wait"}};

constexpr float kRise = 0.18f;
constexpr float kRun = 0.36f;

/// Twenty steps up towards -Z from a meter before the middle, and level on both sides.
float StairsAt(float z) {
    return kRise * std::clamp(std::floor((-z - 1.0f) / kRun) + 1.0f, 0.0f, 20.0f);
}

std::optional<animation::Ground> OnStairs(const glm::vec3& from, float down) {
    const float height = StairsAt(from.z);
    return height > from.y || height < from.y - down ? std::nullopt : std::optional(animation::Ground{height});
}

/// Up a slope of 30 degrees towards -Z.
std::optional<animation::Ground> OnSlope(const glm::vec3& from, float /*down*/) {
    const float slope = std::tan(kPi / 6.0f);
    return animation::Ground{-from.z * slope, glm::normalize(glm::vec3(0.0f, 1.0f, slope))};
}

/// A body moved by the game, and what its feet leave.
struct Body {
    ecs::World world;
    ecs::Entity root;
    std::shared_ptr<const animation::ClipSet> clips;
    glm::vec3 at{0.0f};
    float yaw = 0.0f;
    /// The speed of the floor it is on, and how far that has carried it.
    glm::vec3 ride{0.0f};
    glm::vec3 carried{0.0f};
    /// The most a foot moved over the ground while it was down, in all, from where it was put.
    float slid = 0.0f;
    /// The most a foot went in a frame, and how often each was put down.
    float jumped = 0.0f;
    int steps = 0;
    std::array<Footwork::Print, 2> last{};
    std::array<glm::vec3, 2> put{};
    std::array<glm::vec3, 2> before{};
    bool seen = false;
    animation::GroundProbe probe;
    std::function<void()> look;

    explicit Body(int strides = 1) : clips(Walker(strides)) {
        std::vector<ecs::Entity> nodes;
        for (const math::Transform& rest : clips->restPose) {
            const ecs::Entity node = world.Create();
            world.Add<ecs::LocalTransform>(node, ecs::LocalTransform{rest});
            nodes.push_back(node);
        }
        root = world.Create();
        world.Add<ecs::LocalTransform>(root);
        animation::Animator animator(clips, nodes);
        EXPECT_TRUE(animator.SetRootMotion("Root"));
        EXPECT_TRUE(animator.SetFootwork(kOptions));
        animator.Play("wait");
        world.Add<animation::Animator>(root, std::move(animator));
    }
    animation::Animator& Animator() { return world.Get<animation::Animator>(root); }

    /// Where the ball of a foot is drawn, and not where it was meant to go.
    glm::vec3 Ball(std::size_t side) {
        const glm::mat4 placed = math::ToMatrix(world.Get<ecs::LocalTransform>(root));
        return glm::vec3(placed * Animator().ModelPose()[side == 0 ? BallL : BallR][3]);
    }

    void Go(float speed, float turning, float seconds, const char* clip) {
        for (int frame = 0; frame < static_cast<int>(seconds / kFrame); ++frame) {
            yaw += turning * kFrame;
            at += glm::vec3(-std::sin(yaw), 0.0f, -std::cos(yaw)) * speed * kFrame;
            if (ride != glm::vec3(0.0f)) {
                at += ride * kFrame;
                carried += ride * kFrame;
                Animator().SetCarried(carried);
            }
            if (probe) {
                at.y = probe(at + glm::vec3(0.0f, 5.0f, 0.0f), 10.0f)->height;
            }
            auto& place = world.Get<ecs::LocalTransform>(root);
            place.translation = at;
            place.rotation = glm::angleAxis(yaw, glm::vec3(0.0f, 1.0f, 0.0f));
            Animator().Play(clip, {.fade = 0.25f});
            animation::UpdateAnimators(world, kFrame, probe);
            if (look) {
                look();
            }
            for (std::size_t side = 0; side < 2; ++side) {
                const Footwork::Print print = Animator().Feet()->Prints()[side];
                glm::vec3 ball = Ball(side) - carried;
                ball.y = 0.0f;
                if (print.down && !last[side].down) {
                    put[side] = ball;
                    ++steps;
                }
                if (print.down) {
                    slid = std::max(slid, glm::distance(ball, put[side]));
                }
                if (seen) {
                    jumped = std::max(jumped, glm::distance(ball, before[side]));
                }
                before[side] = ball;
                last[side] = print;
            }
            seen = true;
        }
    }
};

} // namespace

TEST(FootworkTest, FindsWhenTheFeetOfAWalkStand) {
    const auto clips = Walker();
    const std::optional<Footwork> work = Footwork::Make(*clips, Root, kOptions);
    ASSERT_TRUE(work.has_value());
    const animation::Walk& walk = work->TheWalk();
    EXPECT_NEAR(walk.speed, 1.0f, 0.01f);
    EXPECT_NEAR(walk.forward.z, -1.0f, 0.01f);
    for (const animation::Steps& foot : walk.feet) {
        ASSERT_EQ(foot.stands.size(), 1U);
        EXPECT_NEAR(foot.stands[0].up - foot.stands[0].down, 0.6f, 0.08f);
    }
    EXPECT_TRUE(walk.feet[0].Holds(0.3f));
    EXPECT_FALSE(walk.feet[0].Holds(0.8f));
    EXPECT_TRUE(walk.feet[1].Holds(0.8f));
    EXPECT_FALSE(walk.feet[1].Holds(0.3f));
    for (int look = 0; look < 100; ++look) {
        const float phase = static_cast<float>(look) / 100.0f;
        EXPECT_TRUE(walk.feet[0].Holds(phase) || walk.feet[1].Holds(phase)) << phase;
    }
    EXPECT_TRUE(walk.feet[1].Holds(0.02f)); // Across the cycle's end.
}

TEST(FootworkTest, FindsEachStrideOfAWalkOfSeveral) {
    const auto clips = Walker(2);
    const std::optional<Footwork> work = Footwork::Make(*clips, Root, kOptions);
    ASSERT_TRUE(work.has_value());
    const animation::Walk& walk = work->TheWalk();
    EXPECT_NEAR(walk.speed, 1.0f, 0.01f);
    for (const animation::Steps& foot : walk.feet) {
        ASSERT_EQ(foot.stands.size(), 2U);
        for (const animation::Contact& stand : foot.stands) {
            EXPECT_NEAR(stand.up - stand.down, 0.3f, 0.05f);
        }
    }
    const animation::Steps& left = walk.feet[0];
    const float first = left.Middle(0.15f);
    const float second = left.Middle(0.65f);
    EXPECT_NEAR(second - first, kFarther, 0.02f);
    EXPECT_NEAR(left.Middle(0.4f), (first + second) / 2.0f, 0.03f); // In the air, on its way from one to the other.
    EXPECT_NEAR(left.Next(0.15f).middle, second, 0.001f);
    EXPECT_NEAR(left.Next(0.65f).middle, first, 0.001f); // Across the cycle's end.
}

TEST(FootworkTest, AModelWithoutTheNodesOrATravellingWalkHasNone) {
    const auto clips = Walker();
    animation::FootworkOptions options = kOptions;
    options.legs[1].ball = "toe";
    EXPECT_FALSE(Footwork::Make(*clips, Root, options).has_value());
    options = kOptions;
    options.walk = "wait";
    EXPECT_FALSE(Footwork::Make(*clips, Root, options).has_value());
}

TEST(FootworkTest, TheStrideAndTheRateMakeTheSpeed) {
    for (const float speed : {0.1f, 0.5f, 1.0f, 1.4f, 3.0f}) {
        const animation::Pacing pacing = animation::PaceAt(speed, 1.0f);
        EXPECT_NEAR(pacing.rate * pacing.stride, speed, 1e-4f);
        EXPECT_LE(pacing.stride, 1.401f);
    }
    // Faster by longer steps too, not only by more of them.
    EXPECT_GT(animation::PaceAt(1.4f, 1.0f).stride, 1.1f);
}

TEST(FootworkTest, FeetStandStillWhateverTheSpeed) {
    for (const float speed : {0.5f, 0.8f, 1.0f, 1.35f}) {
        Body body;
        body.Go(0.0f, 0.0f, 0.5f, "wait");
        body.Go(speed, 0.0f, 6.0f, "walk");
        EXPECT_LT(body.slid, 0.02f) << speed;
        EXPECT_GT(body.steps, 6) << speed;
        // A foot in the air goes a few times as fast as the body, and never jumps.
        EXPECT_LT(body.jumped, speed * 5.0f * kFrame) << speed;
    }
}

TEST(FootworkTest, FeetStandStillInAWalkOfSeveralStrides) {
    for (const float speed : {0.5f, 1.0f, 1.6f}) {
        Body body(2);
        body.Go(speed, 0.0f, 6.0f, "walk");
        EXPECT_LT(body.slid, 0.02f) << speed;
        EXPECT_LT(body.jumped, 0.1f) << speed;
        EXPECT_GT(body.steps, 6) << speed;
    }
}

TEST(FootworkTest, FromOneWalkToAnotherTheFeetGoOn) {
    // Whenever in its stride it hurries, and slows down again.
    for (const float after : {2.0f, 2.2f, 2.4f, 2.6f, 2.8f, 3.0f}) {
        Body body(2);
        body.Go(0.8f, 0.0f, after, "walk");
        EXPECT_NEAR(body.Animator().Feet()->TheWalk().speed, 1.0f, 0.01f);
        body.Go(1.5f, 0.0f, 2.0f, "hurry");
        EXPECT_NEAR(body.Animator().Feet()->TheWalk().speed, 1.5f, 0.01f);
        EXPECT_NEAR(body.Animator().Feet()->SpeedOf("walk"), 1.0f, 0.01f);
        EXPECT_NEAR(body.Animator().Feet()->SpeedOf("hurry"), 1.5f, 0.01f);
        body.Go(0.8f, 0.0f, 2.0f, "walk");
        EXPECT_NEAR(body.Animator().Feet()->TheWalk().speed, 1.0f, 0.01f);
        EXPECT_LT(body.slid, 0.02f) << after;
        EXPECT_LT(body.jumped, 0.13f) << after;
    }
}

TEST(FootworkTest, FeetStandStillInACurve) {
    Body body;
    body.Go(0.0f, 0.0f, 0.5f, "wait");
    body.Go(1.0f, 0.9f, 6.0f, "walk");
    body.Go(1.0f, -0.9f, 6.0f, "walk");
    EXPECT_LT(body.slid, 0.02f);
}

TEST(FootworkTest, FeetStandStillOnAFloorThatMoves) {
    // As on a floor that does not: the same steps, and the legs as they were.
    Body still;
    Body carried;
    carried.ride = {1.0f, 1.5f, 0.5f};
    for (Body* body : {&still, &carried}) {
        body->Go(0.0f, 0.0f, 1.0f, "wait");
        body->Go(0.8f, 0.3f, 4.0f, "walk");
        body->Go(0.0f, 0.0f, 1.0f, "wait");
        EXPECT_LT(body->slid, 0.02f);
    }
    EXPECT_EQ(carried.steps, still.steps);
    for (std::size_t side = 0; side < 2; ++side) {
        EXPECT_LT(glm::distance(carried.Ball(side) - carried.carried, still.Ball(side)), 0.01f);
    }
}

TEST(FootworkTest, StoppingBringsTheFeetTogetherByStepping) {
    Body body;
    body.Go(0.0f, 0.0f, 0.5f, "wait");
    body.Go(1.0f, 0.0f, 3.3f, "walk");
    body.Go(0.0f, 0.0f, 2.5f, "wait");
    EXPECT_LT(body.slid, 0.02f);
    for (std::size_t side = 0; side < 2; ++side) {
        EXPECT_TRUE(body.last[side].down);
        // Under the body, where it stands: the ball of the foot is 0.12 m before the hips.
        EXPECT_NEAR(body.Ball(side).z, body.at.z - 0.12f, 0.1f);
    }
}

TEST(FootworkTest, TurningOnTheSpotSteps) {
    Body body;
    body.Go(0.0f, 0.0f, 0.5f, "wait");
    const int before = body.steps;
    body.Go(0.0f, 1.5f, 2.0f, "wait");
    body.Go(0.0f, 0.0f, 1.5f, "wait");
    EXPECT_GE(body.steps - before, 4);
    EXPECT_LT(body.slid, 0.02f);
    // Turned by 3 radians, the left foot is on the body's left again.
    const glm::vec3 left = glm::angleAxis(body.yaw, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::vec3(-0.1f, 0.0f, -0.12f);
    EXPECT_NEAR(body.Ball(0).x, left.x, 0.08f);
    EXPECT_NEAR(body.Ball(0).z, left.z, 0.08f);
}

TEST(FootworkTest, OtherClipsHaveTheirFeet) {
    Body body;
    body.Go(1.0f, 0.0f, 2.0f, "walk");
    body.Go(0.0f, 0.0f, 0.5f, "blow");
    EXPECT_FALSE(body.last[0].down);
    EXPECT_FALSE(body.last[1].down);
    EXPECT_NEAR(body.Ball(0).z, body.at.z - 0.12f, 0.01f);
}

TEST(FootworkTest, ABodyPutElsewhereTakesItsFeetWithIt) {
    Body body;
    body.Go(1.0f, 0.0f, 2.0f, "walk");
    body.at += glm::vec3(20.0f, 0.0f, 0.0f);
    body.last = {};
    body.seen = false;
    body.Go(1.0f, 0.0f, kFrame * 1.5f, "walk");
    EXPECT_NEAR(body.Ball(0).x, body.at.x, 0.5f);
    EXPECT_NEAR(body.Ball(1).x, body.at.x, 0.5f);
}

TEST(FootworkTest, OnStairsEachFootStandsOnATread) {
    for (const float speed : {0.5f, 0.6f, 0.75f, 0.9f, 1.05f}) {
        for (const bool up : {true, false}) {
            Body body;
            body.probe = OnStairs;
            if (!up) {
                body.at.z = -9.5f;
                body.yaw = kPi;
            }
            float farthest = 0.0f;
            float nearestEdge = 1.0f;
            float under = 0.0f;
            float jump = 0.0f;
            std::optional<float> hips;
            body.Go(0.0f, 0.0f, 0.5f, "wait");
            body.look = [&] {
                const glm::mat4 placed = math::ToMatrix(body.world.Get<ecs::LocalTransform>(body.root));
                const float now = (placed * body.Animator().ModelPose()[Pelvis])[3].y;
                jump = std::max(jump, std::abs(now - hips.value_or(now)));
                hips = now;
                for (std::size_t side = 0; side < 2; ++side) {
                    const glm::vec3 ball = body.Ball(side);
                    under = std::max(under, StairsAt(ball.z) - ball.y);
                    if (!body.Animator().Feet()->Prints()[side].down) {
                        continue;
                    }
                    farthest = std::max(farthest, std::abs(ball.y - StairsAt(ball.z)));
                    // From the tread's edge, which is towards +Z.
                    const float along = (-ball.z - 1.0f) / kRun;
                    if (along > 0.0f && along < 19.0f) {
                        nearestEdge = std::min(nearestEdge, (along - std::floor(along)) * kRun);
                    }
                }
            };
            body.Go(speed, 0.0f, 9.0f / speed, "walk");
            const std::string what = (up ? "up at " : "down at ") + std::to_string(speed);
            EXPECT_LT(farthest, 0.02f) << what;
            EXPECT_GT(nearestEdge, 0.04f) << what;
            EXPECT_LT(under, 0.06f) << what;
            EXPECT_LT(jump, 0.05f) << what;
            EXPECT_LT(body.slid, 0.02f) << what;
        }
    }
}

TEST(FootworkTest, OnASlopeTheFeetLieAsItDoes) {
    Body body;
    body.probe = OnSlope;
    body.Go(0.0f, 0.0f, 1.0f, "wait");
    for (std::size_t side = 0; side < 2; ++side) {
        const glm::vec3 ball = body.Ball(side);
        EXPECT_NEAR(ball.y, OnSlope(ball, 0.0f)->height, 0.02f);
        const glm::vec3 up = glm::vec3(body.Animator().ModelPose()[side == 0 ? FootL : FootR][1]);
        EXPECT_GT(glm::dot(up, OnSlope(ball, 0.0f)->normal), 0.99f);
    }
}

TEST(FootworkTest, ABodyWithNoWalkIsSetOnTheGroundUnderItsClip) {
    Body body;
    animation::FootworkOptions options = kOptions;
    options.walk.clear();
    ASSERT_TRUE(body.Animator().SetFootwork(options));
    body.probe = OnStairs;
    body.at.z = -3.0f;
    body.Go(0.0f, 0.0f, 1.0f, "wait");
    for (std::size_t side = 0; side < 2; ++side) {
        const glm::vec3 ball = body.Ball(side);
        EXPECT_NEAR(ball.y, StairsAt(ball.z), 0.02f);
    }
    // One that falls is where the game has it.
    body.Animator().SetGrounded(false);
    body.Go(0.0f, 0.0f, 1.0f, "wait");
    EXPECT_NEAR(body.Ball(0).y, body.at.y, 0.02f);
}
