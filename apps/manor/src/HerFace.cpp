// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "HerFace.hpp"

#include <daidalos/scene/Components.hpp>

#include <glm/common.hpp>

#include <algorithm>
#include <cstddef>
#include <memory>
#include <string_view>
#include <utility>

#include "Balance.hpp"
#include "Factory.hpp"
#include "HerBody.hpp"

using namespace daidalos;

namespace manor {

namespace {

/// Her fear shows as nerves from here, and as fright from there.
constexpr float kNervous = 0.3f;
constexpr float kScared = 0.65f;
/// Held, she is horrified for that long, then fights.
constexpr float kHorror = 0.7f;
/// How long her face is set after a shot, in seconds.
constexpr float kAfterShot = 1.5f;
/// A wound's flash at its strongest, in seconds.
constexpr float kWound = 0.4f;

/// How long each of several expressions is kept, in seconds.
constexpr float kKeeps = 2.0f;

/// The one of a list of expressions, separated by commas, whose turn it is.
std::string_view KeptAt(std::string_view list, float time) {
    const auto count = std::ranges::count(list, ',') + 1;
    for (auto turn = static_cast<std::ptrdiff_t>(time / kKeeps) % count; turn > 0; --turn) {
        list.remove_prefix(list.find(',') + 1);
    }
    return list.substr(0, list.find(','));
}

HerState StateOf(const sandbox::Player& player) {
    return {.fear = player.fear,
            .winded = player.winded,
            .hurt = std::clamp(player.hurtTime / kWound, 0.0f, 1.0f),
            .danger = sandbox::ConditionOf(player.health) == sandbox::Condition::Danger,
            .dead = player.dead,
            .armed = !player.holstered,
            .sinceShot = player.sinceShot,
            .held = player.grab.has_value() ? std::optional(player.grab->held) : std::nullopt};
}

} // namespace

HerLook LookOf(const HerState& state) {
    if (state.dead) {
        return {.expressions = {{"dead"}}, .seconds = 1.2f};
    }
    HerLook look;
    float left = 1.0f;
    const auto add = [&](std::string_view expression, float amount) {
        const float taken = std::min(std::clamp(amount, 0.0f, 1.0f), left);
        if (taken > 0.0f) {
            look.expressions.push_back({expression, taken});
            left -= taken;
        }
    };
    if (state.hurt > 0.0f) {
        add("pain", state.hurt);
        look.seconds = 0.12f;
    }
    if (state.held.has_value()) {
        const float horror = 1.0f - glm::smoothstep(kHorror, kHorror * 2.0f, *state.held);
        add("terror", horror);
        add("grit", 1.0f);
        look.seconds = std::min(look.seconds, 0.2f);
    }
    if (state.armed && state.sinceShot < kAfterShot) {
        add("grit", 0.45f * (1.0f - state.sinceShot / kAfterShot));
        look.seconds = std::min(look.seconds, 0.2f);
    }
    if (state.danger) {
        add("pain", 0.35f);
        add("exhausted", 0.4f);
    }
    add("exhausted", 0.7f * state.winded);
    add("scared", glm::smoothstep(kScared, 1.0f, state.fear));
    add("nervous", 0.9f * glm::smoothstep(kNervous, kScared, state.fear));
    add("focused", state.armed ? 0.45f : 0.2f);
    return look;
}

core::Result<void> AddHerFace(scene::Scene& scene, const std::string& file, core::CVar<std::string> kept) {
    std::vector<ecs::Entity> models;
    scene.World().Each<scene::MorphWeights>(
        [&models](ecs::Entity model, const scene::MorphWeights&) { models.push_back(model); });
    if (models.empty()) {
        return {};
    }
    for (const ecs::Entity model : models) {
        DAI_TRY(scene.GiveFace(model, file));
    }
    scene.FrameSystems().Add("Her face", [kept, time = 0.0f](ecs::World& world, core::Seconds delta) mutable {
        time += static_cast<float>(delta.count());
        HerLook look;
        std::shared_ptr<const animation::LipTrack> lips;
        world.Each<sandbox::Player>([&](ecs::Entity entity, const sandbox::Player& player) {
            look = LookOf(StateOf(player));
            if (auto* her = world.TryGet<sandbox::HerBody>(entity)) {
                lips = std::exchange(her->saying, nullptr);
            }
        });
        const std::string& held = kept.Get();
        if (!held.empty()) {
            look = {.expressions = {{KeptAt(held, time)}}, .seconds = 0.35f};
        }
        // One that a scene has wears what the scene says (ADR-0246).
        std::vector<ecs::Entity> acting;
        world.Each<scene::Actor>(
            [&acting](ecs::Entity, const scene::Actor& actor) { acting.push_back(actor.Model()); });
        world.Each<animation::Face>([&](ecs::Entity model, animation::Face& face) {
            if (std::ranges::find(acting, model) != acting.end()) {
                return;
            }
            face.Wear(look.expressions, look.seconds);
            if (lips != nullptr) {
                face.Say(lips);
            }
        });
    });
    return {};
}

} // namespace manor
