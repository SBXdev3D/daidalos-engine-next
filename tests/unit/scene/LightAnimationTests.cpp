// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Level.hpp>
#include <daidalos/scene/LightAnimation.hpp>
#include <daidalos/scene/Systems.hpp>

#include <gtest/gtest.h>

#include <algorithm>

using namespace daidalos;
using scene::LightAnimation;
using scene::LightPattern;

namespace {

struct Range {
    float low = 1.0f;
    float high = 0.0f;
    float mean = 0.0f;
};

// The factors of ten seconds of a pattern, 100 a second.
Range Sample(const LightAnimation& animation, std::uint32_t seed = 7) {
    Range range;
    constexpr int kSamples = 1000;
    for (int step = 0; step < kSamples; ++step) {
        const float factor = scene::LightFactor(animation, step * 0.01, seed);
        range.low = std::min(range.low, factor);
        range.high = std::max(range.high, factor);
        range.mean += factor / kSamples;
    }
    return range;
}

TEST(LightAnimation, SteadyIsAlwaysFull) {
    const Range range = Sample({});
    EXPECT_FLOAT_EQ(range.low, 1.0f);
    EXPECT_FLOAT_EQ(range.high, 1.0f);
}

TEST(LightAnimation, EachPatternKeepsToItsCharacter) {
    const Range flicker = Sample({.pattern = LightPattern::Flicker});
    EXPECT_GT(flicker.low, 0.6f) << "A flame never goes out";
    EXPECT_LT(flicker.high - flicker.low, 0.4f);
    EXPECT_GT(flicker.high - flicker.low, 0.05f) << "But it moves";

    const Range buzz = Sample({.pattern = LightPattern::Buzz});
    EXPECT_GT(buzz.mean, 0.85f) << "A tired tube is mostly on";
    EXPECT_LT(buzz.low, 0.3f) << "With dropouts";

    const Range failing = Sample({.pattern = LightPattern::Failing, .rate = 1.0f}, 3);
    EXPECT_LT(failing.mean, 0.7f) << "A dying light is often dark";
    EXPECT_LT(failing.low, 0.06f);
    EXPECT_GT(failing.high, 0.8f);

    const Range strobe = Sample({.pattern = LightPattern::Strobe, .rate = 2.0f});
    EXPECT_FLOAT_EQ(strobe.low, 0.0f);
    EXPECT_FLOAT_EQ(strobe.high, 1.0f);
    EXPECT_NEAR(strobe.mean, 0.12f, 0.05f);

    const Range pulse = Sample({.pattern = LightPattern::Pulse});
    EXPECT_NEAR(pulse.mean, 0.5f, 0.05f);
}

TEST(LightAnimation, DepthScalesTheChange) {
    const Range shallow = Sample({.pattern = LightPattern::Strobe, .depth = 0.25f});
    EXPECT_FLOAT_EQ(shallow.low, 0.75f);
    const Range none = Sample({.pattern = LightPattern::Failing, .depth = 0.0f});
    EXPECT_FLOAT_EQ(none.low, 1.0f);
}

TEST(LightAnimation, SeedsSetLightsApartAndTheSameSeedRepeats) {
    const LightAnimation candle{.pattern = LightPattern::Flicker};
    EXPECT_EQ(scene::LightFactor(candle, 1.234, 5), scene::LightFactor(candle, 1.234, 5));
    bool differ = false;
    for (int step = 0; step < 50; ++step) {
        differ |= scene::LightFactor(candle, step * 0.1, 5) != scene::LightFactor(candle, step * 0.1, 6);
    }
    EXPECT_TRUE(differ);
}

TEST(LightAnimation, NamesGoBothWays) {
    for (const LightPattern pattern : {LightPattern::Steady, LightPattern::Flicker, LightPattern::Buzz,
                                       LightPattern::Failing, LightPattern::Strobe, LightPattern::Pulse}) {
        LightPattern read = LightPattern::Steady;
        ASSERT_TRUE(scene::LightPatternOf(scene::LightPatternName(pattern), read));
        EXPECT_EQ(read, pattern);
    }
    LightPattern read = LightPattern::Steady;
    EXPECT_FALSE(scene::LightPatternOf("disco", read));
}

TEST(PowerCircuits, ACutGoesDarkAndAReturnBlinksOn) {
    scene::PowerCircuits circuits;
    EXPECT_FLOAT_EQ(circuits.Factor("hall", 10.0), 1.0f) << "A circuit no one switched is on";
    circuits.Set("hall", false, 10.0);
    EXPECT_FALSE(circuits.IsOn("hall"));
    EXPECT_GT(circuits.Factor("hall", 10.05), 0.0f) << "It sags first";
    EXPECT_FLOAT_EQ(circuits.Factor("hall", 10.01 + scene::PowerCircuits::kCutSeconds), 0.0f);
    EXPECT_FLOAT_EQ(circuits.Factor("hall", 20.0), 0.0f);
    circuits.Set("hall", true, 30.0);
    EXPECT_FLOAT_EQ(circuits.Factor("hall", 30.05), 0.0f) << "Starting, a tube is dark";
    EXPECT_FLOAT_EQ(circuits.Factor("hall", 30.0 + scene::PowerCircuits::kStartSeconds), 1.0f);
    EXPECT_FLOAT_EQ(circuits.Factor("cellar", 30.5), 1.0f) << "Other circuits keep their power";
}

TEST(AnimateLights, DrivesTheLightAndItsLampsGlow) {
    ecs::World world;
    const ecs::Entity lamp = world.Create();
    world.Add<scene::ModelInstance>(lamp);
    const ecs::Entity bulb = world.Create();
    ASSERT_TRUE(world.SetParent(bulb, lamp).has_value());
    world.Add<scene::Light>(bulb, scene::Light{.animation = {.pattern = LightPattern::Strobe, .circuit = "hall"}});
    const ecs::Entity steady = world.Create();
    world.Add<scene::Light>(steady);

    scene::PowerCircuits circuits;
    scene::AnimateLights(world, 0.0, circuits);
    const float factor = scene::LightFactor({.pattern = LightPattern::Strobe}, 0.0, bulb.Index() * 2654435761U);
    ASSERT_NE(world.TryGet<scene::LightState>(bulb), nullptr);
    EXPECT_FLOAT_EQ(world.Get<scene::LightState>(bulb).factor, factor);
    ASSERT_NE(world.TryGet<scene::EmissiveScale>(lamp), nullptr) << "The lamp it hangs from glows with it";
    EXPECT_FLOAT_EQ(world.Get<scene::EmissiveScale>(lamp).value, factor);
    EXPECT_EQ(world.TryGet<scene::LightState>(steady), nullptr) << "A steady light costs nothing";

    circuits.Set("hall", false, 0.0);
    scene::AnimateLights(world, 5.0, circuits);
    EXPECT_FLOAT_EQ(world.Get<scene::LightState>(bulb).factor, 0.0f);
    EXPECT_FLOAT_EQ(world.Get<scene::EmissiveScale>(lamp).value, 0.0f);
}

} // namespace

TEST(ExtractScene, AnEntitysRayVisibilityReachesTheMeshesUnderIt) {
    ecs::World world;
    const ecs::Entity figure = world.Create();
    world.Add<ecs::LocalTransform>(figure);
    world.Add<scene::RayVisibility>(figure, scene::RayVisibility{.camera = false, .indirect = false, .wearer = true});
    const ecs::Entity body = world.Create();
    world.Add<ecs::LocalTransform>(body);
    world.Add<scene::MeshRenderer>(body);
    ASSERT_TRUE(world.SetParent(body, figure).has_value());
    const ecs::Entity wall = world.Create();
    world.Add<ecs::LocalTransform>(wall);
    world.Add<scene::MeshRenderer>(wall);
    ecs::PropagateTransforms(world);

    renderer::SceneView view;
    scene::ExtractScene(world, view);
    ASSERT_EQ(view.draws.size(), 2U);
    int hidden = 0;
    for (const renderer::DrawItem& draw : view.draws) {
        if (!draw.seenByCamera) {
            ++hidden;
            EXPECT_FALSE(draw.seenByIndirect);
            EXPECT_TRUE(draw.wearer);
            EXPECT_TRUE(draw.seenInReflections);
            EXPECT_TRUE(draw.castsShadows);
        }
    }
    EXPECT_EQ(hidden, 1) << "Only the figure's body is hidden from the camera";
}

// ADR-0244: the plain shape that casts a figure's shadow shows nowhere else, and is hidden with the figure.
TEST(ExtractScene, WhatOnlyCastsAShadowShowsInShadowsAlone) {
    ecs::World world;
    const ecs::Entity figure = world.Create();
    world.Add<ecs::LocalTransform>(figure);
    const ecs::Entity plain = world.Create();
    world.Add<ecs::LocalTransform>(plain);
    world.Add<scene::MeshRenderer>(plain, scene::MeshRenderer{.shadowOnly = true});
    ASSERT_TRUE(world.SetParent(plain, figure).has_value());
    ecs::PropagateTransforms(world);
    const auto drawn = [&] {
        renderer::SceneView view;
        scene::ExtractScene(world, view);
        EXPECT_EQ(view.draws.size(), 1U);
        return view.draws.front();
    };
    const auto shown = drawn();
    EXPECT_TRUE(shown.castsShadows);
    EXPECT_FALSE(shown.seenByCamera);
    EXPECT_FALSE(shown.seenInReflections);
    EXPECT_FALSE(shown.seenByIndirect);
    world.Add<scene::RayVisibility>(figure, scene::RayVisibility{.camera = true, .shadows = false});
    const auto hidden = drawn();
    EXPECT_FALSE(hidden.castsShadows);
    EXPECT_FALSE(hidden.seenByCamera);
}

TEST(PowerCircuits, WithoutItsSupplyACircuitIsOutHoweverItsSwitchStands) {
    scene::PowerCircuits circuits;
    EXPECT_TRUE(circuits.IsSupplied("kitchen"));
    circuits.Supply("kitchen", false, 10.0);
    EXPECT_FALSE(circuits.IsOn("kitchen"));
    EXPECT_TRUE(circuits.IsSwitchedOn("kitchen"));
    EXPECT_FLOAT_EQ(circuits.Factor("kitchen", 11.0), 0.0f);
    // Its switch moved in the dark lights nothing, and is remembered.
    circuits.Set("kitchen", false, 20.0);
    circuits.Set("kitchen", true, 21.0);
    EXPECT_FALSE(circuits.IsOn("kitchen"));
    EXPECT_FLOAT_EQ(circuits.Factor("kitchen", 21.0 + scene::PowerCircuits::kStartSeconds), 0.0f);
    // Fed again, it blinks on from then.
    circuits.Supply("kitchen", true, 30.0);
    EXPECT_TRUE(circuits.IsOn("kitchen"));
    EXPECT_FLOAT_EQ(circuits.Factor("kitchen", 30.0 + scene::PowerCircuits::kStartSeconds), 1.0f);
    // One switched off stays out as its supply comes back.
    circuits.Supply("hall", false, 0.0);
    circuits.Set("hall", false, 1.0);
    circuits.Supply("hall", true, 2.0);
    EXPECT_FALSE(circuits.IsOn("hall"));
}

TEST(PowerCircuits, ACircuitThatFaltersDipsThenIsSteadyAgain) {
    scene::PowerCircuits circuits;
    circuits.Falter("corridor", 10.0, 4.0);
    EXPECT_FLOAT_EQ(circuits.Factor("corridor", 9.9), 1.0f);
    EXPECT_TRUE(circuits.IsFaltering("corridor", 11.0));
    EXPECT_TRUE(circuits.IsOn("corridor")) << "Its switch has not moved";
    float darkest = 1.0f;
    float brightest = 0.0f;
    for (int step = 0; step < 220; ++step) {
        const float factor = circuits.Factor("corridor", 10.0 + (step / 60.0));
        EXPECT_GE(factor, 0.0f);
        EXPECT_LE(factor, 1.0f);
        darkest = std::min(darkest, factor);
        brightest = std::max(brightest, factor);
    }
    EXPECT_LT(darkest, 0.15f);
    EXPECT_GT(brightest, 0.8f);
    EXPECT_FALSE(circuits.IsFaltering("corridor", 14.0));
    EXPECT_FLOAT_EQ(circuits.Factor("corridor", 14.0), 1.0f);
    // Cut while it falters, it is dark.
    circuits.Falter("corridor", 20.0, 4.0);
    circuits.Set("corridor", false, 21.0);
    EXPECT_FLOAT_EQ(circuits.Factor("corridor", 22.0), 0.0f);
}

TEST(AnimateLights, AGutteringFlameLosesSomeLightThenIsWholeAgain) {
    ecs::World world;
    const ecs::Entity candle = world.Create();
    world.Add<scene::Light>(candle);
    world.Add<scene::LightFalter>(candle, scene::LightFalter{.from = 5.0, .duration = 2.0, .depth = 0.5f});
    const scene::PowerCircuits circuits;
    float darkest = 1.0f;
    for (int step = 0; step < 115; ++step) {
        scene::AnimateLights(world, 5.0 + (step / 60.0), circuits);
        darkest = std::min(darkest, world.Get<scene::LightState>(candle).factor);
    }
    EXPECT_LT(darkest, 0.7f);
    EXPECT_GE(darkest, 0.5f);
    scene::AnimateLights(world, 7.1, circuits);
    scene::AnimateLights(world, 7.2, circuits);
    EXPECT_FALSE(world.Has<scene::LightFalter>(candle));
    EXPECT_FLOAT_EQ(world.Get<scene::LightState>(candle).factor, 1.0f);
}

TEST(DecalFlows, OnlyADecalThatIsEnabledFlows) {
    ecs::World world;
    const ecs::Entity blood = world.Create();
    world.Add<scene::Decal>(blood, scene::Decal{.flow = "flow.png", .enabled = false});
    world.Add<scene::DecalFlow>(blood);
    scene::AdvanceDecalFlows(world, 1.0f);
    EXPECT_FLOAT_EQ(world.Get<scene::DecalFlow>(blood).seconds, 0.0f);
    world.Get<scene::Decal>(blood).enabled = true;
    scene::AdvanceDecalFlows(world, 1.0f);
    scene::AdvanceDecalFlows(world, 0.5f);
    EXPECT_FLOAT_EQ(world.Get<scene::DecalFlow>(blood).seconds, 1.5f);
}
