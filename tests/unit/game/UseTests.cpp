// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/world/Use.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <span>
#include <vector>

namespace {

using game::GoesThrough;
using game::InFurniture;
using game::InLeafsWay;
using game::InReach;
using game::OpenLeaf;
using game::Usable;
using game::UseKind;

constexpr glm::vec3 kEye{0.0f, 1.6f, 0.0f};
constexpr glm::vec3 kAhead{0.0f, 0.0f, -1.0f};

TEST(UseTest, TheThingNearestTheMiddleOfTheViewComesFirst) {
    // A door a little to the left, and a box of rounds on a table straight ahead.
    const std::array things{
        Usable{.kind = UseKind::Open, .place = {-1.2f, 1.1f, -1.5f}, .reach = 2.6f, .radius = 0.6f, .entity = {}},
        Usable{.kind = UseKind::Take, .place = {0.05f, 0.9f, -1.2f}, .reach = 2.1f, .radius = 0.2f, .entity = {}}};
    const glm::vec3 down = glm::normalize(glm::vec3(0.0f, -0.5f, -1.0f));
    const std::vector<std::size_t> order = InReach(things, kEye, down);
    ASSERT_FALSE(order.empty());
    EXPECT_EQ(order.front(), 1U);
    // Turned to the door, it is the door.
    const std::vector<std::size_t> turned = InReach(things, kEye, glm::normalize(glm::vec3(-1.2f, -0.5f, -1.5f)));
    ASSERT_FALSE(turned.empty());
    EXPECT_EQ(turned.front(), 0U);
}

TEST(UseTest, NothingOutOfReachOrBehindTheBack) {
    const std::array things{
        // Too far.
        Usable{.kind = UseKind::Take, .place = {0.0f, 1.0f, -3.0f}, .reach = 2.1f, .radius = 0.2f, .entity = {}},
        // Behind.
        Usable{.kind = UseKind::Take, .place = {0.0f, 1.0f, 1.0f}, .reach = 2.1f, .radius = 0.2f, .entity = {}},
        // Well to the side.
        Usable{.kind = UseKind::Take, .place = {1.5f, 1.4f, -0.5f}, .reach = 2.1f, .radius = 0.2f, .entity = {}},
        // Nothing at all.
        Usable{.kind = UseKind::None, .place = {0.0f, 1.6f, -1.0f}, .reach = 2.1f, .radius = 0.2f, .entity = {}}};
    EXPECT_TRUE(InReach(things, kEye, kAhead).empty());
}

TEST(UseTest, ABigThingMayBeFurtherOffTheMiddle) {
    // Half a meter to the side at a meter and a half: a small thing is not looked at, a doorway is.
    const glm::vec3 place{1.2f, 1.6f, -1.5f};
    const std::array small{Usable{.kind = UseKind::Take, .place = place, .reach = 3.0f, .radius = 0.1f, .entity = {}}};
    const std::array big{Usable{.kind = UseKind::Open, .place = place, .reach = 3.0f, .radius = 0.6f, .entity = {}}};
    EXPECT_TRUE(InReach(small, kEye, kAhead).empty());
    EXPECT_EQ(InReach(big, kEye, kAhead).size(), 1U);
}

TEST(UseTest, OfTwoThingsInTheMiddleTheNearerComesFirst) {
    const std::array things{
        Usable{.kind = UseKind::Read, .place = {0.0f, 1.6f, -1.8f}, .reach = 2.4f, .radius = 0.25f, .entity = {}},
        Usable{.kind = UseKind::Take, .place = {0.0f, 1.6f, -0.9f}, .reach = 2.4f, .radius = 0.25f, .entity = {}}};
    const std::vector<std::size_t> order = InReach(things, kEye, kAhead);
    ASSERT_EQ(order.size(), 2U);
    EXPECT_EQ(order.front(), 1U);
}

TEST(UseTest, WhoStandsWhereALeafClosesKeepsItOpen) {
    // A leaf of 0.9 m hinged at the origin, shut along +x, open by 100 degrees to the side a positive turn takes
    // it: -z.
    const OpenLeaf leaf{
        .hinge = {0.0f, 0.0f, 0.0f}, .shut = {1.0f, 0.0f, 0.0f}, .length = 0.9f, .turned = glm::radians(100.0f)};
    // In the doorway, and between the doorway and the leaf.
    EXPECT_TRUE(InLeafsWay(leaf, {0.45f, 0.0f, 0.0f}, 0.3f));
    EXPECT_TRUE(InLeafsWay(leaf, {0.5f, 0.0f, -0.5f}, 0.3f));
    // On the other side of the wall, beyond the leaf's reach, and behind the open leaf.
    EXPECT_FALSE(InLeafsWay(leaf, {0.45f, 0.0f, 0.8f}, 0.3f));
    EXPECT_FALSE(InLeafsWay(leaf, {0.6f, 0.0f, -1.4f}, 0.3f));
    EXPECT_FALSE(InLeafsWay(leaf, {-0.9f, 0.0f, -0.4f}, 0.3f));
    // Open the other way, it is the other side that is swept.
    const OpenLeaf other{.hinge = leaf.hinge, .shut = leaf.shut, .length = leaf.length, .turned = -leaf.turned};
    EXPECT_TRUE(InLeafsWay(other, {0.5f, 0.0f, 0.5f}, 0.3f));
    EXPECT_FALSE(InLeafsWay(other, {0.5f, 0.0f, -0.8f}, 0.3f));
    // A leaf that is shut sweeps nothing.
    const OpenLeaf shut{.hinge = leaf.hinge, .shut = leaf.shut, .length = leaf.length, .turned = 0.0f};
    EXPECT_FALSE(InLeafsWay(shut, {0.45f, 0.0f, 0.0f}, 0.3f));
}

TEST(UseTest, ACameraGoesThroughADoorwayOrPassesIt) {
    // ADR-0192: a doorway 1.8 m wide along x, its middle at the origin, its hinge at -0.9: a cinematic's camera opens
    // its leaves only if it goes through.
    const glm::vec3 hinge{-0.9f, 0.0f, 0.0f};
    const glm::vec3 middle{0.0f, 0.0f, 0.0f};
    // Through it, a little off its middle, at a camera's height.
    const std::array through{glm::vec3(0.5f, 1.6f, 2.0f), glm::vec3(0.4f, 1.6f, 0.5f), glm::vec3(0.3f, 1.6f, -0.5f)};
    EXPECT_TRUE(GoesThrough(through, hinge, middle, 0.4f));
    // Past its side, across the wall's line 2 m from its middle, and along the wall 2 m in front of it.
    const std::array wall{glm::vec3(2.2f, 1.6f, 1.0f), glm::vec3(2.0f, 1.6f, -1.0f)};
    EXPECT_FALSE(GoesThrough(wall, hinge, middle, 0.4f));
    const std::array along{glm::vec3(-3.0f, 1.6f, 2.0f), glm::vec3(0.0f, 1.6f, 2.0f), glm::vec3(3.0f, 1.6f, 2.0f)};
    EXPECT_FALSE(GoesThrough(along, hinge, middle, 0.4f));
    // In the doorway already, and going away from it.
    const std::array leaving{glm::vec3(0.2f, 1.6f, -0.2f), glm::vec3(0.2f, 1.6f, -2.0f)};
    EXPECT_TRUE(GoesThrough(leaving, hinge, middle, 0.4f));
    // Coming, but not there yet within the way.
    const std::array coming{glm::vec3(0.0f, 1.6f, 4.0f), glm::vec3(0.0f, 1.6f, 1.0f)};
    EXPECT_FALSE(GoesThrough(coming, hinge, middle, 0.4f));
    // The hinge on the other side is the same doorway; a way of none is nowhere.
    EXPECT_TRUE(GoesThrough(through, glm::vec3(0.9f, 0.0f, 0.0f), middle, 0.4f));
    EXPECT_FALSE(GoesThrough(std::span<const glm::vec3>(), hinge, middle, 0.4f));
}

TEST(UseTest, WhatIsInAPieceOfFurnitureAndWhatLiesOnIt) {
    // A commode 1.2 m wide, 1.21 m high and 0.58 m deep, its back to a wall.
    const glm::vec3 low{-0.6f, 0.0f, -0.29f};
    const glm::vec3 high{0.6f, 1.21f, 0.29f};
    // In a drawer, and on the floor of it.
    EXPECT_TRUE(InFurniture({0.1f, 0.6f, 0.0f}, low, high));
    EXPECT_TRUE(InFurniture({-0.5f, 0.0f, 0.2f}, low, high));
    // Lying on its top, a centimeter over it and a centimeter sunk into it.
    EXPECT_FALSE(InFurniture({0.1f, 1.22f, 0.0f}, low, high));
    EXPECT_FALSE(InFurniture({0.1f, 1.20f, 0.0f}, low, high));
    // Beside it, before it and under the floor.
    EXPECT_FALSE(InFurniture({0.7f, 0.6f, 0.0f}, low, high));
    EXPECT_FALSE(InFurniture({0.1f, 0.6f, 0.4f}, low, high));
    EXPECT_FALSE(InFurniture({0.1f, -0.1f, 0.0f}, low, high));
}

} // namespace

TEST(UseTest, AHandGoesToWhatIsTouchedOnly) {
    EXPECT_TRUE(game::IsTouched(game::UseKind::Take));
    EXPECT_TRUE(game::IsTouched(game::UseKind::Open));
    EXPECT_TRUE(game::IsTouched(game::UseKind::SwitchOn));
    EXPECT_FALSE(game::IsTouched(game::UseKind::None));
    EXPECT_FALSE(game::IsTouched(game::UseKind::Examine));
    EXPECT_FALSE(game::IsTouched(game::UseKind::Lift));
}

TEST(UseTest, TheHandleLookedAtIsTheOneNearestTheMiddle) {
    const std::vector<glm::vec3> handles{{-0.4f, 1.0f, -1.0f}, {0.4f, 1.0f, -1.0f}, {0.4f, 0.4f, -1.0f}};
    const glm::vec3 eye(0.0f, 1.6f, 0.0f);
    for (std::size_t index = 0; index < handles.size(); ++index) {
        EXPECT_EQ(game::LookedAt(handles, eye, glm::normalize(handles[index] - eye)), index);
    }
    EXPECT_FALSE(game::LookedAt({}, eye, glm::vec3(0.0f, 0.0f, -1.0f)).has_value());
}
