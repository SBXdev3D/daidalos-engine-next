// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/scene/Scene.hpp>

#include <glm/vec2.hpp>

#include <array>
#include <span>
#include <string>

namespace manor {

// Her body in the first person (ADR-0243): mirrors and shadows have all of it, and she sees her legs and her shirt when
// she looks down. It walks in step with the sound of her steps, and its arms go where the hands are that she sees.

/// Which way her hips and legs go for a velocity, in meters a second to her right and ahead: they turn to it, by as
/// much as hips do, and step backwards for what is behind.
struct LegsGo {
    /// Radians her hips turn to the left of where she looks.
    float turn = 0.0f;
    bool backwards = false;
};
[[nodiscard]] LegsGo LegsFor(glm::vec2 velocity);

/// The speed whose clips take steps as long as hers: cycle is the metres that two of her steps take, and each clip has
/// its speed and the metres of its own two, the slower first, the first of them standing still.
[[nodiscard]] float SpeedOfStride(float cycle, std::array<glm::vec2, 4> clips);

/// What the body follows: one arm of a model of her hands, or none.
struct ArmSource {
    daidalos::ecs::Entity model;
    bool shown = false;
};

/// Gives her a body of this model; held are the models of her weapons and hands that she sees. An error for one that
/// lacks a bone or a clip.
[[nodiscard]] daidalos::core::Result<void> AddFirstPersonBody(daidalos::scene::Scene& scene,
                                                              daidalos::ecs::Entity player, const std::string& model,
                                                              std::span<const daidalos::ecs::Entity> held);
/// Places it for the frame, with the left and the right arm that she sees. After the first person's own update.
void UpdateFirstPersonBody(daidalos::scene::Scene& scene, daidalos::ecs::Entity player,
                           const std::array<ArmSource, 2>& arms, float delta);

} // namespace manor
