// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/navigation/Crowd.hpp>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <utility>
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
    void Add(float lowX, float lowZ, float highX, float highZ, float height = 0.0f) {
        const auto first = static_cast<std::uint32_t>(positions.size());
        positions.insert(positions.end(),
                         {{lowX, height, lowZ}, {lowX, height, highZ}, {highX, height, highZ}, {highX, height, lowZ}});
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
        seconds += kStep;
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
    void Run(float time) {
        for (; time > 0.0f; time -= kStep) {
            Step();
        }
    }

    navigation::NavMesh mesh;
    navigation::Crowd crowd;
    std::vector<Walker> walkers;
    float seconds = 0.0f;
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

TEST(CrowdTest, ItRoundsACornerWithoutStopping) {
    // Two corridors 2 m wide, at a right angle: the inner corner is at (1, 1).
    Floors floors;
    floors.Add(-1.0f, -1.0f, 1.0f, 8.0f);
    floors.Add(1.0f, -1.0f, 8.0f, 1.0f);
    Walk walk(std::move(*navigation::NavMesh::Build(floors.positions, floors.indices)));
    walk.walkers = {{.feet = {0.0f, 0.0f, 7.0f}, .goal = glm::vec3(7.0f, 0.0f, 0.0f)}};
    Walker& walker = walk.walkers[0];
    walk.Run(0.1f);
    float slowest = 10.0f;
    float nearCorner = 10.0f;
    while (walker.feet.x < 5.0f && walk.seconds < 20.0f) {
        walk.Step();
        slowest = std::min(slowest, glm::length(walker.velocity));
        nearCorner = std::min(nearCorner, glm::distance(walker.feet, glm::vec3(1.0f, 0.0f, 1.0f)));
    }
    // Slower round it, and at its full speed after.
    EXPECT_GT(slowest, 0.5f);
    EXPECT_LT(slowest, 0.8f);
    EXPECT_NEAR(glm::length(walker.velocity), 1.0f, 0.01f);
    // Off the wall, by more than its own width.
    EXPECT_GT(nearCorner, 0.5f);
    // To its goal, and not past it.
    float past = 0.0f;
    for (int step = 0; step < 60 * 5; ++step) {
        walk.Step();
        past = std::max(past, walker.feet.x - 7.0f);
    }
    EXPECT_LT(glm::distance(walker.feet, *walker.goal), 0.1f);
    EXPECT_LT(past, 0.02f);
}

TEST(CrowdTest, ItIsSlowerOnStairs) {
    // Twelve steps of 0.18 m by 0.36 m between two floors.
    constexpr float kRise = 0.18f;
    constexpr float kRun = 0.36f;
    const auto height = [](float z) { return kRise * std::clamp(std::floor(-z / kRun) + 1.0f, 0.0f, 12.0f); };
    Floors floors;
    floors.Add(-1.5f, 0.0f, 1.5f, 5.0f);
    for (int step = 0; step < 12; ++step) {
        const float from = -kRun * static_cast<float>(step);
        floors.Add(-1.5f, from - kRun, 1.5f, from, kRise * static_cast<float>(step + 1));
    }
    floors.Add(-1.5f, -10.0f, 1.5f, -12.0f * kRun, 12.0f * kRise);
    Walk walk(std::move(*navigation::NavMesh::Build(floors.positions, floors.indices)));
    walk.walkers = {{.feet = {0.0f, 0.0f, 4.5f}, .goal = glm::vec3(0.0f, 12.0f * kRise, -9.5f)}};
    Walker& walker = walk.walkers.front();
    float level = 0.0f;
    float slowest = 1.0f;
    float fastest = 0.0f;
    for (int step = 0; step < 1500 && walker.feet.z > -8.0f; ++step) {
        walk.Step();
        walker.feet.y = height(walker.feet.z);
        const float speed = glm::length(walker.velocity);
        if (walker.feet.z > 1.5f && walker.feet.z < 2.5f) {
            level = std::max(level, speed);
        } else if (walker.feet.z < -1.0f && walker.feet.z > -3.0f) {
            slowest = std::min(slowest, speed);
            fastest = std::max(fastest, speed);
        }
    }
    EXPECT_NEAR(level, 1.0f, 0.02f);
    EXPECT_NEAR(slowest, 0.7f, 0.05f);
    EXPECT_NEAR(fastest, 0.7f, 0.1f);
    EXPECT_LE(walker.feet.z, -8.0f);
}

TEST(CrowdTest, ItGoesThroughTheMiddleOfADoorway) {
    // Of 2 m, on a slant and from beside it: within a quarter of its width.
    for (const float from : {-4.0f, -2.0f, 0.0f, 3.0f}) {
        Floors floors;
        floors.Add(-5.0f, -6.0f, 5.0f, -0.1f);
        floors.Add(-1.0f, -0.1f, 1.0f, 0.1f);
        floors.Add(-5.0f, 0.1f, 5.0f, 6.0f);
        Walk walk(std::move(*navigation::NavMesh::Build(floors.positions, floors.indices)));
        walk.walkers = {{.feet = {from, 0.0f, -1.5f}, .goal = glm::vec3(-from, 0.0f, 4.0f)}};
        Walker& walker = walk.walkers[0];
        while (walker.feet.z < 0.0f && walk.seconds < 20.0f) {
            walk.Step();
        }
        EXPECT_LT(std::abs(walker.feet.x), 0.5f) << from;
    }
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

TEST(CrowdTest, ItSaysWhenItsWayGoesByALink) {
    // A room, and a floor over its end, by a ladder at its edge.
    Floors floors;
    floors.Add(-3.0f, -8.0f, 3.0f, 0.0f);
    floors.Add(-3.0f, 1.0f, 3.0f, 6.0f, 3.0f);
    const navigation::NavLink ladder{.from = {0.0f, 0.0f, -0.4f}, .to = {0.0f, 3.0f, 1.4f}};
    navigation::NavMesh mesh =
        std::move(*navigation::NavMesh::Build(floors.positions, floors.indices, {}, {}, {&ladder, 1}));
    ASSERT_EQ(mesh.JoinedLinks().size(), 1u);
    navigation::Crowd crowd = std::move(*navigation::Crowd::Create(mesh));
    const auto walk = [&crowd](glm::vec3 feet, const glm::vec3& goal, navigation::NavWays ways) {
        navigation::CrowdMember member;
        navigation::CrowdStride stride;
        glm::vec3 velocity{0.0f};
        for (float time = 0.0f; time < 15.0f && !stride.crosses.has_value(); time += kStep) {
            crowd.Place(member, {.feet = feet, .velocity = velocity, .radius = kRadius, .ways = ways});
            crowd.GoTo(member, goal, 1.0f);
            stride = crowd.StrideOf(member);
            velocity = stride.velocity;
            feet += velocity * kStep;
            crowd.Step(kStep);
        }
        return std::pair{stride, feet};
    };
    const glm::vec3 below{1.0f, 0.0f, -6.0f};
    const glm::vec3 above{-1.0f, 3.0f, 5.0f};
    const navigation::NavWays climbs = navigation::WayBit(navigation::NavWay::Ladder);

    const auto [up, foot] = walk(below, above, climbs);
    ASSERT_TRUE(up.crosses.has_value());
    EXPECT_EQ(up.crosses->link, 0u);
    EXPECT_FALSE(up.crosses->backwards);
    EXPECT_LT(glm::distance(foot, ladder.from), 0.7f);
    const auto [down, top] = walk(above, below, climbs);
    ASSERT_TRUE(down.crosses.has_value());
    EXPECT_TRUE(down.crosses->backwards);
    EXPECT_LT(glm::distance(top, ladder.to), 0.7f);
    // Who climbs none goes as near as it can.
    const auto [cannot, stays] = walk(below, above, navigation::kNoWays);
    EXPECT_FALSE(cannot.crosses.has_value());
    EXPECT_EQ(cannot.state, State::Arrived);
}

TEST(CrowdTest, TheyGoRoundWhatFallsInTheirWay) {
    Floors floors;
    floors.Add(-4.0f, -10.0f, 4.0f, 10.0f);
    Walk walk(std::move(*navigation::NavMesh::Build(floors.positions, floors.indices)));
    walk.walkers = {{.feet = {0.0f, 0.0f, -9.0f}, .goal = glm::vec3(0.0f, 0.0f, 9.0f)}, {.feet = {0.0f, 0.0f, 1.0f}}};
    walk.Run(3.0f);
    // A bookcase across the room, over the one that stands, with a way left at one end.
    static_cast<void>(walk.mesh.AddObstacle(
        {.outline = {{-4.0f, 0.5f}, {-4.0f, 1.5f}, {2.0f, 1.5f}, {2.0f, 0.5f}}, .low = 0.0f, .high = 1.0f}));
    float furthest = 0.0f;
    for (int step = 0; step < 60 * 22; ++step) {
        walk.mesh.Rebuild();
        walk.Step();
        const glm::vec3& at = walk.walkers[0].feet;
        EXPECT_FALSE(at.x < 2.0f && at.z > 0.5f && at.z < 1.5f) << at.x << ' ' << at.z;
        furthest = std::max(furthest, at.x);
    }
    EXPECT_GT(furthest, 2.2f);
    EXPECT_LT(glm::distance(walk.walkers[0].feet, *walk.walkers[0].goal), 0.5f);
}

TEST(CrowdTest, WhatGivesIsGoneRoundAndUpToWhenNothingLeadsRound) {
    Floors floors;
    floors.Add(-2.0f, -6.0f, 2.0f, 6.0f);
    // A leaf that stands across the corridor, to so far.
    const auto leaf = [](float to) {
        return navigation::NavObstacle{.outline = {{-2.0f, -0.03f}, {-2.0f, 0.03f}, {to, 0.03f}, {to, -0.03f}},
                                       .low = 0.0f,
                                       .high = 1.8f,
                                       .gives = true};
    };
    for (const bool round : {true, false}) {
        Walk walk(std::move(*navigation::NavMesh::Build(floors.positions, floors.indices)));
        static_cast<void>(walk.mesh.AddObstacle(leaf(round ? 0.6f : 2.0f)));
        walk.mesh.Rebuild(100);
        const std::optional<glm::vec3> stand = walk.mesh.NearestPoint({-1.0f, 0.0f, -0.1f});
        ASSERT_TRUE(stand.has_value());
        EXPECT_GT(std::abs(stand->z), 0.25f) << "nobody stands in it";
        walk.walkers = {{.feet = {-1.0f, 0.0f, -5.0f}, .goal = glm::vec3(-1.0f, 0.0f, 5.0f)}};
        float across = 0.0f;
        for (int step = 0; step < 60 * 16; ++step) {
            const float before = walk.walkers[0].feet.z;
            walk.Step();
            if (before < 0.0f && walk.walkers[0].feet.z >= 0.0f) {
                across = walk.walkers[0].feet.x;
            }
        }
        EXPECT_LT(glm::distance(walk.walkers[0].feet, *walk.walkers[0].goal), 0.5f) << round;
        if (round) {
            EXPECT_GT(across, 0.8f) << "past its end, with the room a body needs";
        } else {
            EXPECT_LT(across, 0.0f) << "straight at it";
        }
    }
}
