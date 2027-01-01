// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/Result.hpp>
#include <daidalos/resources/ModelData.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <set>
#include <string>
#include <utility>

#include "FirstPerson.hpp"
#include "HandReach.hpp"

namespace {

constexpr float kFrame = 1.0f / 60.0f;
constexpr float kWalk = 1.5f;
constexpr float kRun = 4.35f;

/// Frames of a view told the same thing, and what the last one gave.
manor::ViewOutput Hold(manor::ViewState& state, const manor::ViewInput& input, float seconds) {
    manor::ViewOutput out;
    for (float time = 0.0f; time < seconds; time += kFrame) {
        manor::ViewInput told = input;
        // What happens once happens on the first frame only.
        if (time > 0.0f) {
            told.landed = 0.0f;
            told.jumped = false;
            told.shot = false;
            told.hurt.reset();
        }
        out = manor::StepView(state, told, kFrame);
    }
    return out;
}

manor::ViewInput Standing() {
    return {};
}

manor::ViewInput Aiming() {
    manor::ViewInput input;
    input.aiming = true;
    return input;
}

} // namespace

TEST(FirstPersonTest, ASpringSettlesOnItsTargetWhateverTheFrameLasts) {
    for (const float frame : {1.0f / 240.0f, 1.0f / 60.0f, 1.0f / 20.0f, 0.1f}) {
        manor::Spring spring;
        for (float time = 0.0f; time < 3.0f; time += frame) {
            spring.Step(1.0f, 3.0f, 0.8f, frame);
            ASSERT_LT(std::abs(spring.value), 2.0f) << frame;
        }
        EXPECT_NEAR(spring.value, 1.0f, 1e-3f) << frame;
        EXPECT_NEAR(spring.velocity, 0.0f, 1e-2f) << frame;
    }
}

TEST(FirstPersonTest, ASpringThatRingsPassesItsTargetAndOneThatDoesNotStaysUnder) {
    manor::Spring ringing;
    manor::Spring straight;
    float most = 0.0f;
    for (int frame = 0; frame < 240; ++frame) {
        ringing.Step(1.0f, 3.0f, 0.4f, kFrame);
        straight.Step(1.0f, 3.0f, 1.0f, kFrame);
        most = std::max(most, ringing.value);
        EXPECT_LE(straight.value, 1.0005f);
    }
    EXPECT_GT(most, 1.1f);
}

TEST(FirstPersonTest, TheBodyWalksRunsAndJumpsAsAPersonDoes) {
    const sandbox::Movement movement = manor::FirstPersonMovement();
    EXPECT_NEAR(movement.walkSpeed, kWalk, 1e-4f);
    EXPECT_NEAR(movement.walkSpeed * movement.runFactor, kRun, 1e-3f);
    // A jump of about half a meter, under the earth's pull.
    const float height = (movement.jumpSpeed * movement.jumpSpeed) / (2.0f * movement.gravity);
    EXPECT_GT(height, 0.4f);
    EXPECT_LT(height, 0.6f);
    EXPECT_NEAR(movement.gravity, 9.81f, 1e-3f);
    // Its own landing is heard.
    EXPECT_GT(movement.jumpSpeed, movement.landingSpeed);
    // A run is reached in well under a second, and lost faster.
    EXPECT_GT(movement.acceleration, kRun);
    EXPECT_GT(movement.braking, movement.acceleration);
    EXPECT_LT(movement.airControl, 0.5f);
    EXPECT_TRUE(movement.runsForward);
}

TEST(FirstPersonTest, StepsLengthenWithThePaceAtAPersonsCadence) {
    EXPECT_GT(manor::StrideAt(kRun, false), manor::StrideAt(kWalk, false));
    EXPECT_LT(manor::StrideAt(kWalk, true), manor::StrideAt(kWalk, false));
    // About two steps a second at a walk, about three at a run.
    const float walking = kWalk / manor::StrideAt(kWalk, false);
    const float running = kRun / manor::StrideAt(kRun, false);
    EXPECT_GT(walking, 1.6f);
    EXPECT_LT(walking, 2.2f);
    EXPECT_GT(running, 2.6f);
    EXPECT_LT(running, 3.3f);
    // Standing still asks for no step of no length.
    EXPECT_GE(manor::StrideAt(0.0f, true), 0.4f);
}

TEST(FirstPersonTest, TheHeadIsLowestAsAFootLandsAndHighestBetweenTwo) {
    for (const float speed : {kWalk, kRun}) {
        const float landing = manor::HeadBob(3.0, speed, false, 0.0f).offset.y;
        const float between = manor::HeadBob(3.5, speed, false, 0.0f).offset.y;
        EXPECT_LT(landing, 0.0f);
        EXPECT_GT(between, 0.0f);
        for (double gait = 3.0; gait < 5.0; gait += 0.01) {
            const float height = manor::HeadBob(gait, speed, false, 0.0f).offset.y;
            EXPECT_GE(height, landing - 1e-5f) << gait;
            EXPECT_LE(height, between + 1e-5f) << gait;
        }
    }
}

TEST(FirstPersonTest, TheHeadSwaysOverOneFootThenTheOther) {
    const manor::Bob left = manor::HeadBob(4.5, kWalk, false, 0.0f);
    const manor::Bob right = manor::HeadBob(5.5, kWalk, false, 0.0f);
    EXPECT_GT(left.offset.x * right.offset.x, -1.0f);
    EXPECT_LT(left.offset.x * right.offset.x, 0.0f);
    EXPECT_NEAR(left.offset.x, -right.offset.x, 1e-5f);
    // It leans the way it sways: to the right, its top goes right, which is a roll under zero.
    EXPECT_LT(left.offset.x * left.roll, 0.0f);
    // And it is over neither as a foot lands.
    EXPECT_NEAR(manor::HeadBob(4.0, kWalk, false, 0.0f).offset.x, 0.0f, 1e-5f);
}

TEST(FirstPersonTest, ARunBouncesMoreThanAWalkAndStandingStillNotAtAll) {
    const auto travel = [](float speed, bool crouching) {
        float low = 0.0f;
        float high = 0.0f;
        for (double gait = 0.0; gait < 2.0; gait += 0.01) {
            const float height = manor::HeadBob(gait, speed, crouching, 0.0f).offset.y;
            low = std::min(low, height);
            high = std::max(high, height);
        }
        return high - low;
    };
    // Felt and not sickening: between two and three centimeters at a walk, about twice that at a run.
    EXPECT_GT(travel(kWalk, false), 0.02f);
    EXPECT_LT(travel(kWalk, false), 0.035f);
    EXPECT_GT(travel(kRun, false), 1.8f * travel(kWalk, false));
    EXPECT_LT(travel(kRun, false), 0.07f);
    EXPECT_LT(travel(kWalk, true), travel(kWalk, false));
    EXPECT_FLOAT_EQ(travel(0.0f, false), 0.0f);
    const manor::Bob still = manor::HeadBob(0.37, 0.0f, false, 0.0f);
    EXPECT_FLOAT_EQ(still.offset.x, 0.0f);
    EXPECT_FLOAT_EQ(still.pitch, 0.0f);
    EXPECT_FLOAT_EQ(still.roll, 0.0f);
}

TEST(FirstPersonTest, TheBobIsSeamlessFromOnePairOfStepsToTheNext) {
    for (const float speed : {kWalk, kRun}) {
        const manor::Bob before = manor::HeadBob(7.9999, speed, false, 0.5f);
        const manor::Bob after = manor::HeadBob(8.0001, speed, false, 0.5f);
        EXPECT_NEAR(before.offset.x, after.offset.x, 1e-4f);
        EXPECT_NEAR(before.offset.y, after.offset.y, 1e-4f);
        EXPECT_NEAR(before.pitch, after.pitch, 1e-4f);
        EXPECT_NEAR(before.roll, after.roll, 1e-4f);
    }
}

TEST(FirstPersonTest, ALimpDropsOneFootDeeperThanTheOther) {
    const float bad = manor::HeadBob(4.0, kWalk, false, 1.0f).offset.y;
    const float good = manor::HeadBob(5.0, kWalk, false, 1.0f).offset.y;
    EXPECT_LT(bad, good - 0.01f);
    EXPECT_FLOAT_EQ(good, manor::HeadBob(5.0, kWalk, false, 0.0f).offset.y);
}

TEST(FirstPersonTest, StandingStillTheViewOnlyBreathes) {
    manor::ViewState state;
    float most = 0.0f;
    for (int frame = 0; frame < 600; ++frame) {
        const manor::ViewOutput out = manor::StepView(state, Standing(), kFrame);
        most = std::max(most, glm::length(out.view.offset));
        EXPECT_LT(std::abs(out.view.pitch), glm::radians(0.2f));
        EXPECT_FLOAT_EQ(out.view.roll, 0.0f);
        EXPECT_FLOAT_EQ(out.view.yaw, 0.0f);
        EXPECT_FLOAT_EQ(out.zoom, 1.0f);
        EXPECT_FLOAT_EQ(out.hold.aim, 0.0f);
    }
    EXPECT_GT(most, 0.001f);
    EXPECT_LT(most, 0.004f);
}

TEST(FirstPersonTest, WithNoShakeAskedForOnlyTheBodysPlaceMovesTheView) {
    manor::ViewState state;
    manor::ViewInput walking;
    walking.velocity = {0.6f, kWalk};
    walking.shake = 0.0f;
    for (int frame = 0; frame < 300; ++frame) {
        walking.gait += static_cast<double>(kWalk * kFrame / manor::StrideAt(kWalk, false));
        const manor::ViewOutput out = manor::StepView(state, walking, kFrame);
        EXPECT_NEAR(glm::length(out.view.offset), 0.0f, 1e-5f);
        EXPECT_NEAR(out.view.pitch, 0.0f, 1e-6f);
        EXPECT_NEAR(out.view.roll, 0.0f, 1e-6f);
    }
    // A landing still bends the knees, by half: it tells where the body is.
    manor::ViewState full;
    manor::ViewState none;
    manor::ViewInput landing;
    landing.landed = 3.1f;
    float deep = 0.0f;
    float shallow = 0.0f;
    for (int frame = 0; frame < 60; ++frame) {
        landing.shake = 1.0f;
        deep = std::min(deep, manor::StepView(full, landing, kFrame).view.offset.y - 0.0016f);
        landing.shake = 0.0f;
        shallow = std::min(shallow, manor::StepView(none, landing, kFrame).view.offset.y);
        landing.landed = 0.0f;
    }
    EXPECT_LT(shallow, -0.015f);
    EXPECT_GT(shallow, deep * 0.7f);
}

TEST(FirstPersonTest, ALandingDipsTheHeadAndItComesBack) {
    manor::ViewState state;
    manor::ViewInput landing;
    landing.shake = 1.0f;
    landing.landed = 3.1f;
    float lowest = 0.0f;
    float nod = 0.0f;
    for (int frame = 0; frame < 30; ++frame) {
        const manor::ViewOutput out = manor::StepView(state, landing, kFrame);
        landing.landed = 0.0f;
        lowest = std::min(lowest, out.view.offset.y);
        nod = std::min(nod, out.view.pitch);
    }
    // A jump's landing: a few centimeters, and the eyes dip with it.
    EXPECT_LT(lowest, -0.03f);
    EXPECT_GT(lowest, -0.09f);
    EXPECT_LT(nod, glm::radians(-0.5f));
    const manor::ViewOutput settled = Hold(state, Standing(), 2.0f);
    EXPECT_NEAR(settled.view.offset.y, 0.0f, 0.004f);
    // A fall from higher dips deeper; a stair's step down, not at all.
    manor::ViewState fall;
    landing.landed = 6.5f;
    float deeper = 0.0f;
    for (int frame = 0; frame < 30; ++frame) {
        deeper = std::min(deeper, manor::StepView(fall, landing, kFrame).view.offset.y);
        landing.landed = 0.0f;
    }
    EXPECT_LT(deeper, lowest * 1.8f);
    EXPECT_GT(deeper, -0.25f);
    manor::ViewState stair;
    landing.landed = 1.2f;
    float step = 0.0f;
    for (int frame = 0; frame < 30; ++frame) {
        step = std::min(step, manor::StepView(stair, landing, kFrame).view.offset.y);
        landing.landed = 0.0f;
    }
    EXPECT_GT(step, -0.003f);
}

TEST(FirstPersonTest, StairsAreASlopeToTheEye) {
    constexpr float kStep = 1.0f / 60.0f;
    constexpr float kRise = 0.17f;
    constexpr float kTread = 0.28f;
    for (const float speed : {kWalk, kRun}) {
        // Up a flight: the feet go up a step at a time, the eyes by what is left of each.
        float lag = 0.0f;
        float along = 0.0f;
        float feet = 0.0f;
        float last = 0.0f;
        float fastest = 0.0f;
        float behind = 0.0f;
        for (int step = 0; step < 600; ++step) {
            along += speed * kStep;
            const float now = std::floor(along / kTread) * kRise;
            lag = manor::StairLag(lag - (now - feet), speed, kStep);
            feet = now;
            const float eyes = feet + lag;
            fastest = std::max(fastest, (eyes - last) / kStep);
            behind = std::min(behind, lag);
            EXPECT_GE(eyes, last - 1e-5f);
            last = eyes;
        }
        // Never a step's rise in one go: no faster than twice the flight's own climb, and never far behind it.
        const float climb = speed * kRise / kTread;
        EXPECT_LT(fastest, 2.0f * climb) << speed;
        EXPECT_GT(fastest, 0.8f * climb) << speed;
        EXPECT_GT(behind, -0.3f) << speed;
    }
    // Standing on the step just taken, the eyes are there within a third of a second.
    float lag = -0.17f;
    for (int step = 0; step < 20; ++step) {
        lag = manor::StairLag(lag, 0.0f, kStep);
    }
    EXPECT_FLOAT_EQ(lag, 0.0f);
    // And down as up, without passing where the feet are.
    EXPECT_GT(manor::StairLag(0.17f, kWalk, kStep), 0.0f);
    EXPECT_LT(manor::StairLag(0.17f, kWalk, kStep), 0.17f);
    EXPECT_FLOAT_EQ(manor::StairLag(0.001f, kWalk, kStep), 0.0f);
}

TEST(FirstPersonTest, AStepToTheSideLeansIntoItAndPickingUpThePaceLeansForward) {
    manor::ViewState state;
    manor::ViewInput right;
    right.velocity = {kWalk, 0.0f};
    right.shake = 1.0f;
    EXPECT_LT(Hold(state, right, 1.0f).view.roll, glm::radians(-0.3f));
    manor::ViewInput left;
    left.velocity = {-kWalk, 0.0f};
    EXPECT_GT(Hold(state, left, 1.0f).view.roll, glm::radians(0.3f));

    manor::ViewState starting;
    static_cast<void>(Hold(starting, Standing(), 0.5f));
    manor::ViewInput running;
    running.velocity = {0.0f, kRun};
    running.running = true;
    float forward = 0.0f;
    for (int frame = 0; frame < 20; ++frame) {
        running.gait += 0.04;
        forward = std::min(forward, manor::StepView(starting, running, kFrame).view.pitch);
    }
    EXPECT_LT(forward, glm::radians(-0.6f));
    // Stopping, the head comes back up past level.
    float back = -1.0f;
    for (int frame = 0; frame < 30; ++frame) {
        back = std::max(back, manor::StepView(starting, Standing(), kFrame).view.pitch);
    }
    EXPECT_GT(back, glm::radians(0.3f));
}

TEST(FirstPersonTest, ABlowKnocksTheHeadAwayFromItAndDeathLaysItDown) {
    manor::ViewState state;
    manor::ViewInput hit;
    hit.hurt = 1.0f; // From the right.
    float roll = 0.0f;
    for (int frame = 0; frame < 20; ++frame) {
        roll = std::max(roll, manor::StepView(state, hit, kFrame).view.roll);
        hit.hurt.reset();
    }
    // Its top goes left: a roll over zero.
    EXPECT_GT(roll, glm::radians(1.5f));
    EXPECT_LT(roll, glm::radians(5.0f));
    EXPECT_NEAR(Hold(state, Standing(), 2.5f).view.roll, 0.0f, glm::radians(0.1f));

    manor::ViewInput dead;
    dead.dead = true;
    const manor::ViewOutput fallen = Hold(state, dead, 3.0f);
    EXPECT_GT(fallen.view.roll, glm::radians(35.0f));
    // The other way after a blow from the left.
    manor::ViewState other;
    manor::ViewInput fromLeft;
    fromLeft.hurt = -1.0f;
    static_cast<void>(manor::StepView(other, fromLeft, kFrame));
    EXPECT_LT(Hold(other, dead, 3.0f).view.roll, glm::radians(-35.0f));
}

TEST(FirstPersonTest, HeldSheIsPulledInAndThrownToTheSideShePushesTo) {
    manor::ViewState state;
    manor::ViewInput held;
    held.grabbed = true;
    held.pushes = 1;
    const manor::ViewOutput right = Hold(state, held, 1.0f);
    held.pushes = -1;
    const manor::ViewOutput left = Hold(state, held, 1.0f);
    EXPECT_GT(right.view.offset.x, 0.02f);
    EXPECT_LT(left.view.offset.x, -0.02f);
    EXPECT_LT(right.view.roll, 0.0f);
    EXPECT_GT(left.view.roll, 0.0f);
    // The weapon is down out of the way, and all of it passes once she is free.
    EXPECT_LT(right.hold.offset.y, -0.1f);
    const manor::ViewOutput freed = Hold(state, Standing(), 3.0f);
    EXPECT_NEAR(freed.view.roll, 0.0f, glm::radians(0.3f));
    EXPECT_NEAR(freed.view.offset.x, 0.0f, 0.005f);
}

TEST(FirstPersonTest, AimingRaisesTheWeaponDrawsTheViewInAndSteadiesHeldStill) {
    manor::ViewState state;
    static_cast<void>(Hold(state, Standing(), 0.5f));
    const manor::ViewOutput hip = manor::StepView(state, Standing(), kFrame);
    EXPECT_GT(hip.spread, 1.0f);

    // Up in about a quarter of a second.
    const manor::ViewOutput soon = Hold(state, Aiming(), 0.3f);
    EXPECT_GT(soon.hold.aim, 0.85f);
    const manor::ViewOutput raised = Hold(state, Aiming(), 0.2f);
    EXPECT_NEAR(raised.hold.aim, 1.0f, 0.05f);
    EXPECT_GT(raised.zoom, 1.15f);
    EXPECT_LT(raised.zoom, 1.3f);
    EXPECT_LT(raised.spread, hip.spread);
    const manor::ViewOutput steady = Hold(state, Aiming(), 1.5f);
    EXPECT_LT(steady.spread, 0.3f);
    EXPECT_LT(steady.spread, raised.spread);
    EXPECT_LT(steady.reticle, hip.reticle);

    // A shot unsettles the hand, and walking does.
    manor::ViewInput shot = Aiming();
    shot.shot = true;
    EXPECT_GT(manor::StepView(state, shot, kFrame).spread, steady.spread + 0.2f);
    static_cast<void>(Hold(state, Aiming(), 1.5f));
    manor::ViewInput walking = Aiming();
    walking.velocity = {0.0f, 0.9f};
    EXPECT_GT(Hold(state, walking, 1.0f).spread, 1.0f);

    // Let go, it comes back down.
    const manor::ViewOutput down = Hold(state, Standing(), 0.8f);
    EXPECT_NEAR(down.hold.aim, 0.0f, 0.03f);
    EXPECT_NEAR(down.zoom, 1.0f, 0.01f);
}

TEST(FirstPersonTest, AReloadTakesTheWeaponOffTheEye) {
    manor::ViewState state;
    static_cast<void>(Hold(state, Aiming(), 1.0f));
    manor::ViewInput reloading = Aiming();
    reloading.reloading = true;
    EXPECT_LT(Hold(state, reloading, 0.6f).hold.aim, 0.1f);
    EXPECT_GT(Hold(state, Aiming(), 0.6f).hold.aim, 0.9f);
}

TEST(FirstPersonTest, AReloadIsDoneWhereItIsSeen) {
    manor::ViewState state;
    const manor::ViewOutput hip = Hold(state, Standing(), 0.5f);
    manor::ViewInput reloading;
    reloading.reloading = true;
    const manor::ViewOutput during = Hold(state, reloading, 0.5f);
    // Up, against the game's own reload that takes it down by 12 cm, and its muzzle up.
    EXPECT_GT(during.hold.offset.y, hip.hold.offset.y + 0.08f);
    EXPECT_GT(during.hold.turn.x, hip.hold.turn.x + glm::radians(25.0f));
    const manor::ViewOutput after = Hold(state, Standing(), 1.0f);
    EXPECT_NEAR(after.hold.offset.y, hip.hold.offset.y, 0.004f);
    EXPECT_NEAR(after.hold.turn.x, hip.hold.turn.x, glm::radians(0.5f));
}

TEST(FirstPersonTest, HandsTakeTheWeaponThroughAReloadThemselves) {
    manor::ViewState state;
    manor::ViewInput held = Standing();
    held.hands = true;
    const manor::ViewOutput hip = Hold(state, held, 0.5f);
    manor::ViewInput reloading = held;
    reloading.reloading = true;
    const manor::ViewOutput during = Hold(state, reloading, 0.5f);
    // Their clip moves the weapon in them (ADR-0178): the view leaves it where it holds it, and tells the game to
    // add no dip of its own.
    EXPECT_TRUE(during.hold.reloads);
    EXPECT_NEAR(during.hold.offset.y, hip.hold.offset.y, 0.004f);
    EXPECT_NEAR(during.hold.turn.x, hip.hold.turn.x, glm::radians(0.5f));
    // A weapon alone keeps the game's dip.
    manor::ViewState alone;
    manor::ViewInput bare = Standing();
    bare.reloading = true;
    EXPECT_FALSE(Hold(alone, bare, 0.5f).hold.reloads);
}

TEST(FirstPersonTest, HandsAreHeldWhereTheyAreSeenAndTheSightsStayOnTheEye) {
    manor::ViewState with;
    manor::ViewState without;
    manor::ViewInput held = Standing();
    held.hands = true;
    // At the hip, higher and nearer the middle of the view.
    const manor::ViewOutput shown = Hold(with, held, 1.0f);
    const manor::ViewOutput alone = Hold(without, Standing(), 1.0f);
    EXPECT_GT(shown.hold.offset.y, alone.hold.offset.y + 0.015f);
    EXPECT_LT(shown.hold.offset.x, alone.hold.offset.x - 0.008f);
    // On the eye, where the weapon alone is: the sights are on the centre of the view either way.
    manor::ViewInput aiming = Aiming();
    aiming.hands = true;
    const manor::ViewOutput raised = Hold(with, aiming, 1.5f);
    const manor::ViewOutput raisedAlone = Hold(without, Aiming(), 1.5f);
    EXPECT_NEAR(raised.hold.offset.x, raisedAlone.hold.offset.x, 0.001f);
    EXPECT_NEAR(raised.hold.offset.y, raisedAlone.hold.offset.y, 0.001f);
}

// The handgun with hands is the handgun's own model with arms added (ADR-0178): the game holds it and plays it as it
// does the handgun alone, by the same parts and the same clips.
TEST(FirstPersonTest, TheHandsModelIsThePistolWithArms) {
    const std::filesystem::path folder = std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Shared/Weapons/pistol_9mm";
    const daidalos::core::Result<daidalos::resources::ModelData> pistol =
        daidalos::resources::LoadModelFile(folder / "pistol_9mm.gltf");
    const daidalos::core::Result<daidalos::resources::ModelData> hands =
        daidalos::resources::LoadModelFile(folder / "pistol_9mm_hands.gltf");
    ASSERT_TRUE(pistol.has_value());
    ASSERT_TRUE(hands.has_value());

    std::set<std::string> nodes;
    for (const daidalos::resources::ModelNode& node : hands->nodes) {
        nodes.insert(node.name);
    }
    for (const daidalos::resources::ModelNode& node : pistol->nodes) {
        EXPECT_TRUE(nodes.contains(node.name)) << node.name;
    }
    // The finger that fires has a layer of its own, by its root's name.
    EXPECT_TRUE(nodes.contains("index_01_r"));
    EXPECT_EQ(hands->skins.size(), 1U);

    std::set<std::string> clips;
    for (const daidalos::resources::AnimationData& clip : hands->animations) {
        clips.insert(clip.name);
    }
    for (const daidalos::resources::AnimationData& clip : pistol->animations) {
        EXPECT_TRUE(clips.contains(clip.name)) << clip.name;
    }
    for (const char* clip : {"draw", "finger_trigger", "finger_pull"}) {
        EXPECT_TRUE(clips.contains(clip)) << clip;
    }
}

// The rifle with hands (ADR-0237): its parts, the same arms, and clips that last no longer than the game gives them.
TEST(FirstPersonTest, TheRiflesHandsModelIsTheRifleWithArms) {
    const std::filesystem::path folder =
        std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Shared/Props/bolt_action_rifle_7_62";
    const daidalos::core::Result<daidalos::resources::ModelData> rifle =
        daidalos::resources::LoadModelFile(folder / "bolt_action_rifle_7_62.gltf");
    const daidalos::core::Result<daidalos::resources::ModelData> hands =
        daidalos::resources::LoadModelFile(folder / "bolt_action_rifle_7_62_hands.gltf");
    ASSERT_TRUE(rifle.has_value());
    ASSERT_TRUE(hands.has_value());

    std::set<std::string> nodes;
    for (const daidalos::resources::ModelNode& node : hands->nodes) {
        nodes.insert(node.name);
    }
    for (const daidalos::resources::ModelNode& node : rifle->nodes) {
        EXPECT_TRUE(nodes.contains(node.name)) << node.name;
    }
    for (const char* node : {"index_01_r", "hand_l", "magazine", "rounds"}) {
        EXPECT_TRUE(nodes.contains(node)) << node;
    }
    EXPECT_EQ(hands->skins.size(), 1U);

    std::set<std::string> clips;
    for (const daidalos::resources::AnimationData& clip : hands->animations) {
        clips.insert(clip.name);
    }
    for (const char* clip : {"fire", "reload", "reload_empty", "draw", "finger_trigger", "finger_pull"}) {
        EXPECT_TRUE(clips.contains(clip)) << clip;
    }
    // The last round leaves the bolt closed on nothing: it is not held open, as the handgun's slide is.
    EXPECT_FALSE(clips.contains("empty"));
}

TEST(FirstPersonTest, ARifleIsHeldInHandsWhereItsClipsAreMadeFor) {
    manor::ViewState shortOne;
    manor::ViewState longOne;
    manor::ViewInput held = Standing();
    held.hands = true;
    const manor::ViewOutput handgun = Hold(shortOne, held, 1.0f);
    held.longWeapon = true;
    const manor::ViewOutput rifle = Hold(longOne, held, 1.0f);
    EXPECT_LT(rifle.hold.offset.y, handgun.hold.offset.y - 0.01f);
    EXPECT_TRUE(rifle.hold.reloads);
}

TEST(FirstPersonTest, AWallPushesTheWeaponBackAndUpAndOffTheEye) {
    manor::ViewState state;
    const manor::ViewOutput open = Hold(state, Standing(), 0.5f);
    manor::ViewInput close;
    close.clearance = 0.32f;
    const manor::ViewOutput pushed = Hold(state, close, 0.8f);
    // Back is towards the eye: z over zero. Its muzzle goes up.
    EXPECT_GT(pushed.hold.offset.z, open.hold.offset.z + 0.1f);
    EXPECT_GT(pushed.hold.turn.x, glm::radians(40.0f));
    close.aiming = true;
    EXPECT_LT(Hold(state, close, 0.8f).hold.aim, 0.1f);
    // A wall a step away leaves it alone.
    manor::ViewInput away;
    away.clearance = 0.9f;
    const manor::ViewOutput left = Hold(state, away, 1.0f);
    EXPECT_NEAR(left.hold.offset.z, open.hold.offset.z, 0.005f);
    EXPECT_NEAR(left.hold.turn.x, open.hold.turn.x, glm::radians(0.5f));
}

TEST(FirstPersonTest, TheWeaponTrailsATurnOfTheViewAndCatchesUp) {
    manor::ViewState state;
    const float rest = Hold(state, Standing(), 0.5f).hold.turn.y;
    manor::ViewInput turning;
    turning.turned = {glm::radians(120.0f) * kFrame, 0.0f}; // To the left.
    const float during = Hold(state, turning, 0.4f).hold.turn.y - rest;
    // It points to the right of where it rests: a yaw under it, and no more than a few degrees.
    EXPECT_LT(during, glm::radians(-1.0f));
    EXPECT_GT(during, glm::radians(-4.5f));
    EXPECT_NEAR(Hold(state, Standing(), 1.5f).hold.turn.y, rest, glm::radians(0.1f));
    // On the eye it is held: it trails far less.
    manor::ViewState aimed;
    const float raised = Hold(aimed, Aiming(), 1.0f).hold.turn.y;
    turning.aiming = true;
    EXPECT_GT(Hold(aimed, turning, 0.4f).hold.turn.y - raised, during * 0.4f);
}

TEST(FirstPersonTest, AtARunTheWeaponIsCarriedLowAndAShotNeverTwistsItTheSameWay) {
    manor::ViewState state;
    manor::ViewInput running;
    running.velocity = {0.0f, kRun};
    running.running = true;
    const manor::ViewOutput carried = Hold(state, running, 1.0f);
    EXPECT_LT(carried.hold.turn.x, glm::radians(-8.0f));
    EXPECT_LT(carried.hold.offset.y, -0.02f);
    EXPECT_GT(state.carried.value, 0.9f);
    // Back up in a third of a second once the run stops.
    EXPECT_LT(Hold(state, Standing(), 0.35f).hold.turn.x, glm::radians(1.5f));
    EXPECT_LT(state.carried.value, 0.3f);

    manor::ViewState first;
    manor::ViewInput shot;
    shot.shot = true;
    static_cast<void>(manor::StepView(first, shot, kFrame));
    const float one = Hold(first, Standing(), 0.05f).hold.turn.z;
    static_cast<void>(Hold(first, Standing(), 1.0f));
    static_cast<void>(manor::StepView(first, shot, kFrame));
    const float two = Hold(first, Standing(), 0.05f).hold.turn.z;
    EXPECT_NE(one, two);
    EXPECT_LT(std::abs(one), glm::radians(4.0f));
    // And the same on every run of the game: a recording is the same twice.
    manor::ViewState again;
    static_cast<void>(manor::StepView(again, shot, kFrame));
    EXPECT_FLOAT_EQ(Hold(again, Standing(), 0.05f).hold.turn.z, one);
}

TEST(FirstPersonTest, ALongRunShortensTheBreath) {
    manor::ViewState state;
    const auto breath = [&state](float seconds) {
        float low = 0.0f;
        float high = 0.0f;
        for (float time = 0.0f; time < seconds; time += kFrame) {
            const float height = manor::StepView(state, Standing(), kFrame).view.offset.y;
            low = std::min(low, height);
            high = std::max(high, height);
        }
        return high - low;
    };
    const float rested = breath(5.0f);
    manor::ViewInput running;
    running.velocity = {0.0f, kRun};
    running.running = true;
    running.grounded = true;
    static_cast<void>(Hold(state, running, 9.0f));
    EXPECT_GT(state.exertion, 0.9f);
    static_cast<void>(Hold(state, Standing(), 1.0f));
    EXPECT_GT(breath(2.5f), rested * 2.0f);
    // And it comes back.
    static_cast<void>(Hold(state, Standing(), 15.0f));
    EXPECT_NEAR(breath(5.0f), rested, rested * 0.2f);
}

TEST(HandReachTest, TheHandGoesOutStaysAndComesBack) {
    manor::HandReach reach{.time = 0.0f};
    float last = 0.0f;
    for (float time = 0.0f; time < manor::kHandReaches; time += kFrame) {
        EXPECT_GE(manor::ReachWeight(reach.time), last);
        last = manor::ReachWeight(reach.time);
        manor::StepReach(reach, kFrame);
    }
    EXPECT_FLOAT_EQ(manor::ReachWeight(manor::kHandReaches + (manor::kHandStays * 0.5f)), 1.0f);
    for (float time = 0.0f; time < 1.0f; time += kFrame) {
        manor::StepReach(reach, kFrame);
    }
    EXPECT_FALSE(reach.Active());
    EXPECT_FLOAT_EQ(manor::ReachWeight(reach.time), 0.0f);
}

TEST(HandReachTest, TheFingersReachWhatIsNearAndAreSeenOnWhatIsFar) {
    const glm::vec3 eyes(1.0f, 1.6f, 2.0f);
    const glm::quat look(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::vec3 shoulder = eyes + manor::kShoulder;
    const glm::vec3 near = eyes + glm::vec3(-0.1f, -0.3f, -0.45f);
    EXPECT_NEAR(glm::distance(manor::ReachFor(near, eyes, look, shoulder, 0.15f, 1.0f).wrist, near), 0.15f, 0.001f);
    const glm::vec3 far = eyes + glm::vec3(0.0f, -0.5f, -2.0f);
    const manor::ArmReach arm = manor::ReachFor(far, eyes, look, shoulder, 0.15f, 1.0f);
    const glm::vec3 fingertips = arm.wrist + (arm.fingers * 0.15f);
    EXPECT_LT(glm::distance(arm.wrist, shoulder), 0.6f + manor::kShoulderReaches);
    EXPECT_NEAR(glm::dot(glm::normalize(fingertips - eyes), glm::normalize(far - eyes)), 1.0f, 1e-4f);
    EXPECT_LT(arm.elbow.y, arm.wrist.y);
    EXPECT_FLOAT_EQ(manor::LeanFor(0.5f), 0.0f);
    EXPECT_GT(manor::LeanFor(1.0f), 0.2f);
}

TEST(HandReachTest, FromTheHandleItGoesOnWithoutAJump) {
    manor::HandReach reach;
    const glm::vec3 handle(1.0f, 0.8f, 0.0f);
    const glm::vec3 inside(1.0f, 0.8f, -0.3f);
    manor::ReachOn(reach, handle, manor::Touch::Pinch);
    EXPECT_FLOAT_EQ(manor::ReachWeight(reach.time), 0.0f);
    for (float time = 0.0f; time < 2.0f; time += kFrame) {
        manor::StepReach(reach, kFrame, true);
    }
    // Held, it stays.
    EXPECT_FLOAT_EQ(manor::ReachWeight(reach.time), 1.0f);
    EXPECT_NEAR(glm::distance(manor::PlaceOf(reach), handle), 0.0f, 1e-4f);
    manor::ReachOn(reach, inside, manor::Touch::Rummage);
    EXPECT_FLOAT_EQ(manor::ReachWeight(reach.time), 1.0f);
    EXPECT_NEAR(glm::distance(manor::PlaceOf(reach), handle), 0.0f, 1e-4f);
    for (float time = 0.0f; time <= manor::kHandReaches; time += kFrame) {
        manor::StepReach(reach, kFrame, true);
    }
    EXPECT_NEAR(glm::distance(manor::PlaceOf(reach), inside), 0.0f, 0.01f);
}

TEST(HandReachTest, EveryPartOfTheFurnitureOpensByItsHandle) {
    // open_furniture.py: how many doors, drawers and lids each has.
    for (const auto& [model, parts] :
         {std::pair("gothic_cabinet/gothic_cabinet", 4U), std::pair("vintage_cabinet/vintage_cabinet", 7U),
          std::pair("gothic_commode/gothic_commode", 3U), std::pair("painted_cabinet/painted_cabinet", 4U),
          std::pair("Made/desk", 7U), std::pair("Made/dressing_table", 4U), std::pair("Made/trunk", 1U),
          std::pair("Made/trunk_small", 1U), std::pair("Made/chest", 1U)}) {
        const auto data = daidalos::resources::LoadModelFile(std::filesystem::path(DAI_PROJECT_ASSET_DIR) /
                                                             "Manor/Props" / (std::string(model) + ".gltf"));
        ASSERT_TRUE(data.has_value()) << model;
        ASSERT_EQ(data->animations.size(), parts) << model;
        for (std::size_t index = 0; index < parts; ++index) {
            EXPECT_EQ(data->animations[index].name, "open_" + std::to_string(index + 1)) << model;
            for (const std::string place : {"handle_", "inside_"}) {
                EXPECT_TRUE(std::ranges::any_of(data->nodes, [&](const auto& node) {
                    return node.name == place + std::to_string(index + 1);
                })) << model;
            }
        }
    }
}

TEST(HandReachTest, TheFingersOpenCloseLetGoAndTake) {
    manor::HandReach reach;
    manor::ReachOn(reach, {0.0f, 1.0f, 0.0f}, manor::Touch::Pinch);
    EXPECT_EQ(manor::FingersOf(reach), "reach_out");
    for (float time = 0.0f; time < 1.0f; time += kFrame) {
        manor::StepReach(reach, kFrame, true);
    }
    EXPECT_EQ(manor::FingersOf(reach), "reach_pinch");
    manor::ReachOn(reach, {0.0f, 1.0f, -0.3f}, manor::Touch::Rummage);
    EXPECT_EQ(manor::FingersOf(reach), "reach_let_go");
    // The hand turns on the way, without a jump.
    EXPECT_FLOAT_EQ(manor::ShownOf(reach), 1.0f);
    for (float time = 0.0f; time < 1.0f; time += kFrame) {
        manor::StepReach(reach, kFrame, true);
    }
    EXPECT_EQ(manor::FingersOf(reach), "reach_take");
    EXPECT_LT(manor::ShownOf(reach), 1.0f);
    EXPECT_EQ(manor::TouchOf({.kind = game::UseKind::SwitchOn}), manor::Touch::Press);
}

TEST(HandReachTest, BothWeaponsHandsHaveTheFingersClips) {
    // make_reach_clips.py, run again after make_rifle_hands.py.
    for (const char* const file : {"Weapons/pistol_9mm/pistol_9mm_hands.gltf",
                                   "Props/bolt_action_rifle_7_62/bolt_action_rifle_7_62_hands.gltf"}) {
        const auto data = daidalos::resources::LoadModelFile(std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Shared" /
                                                             std::string(file));
        ASSERT_TRUE(data.has_value()) << file;
        for (const char* const clip :
             {"reach_out", "reach_pinch", "reach_let_go", "reach_take", "reach_point", "reach_under", "reach_knob",
              "reach_ease", "reach_led", "reach_off", "reach_under_over", "reach_knob_over", "reach_ease_over",
              "reach_led_over", "reach_off_over", "reach_palm", "reach_rest"}) {
            const auto found = std::ranges::find_if(data->animations, [clip](const auto& a) { return a.name == clip; });
            ASSERT_NE(found, data->animations.end()) << file << " " << clip;
            EXPECT_EQ(found->channels.size(), 15U) << file << " " << clip;
        }
    }
}

TEST(HandReachTest, EveryDoorOfTheHouseHasAKnobForHerHand) {
    const std::filesystem::path doors = std::filesystem::path(DAI_PROJECT_ASSET_DIR) / "Manor/Kit/Doors";
    int leaves = 0;
    for (const auto& file : std::filesystem::directory_iterator(doors)) {
        const std::string name = file.path().filename().string();
        if (!name.starts_with("leaf_") || file.path().extension() != ".gltf") {
            continue;
        }
        const auto data = daidalos::resources::LoadModelFile(file.path());
        ASSERT_TRUE(data.has_value()) << name;
        std::vector<glm::vec3> corners;
        for (const auto& primitive : data->primitives) {
            for (const auto& vertex : primitive.mesh.vertices) {
                corners.push_back(vertex.position);
            }
        }
        const std::optional<glm::vec3> knob = game::FindKnob(corners);
        ASSERT_TRUE(knob.has_value()) << name;
        EXPECT_NEAR(knob->y, 1.0f, 0.06f) << name;
        ++leaves;
    }
    EXPECT_GE(leaves, 12);
}

TEST(HandReachTest, AWholeHandTurnsADoorsKnobAndLoosensAsItSwings) {
    EXPECT_EQ(manor::TouchOf({.kind = game::UseKind::Open, .knob = game::KnobLies{}}), manor::Touch::Knob);
    EXPECT_EQ(manor::TouchOf({.kind = game::UseKind::Open}), manor::Touch::Pinch) << "a ring is pinched";
    const glm::quat look(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::vec3 knob(0.05f, -0.45f, -0.45f);
    manor::HandReach reach;
    manor::ReachOn(reach, knob, manor::Touch::Knob);
    EXPECT_EQ(manor::FingersOf(reach), "reach_under") << "open, until it is there";
    const manor::ArmReach far = manor::ReachKnob(reach, {}, look);
    EXPECT_GT(glm::distance(far.wrist, knob), 0.15f) << "it comes along the way that is clear of the knob";
    for (float time = 0.0f; time < manor::kHandReaches; time += kFrame) {
        manor::StepReach(reach, kFrame, true);
    }
    EXPECT_EQ(manor::FingersOf(reach), "reach_knob");
    const float hand = glm::length(manor::HeldAt(manor::Touch::Knob));
    const auto holds = [&](const manor::ArmReach& arm) {
        EXPECT_NEAR(glm::distance(arm.wrist + (arm.fingers * hand), knob), 0.0f, 1e-3f);
        EXPECT_NEAR(glm::length(arm.fingers), 1.0f, 1e-2f);
        // Her arm bends at the elbow, and the forearm comes from her side, from below.
        ASSERT_TRUE(arm.shoulder.has_value());
        EXPECT_LT(glm::distance(*arm.shoulder, arm.wrist), 0.465f);
        EXPECT_GT(glm::distance(*arm.shoulder, arm.wrist), 0.15f);
        EXPECT_GT(glm::normalize(arm.wrist - arm.elbow).y, 0.2f);
        EXPECT_NEAR(glm::distance(arm.wrist, arm.elbow), 0.228f, 1e-3f);
    };
    const manor::ArmReach before = manor::ReachKnob(reach, {}, look);
    holds(before);
    EXPECT_LT(before.wrist.x, knob.x) << "it comes from the knob's left";
    EXPECT_GT(before.across.y, 0.5f) << "its thumb is above";
    // Turned, the thumb goes over to the right, without a jump.
    manor::ArmReach last = before;
    for (float time = 0.0f; time < manor::kKnobTurns + kFrame; time += kFrame) {
        manor::TurnKnob(reach, kFrame, true);
        const manor::ArmReach arm = manor::ReachKnob(reach, {}, look);
        holds(arm);
        EXPECT_LT(glm::distance(arm.wrist, last.wrist), 0.02f);
        last = arm;
    }
    EXPECT_FLOAT_EQ(reach.turned, 1.0f);
    EXPECT_GT(last.across.x, before.across.x + 0.3f);
    reach.swings = 0.3f;
    EXPECT_EQ(manor::FingersOf(reach), "reach_ease");
    reach.swings = 1.0f;
    EXPECT_EQ(manor::FingersOf(reach), "reach_led") << "no finger is still while it leads the door";
    const glm::vec3 one = manor::ReachKnob(reach, {}, look).wrist;
    manor::StepReach(reach, 0.5f, true);
    EXPECT_GT(glm::distance(one, manor::ReachKnob(reach, {}, look).wrist), 5e-4f) << "nor the hand";
    // It opens before it goes.
    manor::LeaveKnob(reach, 0.3f * manor::kKnobLeaves);
    EXPECT_EQ(manor::FingersOf(reach), "reach_off");
    holds(manor::ReachKnob(reach, {}, look));
    manor::LeaveKnob(reach, manor::kKnobLeaves);
    EXPECT_GT(glm::distance(manor::ReachKnob(reach, {}, look).wrist, one), 0.1f);
    // With the frame on the knob's left, her palm is over it: her arm comes from before it, not through the frame.
    reach.knob.edgeLeft = true;
    reach.turned = 0.0f;
    reach.swings = 0.0f;
    reach.leaves = 0.0f;
    EXPECT_EQ(manor::FingersOf(reach), "reach_knob_over");
    const float over = glm::length(manor::HeldAt(manor::Touch::Knob, reach.knob));
    const manor::ArmReach onIt = manor::ReachKnob(reach, {}, look);
    EXPECT_NEAR(glm::distance(onIt.wrist + (onIt.fingers * over), knob), 0.0f, 1e-3f);
    EXPECT_LT(onIt.fingers.z, -0.8f) << "it goes on into the door";
    EXPECT_GT(onIt.across.x, 0.7f) << "its thumb is on the right, its back to her";
    // And turns the other way, palm up.
    reach.turned = 1.0f;
    EXPECT_GT(manor::ReachKnob(reach, {}, look).across.y, onIt.across.y + 0.3f);
}

TEST(HandReachTest, APalmRestsAgainOnItsWayHome) {
    manor::HandReach reach;
    manor::ReachOn(reach, glm::vec3(0.0f, -0.2f, -0.4f), manor::Touch::Push);
    reach.time = manor::kHandReaches;
    EXPECT_EQ(manor::FingersOf(reach), "reach_palm");
    reach.time = manor::kHandReaches + manor::kHandStays + 0.01f;
    EXPECT_EQ(manor::FingersOf(reach), "reach_rest");
}

TEST(HandReachTest, APalmLiesAlongTheDoorItPushes) {
    const glm::quat look(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::vec3 shoulder(-0.2f, -0.25f, 0.05f);
    const glm::vec3 place(-0.14f, -0.2f, -0.4f);
    // Shut before her, and half open.
    for (const glm::vec3 out : {glm::vec3(0.0f, 0.0f, 1.0f), glm::normalize(glm::vec3(1.0f, 0.0f, 1.0f))}) {
        const manor::ArmReach arm = manor::ReachFor(place, {}, look, shoulder, 0.06f, 0.0f, out);
        EXPECT_NEAR(glm::dot(arm.fingers, out), 0.0f, 1e-4f) << "no finger goes into the wood";
        EXPECT_NEAR(glm::dot(arm.across, out), 0.0f, 1e-4f);
        EXPECT_GT(arm.fingers.y, 0.85f) << "they point up, and go on from her forearm";
        EXPECT_GT(arm.across.x, 0.5f) << "a left hand's thumb is on its right";
    }
}
