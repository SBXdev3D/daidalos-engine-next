// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/World.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/scene/Hunters.hpp>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>
#include <vector>

using namespace daidalos;
using scene::HunterState;

namespace {

constexpr float kStep = 1.0f / 60.0f;

/// A hunter at the origin, facing -z, and its prey in front of it, their back turned. No level: what it senses is told.
struct Hunt {
    scene::Hunter hunter;
    scene::HunterTraits traits;
    scene::HunterBody body{.health = 50};
    scene::Prey prey{.feet = {0.0f, 0.0f, -5.0f}, .eyes = {0.0f, 1.6f, -5.0f}};
    scene::HunterChoice choice;

    Hunt() { hunter.seed = 1; }
    /// Thinks once, and says where it goes.
    scene::HunterMove Think(float step = kStep) {
        choice = scene::ChooseWhatToDo(hunter, traits, body, prey, step);
        return scene::WhereToGo(hunter, choice, body, prey, nullptr, step);
    }
    void See() {
        hunter.sees = true;
        hunter.lastSeen = prey.feet;
        hunter.memory = scene::kHunterMemory;
    }
    void Lose() { hunter.sees = false; }
};

/// A corridor 1.6 m wide and 12 m long, along x.
navigation::NavMesh Corridor() {
    const std::vector<glm::vec3> positions{
        {-6.0f, 0.0f, -0.8f}, {-6.0f, 0.0f, 0.8f}, {6.0f, 0.0f, 0.8f}, {6.0f, 0.0f, -0.8f}};
    const std::vector<std::uint32_t> indices{0, 1, 2, 0, 2, 3};
    return std::move(*navigation::NavMesh::Build(positions, indices));
}

/// One of the dead as a game moves it: it turns so fast, and walks the way it faces.
struct Body {
    explicit Body(const scene::HunterBody& body, std::optional<glm::vec3> goesTo = std::nullopt)
        : at(body), goal(goesTo) {}

    scene::Hunter hunter;
    scene::HunterBody at;
    std::optional<glm::vec3> goal;
    float pace = 1.0f;
    scene::HunterStride stride;

    void Step(navigation::Crowd* crowd, const navigation::NavMesh& mesh) {
        stride = scene::WalkAmongOthers(hunter, at, goal, pace, crowd, &mesh, kStep);
        at.yaw = stride.yaw;
        at.velocity = glm::vec3(-std::sin(at.yaw), 0.0f, -std::cos(at.yaw)) * stride.speed;
        at.feet += at.velocity * kStep;
    }
};

} // namespace

TEST(HuntersTest, KnowingNothingItWalksItsPatrolAndWaitsAtEachPoint) {
    Hunt hunt;
    hunt.hunter.patrol = {{3.0f, 0.0f, 0.0f}, {-3.0f, 0.0f, 0.0f}};
    hunt.hunter.timer = 0.5f;
    EXPECT_FALSE(hunt.Think(0.4f).target.has_value());
    EXPECT_EQ(hunt.hunter.state, HunterState::Waiting);
    static_cast<void>(hunt.Think(0.2f));
    EXPECT_EQ(hunt.hunter.state, HunterState::Patrolling);
    const scene::HunterMove move = hunt.Think();
    ASSERT_TRUE(move.target.has_value());
    EXPECT_EQ(*move.target, hunt.hunter.patrol[0]);
    hunt.body.feet = {2.8f, 0.0f, 0.0f};
    static_cast<void>(hunt.Think());
    EXPECT_EQ(hunt.hunter.state, HunterState::Waiting);
    EXPECT_EQ(hunt.hunter.nextPoint, 1U);
    EXPECT_FLOAT_EQ(hunt.hunter.timer, scene::kPatrolWait);
}

TEST(HuntersTest, ItChasesWhoItSeesAndStopsWhereItLastSawThem) {
    Hunt hunt;
    hunt.See();
    scene::HunterMove move = hunt.Think();
    EXPECT_EQ(hunt.hunter.state, HunterState::Chasing);
    EXPECT_TRUE(hunt.choice.changed);
    EXPECT_TRUE(hunt.choice.wasIdle);
    EXPECT_EQ(move.target, hunt.prey.feet);
    static_cast<void>(hunt.Think());
    EXPECT_FALSE(hunt.choice.changed);
    hunt.body.feet = {0.0f, 0.0f, -4.8f};
    move = hunt.Think();
    EXPECT_FALSE(move.target.has_value());
    EXPECT_TRUE(move.facePrey);
}

TEST(HuntersTest, ItSearchesAroundWhereItLostThem) {
    Hunt hunt;
    hunt.See();
    static_cast<void>(hunt.Think());
    hunt.Lose();
    const scene::HunterMove move = hunt.Think();
    EXPECT_EQ(hunt.hunter.state, HunterState::Searching);
    EXPECT_FLOAT_EQ(hunt.choice.speed, 0.7f);
    ASSERT_TRUE(move.target.has_value());
    EXPECT_LE(glm::distance(*move.target, hunt.hunter.lastSeen), 6.0f);
    // Once it remembers nothing it goes on searching: the bonus of what it already does equals the score of idling
    // (ADR-0202). Only a noise, the prey in sight or their death takes it elsewhere.
    hunt.hunter.memory = 0.0f;
    static_cast<void>(hunt.Think());
    EXPECT_EQ(hunt.hunter.state, HunterState::Searching);
}

TEST(HuntersTest, ItGoesToANoiseAndLooksAroundThere) {
    Hunt hunt;
    hunt.hunter.heard = glm::vec3(0.0f, 0.0f, 6.0f);
    EXPECT_EQ(hunt.Think().target, glm::vec3(0.0f, 0.0f, 6.0f));
    EXPECT_EQ(hunt.hunter.state, HunterState::Investigating);
    hunt.body.feet = {0.0f, 0.0f, 5.5f};
    EXPECT_FALSE(hunt.Think().target.has_value());
    EXPECT_FALSE(hunt.hunter.heard.has_value());
    EXPECT_FLOAT_EQ(hunt.hunter.memory, scene::kHunterMemory * 0.5f);
    static_cast<void>(hunt.Think());
    EXPECT_EQ(hunt.hunter.state, HunterState::Searching);
}

TEST(HuntersTest, OneInThreeWaitsForAFarNoiseToCome) {
    Hunt hunt;
    hunt.hunter.seed = 3;
    hunt.hunter.heard = glm::vec3(0.0f, 0.0f, 12.0f);
    EXPECT_EQ(hunt.Think().target, glm::vec3(0.0f, 0.0f, 12.0f));
    EXPECT_EQ(hunt.hunter.state, HunterState::Ambushing);
    EXPECT_FALSE(hunt.hunter.heard.has_value());
    hunt.body.feet = {0.0f, 0.0f, 12.0f};
    EXPECT_FALSE(hunt.Think().target.has_value());
    EXPECT_EQ(hunt.hunter.state, HunterState::Ambushing);
    // For ten seconds a fainter call elsewhere does not move it; after them, the next noise does.
    hunt.hunter.heard = glm::vec3(0.0f, 0.0f, 9.0f);
    static_cast<void>(hunt.Think());
    EXPECT_EQ(hunt.hunter.state, HunterState::Ambushing);
    static_cast<void>(hunt.Think(11.0f));
    static_cast<void>(hunt.Think());
    EXPECT_EQ(hunt.hunter.state, HunterState::Investigating);
}

TEST(HuntersTest, WatchedFromAfarItStandsStillAndCreepsWhenTheyLookAway) {
    Hunt hunt;
    hunt.prey.feet = {0.0f, 0.0f, -8.0f};
    hunt.prey.yaw = 3.14159265f; // Towards it.
    hunt.See();
    scene::HunterMove move = hunt.Think();
    EXPECT_EQ(hunt.hunter.state, HunterState::Stalking);
    EXPECT_FALSE(move.target.has_value());
    EXPECT_TRUE(move.facePrey);
    // The bonus of what it already does keeps it stalking: it creeps.
    hunt.prey.yaw = 0.0f;
    move = hunt.Think();
    EXPECT_FALSE(hunt.choice.watched);
    EXPECT_TRUE(move.target.has_value());
    // What has no cunning comes straight on.
    Hunt dog;
    dog.traits.cunning = false;
    dog.prey = hunt.prey;
    dog.prey.yaw = 3.14159265f;
    dog.See();
    static_cast<void>(dog.Think());
    EXPECT_EQ(dog.hunter.state, HunterState::Chasing);
}

TEST(HuntersTest, BadlyHurtItBacksAway) {
    Hunt hunt;
    hunt.body.health = 15;
    hunt.See();
    const scene::HunterMove move = hunt.Think();
    EXPECT_EQ(hunt.hunter.state, HunterState::Hiding);
    ASSERT_TRUE(move.target.has_value());
    EXPECT_GT(glm::distance(*move.target, hunt.prey.feet), glm::distance(hunt.body.feet, hunt.prey.feet));
}

TEST(HuntersTest, ADeadPreyIsLeftAlone) {
    Hunt hunt;
    hunt.See();
    static_cast<void>(hunt.Think());
    hunt.prey.dead = true;
    static_cast<void>(hunt.Think());
    EXPECT_EQ(hunt.hunter.state, HunterState::Waiting);
}

TEST(HuntersTest, ItStopsAtTheDoorOfARefugeAndAtItsLeash) {
    Hunt hunt;
    const scene::Refuge refuge = [](const glm::vec3& point) { return point.z < -4.0f; };
    scene::HunterMove move{.target = glm::vec3(0.0f, 0.0f, -5.0f)};
    scene::KeepWithin(move, hunt.hunter, hunt.traits, hunt.body, refuge);
    EXPECT_FALSE(move.target.has_value());
    hunt.traits.leash = 3.0f;
    move.target = glm::vec3(0.0f, 0.0f, 10.0f);
    scene::KeepWithin(move, hunt.hunter, hunt.traits, hunt.body, refuge);
    ASSERT_TRUE(move.target.has_value());
    EXPECT_FLOAT_EQ(move.target->z, 3.0f);
    hunt.body.feet = {0.0f, 0.0f, 2.8f};
    hunt.hunter.sees = true;
    move.target = glm::vec3(0.0f, 0.0f, 10.0f);
    scene::KeepWithin(move, hunt.hunter, hunt.traits, hunt.body, {});
    EXPECT_FALSE(move.target.has_value());
    EXPECT_TRUE(move.facePrey);
}

TEST(HuntersTest, AgainstAWallItGivesUp) {
    Hunt hunt;
    hunt.hunter.state = HunterState::Chasing;
    hunt.hunter.lastSeen = {9.0f, 0.0f, 0.0f};
    scene::GiveUpWhenStuck(hunt.hunter, hunt.body, true, 0.1f, 1.0f, 1.0f);
    EXPECT_FLOAT_EQ(hunt.hunter.lastSeen.x, 9.0f);
    // One step forward starts the count over.
    scene::GiveUpWhenStuck(hunt.hunter, hunt.body, true, 0.9f, 1.0f, 1.0f);
    scene::GiveUpWhenStuck(hunt.hunter, hunt.body, true, 0.1f, 1.0f, 1.0f);
    EXPECT_FLOAT_EQ(hunt.hunter.lastSeen.x, 9.0f);
    scene::GiveUpWhenStuck(hunt.hunter, hunt.body, true, 0.1f, 1.0f, 1.0f);
    EXPECT_FLOAT_EQ(hunt.hunter.lastSeen.x, 0.0f);
    hunt.hunter.state = HunterState::Patrolling;
    hunt.hunter.patrol = {glm::vec3(1.0f), glm::vec3(2.0f)};
    scene::GiveUpWhenStuck(hunt.hunter, hunt.body, true, 0.0f, 1.0f, 2.0f);
    EXPECT_EQ(hunt.hunter.state, HunterState::Waiting);
    EXPECT_EQ(hunt.hunter.nextPoint, 1U);
}

TEST(HuntersTest, HeldASecondItStepsAwayBeforeItGivesUp) {
    Hunt hunt;
    hunt.hunter.state = HunterState::Chasing;
    hunt.hunter.lastSeen = {0.0f, 0.0f, -9.0f};
    scene::GiveUpWhenStuck(hunt.hunter, hunt.body, true, 0.0f, 1.0f, 0.9f);
    EXPECT_FLOAT_EQ(hunt.hunter.away, 0.0f);
    scene::GiveUpWhenStuck(hunt.hunter, hunt.body, true, 0.0f, 1.0f, 0.2f);
    EXPECT_GT(hunt.hunter.away, 0.0f);
    // Behind it, to one side; and who it is after is still who it is after.
    EXPECT_GT(hunt.hunter.awayTo.z - hunt.body.feet.z, 0.4f);
    EXPECT_GT(std::abs(hunt.hunter.awayTo.x - hunt.body.feet.x), 0.4f);
    EXPECT_FLOAT_EQ(hunt.hunter.lastSeen.z, -9.0f);
    // It walks there, and then goes on.
    const scene::HunterStride back =
        scene::WalkAmongOthers(hunt.hunter, hunt.body, hunt.hunter.lastSeen, 1.0f, nullptr, nullptr, 1.0f / 60.0f);
    ASSERT_TRUE(back.target.has_value());
    EXPECT_GT(back.target->z, hunt.body.feet.z);
    hunt.body.feet = hunt.hunter.awayTo;
    const scene::HunterStride on =
        scene::WalkAmongOthers(hunt.hunter, hunt.body, hunt.hunter.lastSeen, 1.0f, nullptr, nullptr, 1.0f / 60.0f);
    EXPECT_FLOAT_EQ(hunt.hunter.away, 0.0f);
    ASSERT_TRUE(on.target.has_value());
    EXPECT_LT(on.target->z, hunt.body.feet.z);
    // Held again at once, it does not step away for ever: it gives up.
    scene::GiveUpWhenStuck(hunt.hunter, hunt.body, true, 0.0f, 1.0f, 1.6f);
    EXPECT_FLOAT_EQ(hunt.hunter.lastSeen.z, hunt.body.feet.z);
}

TEST(HuntersTest, AShotBringsItButNotWhileItStrikes) {
    scene::Hunter hunter;
    hunter.state = HunterState::Attacking;
    scene::Alert(hunter, glm::vec3(4.0f));
    EXPECT_EQ(hunter.state, HunterState::Attacking);
    hunter.state = HunterState::Waiting;
    scene::Alert(hunter, glm::vec3(4.0f));
    EXPECT_EQ(hunter.state, HunterState::Chasing);
    EXPECT_EQ(hunter.lastSeen, glm::vec3(4.0f));
    EXPECT_FLOAT_EQ(hunter.memory, scene::kHunterMemory);
}

TEST(HuntersTest, ItSeesInFrontOfItAsFarAsTheLightAllows) {
    physics::PhysicsWorld physics;
    Hunt hunt;
    hunt.prey.feet = {0.0f, 0.0f, -8.0f};
    hunt.prey.eyes = {0.0f, 1.45f, -8.0f};
    hunt.prey.body = physics.CharacterBody(physics.AddCharacter({}, hunt.prey.feet));
    const auto sees = [&] { return scene::SeesPrey(physics, hunt.hunter, hunt.traits, hunt.body, hunt.prey); };
    EXPECT_TRUE(sees());
    hunt.prey.exposure = 0.0f; // In the dark: three metres and a half.
    EXPECT_FALSE(sees());
    hunt.traits.nightSight = true;
    EXPECT_TRUE(sees());
    hunt.body.yaw = 3.14159265f; // Its back turned.
    EXPECT_FALSE(sees());
    hunt.hunter.state = HunterState::Chasing; // Hunting, it knows where to look.
    EXPECT_TRUE(sees());
}

TEST(HuntersTest, InARefugeNobodyIsSeenNorHeard) {
    physics::PhysicsWorld physics;
    ecs::World world;
    Hunt hunt;
    hunt.prey.entity = world.Create();
    hunt.prey.eyes = {0.0f, 1.2f, -5.0f};
    hunt.prey.body = physics.CharacterBody(physics.AddCharacter({}, hunt.prey.feet));
    const std::vector<scene::Noise> noises{{.position = hunt.prey.feet, .reach = 20.0f, .maker = hunt.prey.entity},
                                           {.position = {1.0f, 0.0f, 0.0f}, .reach = 20.0f, .maker = world.Create()}};
    const auto sense = [&](const scene::Refuge& refuge) {
        scene::Sense(hunt.hunter, hunt.traits, hunt.body, hunt.prey, physics, nullptr, noises, refuge, kStep);
    };
    sense([](const glm::vec3&) { return true; });
    EXPECT_FALSE(hunt.hunter.sees);
    EXPECT_FALSE(hunt.hunter.heard.has_value());
    sense({});
    EXPECT_TRUE(hunt.hunter.sees);
    EXPECT_FLOAT_EQ(hunt.hunter.memory, scene::kHunterMemory);
    // Their noise, and nobody else's.
    EXPECT_EQ(hunt.hunter.heard, hunt.prey.feet);
}

TEST(HuntersTest, EachNoiseIsJudgedOnce) {
    physics::PhysicsWorld physics;
    ecs::World world;
    Hunt hunt;
    hunt.prey.entity = world.Create();
    std::vector<scene::Noise> noises{
        {.position = {30.0f, 0.0f, 0.0f}, .reach = 20.0f, .maker = hunt.prey.entity, .number = 1},
        {.position = {5.0f, 0.0f, 0.0f}, .reach = 20.0f, .maker = hunt.prey.entity, .number = 2}};
    const auto sense = [&] {
        scene::Sense(hunt.hunter, hunt.traits, hunt.body, hunt.prey, physics, nullptr, noises, {}, kStep);
    };
    sense();
    EXPECT_EQ(hunt.hunter.heard, noises[1].position);
    hunt.hunter.heard.reset();
    // Nearer to the first now, too late.
    hunt.body.feet = {25.0f, 0.0f, 0.0f};
    sense();
    EXPECT_FALSE(hunt.hunter.heard.has_value());
    noises.push_back({.position = {30.0f, 0.0f, 0.0f}, .reach = 20.0f, .maker = hunt.prey.entity, .number = 3});
    sense();
    EXPECT_EQ(hunt.hunter.heard, noises[2].position);
}

TEST(HuntersTest, AmongOthersItWalksRoundThem) {
    navigation::NavMesh mesh = Corridor();
    navigation::Crowd crowd = std::move(*navigation::Crowd::Create(mesh));
    Body walker({.feet = {-4.0f, 0.0f, 0.0f}, .yaw = -1.5707963f}, glm::vec3(4.0f, 0.0f, 0.0f));
    Body other({.feet = {4.0f, 0.0f, 0.1f}, .yaw = 1.5707963f}, glm::vec3(-4.0f, 0.0f, 0.1f));
    float nearest = 100.0f;
    for (int step = 0; step < 60 * 14; ++step) {
        walker.Step(&crowd, mesh);
        other.Step(&crowd, mesh);
        crowd.Step(kStep);
        nearest = std::min(nearest, glm::distance(walker.at.feet, other.at.feet));
    }
    EXPECT_GT(walker.at.feet.x, 3.4f);
    EXPECT_LT(other.at.feet.x, -3.4f);
    EXPECT_GT(nearest, 0.5f);
}

TEST(HuntersTest, WithNoRoomItWaitsForThemToGo) {
    navigation::NavMesh mesh = Corridor();
    navigation::Crowd crowd = std::move(*navigation::Crowd::Create(mesh));
    Body walker({.feet = {-4.0f, 0.0f, 0.0f}, .yaw = -1.5707963f}, glm::vec3(4.0f, 0.0f, 0.0f));
    Body wide({.feet = {0.0f, 0.0f, 0.0f}, .radius = 0.7f});
    const auto run = [&](float seconds) {
        for (float time = 0.0f; time < seconds; time += kStep) {
            walker.Step(&crowd, mesh);
            wide.Step(&crowd, mesh);
            crowd.Step(kStep);
        }
    };
    run(8.0f);
    EXPECT_LT(walker.at.feet.x, -0.8f);
    EXPECT_TRUE(walker.stride.held);
    EXPECT_FALSE(walker.stride.target.has_value());
    wide.at.feet.x = 5.5f;
    run(4.0f);
    EXPECT_FALSE(walker.stride.held);
    EXPECT_GT(walker.at.feet.x, 0.5f);
}

TEST(HuntersTest, SixThroughADoorwayAfterTheSamePrey) {
    // Two rooms and a doorway of 1.1 m, with the physics' walls and capsules, as in a house.
    std::vector<glm::vec3> positions;
    std::vector<std::uint32_t> indices;
    const auto wall = [&](const glm::vec3& low, const glm::vec3& high) {
        const auto first = static_cast<std::uint32_t>(positions.size());
        for (std::uint32_t corner = 0; corner < 8; ++corner) {
            positions.emplace_back((corner & 1U) != 0 ? high.x : low.x, (corner & 2U) != 0 ? high.y : low.y,
                                   (corner & 4U) != 0 ? high.z : low.z);
        }
        for (const std::uint32_t corner : {0U, 4U, 6U, 0U, 6U, 2U, 1U, 3U, 7U, 1U, 7U, 5U, 0U, 1U, 5U, 0U, 5U, 4U,
                                           2U, 6U, 7U, 2U, 7U, 3U, 0U, 2U, 3U, 0U, 3U, 1U, 4U, 5U, 7U, 4U, 7U, 6U}) {
            indices.push_back(first + corner);
        }
    };
    wall({-5.0f, -0.2f, -6.0f}, {5.0f, 0.0f, 6.0f});
    wall({-5.0f, 0.0f, -0.1f}, {-0.55f, 2.5f, 0.1f});
    wall({0.55f, 0.0f, -0.1f}, {5.0f, 2.5f, 0.1f});
    core::Result<navigation::NavMesh> mesh = navigation::NavMesh::Build(positions, indices);
    ASSERT_TRUE(mesh.has_value());
    navigation::Crowd crowd = std::move(*navigation::Crowd::Create(*mesh));
    physics::PhysicsWorld physics;
    ASSERT_TRUE(physics.AddStaticMesh(positions, indices).has_value());

    struct Dead {
        Body body;
        physics::CharacterHandle character;
    };
    std::vector<Dead> dead;
    for (int index = 0; index < 6; ++index) {
        const glm::vec3 feet(-1.5f + (1.5f * static_cast<float>(index % 3)), 0.0f,
                             -2.0f - (1.5f * static_cast<float>(index / 3)));
        dead.push_back({.body = Body({.feet = feet, .yaw = 3.1415927f, .radius = 0.35f}, glm::vec3(0.0f, 0.0f, 4.0f)),
                        .character = physics.AddCharacter({}, feet)});
    }
    float nearest = 100.0f;
    for (int step = 0; step < 60 * 15; ++step) {
        for (Dead& one : dead) {
            const glm::vec3 before = one.body.at.feet;
            one.body.Step(&crowd, *mesh);
            physics.MoveCharacter(one.character, one.body.at.velocity - glm::vec3(0.0f, 1.0f, 0.0f), kStep);
            one.body.at.feet = physics.CharacterPosition(one.character);
            one.body.at.velocity = (one.body.at.feet - before) / kStep;
        }
        crowd.Step(kStep);
        physics.Step(kStep);
        for (std::size_t one = 0; one < dead.size(); ++one) {
            for (std::size_t other = one + 1; other < dead.size(); ++other) {
                nearest = std::min(nearest, glm::distance(dead[one].body.at.feet, dead[other].body.at.feet));
            }
        }
    }
    // All of them, and none pushed through another.
    for (const Dead& one : dead) {
        EXPECT_GT(one.body.at.feet.z, 0.5f);
    }
    EXPECT_GT(nearest, 0.6f);
}

TEST(HuntersTest, ItWalksACurveRoundACorner) {
    // Two corridors 2 m wide, at a right angle; a slow body, and one that runs.
    const std::vector<glm::vec3> positions{{-1.0f, 0.0f, -1.0f}, {-1.0f, 0.0f, 8.0f}, {1.0f, 0.0f, 8.0f},
                                           {1.0f, 0.0f, -1.0f},  {1.0f, 0.0f, 1.0f},  {8.0f, 0.0f, 1.0f},
                                           {8.0f, 0.0f, -1.0f}};
    const std::vector<std::uint32_t> indices{0, 1, 2, 0, 2, 3, 3, 4, 5, 3, 5, 6};
    for (const float pace : {0.5f, 1.0f, 3.5f}) {
        navigation::NavMesh mesh = std::move(*navigation::NavMesh::Build(positions, indices));
        navigation::Crowd crowd = std::move(*navigation::Crowd::Create(mesh));
        Body walker({.feet = {0.0f, 0.0f, 7.0f}, .turnSpeed = pace > 2.0f ? 6.0f : 2.3f}, glm::vec3(7.0f, 0.0f, 0.0f));
        walker.pace = pace;
        float slowest = 10.0f;
        float nearCorner = 10.0f;
        float past = 0.0f;
        float sharpest = 0.0f;
        for (int step = 0; step < 60 * 32 && walker.at.feet.x < 6.95f; ++step) {
            const float yaw = walker.at.yaw;
            walker.Step(&crowd, mesh);
            crowd.Step(kStep);
            sharpest = std::max(sharpest, std::abs(walker.at.yaw - yaw) / kStep);
            nearCorner = std::min(nearCorner, glm::distance(walker.at.feet, glm::vec3(1.0f, 0.0f, 1.0f)));
            if (walker.at.feet.z < 6.0f && walker.at.feet.x < 5.0f) {
                slowest = std::min(slowest, walker.stride.speed);
            }
        }
        for (int step = 0; step < 120; ++step) {
            walker.Step(&crowd, mesh);
            crowd.Step(kStep);
            past = std::max(past, walker.at.feet.x - 7.0f);
        }
        // It never stands nor turns on the spot, it rounds the corner off the wall, and it ends where it goes.
        EXPECT_GT(slowest, 0.4f * pace);
        EXPECT_LT(slowest, 0.8f * pace);
        EXPECT_LT(sharpest, 3.0f);
        EXPECT_GT(nearCorner, 0.45f);
        EXPECT_LT(past, 0.05f);
        EXPECT_LT(glm::distance(walker.at.feet, *walker.goal), 0.1f);
        EXPECT_EQ(walker.stride.speed, 0.0f);
    }
}

TEST(HuntersTest, ItStartsAndStopsByDegreesAndTurnsOnTheSpotOnlyForWhatIsBehind) {
    // Beside it, it walks round to it; behind it, it turns first.
    for (const float yaw : {-1.5707963f, 0.0f, 1.5707963f}) {
        Body walker({.feet = {-2.0f, 0.0f, 0.0f}, .yaw = yaw}, glm::vec3(3.0f, 0.0f, 0.0f));
        const navigation::NavMesh mesh = Corridor();
        bool turnedOnTheSpot = false;
        float fastest = 0.0f;
        for (int step = 0; step < 60 * 3; ++step) {
            const float speed = walker.stride.speed;
            const float before = walker.at.yaw;
            walker.Step(nullptr, mesh);
            EXPECT_LT(std::abs(walker.stride.speed - speed), 0.07f);
            turnedOnTheSpot = turnedOnTheSpot || (step > 0 && speed == 0.0f && walker.at.yaw != before);
            fastest = std::max(fastest, walker.stride.speed);
        }
        EXPECT_EQ(turnedOnTheSpot, yaw > 1.0f) << yaw;
        EXPECT_NEAR(fastest, 1.0f, 0.01f);
        // Told to go nowhere, it is still in a few steps.
        walker.goal.reset();
        walker.Step(nullptr, mesh);
        EXPECT_GT(walker.stride.speed, 0.5f);
        const glm::vec3 told = walker.at.feet;
        for (int step = 0; step < 30; ++step) {
            walker.Step(nullptr, mesh);
        }
        EXPECT_EQ(walker.stride.speed, 0.0f);
        EXPECT_LT(glm::distance(walker.at.feet, told), 0.25f);
    }
}

TEST(HuntersTest, WithNoCrowdItFollowsItsPath) {
    const navigation::NavMesh mesh = Corridor();
    Body walker({.feet = {-4.0f, 0.0f, 0.0f}, .yaw = -1.5707963f}, glm::vec3(4.0f, 0.0f, 0.0f));
    for (int step = 0; step < 60 * 9; ++step) {
        walker.Step(nullptr, mesh);
    }
    EXPECT_GT(walker.at.feet.x, 3.4f);
    walker.goal.reset();
    walker.Step(nullptr, mesh);
    EXPECT_FALSE(walker.stride.target.has_value());
    EXPECT_TRUE(walker.hunter.path.empty());
}

namespace {

/// A floor with a second one over a part of it, and the ways up.
navigation::NavMesh TwoFloors(std::span<const navigation::NavLink> links) {
    std::vector<glm::vec3> positions;
    std::vector<std::uint32_t> indices;
    const auto slab = [&](float low, float high, float y) {
        const auto first = static_cast<std::uint32_t>(positions.size());
        positions.insert(positions.end(), {{low, y, -2.0f}, {high, y, -2.0f}, {high, y, 2.0f}, {low, y, 2.0f}});
        for (const std::uint32_t corner : {0u, 2u, 1u, 0u, 3u, 2u}) {
            indices.push_back(first + corner);
        }
    };
    slab(-6.0f, 6.0f, 0.0f);
    slab(1.0f, 6.0f, 3.0f);
    return std::move(*navigation::NavMesh::Build(positions, indices, {}, {}, links));
}

} // namespace

TEST(HuntersTest, WhoClimbsGoesUpToWhomItIsUnder) {
    const std::array<navigation::NavLink, 1> ladder{
        {{.from = {0.4f, 0.0f, 0.0f}, .to = {1.7f, 3.0f, 0.0f}, .way = navigation::NavWay::Ladder}}};
    navigation::NavMesh mesh = TwoFloors(ladder);
    // Its prey is right over it.
    const glm::vec3 prey(4.0f, 3.0f, 0.0f);
    for (const bool climbs : {false, true}) {
        const scene::HunterBody body{.feet = {4.0f, 0.0f, 0.0f},
                                     .ways =
                                         climbs ? navigation::WayBit(navigation::NavWay::Ladder) : navigation::kNoWays};
        scene::Hunter hunter;
        scene::Alert(hunter, prey);
        const scene::HunterMove move = scene::WhereToGo(hunter, {}, body, {}, &mesh, kStep);
        EXPECT_EQ(move.target.has_value(), climbs);
        if (!climbs) {
            continue;
        }
        navigation::Crowd crowd = std::move(*navigation::Crowd::Create(mesh));
        Body walker(body, prey);
        walker.hunter = hunter;
        bool crosses = false;
        for (int step = 0; step < 60 * 10 && !crosses; ++step) {
            walker.Step(&crowd, mesh);
            crowd.Step(kStep);
            crosses = walker.stride.crosses.has_value();
        }
        ASSERT_TRUE(crosses) << walker.at.feet.x;
        EXPECT_LT(glm::distance(walker.at.feet, ladder[0].from), 0.6f);
        EXPECT_FALSE(walker.stride.crosses->backwards);
        EXPECT_EQ(walker.stride.crosses->link, 0u);
    }
}

TEST(HuntersTest, WhomNothingLeadsToIsGivenUp) {
    navigation::NavMesh mesh = TwoFloors({});
    navigation::Crowd crowd = std::move(*navigation::Crowd::Create(mesh));
    Body walker({.feet = {-2.0f, 0.0f, 0.0f}, .ways = navigation::kEveryWay}, glm::vec3(4.0f, 3.0f, 0.0f));
    scene::Alert(walker.hunter, *walker.goal);
    for (int step = 0; step < 60 * 20; ++step) {
        walker.Step(&crowd, mesh);
        crowd.Step(kStep);
    }
    // It waits below, where it lost its prey.
    EXPECT_LT(std::abs(walker.hunter.lastSeen.y), 0.5f);
    EXPECT_FALSE(walker.stride.crosses.has_value());
}
