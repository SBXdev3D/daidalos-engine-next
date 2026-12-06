// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/House.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/mat4x4.hpp>
#include <glm/trigonometric.hpp>
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <optional>

using game::FearCauses;
using game::HouseEventChoice;
using game::HouseInput;
using game::HouseMind;
using game::HouseMood;

namespace {

// Runs the mind for some seconds, a tenth at a time.
void RunFor(HouseMind& mind, HouseInput input, float seconds) {
    input.seconds = 0.1f;
    for (float time = 0.0f; time < seconds; time += 0.1f) {
        mind.Update(input);
    }
}

float FearAfter(float fear, const FearCauses& causes, float seconds) {
    for (float time = 0.0f; time < seconds; time += 0.1f) {
        fear = game::NextFear(fear, causes, 0.1f);
    }
    return fear;
}

TEST(HouseFear, TheDeadCloseByFrightenFastAndTheFearLingers) {
    const float afraid = FearAfter(0.0f, {.threat = 0.9f}, 2.0f);
    EXPECT_NEAR(afraid, 0.9f, 0.01f) << "Two seconds of the dead close by";
    const float later = FearAfter(afraid, {}, 5.0f);
    EXPECT_GT(later, 0.7f) << "Five seconds after, it has not gone";
    EXPECT_LT(later, afraid);
}

TEST(HouseFear, TheDarkFrightensLessWithAFlashlight) {
    const float dark = FearAfter(0.0f, {.darkness = 1.0f}, 3.0f);
    const float lit = FearAfter(0.0f, {.darkness = 1.0f, .flashlightOn = true}, 3.0f);
    EXPECT_GT(dark, lit);
    EXPECT_GT(lit, 0.0f);
    EXPECT_LT(dark, 0.5f) << "The dark alone never reaches what the dead do";
}

TEST(HouseFear, AStartleAddsAtOnceAndASafeRoomCalms) {
    EXPECT_NEAR(game::NextFear(0.1f, {.startle = 0.3f}, 0.0f), 0.4f, 1e-5f);
    const float sheltered = FearAfter(0.8f, {.sheltered = true}, 3.0f);
    EXPECT_LT(sheltered, 0.1f);
    EXPECT_EQ(game::NextFear(0.8f, {.dead = true}, 0.1f), 0.0f);
}

TEST(HouseMind, ItSleepsUntilItHasWoken) {
    HouseMind mind;
    RunFor(mind, {.progress = 1.0f}, 300.0f);
    EXPECT_EQ(mind.Mood(), HouseMood::Dormant);
    EXPECT_FALSE(mind.MayAct(HouseMood::Watching));
    EXPECT_EQ(mind.Clock(), 0.0f);
}

TEST(HouseMind, ItWatchesThenWakesAsSheGoesFurther) {
    HouseMind mind;
    RunFor(mind, {.progress = 0.05f, .woken = true}, 30.0f);
    EXPECT_EQ(mind.Mood(), HouseMood::Watching);
    EXPECT_TRUE(mind.MayAct(HouseMood::Watching));
    // Early in the house, it does not wake however long she waits.
    RunFor(mind, {.progress = 0.05f, .woken = true}, 300.0f);
    EXPECT_EQ(mind.Mood(), HouseMood::Watching);
    RunFor(mind, {.progress = 0.3f, .woken = true}, 1.0f);
    EXPECT_EQ(mind.Mood(), HouseMood::Awake);
    RunFor(mind, {.progress = 0.6f, .woken = true}, 1.0f);
    EXPECT_EQ(mind.Mood(), HouseMood::Hostile);
}

TEST(HouseMind, AnActSpendsTheMenaceAndRests) {
    HouseMind mind;
    RunFor(mind, {.progress = 0.6f, .woken = true}, 300.0f);
    ASSERT_EQ(mind.Mood(), HouseMood::Hostile);
    mind.Acted(0.4f, false);
    EXPECT_FALSE(mind.MayAct(HouseMood::Watching)) << "Resting";
    EXPECT_GT(mind.Rest(), 0.0f);
    RunFor(mind, {.progress = 0.6f, .woken = true}, 21.0f);
    EXPECT_TRUE(mind.MayAct(HouseMood::Watching)) << "Rested";
    mind.Acted(0.1f, true);
    RunFor(mind, {.progress = 0.6f, .woken = true}, 21.0f);
    EXPECT_FALSE(mind.MayAct(HouseMood::Watching)) << "A peak rests it longer";
}

TEST(HouseMind, ItHoldsBackWhenSheIsAfraidOrSafe) {
    HouseMind mind;
    RunFor(mind, {.progress = 0.6f, .woken = true}, 300.0f);
    RunFor(mind, {.progress = 0.6f, .fear = 0.9f, .woken = true}, 0.1f);
    EXPECT_FALSE(mind.MayAct(HouseMood::Watching)) << "The dead are doing its work";
    EXPECT_GT(mind.Rest(), 60.0f) << "Her fear at its height rests it as a peak does";

    HouseMind other;
    RunFor(other, {.progress = 0.6f, .woken = true}, 300.0f);
    RunFor(other, {.progress = 0.6f, .sheltered = true, .woken = true}, 0.1f);
    EXPECT_FALSE(other.MayAct(HouseMood::Watching)) << "Safe rooms stay safe";
}

TEST(HouseMind, ACalmLoudPlayerDrawsItSooner) {
    HouseMind calm;
    HouseMind afraid;
    RunFor(calm, {.progress = 0.3f, .fear = 0.0f, .noise = 1.0f, .woken = true}, 20.0f);
    RunFor(afraid, {.progress = 0.3f, .fear = 0.6f, .noise = 0.0f, .woken = true}, 20.0f);
    EXPECT_GT(calm.Menace(), afraid.Menace());
}

TEST(HouseEvents, OnlyThoseReadyAreChosenByWeight) {
    std::array<HouseEventChoice, 4> events{{
        {.needs = HouseMood::Watching, .weight = 1.0f},
        {.needs = HouseMood::Hostile, .weight = 5.0f},
        {.needs = HouseMood::Watching, .weight = 3.0f, .possible = false},
        {.needs = HouseMood::Awake, .weight = 3.0f},
    }};
    // Awake: the hostile one and the impossible one are out; the first has 1 of 4, the last 3 of 4.
    EXPECT_EQ(game::ChooseEvent(events, HouseMood::Awake, 0.0f, 0.1f), 0U);
    EXPECT_EQ(game::ChooseEvent(events, HouseMood::Awake, 0.0f, 0.5f), 3U);
    EXPECT_EQ(game::ChooseEvent(events, HouseMood::Awake, 0.0f, 1.0f), 3U);
    EXPECT_FALSE(game::ChooseEvent(events, HouseMood::Dormant, 0.0f, 0.5f).has_value());
}

TEST(HouseEvents, ACooldownAndOnceAreKept) {
    std::array<HouseEventChoice, 2> events{{
        {.needs = HouseMood::Watching, .cooldown = 60.0f, .last = 100.0f},
        {.needs = HouseMood::Watching, .last = 10.0f, .once = true},
    }};
    EXPECT_FALSE(game::ChooseEvent(events, HouseMood::Hostile, 150.0f, 0.5f).has_value());
    EXPECT_EQ(game::ChooseEvent(events, HouseMood::Hostile, 160.0f, 0.5f), 0U);
}

TEST(HouseView, WhatIsAheadIsSeenAndWhatIsBehindOrAsideIsNot) {
    glm::mat4 camera(1.0f);
    camera[3] = glm::vec4(0.0f, 1.6f, 0.0f, 1.0f);
    const float fov = glm::radians(60.0f);
    EXPECT_TRUE(game::InView(camera, fov, 16.0f / 9.0f, {0.0f, 1.6f, -5.0f}, 0.2f, 0.0f));
    EXPECT_FALSE(game::InView(camera, fov, 16.0f / 9.0f, {0.0f, 1.6f, 5.0f}, 0.2f, 0.0f));
    // Ninety degrees to the right: outside a 16:9 view of 60 degrees up, about 91 across.
    EXPECT_FALSE(game::InView(camera, fov, 16.0f / 9.0f, {5.0f, 1.6f, 0.0f}, 0.2f, 0.0f));
    // 40 degrees to the right: inside it, and outside a 4:3 one, but inside again with a margin.
    const glm::vec3 aside{5.0f * std::sin(glm::radians(40.0f)), 1.6f, -5.0f * std::cos(glm::radians(40.0f))};
    EXPECT_TRUE(game::InView(camera, fov, 16.0f / 9.0f, aside, 0.0f, 0.0f));
    EXPECT_FALSE(game::InView(camera, fov, 1.0f, aside, 0.0f, 0.0f));
    EXPECT_TRUE(game::InView(camera, fov, 1.0f, aside, 0.0f, glm::radians(15.0f)));
    // Something big enough beside the camera reaches into the view.
    EXPECT_TRUE(game::InView(camera, fov, 1.0f, {1.0f, 1.6f, 0.0f}, 1.5f, 0.0f));
}

TEST(HouseView, TheCamerasTurnIsFollowed) {
    // Turned a quarter to the left, it looks along -X.
    const glm::mat4 camera = glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    EXPECT_TRUE(game::InView(camera, glm::radians(60.0f), 1.5f, {-4.0f, 0.0f, 0.0f}, 0.1f, 0.0f));
    EXPECT_FALSE(game::InView(camera, glm::radians(60.0f), 1.5f, {0.0f, 0.0f, -4.0f}, 0.1f, 0.0f));
}

} // namespace
