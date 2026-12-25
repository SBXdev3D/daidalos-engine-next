// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/scene/SaveGame.hpp>

#include <game/world/Interactables.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <gtest/gtest.h>

#include <string>
#include <vector>

using namespace daidalos;
using game::Carrier;
using game::Door;

namespace {

// The chapel's: a puzzle opens one lock, the crest the other (ADR-0208).
Door TheChapels() {
    return Door{.locked = true, .keys = {"valves", "crest"}, .locks = {"valves", "crest"}};
}

Carrier WithItems(const std::vector<std::string>& items) {
    Carrier carrier;
    carrier.inventory.emplace(game::kStartSlots);
    for (const std::string& item : items) {
        static_cast<void>(carrier.inventory->Add(item, 1));
    }
    carrier.keys = carrier.inventory->Keys();
    return carrier;
}

} // namespace

TEST(DoorsTest, ADoorOfSeveralLocksSaysTheFirstThatIsMissing) {
    Door door = TheChapels();
    EXPECT_EQ(game::MissingLock(door, WithItems({})), "valves");
    // The crest alone does not do, and a puzzle's lock is nothing one carries.
    EXPECT_EQ(game::MissingLock(door, WithItems({"crest"})), "valves");
    game::OpenLock(door, "valves");
    EXPECT_TRUE(door.locked);
    EXPECT_EQ(game::MissingLock(door, WithItems({})), "crest");
    EXPECT_EQ(game::MissingLock(door, WithItems({"crest"})), "");
}

TEST(DoorsTest, ALockOpenedByAPuzzleUnlocksADoorThatHadNoOther) {
    Door door{.locked = true, .keys = {"valves"}, .locks = {"valves"}};
    game::OpenLock(door, "clock");
    EXPECT_TRUE(door.locked);
    game::OpenLock(door, "valves");
    EXPECT_FALSE(door.locked);
}

TEST(DoorsTest, AKeyOpensItsLockByItsName) {
    const Door door{.locked = true, .keys = {"raven"}, .locks = {"raven"}};
    EXPECT_EQ(game::MissingLock(door, WithItems({"key.moth"})), "raven");
    EXPECT_EQ(game::MissingLock(door, WithItems({"key.raven"})), "");
    // In a game without an inventory, the keys carried are names.
    Carrier factory;
    factory.keys = {"raven"};
    EXPECT_EQ(game::MissingLock(door, factory), "");
}

TEST(DoorsTest, ABoltIsReachedFromItsSideOnly) {
    // A door across x, as the one at the foot of the garden stairs: the cellar is on its west.
    Door door{.closedPosition = {11.0f, -4.5f, -25.45f},
              .locked = true,
              .boltedFrom = glm::vec3(10.0f, -4.5f, -26.0f),
              .closedRotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3(0.0f, 1.0f, 0.0f))};
    EXPECT_TRUE(game::OnBoltSide(door, {10.2f, -2.9f, -25.0f}));
    EXPECT_FALSE(game::OnBoltSide(door, {12.0f, -2.9f, -26.0f}));
    door.boltedFrom.reset();
    EXPECT_FALSE(game::OnBoltSide(door, {10.2f, -2.9f, -25.0f}));
}

TEST(DoorsTest, ASaveKeepsWhichLocksAreStillShut) {
    Door door = TheChapels();
    game::OpenLock(door, "valves");
    scene::SaveData data;
    game::SaveDoor(door, "door.Chapel#0", data);
    Door built = TheChapels();
    game::LoadDoor(built, "door.Chapel#0", data);
    EXPECT_TRUE(built.locked);
    EXPECT_EQ(built.locks, (std::vector<std::string>{"crest"}));
    // Open, none is.
    door.locks.clear();
    door.locked = false;
    door.open = true;
    game::SaveDoor(door, "door.Chapel#0", data);
    built = TheChapels();
    game::LoadDoor(built, "door.Chapel#0", data);
    EXPECT_FALSE(built.locked);
    EXPECT_TRUE(built.locks.empty());
    EXPECT_TRUE(built.open);
}

TEST(DoorsTest, ADoorSavedWithOneLockKeepsThatOneAlone) {
    // Before the crest was needed, it could be thrown away: who did could not go on (ADR-0208).
    scene::SaveData data;
    data.Put("door.Chapel#0.locked", true);
    Door built = TheChapels();
    game::LoadDoor(built, "door.Chapel#0", data);
    EXPECT_EQ(built.locks, (std::vector<std::string>{"valves"}));
    data.Put("door.Chapel#0.locked", false);
    built = TheChapels();
    game::LoadDoor(built, "door.Chapel#0", data);
    EXPECT_FALSE(built.locked);
    EXPECT_TRUE(built.locks.empty());
    // A door the save does not know stands as the level has it.
    built = TheChapels();
    game::LoadDoor(built, "door.New#0", data);
    EXPECT_TRUE(built.locked);
    EXPECT_EQ(built.locks.size(), 2U);
}

TEST(DoorsTest, TheDoorBangedOnIsTheShutOneInTheWay) {
    ecs::World world;
    const auto hang = [&world](float x, float swing) {
        const ecs::Entity entity = world.Create();
        world.Add<Door>(entity,
                        Door{.closedPosition = {x, 0.0f, 0.0f}, .swing = swing, .middle = {x + 0.5f, 0.0f, 0.0f}});
        return entity;
    };
    const ecs::Entity near = hang(0.0f, 1.7f);
    static_cast<void>(hang(3.0f, 1.7f));
    const glm::vec3 from{0.5f, 0.0f, -0.8f};
    const glm::vec3 her{0.6f, 0.0f, 4.0f};
    EXPECT_EQ(game::ShutDoorBetween(world, from, her, 1.2f), near);
    // Not from further, not on another floor, not when she is on the same side.
    EXPECT_TRUE(game::ShutDoorBetween(world, {0.5f, 0.0f, -2.0f}, her, 1.2f).IsNull());
    EXPECT_TRUE(game::ShutDoorBetween(world, {0.5f, 4.0f, -0.8f}, {0.6f, 4.0f, 4.0f}, 1.2f).IsNull());
    EXPECT_TRUE(game::ShutDoorBetween(world, from, {0.6f, 0.0f, -4.0f}, 1.2f).IsNull());
    // An open one stops nobody.
    world.Get<Door>(near).open = true;
    EXPECT_TRUE(game::ShutDoorBetween(world, from, her, 1.2f).IsNull());
}
