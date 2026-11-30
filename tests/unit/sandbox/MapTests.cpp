// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <gtest/gtest.h>

#include <array>
#include <vector>

#include "Map.hpp"

using sandbox::MapRoom;
using sandbox::RoomShade;

namespace {

// A hall two floors high with its landing, a kitchen beside it, a bedroom above the kitchen and a cellar below.
std::vector<MapRoom> House() {
    return {
        {.id = "hall", .floors = {0, 1}, .low = {0.0f, 0.0f, 0.0f}, .high = {10.0f, 8.0f, 10.0f}},
        {.id = "kitchen", .floors = {0}, .low = {10.0f, 0.0f, 0.0f}, .high = {20.0f, 3.6f, 10.0f}},
        {.id = "bedroom", .floors = {1}, .low = {10.0f, 4.0f, 0.0f}, .high = {20.0f, 7.4f, 10.0f}},
        {.id = "cellar", .floors = {-1}, .low = {0.0f, -4.5f, 0.0f}, .high = {20.0f, -1.3f, 30.0f}},
    };
}

} // namespace

TEST(MapTest, ARoomShowsByWhatThePlayerKnows) {
    EXPECT_EQ(sandbox::ShadeOf(false, false, true), RoomShade::Hidden);
    EXPECT_EQ(sandbox::ShadeOf(false, true, true), RoomShade::Unvisited);
    EXPECT_EQ(sandbox::ShadeOf(true, false, true), RoomShade::ItemsLeft);
    EXPECT_EQ(sandbox::ShadeOf(true, true, false), RoomShade::Cleared);
}

TEST(MapTest, ThePlayerIsInTheSmallestRoomAndOnItsFloor) {
    const std::vector<MapRoom> house = House();
    ASSERT_NE(sandbox::RoomAt(house, {15.0f, 1.0f, 5.0f}), nullptr);
    EXPECT_EQ(sandbox::RoomAt(house, {15.0f, 1.0f, 5.0f})->id, "kitchen");
    EXPECT_EQ(sandbox::RoomAt(house, {15.0f, 5.0f, 5.0f})->id, "bedroom");
    EXPECT_EQ(sandbox::RoomAt(house, {50.0f, 1.0f, 5.0f}), nullptr);
    // In the hall: on the ground floor at its floor, on the upper floor on its landing.
    EXPECT_EQ(sandbox::FloorAt(house, {5.0f, 0.1f, 5.0f}), 0);
    EXPECT_EQ(sandbox::FloorAt(house, {5.0f, 4.1f, 5.0f}), 1);
    EXPECT_EQ(sandbox::FloorAt(house, {5.0f, -4.0f, 5.0f}), -1);
    EXPECT_EQ(sandbox::Floors(house), (std::vector<int>{-1, 0, 1}));
}

TEST(MapTest, TheMapFitsItsAreaNorthUp) {
    const std::vector<MapRoom> house = House();
    const std::array<const MapRoom*, 2> ground{&house[0], &house[1]};
    // 20 m across and 10 m deep, into 400 by 400: 20 a metre, centred down.
    const sandbox::MapView view = sandbox::FitMap(ground, {100.0f, 100.0f}, {400.0f, 400.0f});
    EXPECT_FLOAT_EQ(view.scale, 20.0f);
    EXPECT_EQ(view.ToScreen(0.0f, 0.0f), glm::vec2(100.0f, 200.0f));
    EXPECT_EQ(view.ToScreen(20.0f, 10.0f), glm::vec2(500.0f, 400.0f));
}
