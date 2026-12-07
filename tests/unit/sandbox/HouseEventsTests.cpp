// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <map>
#include <optional>
#include <string>
#include <string_view>

#include "HouseEvents.hpp"

namespace sandbox {
namespace {

std::optional<HouseEvent> Read(const std::map<std::string, std::string, std::less<>>& values) {
    return ReadHouseEvent("House test", [&values](std::string_view key) -> std::string_view {
        const auto found = values.find(key);
        return found == values.end() ? std::string_view{} : std::string_view(found->second);
    });
}

TEST(HouseEvents, ReadFromTheLevelsTags) {
    const std::optional<HouseEvent> event = Read({{"event", "sound"},
                                                  {"needs", "hostile"},
                                                  {"weight", "0.5"},
                                                  {"cooldown", "900"},
                                                  {"peak", "true"},
                                                  {"startle", "0.4"},
                                                  {"place", "behind"},
                                                  {"rooms", "kitchen, pantry"},
                                                  {"clip", "Manor/Sounds/House/whisper.wav"}});
    ASSERT_TRUE(event.has_value());
    EXPECT_EQ(event->id, "House test");
    EXPECT_EQ(event->act, HouseAct::Sound);
    EXPECT_EQ(event->needs, game::HouseMood::Hostile);
    EXPECT_FLOAT_EQ(event->weight, 0.5f);
    EXPECT_FLOAT_EQ(event->cooldown, 900.0f);
    EXPECT_TRUE(event->peak);
    EXPECT_FALSE(event->once);
    EXPECT_FLOAT_EQ(event->startle, 0.4f);
    EXPECT_EQ(event->place, HousePlace::Behind);
    EXPECT_EQ(event->rooms, (std::vector<std::string>{"kitchen", "pantry"}));
    EXPECT_EQ(event->clip, "Manor/Sounds/House/whisper.wav");
}

TEST(HouseEvents, UnknownActsAreNotEventsAndSwapsHappenOnce) {
    EXPECT_FALSE(Read({{"event", "dance"}}).has_value());
    EXPECT_FALSE(Read({}).has_value());
    const std::optional<HouseEvent> swap = Read({{"event", "swap"}, {"target", "Chair"}, {"show", "Chair turned"}});
    ASSERT_TRUE(swap.has_value());
    EXPECT_TRUE(swap->once);
    EXPECT_TRUE(swap->unseen);
    // What is not given keeps its default, and a bad number too.
    const std::optional<HouseEvent> door = Read({{"event", "door"}, {"weight", "many"}});
    ASSERT_TRUE(door.has_value());
    EXPECT_EQ(door->needs, game::HouseMood::Watching);
    EXPECT_FLOAT_EQ(door->weight, 1.0f);
}

TEST(HouseEvents, TargetsNameOneOrAllThatStartSo) {
    EXPECT_TRUE(NameMatches("Door Kitchen - Pantry", "Door Kitchen - Pantry"));
    EXPECT_FALSE(NameMatches("Door Kitchen", "Door Kitchen - Pantry"));
    EXPECT_TRUE(NameMatches("Door *", "Door Kitchen - Pantry"));
    EXPECT_FALSE(NameMatches("Door *", "Doorway"));
    EXPECT_TRUE(NameMatches("*", "anything"));
}

TEST(HouseEvents, SoundsAboveBehindAndNearAreWhereSheDoesNotLook) {
    const glm::vec3 eye{1.0f, 1.6f, 2.0f};
    const glm::vec3 look{0.0f, 0.0f, -1.0f};
    const glm::vec3 above = PlaceOfSound(HousePlace::Above, eye, look, 0.2f);
    EXPECT_NEAR(above.y - eye.y, 3.0f, 1e-4f);
    const glm::vec3 behind = PlaceOfSound(HousePlace::Behind, eye, look, 0.8f);
    EXPECT_GT(behind.z, eye.z + 1.5f);
    EXPECT_NEAR(behind.y, eye.y, 1e-4f);
    // Near is five meters away, out of the way she looks, on the side the turn picks.
    const glm::vec3 left = PlaceOfSound(HousePlace::Near, eye, look, 0.2f);
    const glm::vec3 right = PlaceOfSound(HousePlace::Near, eye, look, 0.8f);
    EXPECT_NEAR(glm::distance(left, eye), 5.0f, 1e-3f);
    EXPECT_LT(glm::dot(glm::normalize(left - eye), look), 0.0f);
    EXPECT_LT((left.x - eye.x) * (right.x - eye.x), 0.0f);
}

TEST(HouseEvents, TheHouseBreathesInThenOutThenIsStill) {
    EXPECT_NEAR(BreathOf(0.0f), 0.0f, 1e-5f);
    EXPECT_NEAR(BreathOf(0.4f), 1.0f, 1e-5f);
    EXPECT_GT(BreathOf(0.2f), 0.4f);
    EXPECT_LT(BreathOf(0.6f), BreathOf(0.5f));
    EXPECT_NEAR(BreathOf(0.8f), 0.0f, 1e-5f);
    EXPECT_FLOAT_EQ(BreathOf(0.9f), 0.0f);
    EXPECT_NEAR(BreathOf(1.4f), BreathOf(0.4f), 1e-5f);
}

} // namespace
} // namespace sandbox
