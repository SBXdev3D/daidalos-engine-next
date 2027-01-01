// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/scene/LightAnimation.hpp>

#include <game/Flashlight.hpp>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>

using namespace daidalos;

namespace game {

namespace {

constexpr float kStiffness = 90.0f; // The spring that brings the beam back to the aim, per second squared.
constexpr float kMaxLag = 0.14f;    // Radians: the hand never trails further.
constexpr float kStepLength = 1.4f; // Meters per full cycle of the bob, two steps.
constexpr float kBobYaw = 0.006f;   // Radians the beam sways sideways, at a walk.
constexpr float kBobPitch = 0.010f; // And up and down.
constexpr float kWalkSpeed = 4.0f;  // Meters per second at which the bob is full.
constexpr std::uint32_t kSeed = 0x5eed;
// Worn (ADR-0239): from her eyes to the lens, a hand's breadth under her left collarbone and just before her breast;
// how much of the sway of a hand it has, and of its trembling, as her breath lifts it; how much of a look up or down
// her chest bends with; and how far off it meets her look, in metres.
constexpr glm::vec3 kChest{-0.09f, -0.27f, -0.06f};
constexpr glm::vec3 kChestMiddle{0.03f, -0.25f, -0.10f};
constexpr float kChestSway = 0.4f;
constexpr float kChestTremble = 0.4f;
constexpr float kChestBends = 0.8f;
constexpr float kChestAims = 6.0f;

} // namespace

void SwayFlashlight(FlashlightState& state, float yawTurned, float pitchTurned, float walkSpeed, float seconds) {
    if (seconds <= 0.0f) {
        return;
    }
    // The camera turned; the hand has not yet.
    state.lag -= glm::vec2(yawTurned, pitchTurned);
    state.lag = glm::clamp(state.lag, glm::vec2(-kMaxLag), glm::vec2(kMaxLag));
    // A critically damped spring brings it back, in steps short enough to stay stable.
    const float damping = 2.0f * std::sqrt(kStiffness);
    const int steps = std::max(1, static_cast<int>(std::ceil(seconds / 0.005f)));
    const float step = seconds / static_cast<float>(steps);
    for (int index = 0; index < steps; ++index) {
        state.velocity += (-kStiffness * state.lag - damping * state.velocity) * step;
        state.lag += state.velocity * step;
    }
    state.bob = std::fmod(state.bob + walkSpeed / kStepLength * 6.2831853f * seconds, 62.831853f);
    // The sway eases in and out with the walk, so stopping leaves the beam where it aims.
    const float target = std::clamp(walkSpeed / kWalkSpeed, 0.0f, 1.0f);
    state.stride += (target - state.stride) * std::min(seconds * 6.0f, 1.0f);
}

glm::vec2 FlashlightAim(const FlashlightState& state) {
    // The bob grows with the walk; at rest it settles where it was.
    return state.lag + state.stride * glm::vec2(kBobYaw * std::sin(state.bob * 0.5f), kBobPitch * std::sin(state.bob));
}

BeamPlace ChestBeam(const glm::quat& eyes, float pitch, glm::vec2 sway, glm::vec2 tremble, float middle) {
    const glm::vec3 worn = glm::mix(kChest, kChestMiddle, middle);
    const glm::vec3 up{0.0f, 1.0f, 0.0f};
    const glm::vec3 right{1.0f, 0.0f, 0.0f};
    const glm::vec2 turned = (sway * kChestSway) + (tremble * kChestTremble);
    // It meets the look a few metres ahead, level.
    const glm::quat meets = glm::quatLookAtRH(glm::normalize(glm::vec3(0.0f, 0.0f, -kChestAims) - worn), up);
    const glm::quat body = glm::angleAxis(turned.x, up) * glm::angleAxis((pitch * kChestBends) + turned.y, right);
    const glm::quat into = glm::conjugate(eyes);
    return {.position = into * worn, .rotation = glm::normalize(into * body * meets)};
}

void DrainFlashlight(FlashlightState& state, float seconds, float lifetime) {
    if (lifetime > 0.0f) {
        state.battery = std::max(state.battery - seconds / lifetime, 0.0f);
    }
    state.fault = std::max(state.fault - seconds, 0.0f);
}

float FlashlightBrightness(const FlashlightState& state, double time) {
    if (state.battery <= 0.0f) {
        return 0.0f;
    }
    float brightness = 1.0f;
    if (state.battery < kLowBattery) {
        // A weak battery: dimmer as it goes, and buzzing.
        const float weak = state.battery / kLowBattery;
        brightness =
            (0.35f + 0.65f * weak) *
            scene::LightFactor({.pattern = scene::LightPattern::Buzz, .rate = 1.5f, .depth = 1.0f - weak}, time, kSeed);
    }
    if (state.fault > 0.0f) {
        brightness *= scene::LightFactor({.pattern = scene::LightPattern::Failing, .rate = 3.0f}, time, kSeed);
    }
    return std::clamp(brightness, 0.0f, 1.0f);
}

} // namespace game
