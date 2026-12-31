// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "HouseEvents.hpp"

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/scene/Bodies.hpp>
#include <daidalos/scene/Components.hpp>

#include <game/world/CreakingFloors.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <format>
#include <sstream>
#include <utility>

#include "Combat.hpp"
#include "Factory.hpp"
#include "HerBody.hpp"

using namespace daidalos;

namespace sandbox {

namespace {

// How often the house looks for something to do, in seconds, once its mind lets it.
constexpr float kDecideEvery = 0.5f;
// The view the house keeps out of (OutOfSight): wider than the menu's widest field of view, 120 degrees across at
// 16:9, so that what it changes is never at the edge of the screen either, and the margin past it.
constexpr float kSightVertical = 1.54f;
constexpr float kSightAspect = 16.0f / 9.0f;
constexpr float kSightMargin = 0.15f;
// A door moves only with her at least this far from it, and the lamps within this of a flame go out with it.
constexpr float kDoorClearance = 2.5f;
constexpr float kFlameLamps = 0.5f;
// Loose boards creak by no one (ADR-0213) only with her at least this far from them: nearer, it would be her own step.
constexpr float kBoardsClearance = 2.5f;
// Steps above: how many, how far apart in seconds, from how far aside, and how high above her ears.
constexpr int kSteps = 6;
constexpr float kStepApart = 0.7f;
constexpr float kStepsFrom = 5.0f;
constexpr float kFloorAbove = 3.0f;
// The house's breath: seconds from one to the next, and how much harder the draughts blow at its height. An exhale
// blows them this many times as hard, for this long.
constexpr float kBreathSeconds = 14.0f;
constexpr float kBreathSwell = 0.6f;
constexpr float kExhaleFactor = 4.0f;
constexpr float kExhaleSeconds = 2.5f;
// A flicker's seconds when its event does not say, how much light a guttering flame loses, and what hangs is still
// below this many radians, so that it can be set swinging again.
constexpr float kFlickerLeast = 2.0f;
constexpr float kFlickerMost = 6.0f;
constexpr float kGutterDepth = 0.85f;
constexpr float kStill = 0.004f;
// Seconds the blood that ran down a wall drips from its foot; and enough seconds that what it left is dry.
constexpr float kDripSeconds = 25.0f;
constexpr float kLongDry = 3600.0f;

float Number(std::string_view text, float fallback) {
    float value = fallback;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    return error == std::errc{} && end == text.data() + text.size() ? value : fallback;
}

std::vector<std::string> Names(std::string_view list) {
    std::vector<std::string> names;
    std::istringstream stream{std::string(list)};
    for (std::string name; std::getline(stream, name, ',');) {
        const std::size_t first = name.find_first_not_of(' ');
        const std::size_t last = name.find_last_not_of(' ');
        if (first != std::string::npos) {
            names.push_back(name.substr(first, last - first + 1));
        }
    }
    return names;
}

/// The next of the house's random numbers, from 0 to 1.
float Random(House& house) {
    house.seed ^= house.seed << 13U;
    house.seed ^= house.seed >> 17U;
    house.seed ^= house.seed << 5U;
    return static_cast<float>(house.seed >> 8U) / static_cast<float>(1U << 24U);
}

glm::vec3 PlaceOf(ecs::World& world, ecs::Entity entity) {
    const ecs::WorldTransform* placed = world.TryGet<ecs::WorldTransform>(entity);
    return placed != nullptr ? glm::vec3(placed->matrix[3]) : glm::vec3(0.0f);
}

std::string NameOf(ecs::World& world, ecs::Entity entity) {
    const scene::NodeName* name = world.TryGet<scene::NodeName>(entity);
    return name != nullptr ? name->value : std::string{};
}

void Show(scene::Scene& scene, ecs::Entity entity, bool shown) {
    ecs::World& world = scene.World();
    scene::RayVisibility& visibility = world.Has<scene::RayVisibility>(entity)
                                           ? world.Get<scene::RayVisibility>(entity)
                                           : world.Add<scene::RayVisibility>(entity);
    visibility = {shown, shown, shown, shown};
    // What it gives off goes with it: a fire's flames, light and crackle; a decal.
    if (scene::Decal* decal = world.TryGet<scene::Decal>(entity)) {
        decal->enabled = shown;
    }
    if (scene::ParticleEmitter* emitter = world.TryGet<scene::ParticleEmitter>(entity)) {
        emitter->enabled = shown;
    }
    if (scene::Light* light = world.TryGet<scene::Light>(entity)) {
        light->enabled = shown;
    }
    if (scene::SoundEmitter* sound = world.TryGet<scene::SoundEmitter>(entity)) {
        sound->volume = shown ? std::max(sound->volume, 0.0f) : 0.0f;
        scene.Sounds().SetVolume(sound->voice, sound->volume);
    }
}

/// A flame goes out, and the lamps beside it.
void Snuff(ecs::World& world, ecs::Entity flame) {
    if (scene::ParticleEmitter* emitter = world.TryGet<scene::ParticleEmitter>(flame)) {
        emitter->enabled = false;
    }
    const glm::vec3 at = PlaceOf(world, flame);
    world.Each<scene::Light, ecs::WorldTransform>(
        [&at](ecs::Entity /*entity*/, scene::Light& light, const ecs::WorldTransform& placed) {
            if (glm::distance(glm::vec3(placed.matrix[3]), at) < kFlameLamps) {
                light.enabled = false;
            }
        });
}

/// A flame gutters, with the lamps beside it.
void Gutter(scene::Scene& scene, ecs::Entity flame, float seconds) {
    ecs::World& world = scene.World();
    const glm::vec3 at = PlaceOf(world, flame);
    std::vector<ecs::Entity> lamps;
    world.Each<scene::Light, ecs::WorldTransform>(
        [&](ecs::Entity entity, const scene::Light& light, const ecs::WorldTransform& placed) {
            if (light.enabled && glm::distance(glm::vec3(placed.matrix[3]), at) < kFlameLamps) {
                lamps.push_back(entity);
            }
        });
    for (const ecs::Entity lamp : lamps) {
        if (!world.Has<scene::LightFalter>(lamp)) {
            world.Add<scene::LightFalter>(
                lamp, scene::LightFalter{.from = scene.LightClock(), .duration = seconds, .depth = kGutterDepth});
        }
    }
}

/// What a swap or a candle left, put back silently, as a save had it.
void Lasting(scene::Scene& scene, const HouseEvent& event, ecs::Entity target) {
    if (event.act == HouseAct::Candle) {
        Snuff(scene.World(), target);
    } else if (event.act == HouseAct::Swap) {
        for (const ecs::Entity hidden : event.found) {
            Show(scene, hidden, false);
        }
        for (const ecs::Entity shown : event.shown) {
            Show(scene, shown, true);
        }
    } else if (event.act == HouseAct::Bleed) {
        // It ran long ago: whole, and dry.
        for (const ecs::Entity stain : event.found) {
            Show(scene, stain, true);
            if (scene::DecalFlow* flow = scene.World().TryGet<scene::DecalFlow>(stain)) {
                flow->seconds = kLongDry;
            }
        }
    }
}

/// Whether an event can happen now on a target, and where: its place for the sight test and the distance.
struct Possible {
    ecs::Entity target;
    glm::vec3 place{0.0f};
};

std::optional<Possible> PossibleOn(scene::Scene& scene, ecs::Entity playerEntity, const HouseEvent& event,
                                   ecs::Entity eventEntity, ecs::Entity target, const glm::vec3& eye,
                                   const Player& player, float progress) {
    ecs::World& world = scene.World();
    if (progress < event.after) {
        return std::nullopt;
    }
    if (!event.rooms.empty()) {
        const MapRoom* here = game::RoomOf(player);
        if (here == nullptr || std::ranges::find(event.rooms, here->id) == event.rooms.end()) {
            return std::nullopt;
        }
    }
    glm::vec3 place = target.IsNull() ? PlaceOf(world, eventEntity) : PlaceOf(world, target);
    switch (event.act) {
    case HouseAct::Door:
    case HouseAct::Slam: {
        const std::optional<HandDoor> door = game::HandDoorOf(scene, target);
        if (!door.has_value() || door->shut || (event.act == HouseAct::Slam && !door->open)) {
            return std::nullopt;
        }
        place = door->middle + (math::kUp * 1.0f);
        if (glm::distance(door->middle, player.feet) < kDoorClearance) {
            return std::nullopt;
        }
        break;
    }
    case HouseAct::Candle: {
        const scene::ParticleEmitter* emitter = world.TryGet<scene::ParticleEmitter>(target);
        if (emitter == nullptr || !emitter->enabled) {
            return std::nullopt;
        }
        break;
    }
    case HouseAct::Circuit:
        if (!scene.Power().IsOn(event.circuit)) {
            return std::nullopt;
        }
        break;
    case HouseAct::Swap: {
        if (event.last.has_value()) {
            return std::nullopt;
        }
        // All it hides and all it shows, out of her sight: a trail of footprints, a whole room's change.
        const auto unseen = [&](const ecs::Entity entity) {
            return OutOfSight(scene, playerEntity, PlaceOf(world, entity), 0.5f);
        };
        if (!std::ranges::all_of(event.found, unseen) || !std::ranges::all_of(event.shown, unseen)) {
            return std::nullopt;
        }
        const std::vector<ecs::Entity>& some = event.found.empty() ? event.shown : event.found;
        if (!some.empty()) {
            place = PlaceOf(world, some.front());
        }
        break;
    }
    case HouseAct::Sound:
        if (!target.IsNull() && world.Has<game::CreakingFloor>(target) &&
            glm::distance(place, player.feet) < kBoardsClearance) {
            return std::nullopt;
        }
        break;
    case HouseAct::Steps:
    case HouseAct::Exhale:
        break;
    case HouseAct::Bleed:
        if (event.last.has_value()) {
            return std::nullopt;
        }
        break;
    case HouseAct::Sway: {
        const std::optional<float> angle = scene::HangingAngle(scene, target);
        if (!angle.has_value() || *angle > kStill) {
            return std::nullopt;
        }
        break;
    }
    case HouseAct::Flicker:
        if (!event.circuit.empty()) {
            if (!scene.Power().IsOn(event.circuit) || scene.Power().IsFaltering(event.circuit, scene.LightClock())) {
                return std::nullopt;
            }
        } else if (const scene::ParticleEmitter* emitter = world.TryGet<scene::ParticleEmitter>(target);
                   emitter == nullptr || !emitter->enabled) {
            return std::nullopt;
        }
        break;
    case HouseAct::Send:
        // Where she is: whether one of the dead can come is known only as it is sent.
        place = eye;
        break;
    }
    if (glm::distance(place, eye) > event.near) {
        return std::nullopt;
    }
    // What moves before her, as she might turn: a swap checked all it changes above; the dead it sends are checked as
    // they are sent.
    const bool moves = event.act == HouseAct::Door || event.act == HouseAct::Slam || event.act == HouseAct::Candle ||
                       event.act == HouseAct::Bleed;
    if (event.unseen && moves && !OutOfSight(scene, playerEntity, place, 0.5f)) {
        return std::nullopt;
    }
    return Possible{target, place};
}

/// The event done, on its target.
bool Do(scene::Scene& scene, ecs::Entity playerEntity, House& house, HouseEvent& event, const Possible& on,
        const glm::vec3& eye, const glm::vec3& look) {
    ecs::World& world = scene.World();
    const auto play = [&](std::optional<glm::vec3> at, float delay = 0.0f, std::size_t which = 0) {
        if (event.sounds.empty()) {
            return;
        }
        scene.Sounds().Play(event.sounds[which % event.sounds.size()], {.position = at,
                                                                        .volume = event.volume,
                                                                        .maxDistance = event.reach,
                                                                        .ducking = event.ducking,
                                                                        .delay = delay});
    };
    switch (event.act) {
    case HouseAct::Door:
        if (const std::optional<HandDoor> door = game::HandDoorOf(scene, on.target)) {
            game::MoveDoor(scene, on.target, !door->open, false);
        }
        break;
    case HouseAct::Slam:
        // The house exhales as it slams.
        game::MoveDoor(scene, on.target, false, true);
        house.exhaleLeft = kExhaleSeconds;
        break;
    case HouseAct::Candle:
        Snuff(world, on.target);
        play(on.place);
        break;
    case HouseAct::Circuit:
        game::SwitchCircuit(scene, event.circuit, false);
        play(on.place);
        break;
    case HouseAct::Swap:
        Lasting(scene, event, on.target);
        play(on.place);
        break;
    case HouseAct::Sound: {
        const glm::vec3 at =
            event.place == HousePlace::Here ? on.place : PlaceOfSound(event.place, eye, look, Random(house));
        // Of several, any one.
        const float which = event.sounds.size() > 1 ? Random(house) * static_cast<float>(event.sounds.size()) : 0.0f;
        play(at, 0.0f, static_cast<std::size_t>(which));
        break;
    }
    case HouseAct::Steps: {
        // From aside, across the floor above, to stand over her.
        const glm::vec3 above = eye + (math::kUp * kFloorAbove);
        const float angle = Random(house) * 6.2832f;
        const glm::vec3 from = above + (glm::vec3(std::cos(angle), 0.0f, std::sin(angle)) * kStepsFrom);
        for (int step = 0; step < kSteps; ++step) {
            const float along = static_cast<float>(step) / static_cast<float>(kSteps - 1);
            play(glm::mix(from, above, along), static_cast<float>(step) * kStepApart, static_cast<std::size_t>(step));
        }
        break;
    }
    case HouseAct::Exhale:
        house.exhaleLeft = kExhaleSeconds;
        play(std::nullopt);
        break;
    case HouseAct::Send:
        if (!SendZombie(scene, playerEntity, event.near, [&scene, playerEntity](const glm::vec3& place) {
                return OutOfSight(scene, playerEntity, place, 0.5f);
            })) {
            return false;
        }
        play(PlaceOfSound(HousePlace::Near, eye, look, Random(house)));
        break;
    case HouseAct::Bleed:
        for (const ecs::Entity stain : event.found) {
            Show(scene, stain, true);
            if (const scene::Decal* decal = world.TryGet<scene::Decal>(stain)) {
                event.laterIn = std::max(event.laterIn, decal->flowSeconds);
            }
        }
        play(on.place);
        break;
    case HouseAct::Sway:
        scene::Swing(scene, on.target, glm::radians(event.swing), Random(house) * glm::two_pi<float>());
        if (!event.circuit.empty()) {
            scene.Power().Falter(event.circuit, scene.LightClock(), kFlickerMost);
        }
        break;
    case HouseAct::Flicker: {
        const float seconds =
            event.seconds > 0.0f ? event.seconds : glm::mix(kFlickerLeast, kFlickerMost, Random(house));
        if (event.circuit.empty()) {
            Gutter(scene, on.target, seconds);
        } else {
            scene.Power().Falter(event.circuit, scene.LightClock(), seconds);
            event.laterIn = event.endsDark ? seconds : -1.0f;
        }
        play(on.place);
        break;
    }
    }
    return true;
}

/// What comes later of what the house did: the blood that reached the floor drips a while, the lights that faltered
/// die.
void UpdateLater(scene::Scene& scene, float seconds) {
    std::vector<std::string> dying;
    scene.World().Each<HouseEvent>([&](ecs::Entity /*entity*/, HouseEvent& event) {
        const auto passed = [seconds](float& left) {
            if (left < 0.0f) {
                return false;
            }
            left -= seconds;
            return left < 0.0f;
        };
        if (passed(event.laterIn)) {
            if (event.act == HouseAct::Flicker) {
                dying.push_back(event.circuit);
            } else {
                event.stopsIn = kDripSeconds;
            }
        }
        if (event.act != HouseAct::Bleed) {
            return;
        }
        const bool stopped = passed(event.stopsIn);
        for (const ecs::Entity drip : event.shown) {
            if (scene::ParticleEmitter* emitter = scene.World().TryGet<scene::ParticleEmitter>(drip)) {
                emitter->enabled = !stopped && event.stopsIn >= 0.0f;
            }
        }
    });
    for (const std::string& circuit : dying) {
        game::SwitchCircuit(scene, circuit, false);
    }
}

/// What hangs creaks each time it turns back.
void UpdateHanging(scene::Scene& scene) {
    scene.World().Each<HangingSound>([&scene](ecs::Entity entity, HangingSound& hanging) {
        const float angle = scene::HangingAngle(scene, entity).value_or(0.0f);
        const bool rising = angle > hanging.angle;
        if (hanging.rising && !rising) {
            if (const float volume = SwingVolume(hanging.angle); volume > 0.0f) {
                scene.Sounds().Play(hanging.clip, {.position = PlaceOf(scene.World(), entity),
                                                   .volume = hanging.volume * volume,
                                                   .maxDistance = 25.0f});
            }
        }
        hanging.rising = rising;
        hanging.angle = angle;
    });
}

} // namespace

float SwingVolume(float angle) {
    // Under half a degree it is silent; from eight, as loud as it gets.
    return std::clamp((glm::degrees(angle) - 0.5f) / 7.5f, 0.0f, 1.0f);
}

std::optional<HouseAct> HouseActOf(std::string_view name) {
    static constexpr std::array<std::pair<std::string_view, HouseAct>, 12> kActs{{{"door", HouseAct::Door},
                                                                                  {"slam", HouseAct::Slam},
                                                                                  {"candle", HouseAct::Candle},
                                                                                  {"circuit", HouseAct::Circuit},
                                                                                  {"swap", HouseAct::Swap},
                                                                                  {"sound", HouseAct::Sound},
                                                                                  {"steps", HouseAct::Steps},
                                                                                  {"exhale", HouseAct::Exhale},
                                                                                  {"send", HouseAct::Send},
                                                                                  {"bleed", HouseAct::Bleed},
                                                                                  {"sway", HouseAct::Sway},
                                                                                  {"flicker", HouseAct::Flicker}}};
    for (const auto& [text, act] : kActs) {
        if (text == name) {
            return act;
        }
    }
    return std::nullopt;
}

std::optional<game::HouseMood> HouseMoodOf(std::string_view name) {
    for (const game::HouseMood mood : {game::HouseMood::Watching, game::HouseMood::Awake, game::HouseMood::Hostile}) {
        if (game::NameOf(mood) == name) {
            return mood;
        }
    }
    return std::nullopt;
}

std::optional<HouseEvent> ReadHouseEvent(std::string_view name,
                                         const std::function<std::string_view(std::string_view)>& tag) {
    const std::optional<HouseAct> act = HouseActOf(tag("event"));
    if (!act.has_value()) {
        return std::nullopt;
    }
    HouseEvent event{.id = std::string(name), .act = *act};
    event.needs = HouseMoodOf(tag("needs")).value_or(game::HouseMood::Watching);
    event.weight = Number(tag("weight"), event.weight);
    event.cooldown = Number(tag("cooldown"), event.cooldown);
    // What is moved stays moved, and what bled stays: they happen once.
    event.once = tag("once") == "true" || *act == HouseAct::Swap || *act == HouseAct::Bleed;
    event.swing = Number(tag("swing"), event.swing);
    event.seconds = Number(tag("seconds"), event.seconds);
    event.endsDark = tag("ends") == "dark";
    event.cost = Number(tag("cost"), event.cost);
    event.peak = tag("peak") == "true";
    event.startle = Number(tag("startle"), event.startle);
    event.near = Number(tag("near"), event.near);
    event.after = Number(tag("after"), event.after);
    event.unseen = tag("unseen") != "false";
    event.targets = Names(tag("target"));
    event.show = Names(tag("show"));
    event.circuit = std::string(tag("circuit"));
    event.rooms = Names(tag("rooms"));
    event.clip = std::string(tag("clip"));
    event.volume = Number(tag("volume"), event.volume);
    event.reach = Number(tag("reach"), event.reach);
    event.ducking = Number(tag("ducking"), event.ducking);
    const std::string_view place = tag("place");
    event.place = place == "above"    ? HousePlace::Above
                  : place == "behind" ? HousePlace::Behind
                  : place == "near"   ? HousePlace::Near
                                      : HousePlace::Here;
    return event;
}

bool NameMatches(std::string_view target, std::string_view name) {
    if (target.ends_with('*')) {
        return name.starts_with(target.substr(0, target.size() - 1));
    }
    return target == name;
}

glm::vec3 PlaceOfSound(HousePlace place, const glm::vec3& eye, const glm::vec3& look, float turn) {
    glm::vec3 flat{look.x, 0.0f, look.z};
    flat = glm::dot(flat, flat) > 1e-6f ? glm::normalize(flat) : math::kForward;
    const glm::vec3 side{-flat.z, 0.0f, flat.x};
    const float sign = turn < 0.5f ? -1.0f : 1.0f;
    switch (place) {
    case HousePlace::Above:
        return eye + (math::kUp * kFloorAbove) + (side * sign * 1.5f);
    case HousePlace::Behind:
        return eye - (flat * 2.0f) + (side * sign * 0.4f);
    case HousePlace::Near:
        // To a side and back: out of the view, where she must turn to look.
        return eye + (glm::normalize((side * sign) - (flat * 0.6f)) * 5.0f);
    case HousePlace::Here:
        break;
    }
    return eye;
}

bool OutOfSight(scene::Scene& scene, ecs::Entity player, const glm::vec3& place, float radius) {
    ecs::World& world = scene.World();
    const ecs::WorldTransform* eyes = world.TryGet<ecs::WorldTransform>(player);
    const Player* body = world.TryGet<Player>(player);
    if (eyes == nullptr || body == nullptr) {
        return true;
    }
    if (!game::InView(eyes->matrix, kSightVertical, kSightAspect, place, radius, kSightMargin)) {
        return true;
    }
    const glm::vec3 eye{eyes->matrix[3]};
    const glm::vec3 to = place - eye;
    const float distance = glm::length(to);
    if (distance < 0.01f) {
        return false;
    }
    const std::optional<physics::RayHit> hit =
        scene.Physics().CastRay(eye, to / distance, distance, scene.Physics().CharacterBody(body->character));
    return hit.has_value() && hit->distance < distance - radius - 0.3f;
}

float BreathOf(float phase) {
    // In over two fifths of it, out over the next two, then still.
    const float t = phase - std::floor(phase);
    constexpr float kIn = 0.4f;
    constexpr float kOut = 0.8f;
    if (t < kIn) {
        return 0.5f - (0.5f * std::cos(t / kIn * glm::pi<float>()));
    }
    if (t < kOut) {
        return 0.5f + (0.5f * std::cos((t - kIn) / (kOut - kIn) * glm::pi<float>()));
    }
    return 0.0f;
}

void PrepareHouseEvents(scene::Scene& scene) {
    ecs::World& world = scene.World();
    // The draughts as the level placed them, which the house's breath swells.
    std::vector<std::pair<ecs::Entity, glm::vec3>> draughts;
    world.Each<scene::WindVolume>([&](ecs::Entity entity, const scene::WindVolume& wind) {
        if (!world.Has<HouseDraught>(entity)) {
            draughts.emplace_back(entity, wind.velocity);
        }
    });
    for (const auto& [entity, velocity] : draughts) {
        world.Add<HouseDraught>(entity, HouseDraught{velocity});
    }
    std::vector<std::pair<std::string, ecs::Entity>> named;
    world.Each<scene::NodeName>(
        [&named](ecs::Entity entity, const scene::NodeName& name) { named.emplace_back(name.value, entity); });
    std::vector<std::pair<ecs::Entity, HangingSound>> hanging;
    world.Each<HouseEvent>([&](ecs::Entity /*entity*/, HouseEvent& event) {
        const auto find = [&named](const std::vector<std::string>& names) {
            std::vector<ecs::Entity> found;
            for (const std::string& name : names) {
                for (const auto& [value, entity] : named) {
                    if (NameMatches(name, value)) {
                        found.push_back(entity);
                    }
                }
            }
            return found;
        };
        event.found = find(event.targets);
        event.shown = find(event.show);
        if (!event.targets.empty() && event.found.empty()) {
            DAI_LOG_WARNING("house", "{}: none of its targets is in the level", event.id);
        }
        // What a swap shows is not there until it happens.
        if (!event.last.has_value()) {
            for (const ecs::Entity shown : event.shown) {
                Show(scene, shown, false);
            }
            // Nor is the blood on the wall.
            if (event.act == HouseAct::Bleed) {
                for (const ecs::Entity stain : event.found) {
                    Show(scene, stain, false);
                }
            }
        }
        if (event.sounds.empty()) {
            // Steps are the recorded steps on wood (ADR-0189), and loose boards creak as under her feet (ADR-0213);
            // the others, their clip.
            std::vector<std::string> clips;
            if (event.act == HouseAct::Steps && event.clip.empty()) {
                for (int step = 1; step <= kSteps; ++step) {
                    clips.push_back(std::format("Shared/Sounds/Surfaces/step_wood_{}.wav", step));
                }
            } else if (!event.clip.empty()) {
                clips.push_back(event.clip);
            } else if (event.act == HouseAct::Sound &&
                       std::ranges::any_of(event.found, [&world](const ecs::Entity target) {
                           return world.Has<game::CreakingFloor>(target);
                       })) {
                for (int creak = 1; creak <= game::kCreakSounds; ++creak) {
                    clips.push_back(std::format("Shared/Sounds/Surfaces/creak_wood_{}.wav", creak));
                }
            }
            for (const std::string& clip : clips) {
                if (core::Result<audio::ClipHandle> loaded = scene.Sounds().Load(clip)) {
                    event.sounds.push_back(*loaded);
                } else {
                    DAI_LOG_WARNING("house", "{}: {}", event.id, core::Format(loaded.error()));
                }
            }
        }
        if (event.act == HouseAct::Sway && !event.sounds.empty()) {
            for (const ecs::Entity target : event.found) {
                hanging.emplace_back(target, HangingSound{.clip = event.sounds.front(), .volume = event.volume});
            }
        }
    });
    for (const auto& [entity, sound] : hanging) {
        if (!world.Has<HangingSound>(entity)) {
            world.Add<HangingSound>(entity, sound);
        }
    }
}

void UpdateHouseEvents(scene::Scene& scene, ecs::Entity playerEntity, House& house, float seconds) {
    ecs::World& world = scene.World();
    // Its breath, in the draughts: slow, and a gust when it exhales, the flames and the curtains leaning with them.
    house.breath = std::fmod(house.breath + seconds, kBreathSeconds);
    house.exhaleLeft = std::max(house.exhaleLeft - seconds, 0.0f);
    const float exhale =
        house.exhaleLeft > 0.0f ? std::sin(house.exhaleLeft / kExhaleSeconds * glm::pi<float>()) : 0.0f;
    const float swell = BreathOf(house.breath / kBreathSeconds);
    world.Each<HouseDraught, scene::WindVolume>([&](ecs::Entity /*entity*/, const HouseDraught& draught,
                                                    scene::WindVolume& wind) {
        wind.velocity = draught.velocity * (1.0f + (kBreathSwell * swell)) * (1.0f + ((kExhaleFactor - 1.0f) * exhale));
    });
    UpdateLater(scene, seconds);
    UpdateHanging(scene);
    house.decideIn -= seconds;
    if (house.decideIn > 0.0f || !house.mind.MayAct(game::HouseMood::Watching)) {
        return;
    }
    house.decideIn = kDecideEvery;
    const Player& player = world.Get<Player>(playerEntity);
    const ecs::LocalTransform& view = world.Get<ecs::LocalTransform>(playerEntity);
    const glm::vec3 eye = view.translation;
    const glm::vec3 look = view.rotation * math::kForward;

    // Each event, possible or not now, and on which of its targets; one of them chosen by the mind's rules.
    std::vector<ecs::Entity> entities;
    std::vector<game::HouseEventChoice> choices;
    std::vector<std::optional<Possible>> where;
    world.Each<HouseEvent>([&](ecs::Entity entity, const HouseEvent& event) {
        std::optional<Possible> possible;
        if (house.mind.MayAct(event.needs)) {
            if (event.found.empty() && event.targets.empty()) {
                possible = PossibleOn(scene, playerEntity, event, entity, {}, eye, player, house.progress);
            } else if (!event.found.empty()) {
                // From a random one of its targets, the first possible.
                const auto first = static_cast<std::size_t>(Random(house) * static_cast<float>(event.found.size()));
                for (std::size_t index = 0; index < event.found.size() && !possible.has_value(); ++index) {
                    possible =
                        PossibleOn(scene, playerEntity, event, entity,
                                   event.found[(first + index) % event.found.size()], eye, player, house.progress);
                }
            }
        }
        entities.push_back(entity);
        where.push_back(possible);
        choices.push_back({.needs = event.needs,
                           .weight = event.weight,
                           .cooldown = event.cooldown,
                           .last = event.last,
                           .once = event.once,
                           .possible = possible.has_value()});
    });
    const std::optional<std::size_t> chosen =
        game::ChooseEvent(choices, house.mind.Mood(), house.mind.Clock(), Random(house));
    if (!chosen.has_value()) {
        return;
    }
    HouseEvent& event = world.Get<HouseEvent>(entities[*chosen]);
    const Possible& on = *where[*chosen];
    if (!Do(scene, playerEntity, house, event, on, eye, look)) {
        return;
    }
    event.last = house.mind.Clock();
    event.lastTarget = on.target.IsNull() ? std::string{} : NameOf(world, on.target);
    house.mind.Acted(event.cost, event.peak);
    house.startle += event.startle;
    if (HerBody* her = world.TryGet<HerBody>(playerEntity)) {
        her->startle = std::max(her->startle, event.startle);
        // After the gasp, if she says anything.
        her->remarks.Ask(event.act == HouseAct::Slam ? game::Remark::Slam : game::Remark::House, kSaysAfter);
    }
    DAI_LOG_INFO("house", "{}{}{} ({} house, her fear {:.2f})", event.id, event.lastTarget.empty() ? "" : ": ",
                 event.lastTarget, game::NameOf(house.mind.Mood()), player.fear);
}

void UpdateHouseGrades(ecs::World& world, game::HouseMood mood, bool active, float seconds) {
    const float step = seconds / kHouseGradeSeconds;
    world.Each<HouseGrade, scene::ColorGradeVolume>(
        [&](ecs::Entity /*entity*/, HouseGrade& grade, scene::ColorGradeVolume& volume) {
            const float target = active && mood >= grade.needs ? 1.0f : 0.0f;
            grade.weight =
                target > grade.weight ? std::min(grade.weight + step, target) : std::max(grade.weight - step, target);
            volume.weight = grade.weight;
        });
}

void MakeAllStages(scene::Scene& scene) {
    scene.World().Each<HouseEvent>([&scene](ecs::Entity /*entity*/, HouseEvent& event) {
        if (event.act == HouseAct::Swap && event.after > 0.0f) {
            Lasting(scene, event, {});
            event.last = 0.0f;
        }
    });
}

void SaveHouseEvents(scene::Scene& scene, scene::SaveData& data) {
    scene.World().Each<HouseEvent>([&data](ecs::Entity /*entity*/, const HouseEvent& event) {
        if (event.last.has_value()) {
            data.Put("house.event." + event.id, static_cast<double>(*event.last));
            data.Put("house.event." + event.id + ".target", event.lastTarget);
        }
    });
}

void LoadHouseEvents(scene::Scene& scene, const scene::SaveData& data) {
    ecs::World& world = scene.World();
    PrepareHouseEvents(scene);
    world.Each<HouseEvent>([&](ecs::Entity /*entity*/, HouseEvent& event) {
        const std::optional<double> last = data.Number("house.event." + event.id);
        if (!last.has_value()) {
            return;
        }
        event.last = static_cast<float>(*last);
        event.lastTarget = data.Text("house.event." + event.id + ".target").value_or("");
        ecs::Entity target;
        for (const ecs::Entity found : event.found) {
            if (NameOf(world, found) == event.lastTarget) {
                target = found;
            }
        }
        Lasting(scene, event, target);
    });
}

} // namespace sandbox
