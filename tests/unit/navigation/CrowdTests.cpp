// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/navigation/Crowd.hpp>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <optional>
#include <vector>

using namespace daidalos;
using State = navigation::CrowdStride::State;

namespace {

constexpr float kStep = 1.0f / 60.0f;
constexpr float kRadius = 0.3f;

/// Floors, side by side: what is between two of them is a wall.
struct Floors {
    std::vector<glm::vec3> positions;
    std::vector<std::uint32_t> indices;
    void Add(float lowX, float lowZ, float highX, float highZ) {
        const auto first = static_cast<std::uint32_t>(positions.size());
        positions.insert(positions.end(),
                         {{lowX, 0.0f, lowZ}, {lowX, 0.0f, highZ}, {highX, 0.0f, highZ}, {highX, 0.0f, lowZ}});
        for (const std::uint32_t corner : {0U, 1U, 2U, 0U, 2U, 3U}) {
            indices.push_back(first + corner);
        }
    }
};

/// Two rooms of 10 m by 6 m, and a doorway of 1.1 m between them, which has a door.
const navigation::NavBox kDoor{{-1.2f, -0.5f, -0.5f}, {1.2f, 2.0f, 0.5f}};
navigation::NavMesh TwoRooms() {
    Floors floors;
    floors.Add(-5.0f, -6.0f, 5.0f, -0.1f);
    floors.Add(-0.55f, -0.1f, 0.55f, 0.1f);
    floors.Add(-5.0f, 0.1f, 5.0f, 6.0f);
    return std::move(*navigation::NavMesh::Build(floors.positions, floors.indices, {&kDoor, 1}));
}

struct Walker {
    glm::vec3 feet{0.0f};
    std::optional<glm::vec3> goal;
    float speed = 1.0f;
    glm::vec3 velocity{0.0f};
    navigation::CrowdMember member;
    navigation::CrowdStride stride;
};

/// Bodies that go where the crowd says, and that nothing else keeps apart.
struct Walk {
    explicit Walk(navigation::NavMesh built)
        : mesh(std::move(built)), crowd(std::move(*navigation::Crowd::Create(mesh))) {}

    void Step() {
        for (Walker& walker : walkers) {
            crowd.Place(walker.member, {.feet = walker.feet, .velocity = walker.velocity, .radius = kRadius});
            if (walker.goal.has_value()) {
                crowd.GoTo(walker.member, *walker.goal, walker.speed);
            } else {
                crowd.Stop(walker.member);
            }
            walker.stride = crowd.StrideOf(walker.member);
            walker.velocity = walker.stride.velocity;
            walker.feet += walker.velocity * kStep;
        }
        crowd.Step(kStep);
        for (std::size_t one = 0; one < walkers.size(); ++one) {
            for (std::size_t other = one + 1; other < walkers.size(); ++other) {
                nearest = std::min(nearest, glm::distance(walkers[one].feet, walkers[other].feet));
            }
        }
    }
    void Run(float seconds) {
        for (float time = 0.0f; time < seconds; time += kStep) {
            Step();
        }
    }

    navigation::NavMesh mesh;
    navigation::Crowd crowd;
    std::vector<Walker> walkers;
    /// The nearest two ever came to each other.
    float nearest = 100.0f;
};

} // namespace

TEST(CrowdTest, TwoThatMeetPassEachOther) {
    Walk walk(TwoRooms());
    walk.walkers = {{.feet = {-3.0f, 0.0f, 3.0f}, .goal = glm::vec3(3.0f, 0.0f, 3.0f)},
                    {.feet = {3.0f, 0.0f, 3.0f}, .goal = glm::vec3(-3.0f, 0.0f, 3.0f)}};
    walk.Run(9.0f); // 6 m at 1 m/s, and a little for the way round.
    EXPECT_GT(walk.nearest, 1.8f * kRadius);
    for (const Walker& walker : walk.walkers) {
        EXPECT_EQ(walker.stride.state, State::Arrived);
        EXPECT_LT(glm::distance(walker.feet, *walker.goal), 0.5f);
    }
}

TEST(CrowdTest, OneThatStandsIsWalkedRound) {
    Walk walk(TwoRooms());
    walk.walkers = {{.feet = {-3.0f, 0.0f, 3.0f}, .goal = glm::vec3(3.0f, 0.0f, 3.0f)}, {.feet = {0.0f, 0.0f, 3.0f}}};
    walk.Run(9.0f); // 6 m at 1 m/s, and a little for the way round.
    EXPECT_GT(walk.nearest, 1.8f * kRadius);
    EXPECT_LT(glm::distance(walk.walkers[0].feet, *walk.walkers[0].goal), 0.5f);
    EXPECT_EQ(walk.walkers[1].stride.state, State::Standing);
    EXPECT_EQ(walk.walkers[1].feet, glm::vec3(0.0f, 0.0f, 3.0f));
}

TEST(CrowdTest, EightGoThroughADoorwayOneAfterAnother) {
    Walk walk(TwoRooms());
    for (int index = 0; index < 8; ++index) {
        const float x = -1.8f + (1.2f * static_cast<float>(index % 4));
        const float z = -2.0f - (1.2f * static_cast<float>(index / 4));
        walk.walkers.push_back({.feet = {x, 0.0f, z}, .goal = glm::vec3(-x * 2.0f, 0.0f, 2.5f - z * 0.6f)});
    }
    walk.Run(25.0f);
    EXPECT_GT(walk.nearest, 1.4f * kRadius);
    for (const Walker& walker : walk.walkers) {
        EXPECT_GT(walker.feet.z, 0.5f);
    }
}

TEST(CrowdTest, AShutDoorStopsThemAndAnOpenOneLetsThemThrough) {
    Walk walk(TwoRooms());
    walk.mesh.SetBlocked(kDoor.low, kDoor.high, true);
    walk.walkers = {{.feet = {2.0f, 0.0f, -4.0f}, .goal = glm::vec3(2.0f, 0.0f, 4.0f)}};
    walk.Run(10.0f);
    EXPECT_LT(walk.walkers[0].feet.z, 0.0f);
    EXPECT_EQ(walk.walkers[0].stride.state, State::Arrived);
    walk.mesh.SetBlocked(kDoor.low, kDoor.high, false);
    walk.Run(12.0f);
    EXPECT_GT(walk.walkers[0].feet.z, 3.5f);
    // Shut in its face, on its way back.
    walk.walkers[0].goal = glm::vec3(2.0f, 0.0f, -4.0f);
    walk.Run(1.5f);
    walk.mesh.SetBlocked(kDoor.low, kDoor.high, true);
    walk.Run(10.0f);
    EXPECT_GT(walk.walkers[0].feet.z, 0.0f);
}

TEST(CrowdTest, OneThatRunsAwayIsFollowed) {
    Walk walk(TwoRooms());
    walk.walkers = {{.feet = {-4.0f, 0.0f, -5.0f}, .speed = 3.0f}};
    // Along the first room, through the doorway, and across the second, at 2 m/s.
    const std::vector<glm::vec3> way{{4.0f, 0.0f, -5.0f}, {0.0f, 0.0f, -1.0f}, {0.0f, 0.0f, 1.0f}, {-4.0f, 0.0f, 5.0f}};
    glm::vec3 prey(-1.0f, 0.0f, -5.0f);
    for (const glm::vec3& corner : way) {
        while (glm::distance(prey, corner) > 0.05f) {
            prey += glm::normalize(corner - prey) * 2.0f * kStep;
            walk.walkers[0].goal = prey;
            walk.Step();
        }
    }
    walk.Run(3.0f);
    EXPECT_LT(glm::distance(walk.walkers[0].feet, prey), 0.5f);
}

TEST(CrowdTest, WhoIsNotPlacedLeavesAndMayComeBack) {
    Walk walk(TwoRooms());
    walk.walkers = {{.feet = {2.0f, 0.0f, 3.0f}}, {.feet = {-2.0f, 0.0f, 3.0f}}};
    walk.Step();
    EXPECT_EQ(walk.crowd.Count(), 2);
    const Walker gone = walk.walkers.back();
    walk.walkers.pop_back();
    walk.Step();
    EXPECT_EQ(walk.crowd.Count(), 1);
    EXPECT_FALSE(walk.crowd.GoTo(gone.member, {0.0f, 0.0f, 3.0f}, 1.0f));
    EXPECT_EQ(walk.crowd.StrideOf(gone.member).state, State::Standing);
    // Its slot is another's now, and it knows.
    walk.walkers.push_back({.feet = {-1.0f, 0.0f, 3.0f}});
    walk.Step();
    EXPECT_FALSE(walk.crowd.GoTo(gone.member, {0.0f, 0.0f, 3.0f}, 1.0f));
    navigation::CrowdMember back = gone.member;
    EXPECT_TRUE(walk.crowd.Place(back, {.feet = gone.feet}));
    EXPECT_TRUE(walk.crowd.GoTo(back, {0.0f, 0.0f, 3.0f}, 1.0f));
}

TEST(CrowdTest, OffTheMeshOrWithNoRoomLeftNobodyEnters) {
    navigation::NavMesh mesh = TwoRooms();
    core::Result<navigation::Crowd> crowd = navigation::Crowd::Create(mesh, 1);
    ASSERT_TRUE(crowd.has_value());
    navigation::CrowdMember far;
    EXPECT_FALSE(crowd->Place(far, {.feet = {40.0f, 0.0f, 0.0f}}));
    EXPECT_EQ(crowd->Count(), 0);
    navigation::CrowdMember one;
    navigation::CrowdMember two;
    EXPECT_TRUE(crowd->Place(one, {.feet = {2.0f, 0.0f, 3.0f}}));
    EXPECT_FALSE(crowd->Place(two, {.feet = {-2.0f, 0.0f, 3.0f}}));
    EXPECT_FALSE(crowd->GoTo(one, {40.0f, 0.0f, 0.0f}, 1.0f));
    EXPECT_FALSE(navigation::Crowd::Create(mesh, 0).has_value());
}

TEST(CrowdTest, TheSameWalkTwiceIsTheSame) {
    const auto run = [] {
        Walk walk(TwoRooms());
        for (int index = 0; index < 6; ++index) {
            const float x = -2.5f + static_cast<float>(index);
            walk.walkers.push_back({.feet = {x, 0.0f, -3.0f}, .goal = glm::vec3(-x, 0.0f, 3.0f)});
        }
        walk.Run(8.0f);
        std::vector<glm::vec3> feet;
        for (const Walker& walker : walk.walkers) {
            feet.push_back(walker.feet);
        }
        return feet;
    };
    EXPECT_EQ(run(), run());
}
