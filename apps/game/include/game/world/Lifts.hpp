// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/audio/Audio.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/SaveGame.hpp>
#include <daidalos/scene/Scene.hpp>

#include <glm/vec3.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Carrier.hpp"

// Lifts (ADR-0219): a mover of the level (ADR-0218) that is called to its landings and sent from inside by buttons,
// with doors or without.
namespace game {

/// A lift, on a level entity with a mover tagged "lift". Its landings are the mover's stops.
struct Lift {
    /// The power circuit it runs on (the "power" tag): cut, it stands where it is. Empty: it always runs.
    std::string circuit;
    /// The key its buttons ask for (the "key" tag), or none.
    std::string key;
    /// Seconds its doors stand open (the "wait" tag).
    float wait = 4.0f;
    /// The landings it was called to and has not served, one for each stop.
    std::vector<bool> calls;
    /// It serves the landings towards its last stop, then those back.
    bool up = true;
    /// How far its doors are open, from 0 to 1, at the landing it stands at.
    float open = 0.0f;
    bool opening = false;
    /// Seconds its doors have stood open.
    float stood = 0.0f;
    /// Someone inside pressed a button: it waits no longer than it must.
    bool hurried = false;
    /// It left a landing, and has not reached the next.
    bool riding = false;
    /// Something stopped it, and it goes back to the landing it left: it forgot its calls.
    bool turnedBack = false;
    /// Its power was cut on the way.
    bool cut = false;
    bool hasDoors = false;
};

/// A leaf of a lift's doors, on an entity tagged "lift_door": the car's, under the lift in the hierarchy, or a
/// landing's, which names its lift and its stop. It slides by its "travel" tag, in its parent's axes, in meters.
struct LiftDoor {
    daidalos::ecs::Entity lift;
    std::optional<std::uint32_t> stop;
    glm::vec3 closed{0.0f};
    glm::vec3 travel{0.0f};
    /// The box it fills when closed, in its own frame.
    glm::vec3 low{0.0f};
    glm::vec3 high{0.0f};
};

/// A button of a lift, on an entity tagged "lift_button": at a landing, it calls the lift there; inside, it sends it to
/// its stop, or to the next one if it names none, as the only button of a platform between two landings.
struct LiftButton {
    daidalos::ecs::Entity lift;
    std::optional<std::uint32_t> stop;
    bool inside = false;
    /// The text key of where it goes (the "label" tag), which the prompt says.
    std::string label;
};

/// What a lift did, for its sounds and captions.
struct LiftEvent {
    enum class Kind : std::uint8_t { Left, Arrived, Blocked, DoorsOpen, DoorsClose };
    Kind kind = Kind::Left;
    daidalos::ecs::Entity lift;
};

/// The landing a lift goes to next, as lifts do: those called on its way first, nearest first, then those on the way
/// back. along is where each stop is on its way, at and speed where it is and how fast it goes; one it can no longer
/// stop at is left for the way back. Turns up when it turns. None: it was not called.
[[nodiscard]] std::optional<std::uint32_t> NextLanding(const std::vector<bool>& calls, std::span<const float> along,
                                                       float at, float speed, float acceleration, bool& up);

/// What pressing a button did.
enum class LiftAnswer : std::uint8_t { Called, NoPower, Locked };
/// Presses a button of a lift: its call is remembered until it is served.
LiftAnswer PressLiftButton(daidalos::ecs::World& world, daidalos::ecs::Entity button, const Carrier& carrier,
                           const daidalos::scene::PowerCircuits& power);

/// Every lift's step, after the movers have moved: its doors, which let it go only once they are shut and close on no
/// one, and where it goes next. standing is where people's feet are.
void StepLifts(daidalos::ecs::World& world, const daidalos::physics::PhysicsWorld& physics,
               const daidalos::scene::PowerCircuits& power, std::span<const glm::vec3> standing, float step,
               std::vector<LiftEvent>& events);

/// Their sounds, as a component of the player's entity; without it, they are silent.
struct LiftSounds {
    daidalos::audio::ClipHandle motor;
    daidalos::audio::ClipHandle stop;
    daidalos::audio::ClipHandle chime;
    daidalos::audio::ClipHandle button;
    daidalos::audio::ClipHandle doorStart;
};
/// Loads them from the directory of the interactions' sounds, which ends in a slash.
[[nodiscard]] LiftSounds LoadLiftSounds(daidalos::scene::Scene& scene, std::string_view directory);

/// The lifts of a scene: StepLifts, and what is heard of them. listener is the player's entity.
void UpdateLifts(daidalos::scene::Scene& scene, daidalos::ecs::Entity listener, std::span<const glm::vec3> standing,
                 float step);

/// Makes a lift, a door or a button of an entity's tags, once the level is made. False when the tags are none of these.
/// A door and a button name their lift by its entity's name.
[[nodiscard]] bool AddLiftPart(daidalos::ecs::World& world, daidalos::ecs::Entity entity,
                               const daidalos::scene::Tags& tags);
/// Once all are made: which door and which button is whose.
void JoinLifts(daidalos::ecs::World& world);

/// Where the lifts stop, for the map.
[[nodiscard]] std::vector<glm::vec3> LiftLandings(daidalos::ecs::World& world);

/// A lift into a save under a prefix, and back. Where it is on its way is the mover's to save.
void SaveLift(const Lift& lift, const std::string& prefix, daidalos::scene::SaveData& data);
void LoadLift(Lift& lift, const std::string& prefix, const daidalos::scene::SaveData& data);

} // namespace game
