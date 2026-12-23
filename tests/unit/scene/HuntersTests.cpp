// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/World.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/scene/Hunters.hpp>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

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
