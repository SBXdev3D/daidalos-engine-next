// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Face.hpp>
#include <daidalos/core/CVarRegistry.hpp>
#include <daidalos/core/Result.hpp>
#include <daidalos/scene/Scene.hpp>

#include <optional>
#include <string>
#include <vector>

// What she goes through, on her face (ADR-0245): seen in mirrors, from behind her shoulder and in cinematics.
namespace manor {

/// What shows on her face, of all that happens to her.
struct HerState {
    /// From 0 to 1: her fear, and how short of breath she is.
    float fear = 0.0f;
    float winded = 0.0f;
    /// From 1 at a wound down to 0.
    float hurt = 0.0f;
    /// She is badly hurt, or dead.
    bool danger = false;
    bool dead = false;
    /// A weapon is in her hand, and the seconds since it last fired.
    bool armed = false;
    float sinceShot = 10.0f;
    /// One of the dead holds her: for how many seconds.
    std::optional<float> held;
};

struct HerLook {
    std::vector<daidalos::animation::Worn> expressions;
    /// How fast her face takes it.
    float seconds = 0.5f;
};

/// What her face shows: what is most urgent first, and never more than a whole face of it.
[[nodiscard]] HerLook LookOf(const HerState& state);

/// Gives every model of hers in the scene its face, and has it follow the player's state and her lines. An expression
/// named by the variable is kept instead.
daidalos::core::Result<void> AddHerFace(daidalos::scene::Scene& scene, const std::string& file,
                                        daidalos::core::CVar<std::string> kept);

} // namespace manor
