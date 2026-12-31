// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/Body.hpp>
#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>

namespace {

constexpr float kFrame = 1.0f / 60.0f;

struct Heard {
    game::BodySigns last;
    int gasps = 0;
    int outs = 0;
    int beats = 0;
    int after = 0;
    float shaken = 0.0f;
};

Heard Live(game::Body& body, const game::BodyCauses& causes, float seconds) {
    Heard heard;
    for (float time = 0.0f; time < seconds; time += kFrame) {
        heard.last = body.Update(causes, kFrame);
        heard.gasps += heard.last.gasps ? 1 : 0;
        heard.outs += heard.last.breathesOut ? 1 : 0;
        heard.beats += heard.last.beats ? 1 : 0;
        heard.after += heard.last.beatsAfter ? 1 : 0;
        heard.shaken = std::max(heard.shaken, glm::length(heard.last.tremble));
    }
    return heard;
}

float Breath(const Heard& heard, game::BreathKind kind) {
    return heard.last.breaths[static_cast<std::size_t>(kind)];
}

} // namespace

TEST(BodyTest, CalmSheIsNotHeard) {
    game::Body body;
    const Heard heard = Live(body, {.fear = 0.05f}, 10.0f);
    for (const float breath : heard.last.breaths) {
        EXPECT_LT(breath, 0.01f);
    }
    EXPECT_EQ(heard.beats, 0);
    EXPECT_FLOAT_EQ(heard.shaken, 0.0f);
}

TEST(BodyTest, HerBreathGoesFromOneToTheNextAsHerFearRises) {
    game::Body body;
    const Heard uneasy = Live(body, {.fear = 0.45f}, 8.0f);
    EXPECT_GT(Breath(uneasy, game::BreathKind::Uneasy), 0.9f);
    EXPECT_LT(Breath(uneasy, game::BreathKind::Afraid), 0.05f);
    const Heard afraid = Live(body, {.fear = 0.9f}, 8.0f);
    EXPECT_LT(Breath(afraid, game::BreathKind::Uneasy), 0.05f);
    EXPECT_GT(Breath(afraid, game::BreathKind::Afraid), 0.9f);
}

TEST(BodyTest, InDangerThePainIsHeardOverTheFearAndTheRunOverBoth) {
    game::Body body;
    const Heard hurt = Live(body, {.fear = 0.9f, .hurt = 0.9f}, 8.0f);
    EXPECT_GT(Breath(hurt, game::BreathKind::Hurt), 0.85f);
    EXPECT_LT(Breath(hurt, game::BreathKind::Afraid), 0.15f);
    const Heard winded = Live(body, {.fear = 0.9f, .winded = 1.0f, .hurt = 0.9f}, 8.0f);
    EXPECT_GT(Breath(winded, game::BreathKind::Winded), 0.99f);
    EXPECT_LT(Breath(winded, game::BreathKind::Hurt), 0.05f);
}

TEST(BodyTest, CrouchedByOneOfTheDeadSheHoldsHerBreathAndLetsItGoAfter) {
    game::Body body;
    Live(body, {.fear = 0.9f}, 5.0f);
    const Heard held = Live(body, {.fear = 0.9f, .nearest = 3.0f, .crouching = true}, 4.0f);
    EXPECT_TRUE(body.HoldsBreath());
    EXPECT_LT(Breath(held, game::BreathKind::Afraid), 0.01f);
    EXPECT_EQ(held.outs, 0);
    const Heard after = Live(body, {.fear = 0.9f, .nearest = 12.0f, .crouching = true}, 4.0f);
    EXPECT_FALSE(body.HoldsBreath());
    EXPECT_EQ(after.outs, 1);
    EXPECT_GT(Breath(after, game::BreathKind::Afraid), 0.8f);
}

TEST(BodyTest, SheCannotHoldItForEver) {
    game::Body body;
    const Heard heard = Live(body, {.fear = 0.6f, .nearest = 3.0f, .crouching = true}, 16.0f);
    EXPECT_FALSE(body.HoldsBreath());
    EXPECT_EQ(heard.outs, 1);
}

TEST(BodyTest, StandingFoundOrOutOfBreathSheDoesNotHoldIt) {
    game::Body body;
    Live(body, {.nearest = 3.0f}, 1.0f);
    EXPECT_FALSE(body.HoldsBreath());
    Live(body, {.nearest = 3.0f, .hunted = true, .crouching = true}, 1.0f);
    EXPECT_FALSE(body.HoldsBreath());
    Live(body, {.winded = 0.8f, .nearest = 3.0f, .crouching = true}, 1.0f);
    EXPECT_FALSE(body.HoldsBreath());
}

TEST(BodyTest, SheGaspsAtWhatStartlesHerButNotEachTime) {
    game::Body body;
    EXPECT_TRUE(body.Update({.startle = 0.2f}, kFrame).gasps);
    EXPECT_EQ(Live(body, {.startle = 0.2f}, 5.0f).gasps, 0);
    EXPECT_EQ(Live(body, {.startle = 0.2f}, 6.0f).gasps, 1);
    game::Body small;
    EXPECT_FALSE(small.Update({.startle = 0.02f}, kFrame).gasps);
}

TEST(BodyTest, HerHeartBeatsFasterAsSheIsMoreAfraidEachBeatWithTheOneAfterIt) {
    game::Body body;
    Live(body, {.fear = 0.7f}, 8.0f);
    const Heard some = Live(body, {.fear = 0.7f}, 30.0f);
    Live(body, {.fear = 1.0f}, 8.0f);
    const Heard most = Live(body, {.fear = 1.0f}, 30.0f);
    EXPECT_GT(some.beats, 35);
    EXPECT_GT(most.beats, some.beats + 10);
    EXPECT_LE(most.beats, 70);
    EXPECT_NEAR(some.beats, some.after, 1);
    EXPECT_NEAR(most.beats, most.after, 1);
}

TEST(BodyTest, HerHandTremblesALittleWhenSheIsAfraid) {
    game::Body body;
    const Heard heard = Live(body, {.fear = 1.0f}, 8.0f);
    EXPECT_GT(heard.shaken, 0.002f);
    EXPECT_LT(heard.shaken, 0.009f) << "half a degree at most";
}

TEST(BodyTest, InASafeRoomItGoesAndDeadItIsAtOnceSilent) {
    game::Body body;
    Live(body, {.fear = 1.0f}, 8.0f);
    const Heard sheltered = Live(body, {.fear = 0.5f, .sheltered = true}, 15.0f);
    EXPECT_LT(Breath(sheltered, game::BreathKind::Afraid), 0.01f);
    Live(body, {.fear = 1.0f}, 8.0f);
    const game::BodySigns dead = body.Update({.fear = 1.0f, .dead = true}, kFrame);
    EXPECT_FLOAT_EQ(dead.heart, 0.0f);
    for (const float breath : dead.breaths) {
        EXPECT_FLOAT_EQ(breath, 0.0f);
    }
}
