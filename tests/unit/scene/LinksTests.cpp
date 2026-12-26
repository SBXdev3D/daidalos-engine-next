// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/navigation/NavMesh.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/scene/Links.hpp>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <vector>

using namespace daidalos;
using navigation::NavWay;
using scene::CrossingStep;

namespace {

constexpr float kStep = 1.0f / 60.0f;

/// The steps of a crossing, in order, and the largest move between two moments.
struct Walked {
    std::vector<CrossingStep> steps;
    float farthest = 0.0f;
    float highest = -100.0f;
    glm::vec3 last{0.0f};
};

Walked Walk(scene::Crossing crossing) {
    Walked walked;
    walked.steps.push_back(crossing.Step());
    glm::vec3 before = crossing.Place().feet;
    for (int step = 0; step < 3000 && crossing.Step() != CrossingStep::Done; ++step) {
        crossing.Advance(kStep);
        const animation::Standing at = crossing.Place();
        EXPECT_NEAR(glm::length(at.facing), 1.0f, 1e-3f);
        walked.farthest = std::max(walked.farthest, glm::distance(at.feet, before));
        walked.highest = std::max(walked.highest, at.feet.y);
        before = at.feet;
        if (crossing.Began()) {
            walked.steps.push_back(crossing.Step());
        }
    }
    walked.last = before;
    return walked;
}

} // namespace

TEST(LinksTest, ALevelsWaysAreItsLinksAndItsLaddersWithAFloor) {
    ecs::World world;
    const auto add = [&world](const glm::vec3& at) {
        const ecs::Entity entity = world.Create();
        ecs::LocalTransform transform;
        transform.translation = at;
        world.Add<ecs::LocalTransform>(entity, transform);
        return entity;
    };
    const ecs::Entity window = add({4.0f, 0.0f, 0.0f});
    world.Add<scene::Link>(window, scene::Link{});
    const ecs::Entity ladder = add({0.0f, 0.0f, 0.0f});
    world.Add<scene::Ladder>(ladder, scene::Ladder{.floor = 3.0f});
    world.Add<scene::Ladder>(add({8.0f, 0.0f, 0.0f}), scene::Ladder{});

    const std::vector<scene::WayOff> ways = scene::WaysOff(world);
    ASSERT_EQ(ways.size(), 2u);
    EXPECT_EQ(ways[0].entity, window);
    EXPECT_EQ(ways[0].link.way, NavWay::Window);
    EXPECT_NEAR(glm::distance(ways[0].link.to, glm::vec3(4.0f, 0.0f, -1.4f)), 0.0f, 1e-4f);
    EXPECT_FLOAT_EQ(ways[0].sill, 0.9f);
    EXPECT_EQ(ways[1].entity, ladder);
    EXPECT_EQ(ways[1].link.way, NavWay::Ladder);
    EXPECT_NEAR(ways[1].link.from.y, 0.0f, 1e-3f);
    EXPECT_NEAR(ways[1].link.to.y, 3.0f, 1e-3f);
    EXPECT_GT(ways[1].link.from.z, 0.1f) << "One climbs it on its +Z side";
    EXPECT_LT(ways[1].link.to.z, 0.0f);
    EXPECT_EQ(scene::NavLinksOf(ways).size(), 2u);
}

TEST(LinksTest, AWindowIsClimbedThroughEitherWay) {
    const scene::WayOff window{.link = {.from = {0.0f, 0.0f, 0.0f}, .to = {0.0f, 0.0f, -1.4f}, .way = NavWay::Window},
                               .sill = 1.2f};
    // Standing a little off, turned away.
    const animation::Standing standing{.feet = {0.3f, 0.0f, 0.2f}, .facing = {1.0f, 0.0f, 0.0f}};
    const scene::Crossing crossing(window, false, standing);
    EXPECT_NEAR(glm::distance(crossing.Place().feet, standing.feet), 0.0f, 1e-4f);
    EXPECT_NEAR(glm::distance(crossing.Place().facing, standing.facing), 0.0f, 1e-4f);
    const Walked walked = Walk(crossing);
    EXPECT_EQ(walked.steps, (std::vector{CrossingStep::Nears, CrossingStep::Over, CrossingStep::Done}));
    EXPECT_NEAR(glm::distance(walked.last, window.link.to), 0.0f, 1e-3f);
    EXPECT_LT(walked.farthest, 0.06f) << "It never jumps";
    EXPECT_NEAR(walked.highest, 1.2f - scene::kClipSill, 0.02f) << "Over a higher sill, the body is lifted";

    const scene::Crossing back(window, true, {.feet = window.link.to, .facing = {0.0f, 0.0f, 1.0f}});
    EXPECT_NEAR(glm::distance(back.To(), window.link.from), 0.0f, 1e-4f);
    EXPECT_NEAR(glm::distance(Walk(back).last, window.link.from), 0.0f, 1e-3f);
}

TEST(LinksTest, WhoTurnsRoundTurnsTheShortWay) {
    const scene::WayOff window{.link = {.to = {0.0f, 0.0f, -1.4f}, .way = NavWay::Window}, .sill = 0.9f};
    for (const float side : {-1.0f, 1.0f}) {
        scene::Crossing crossing(window, false, {.facing = {side, 0.0f, 0.0f}});
        while (crossing.Step() == CrossingStep::Nears) {
            // From one side to ahead, never through the back.
            EXPECT_LT(crossing.Place().facing.z, 0.01f);
            EXPECT_GT(crossing.Place().facing.x * side, -0.01f);
            crossing.Advance(kStep);
        }
        EXPECT_NEAR(crossing.Place().facing.z, -1.0f, 1e-3f);
    }
}

TEST(LinksTest, ADropFallsAsAnythingDoes) {
    const scene::WayOff drop{
        .link = {.from = {0.0f, 3.0f, 0.0f}, .to = {0.0f, 0.0f, -1.6f}, .way = NavWay::Drop, .both = false},
        .sill = 1.0f};
    scene::Crossing crossing(drop, false, {.feet = drop.link.from});
    EXPECT_NEAR(crossing.Fall(), 3.0f, 1e-4f);
    float fell = 0.0f;
    while (crossing.Step() != CrossingStep::Lands) {
        fell += crossing.Step() == CrossingStep::Falls ? kStep : 0.0f;
        crossing.Advance(kStep);
    }
    EXPECT_NEAR(fell, std::sqrt(2.0f * 3.0f / 9.81f), 2.0f * kStep);
    const Walked walked = Walk(scene::Crossing(drop, false, {.feet = drop.link.from}));
    EXPECT_EQ(walked.steps, (std::vector{CrossingStep::Nears, CrossingStep::Over, CrossingStep::Falls,
                                         CrossingStep::Lands, CrossingStep::Done}));
    EXPECT_NEAR(glm::distance(walked.last, drop.link.to), 0.0f, 1e-3f);

    // With no rail, it walks off the edge.
    scene::WayOff edge = drop;
    edge.sill = 0.0f;
    EXPECT_EQ(Walk(scene::Crossing(edge, false, {.feet = drop.link.from})).steps,
              (std::vector{CrossingStep::Nears, CrossingStep::Nears, CrossingStep::Falls, CrossingStep::Lands,
                           CrossingStep::Done}));
}

TEST(LinksTest, AVentIsCrawledThrough) {
    const scene::WayOff vent{.link = {.to = {0.0f, 0.0f, -2.0f}, .way = NavWay::Crawl}};
    const Walked walked = Walk(scene::Crossing(vent, false, {}, {.crawls = 0.5f}));
    EXPECT_EQ(walked.steps, (std::vector{CrossingStep::Nears, CrossingStep::Lowers, CrossingStep::Crawls,
                                         CrossingStep::Rises, CrossingStep::Done}));
    EXPECT_LT(walked.farthest, 0.02f);
}

TEST(LinksTest, OneAtATimeIsOnALink) {
    ecs::World world;
    const ecs::Entity link = world.Create();
    const ecs::Entity one = world.Create();
    const ecs::Entity other = world.Create();
    EXPECT_FALSE(scene::IsTaken(world, link, other));
    world.Add<scene::Crosser>(one,
                              scene::Crosser{link, scene::Crossing({.link = {.to = {0.0f, 0.0f, -1.4f}}}, false, {})});
    EXPECT_TRUE(scene::IsTaken(world, link, other));
    EXPECT_FALSE(scene::IsTaken(world, link, one));
}

TEST(LinksTest, WhatFallsInTheWayIsGoneRound) {
    physics::PhysicsWorld physics;
    const std::array<glm::vec3, 4> floor{{{-6, 0, -6}, {6, 0, -6}, {6, 0, 6}, {-6, 0, 6}}};
    const std::array<std::uint32_t, 6> faces{0, 2, 1, 0, 3, 2};
    ASSERT_TRUE(physics.AddStaticMesh(floor, faces).has_value());
    core::Result<navigation::NavMesh> mesh = navigation::NavMesh::Build(floor, faces);
    ASSERT_TRUE(mesh.has_value());

    // A bookcase that falls across the way.
    ecs::World world;
    const ecs::Entity bookcase = world.Create();
    physics::DynamicBodyDesc desc;
    desc.shape.size = {3.0f, 0.8f, 0.8f};
    desc.mass = 90.0f;
    math::Transform at;
    at.translation = {0.0f, 1.5f, 0.0f};
    const core::Result<physics::BodyId> body = physics.AddDynamicBody(desc, at);
    ASSERT_TRUE(body.has_value());
    world.Add<scene::RigidBody>(bookcase, *body, std::string("wood"));
    world.Add<scene::Blocker>(bookcase, scene::Blocker{.low = {-1.5f, -0.4f, -0.4f}, .high = {1.5f, 0.4f, 0.4f}});
    const auto run = [&](float seconds) {
        for (float time = 0.0f; time < seconds; time += kStep) {
            physics.Step(kStep);
            scene::UpdateBlockers(world, physics, *mesh, kStep);
            mesh->Rebuild();
        }
    };
    const auto goesRound = [&mesh] {
        const std::vector<glm::vec3> path = mesh->FindPath({0.0f, 0.0f, 3.0f}, {0.0f, 0.0f, -3.0f});
        return std::ranges::any_of(path, [](const glm::vec3& point) { return std::abs(point.x) > 1.5f; });
    };
    run(0.2f);
    EXPECT_FALSE(goesRound()) << "It falls still";
    run(3.0f);
    EXPECT_NE(world.Get<scene::Blocker>(bookcase).id, 0u);
    EXPECT_TRUE(goesRound());

    // Taken away, the way is free again.
    physics.SetBodyVelocity(*body, {9.0f, 3.0f, 0.0f}, {});
    run(0.5f);
    EXPECT_FALSE(goesRound());
}
