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

TEST(DoorsTest, AnOpenLeafStandsInTheWayAndSoDoesTheShutOneOfItsPair) {
    using game::LeafInTheWay;
    Door door{.closedPosition = {0.0f, 1.0f, 0.0f}, .swing = 1.5f, .middle = {0.5f, 0.0f, 0.0f}, .leafLength = 1.0f};
    EXPECT_EQ(game::LeafStands(door, false), LeafInTheWay::Not);
    EXPECT_EQ(game::LeafStands(door, true), LeafInTheWay::Not) << "alone, its doorway is shut";
    door.paired = true;
    EXPECT_EQ(game::LeafStands(door, true), LeafInTheWay::Shut);
    door.rise = game::kDoorRise;
    EXPECT_EQ(game::LeafStands(door, false), LeafInTheWay::OpenOneWay);
    door.swingSign = -1.0f;
    EXPECT_EQ(game::LeafStands(door, false), LeafInTheWay::OpenTheOther);
    // Half way it is as it was.
    door.rise = game::kDoorRise * 0.5f;
    EXPECT_EQ(game::LeafStands(door, false), LeafInTheWay::Not);

    const auto reaches = [&door](LeafInTheWay stands) {
        const daidalos::navigation::NavObstacle leaf = game::LeafObstacle(door, stands);
        glm::vec2 far(0.0f);
        for (const glm::vec2& corner : leaf.outline) {
            far = glm::length(corner) > glm::length(far) ? corner : far;
        }
        EXPECT_FLOAT_EQ(leaf.low, 0.0f);
        return far;
    };
    EXPECT_NEAR(reaches(LeafInTheWay::Shut).x, 1.0f, 0.05f);
    EXPECT_NEAR(std::abs(reaches(LeafInTheWay::OpenOneWay).y), 1.0f, 0.05f);
    EXPECT_LT(reaches(LeafInTheWay::OpenOneWay).y * reaches(LeafInTheWay::OpenTheOther).y, 0.0f);
}

TEST(DoorsTest, WhoIsHeldByAnOpenLeafPushesItShutFromBehind) {
    ecs::World world;
    const ecs::Entity entity = world.Create();
    world.Add<Door>(entity, Door{.radius = -1.0f,
                                 .open = true,
                                 .rise = game::kDoorRise,
                                 .swing = 1.5707963f,
                                 .middle = {0.5f, 0.0f, 0.0f},
                                 .leafLength = 1.0f});
    // Open, it stands along -Z from its hinge; its sweep is over +X.
    EXPECT_FALSE(game::PushLeafShut(world, {0.4f, 0.0f, -0.6f}, 0.6f)) << "in its sweep";
    EXPECT_FALSE(game::PushLeafShut(world, {-1.5f, 0.0f, -0.6f}, 0.6f)) << "too far";
    EXPECT_FALSE(game::PushLeafShut(world, {-0.45f, 4.0f, -0.6f}, 0.6f)) << "a floor above";
    EXPECT_TRUE(game::PushLeafShut(world, {-0.45f, 0.0f, -0.6f}, 0.6f));
    EXPECT_EQ(world.Get<Door>(entity).houseWants, std::optional(false));
}

TEST(DoorsTest, ABodyLeansOnTheShutLeafItWalksInto) {
    // Along +X from its hinge.
    Door door{.swing = 1.5707963f, .middle = {0.5f, 0.0f, 0.0f}, .leafLength = 1.0f};
    const glm::vec3 near{0.5f, 0.0f, 0.36f};
    const glm::vec3 into{0.0f, 0.0f, -1.6f};
    EXPECT_TRUE(game::LeansOn(door, near, into));
    EXPECT_TRUE(game::LeansOn(door, {0.5f, 0.0f, -0.36f}, -into)) << "from its other side";
    EXPECT_FALSE(game::LeansOn(door, near, -into)) << "walking away";
    EXPECT_FALSE(game::LeansOn(door, near, {1.6f, 0.0f, -0.5f})) << "walking past";
    EXPECT_FALSE(game::LeansOn(door, near, {})) << "standing";
    EXPECT_FALSE(game::LeansOn(door, {0.5f, 0.0f, 0.8f}, into)) << "too far";
    EXPECT_FALSE(game::LeansOn(door, {0.5f, 0.0f, 0.7f}, into * 2.0f, true)) << "a runner strikes it, no sooner";
    EXPECT_FALSE(game::LeansOn(door, {1.4f, 0.0f, 0.36f}, into)) << "beside it";
    EXPECT_FALSE(game::LeansOn(door, {0.5f, 4.0f, 0.36f}, into)) << "a floor above";
    door.open = true;
    EXPECT_FALSE(game::LeansOn(door, near, into));
}

TEST(DoorsTest, ADoorOpenedOnceDoesNotLatchAndASaveKeepsIt) {
    scene::SaveData data;
    const Door left{.unlatched = true};
    game::SaveDoor(left, "door.Hall#0", data);
    Door built;
    game::LoadDoor(built, "door.Hall#0", data);
    EXPECT_TRUE(built.unlatched);
    // Saved before there were such doors: one that stood open.
    scene::SaveData old;
    old.Put("door.Hall#0.open", true);
    built = Door{};
    game::LoadDoor(built, "door.Hall#0", old);
    EXPECT_TRUE(built.unlatched);
}

TEST(DoorsTest, TheKnobOfALeafIsWhatStandsOutByItsFreeEdge) {
    // A plank with its knob by the far edge, and a stud that stands out as much in its middle.
    const std::vector<glm::vec3> corners{{0.0f, 0.0f, -0.02f},  {1.1f, 2.2f, 0.02f},   {0.5f, 1.0f, 0.09f},
                                         {1.01f, 0.98f, 0.08f}, {1.07f, 1.04f, 0.08f}, {1.04f, 0.9f, 0.026f}};
    const std::optional<glm::vec3> knob = game::FindKnob(corners);
    ASSERT_TRUE(knob.has_value());
    EXPECT_NEAR(glm::distance(*knob, glm::vec3(1.04f, 1.01f, 0.08f)), 0.0f, 1e-4f);
    EXPECT_FALSE(game::FindKnob(std::span(corners).first(1)).has_value());
    // It has one on each side, and goes with the leaf.
    const Door door{.knob = knob};
    ecs::LocalTransform hung;
    hung.translation = {2.0f, 0.0f, 0.0f};
    EXPECT_GT(game::KnobOf(door, hung, {2.5f, 1.6f, 1.0f})->z, 0.0f);
    EXPECT_LT(game::KnobOf(door, hung, {2.5f, 1.6f, -1.0f})->z, 0.0f);
    hung.rotation = glm::angleAxis(glm::half_pi<float>(), glm::vec3(0.0f, 1.0f, 0.0f));
    EXPECT_NEAR(game::KnobOf(door, hung, {3.0f, 1.6f, 0.0f})->z, -1.04f, 1e-3f);
}

TEST(DoorsTest, AHandGoesRoundAKnobThatStandsOutAndNotRoundARing) {
    Door door{.knob = glm::vec3(1.04f, 1.01f, 0.084f)};
    const ecs::LocalTransform hung;
    const std::optional<game::KnobLies> front = game::KnobLiesOf(door, hung, {1.0f, 1.6f, 1.0f});
    const std::optional<game::KnobLies> back = game::KnobLiesOf(door, hung, {1.0f, 1.6f, -1.0f});
    ASSERT_TRUE(front.has_value() && back.has_value());
    EXPECT_NEAR(front->out.z, 1.0f, 1e-5f) << "out of the door, to her";
    EXPECT_NEAR(back->out.z, -1.0f, 1e-5f);
    EXPECT_FALSE(front->edgeLeft);
    EXPECT_TRUE(back->edgeLeft) << "from behind, the frame is on the knob's left";
    door.knob->z = 0.03f;
    EXPECT_FALSE(game::KnobLiesOf(door, hung, {1.0f, 1.6f, 1.0f}).has_value());
}

TEST(DoorsTest, ALeafsTurnAndItsFractionAreEachOthersInverse) {
    for (float fraction = 0.0f; fraction <= 1.0f; fraction += 0.05f) {
        EXPECT_NEAR(game::FractionTurned(1.7f, game::TurnedBy(1.7f, fraction)), fraction, 2e-3f);
    }
}

TEST(DoorsTest, ADoorHeldByItsKnobGoesWithWhoHoldsIt) {
    // Its hinge at the origin and its knob a meter along +X: it opens away from who stands at +Z, turning about +Y.
    const glm::vec3 knob{1.0f, 1.0f, 0.0f};
    const auto turn = [&](const glm::vec3& wanted, float turned, float sign) {
        return game::HeldTurn({}, knob, wanted, turned, sign, 1.7f);
    };
    EXPECT_FLOAT_EQ(turn(knob, 0.0f, 1.0f), 0.0f);
    EXPECT_NEAR(turn({1.0f, 1.0f, -1.0f}, 0.0f, 1.0f), glm::quarter_pi<float>(), 1e-4f) << "a step ahead pushes it";
    EXPECT_FLOAT_EQ(turn({1.0f, 1.0f, 1.0f}, 0.0f, 1.0f), 0.0f) << "it does not come through its frame";
    EXPECT_NEAR(turn({1.0f, 1.0f, 1.0f}, 1.0f, 1.0f), 1.0f - glm::quarter_pi<float>(), 1e-4f) << "a step back pulls it";
    EXPECT_NEAR(turn({1.0f, 1.0f, 1.0f}, 0.0f, -1.0f), glm::quarter_pi<float>(), 1e-4f) << "and the other way round";
    EXPECT_FLOAT_EQ(turn({-1.0f, 1.0f, -0.1f}, 0.0f, 1.0f), 1.7f) << "no further than its hinges let it";
}

TEST(DoorsTest, ADoorLeftAjarIsLeantOnTheWayItOpensAndBarsUntilABodyFits) {
    Door door{.open = true,
              .rise = 0.6f,
              .swing = 1.5707963f,
              .swingSign = 1.0f,
              .middle = {0.5f, 0.0f, 0.0f},
              .leafLength = 1.0f,
              .ajar = 0.6f};
    EXPECT_TRUE(game::LeansOn(door, {0.5f, 0.0f, 0.3f}, {0.0f, 0.0f, -1.6f}));
    EXPECT_FALSE(game::LeansOn(door, {0.5f, 0.0f, -0.6f}, {0.0f, 0.0f, 1.6f})) << "it does not open towards them";
    door.held = true;
    EXPECT_FALSE(game::LeansOn(door, {0.5f, 0.0f, 0.3f}, {0.0f, 0.0f, -1.6f})) << "a hand has it";
    // It is still ajar in a save made while it was held.
    scene::SaveData data;
    game::SaveDoor(door, "door.Hall#0", data);
    Door built;
    game::LoadDoor(built, "door.Hall#0", data);
    ASSERT_TRUE(built.ajar.has_value());
    EXPECT_NEAR(*built.ajar, 0.6f, 1e-4f);
    EXPECT_FALSE(built.held);
}

TEST(DoorsTest, HowFarFromALeafAPlaceIs) {
    const game::OpenLeaf leaf{.length = 1.0f, .turned = glm::half_pi<float>()};
    EXPECT_NEAR(game::FromLeaf(leaf, {0.4f, 1.0f, -0.5f}), 0.4f, 1e-4f);
    EXPECT_NEAR(game::FromLeaf(leaf, {0.0f, 0.0f, -1.5f}), 0.5f, 1e-4f) << "past its edge";
}
