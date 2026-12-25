// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/World.hpp>
#include <daidalos/scene/LightAnimation.hpp>

#include <game/world/Carrier.hpp>
#include <game/world/FuseBox.hpp>
#include <game/world/Walker.hpp>
#include <gtest/gtest.h>

#include <string>
#include <vector>

using namespace daidalos;

namespace {

game::FuseBox TheBox() {
    return game::MakeFuseBox(
        {.kind = "fuse_box",
         .values = {
             {"item", "fuse"}, {"wings", "west upper"}, {"west", "dining_room kitchen"}, {"upper", "upper_corridor"}}});
}

game::Carrier With(int fuses) {
    game::Carrier carrier;
    carrier.inventory.emplace(6U);
    static_cast<void>(carrier.inventory->Add("fuse", fuses));
    return carrier;
}

} // namespace

TEST(FuseBoxTest, ItsTagsNameItsWingsInTheirOrder) {
    const game::FuseBox box = TheBox();
    EXPECT_EQ(box.item, "fuse");
    ASSERT_EQ(box.wings.size(), 2U);
    EXPECT_EQ(box.wings[0].id, "west");
    EXPECT_EQ(box.wings[0].circuits, (std::vector<std::string>{"dining_room", "kitchen"}));
    EXPECT_EQ(box.wings[1].id, "upper");
    EXPECT_EQ(box.fuses, 0U);
    EXPECT_FALSE(box.Full());
}

TEST(FuseBoxTest, EachFuseLightsTheNextWing) {
    game::FuseBox box = TheBox();
    game::Carrier carrier = With(3);
    scene::PowerCircuits power;
    game::Feed(box, power, 0.0);
    EXPECT_FALSE(power.IsOn("kitchen"));
    EXPECT_FALSE(power.IsOn("upper_corridor"));
    EXPECT_TRUE(power.IsOn("entrance_hall")); // On no wing of the box.

    const game::FuseBox::Wing* wing = game::PutFuse(box, carrier);
    ASSERT_NE(wing, nullptr);
    EXPECT_EQ(wing->id, "west");
    EXPECT_EQ(carrier.inventory->Count("fuse"), 2);
    game::Feed(box, power, 1.0);
    EXPECT_TRUE(power.IsOn("dining_room"));
    EXPECT_TRUE(power.IsOn("kitchen"));
    EXPECT_FALSE(power.IsOn("upper_corridor"));

    wing = game::PutFuse(box, carrier);
    ASSERT_NE(wing, nullptr);
    EXPECT_EQ(wing->id, "upper");
    game::Feed(box, power, 2.0);
    EXPECT_TRUE(power.IsOn("upper_corridor"));

    // Full, it takes no more, and she keeps what she has.
    EXPECT_TRUE(box.Full());
    EXPECT_FALSE(game::CanPutFuse(box, carrier));
    EXPECT_EQ(game::PutFuse(box, carrier), nullptr);
    EXPECT_EQ(carrier.inventory->Count("fuse"), 1);
}

TEST(FuseBoxTest, WithoutAFuseItIsOnlyLookedAt) {
    game::FuseBox box = TheBox();
    game::Carrier none = With(0);
    EXPECT_FALSE(game::CanPutFuse(box, none));
    EXPECT_EQ(game::PutFuse(box, none), nullptr);
    game::Carrier factory; // No inventory.
    EXPECT_EQ(game::PutFuse(box, factory), nullptr);
    EXPECT_EQ(box.fuses, 0U);
}

TEST(FuseBoxTest, AWalkerPutsAFuseInAndDoesNotStareAtTheBox) {
    ecs::World world;
    const ecs::Entity entity = world.Create();
    world.Add<game::FuseBox>(entity, TheBox());
    const game::Carrier carrier = With(1);
    EXPECT_TRUE(game::ToBeUsed(world, carrier, {.kind = game::UseKind::PutFuse, .entity = entity}, {}));
    EXPECT_FALSE(game::ToBeUsed(world, carrier, {.kind = game::UseKind::Examine, .entity = entity}, {}));
}
