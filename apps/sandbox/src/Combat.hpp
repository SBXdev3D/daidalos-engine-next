// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Footwork.hpp>
#include <daidalos/core/Result.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/input/ActionMap.hpp>
#include <daidalos/input/InputState.hpp>
#include <daidalos/scene/SaveGame.hpp>
#include <daidalos/scene/Scene.hpp>

#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "AimAssist.hpp"
#include "Factory.hpp"

namespace sandbox {

// Weapons, zombies and wounds: the fighting of the demo (docs/DEMO.md). Zombies go straight for the
// player they see, with no path finding.

/// Loads the sounds of the fight, and puts the weapons in the player's hands. Their models are found
/// under Shared/. Missing models leave the weapons invisible, with a warning. The player's voice is the
/// directory's under the assets (ADR-0192, FactoryOptions::voice), or the factory's.
void SetUpCombat(daidalos::scene::Scene& scene, daidalos::ecs::Entity player, std::string_view voice = {});

/// The arms of a weapon's model without the weapon (ADR-0239), held where they hold it, of no size until they are
/// shown. Null when the model cannot be loaded.
daidalos::ecs::Entity AddBareArms(daidalos::scene::Scene& scene, daidalos::ecs::Entity player, WeaponKind weapon,
                                  const std::string& path);

/// Holds a weapon as another model (ADR-0178): the weapon with the hands that hold it, for a first person. The model
/// stands where the weapon's own did, in the weapon's space, and plays the clips of the same names. path is under the
/// asset root. Returns the model's root, which carries its animator; a null entity when the model cannot be loaded,
/// which leaves the weapon as it was.
daidalos::ecs::Entity HoldWeaponAs(daidalos::scene::Scene& scene, daidalos::ecs::Entity player, WeaponKind weapon,
                                   const std::string& path);

/// What a zombie is besides its model. ragdoll is the model's .ragdoll.json file under the asset root (ADR-0131):
/// it falls as one when it dies, or plays its die clip without one. creature names its breed ("dog", or the dead:
/// ADR-0149), and pack the others it calls when it sees the player. wakes names what wakes it (ADR-0162): until
/// then it is nowhere, unseen and thinking of nothing; wakesAt is where it stands when it wakes, if not where it
/// waited. home is the middle of where a leashed breed stays (ADR-0165), if not where the level put it. drops names
/// the level's entity that lies where it died from then on, its origin dropsLift metres over the floor, and dies the
/// sequence its death plays, a file under the asset root.
struct ZombieSetup {
    std::string ragdoll;
    std::string creature;
    std::string pack;
    std::string wakes;
    std::optional<glm::vec3> wakesAt;
    std::optional<glm::vec3> home;
    std::string drops;
    float dropsLift = 0.05f;
    std::string dies;
    /// It lies on the floor as one of the dead (ADR-0166), seen, until the player comes within risesWithin meters,
    /// shoots it, or a sequence says "wake" and its wakes name: it then gets up, and hunts.
    bool lies = false;
    float risesWithin = 0.0f;
    /// Felled with its head on, the seconds until it gets up again (ADR-0221), 0 for one that stays down; its
    /// breed's own time without it.
    std::optional<float> rests;
};

/// Puts the flesh at a character's cuts out of sight (ADR-0227): for one that stands whole and stays so.
void HideCutEnds(daidalos::ecs::World& world, daidalos::ecs::Entity model);

/// Makes a zombie of a level node standing on the floor, with its model as a child. patrol is the
/// legacy list of points to walk between, "x:y:z|x:y:z" in legacy units from where it stands.
void AddZombie(daidalos::scene::Scene& scene, daidalos::ecs::Entity node, daidalos::ecs::Entity model,
               std::string_view patrol, ZombieSetup setup = {});

/// What a weapon does, for those who count with it (ADR-0167): the damage of a shot, and the rounds it holds.
struct WeaponNumbers {
    int damage = 0;
    int magazine = 0;
};
[[nodiscard]] WeaponNumbers NumbersOf(WeaponKind weapon);

/// Gives the player the rifle, loaded. A second one only brings its rounds.
void GiveRifle(Player& player);
/// Adds rounds to what the player carries for a weapon, up to what can be carried.
void AddAmmo(Player& player, WeaponKind weapon, int rounds);

/// The player asks for the weapon put away (ADR-0188) to be drawn: it comes up in the hands, as a switch brings one,
/// once no cinematic has the camera. Nothing for a weapon already in hand. Held until the first of the dead
/// (Player::weaponHeld, ADR-0191), it stays put away, and the player says why.
void DrawWeapon(Player& player);
/// The game lets the weapon put away go and brings it up (ADR-0191): a scene's "draw", the first zombie that hunts.
void FreeWeapon(Player& player);

/// How she shakes free of what holds her (ADR-0222), on every frame, so that no push is missed: left and right in turn,
/// or the action button held.
void ShakeFree(daidalos::scene::Scene& scene, daidalos::ecs::Entity player, const daidalos::input::InputState& input,
               const daidalos::input::ActionMap& actions, bool byHolding, float delta);

/// Firing, reloading and switching, on every frame, so that no press is missed. A weapon put away is drawn by a
/// pull of the trigger, which fires nothing.
void UpdateWeapons(daidalos::scene::Scene& scene, daidalos::ecs::Entity player,
                   const daidalos::input::InputState& input, const daidalos::input::ActionMap& actions, float delta);

/// Fires the shot cues the level's sequences played (ADR-0129), as the player's weapon of that name would, from
/// an unseen gun: heard where it is fired, landing as the player's shots land. It hurts no zombie.
void FireCueShots(daidalos::scene::Scene& scene, daidalos::ecs::Entity player);

/// The middle of the weak point (ADR-0165) a look finds, from a point along a direction of length one, no further
/// than reach metres: the first on its way, on the side of its body that faces the look. A third-person camera
/// aims there: its centre sees past a sac that stands out of the body, and the shot leaves from elsewhere.
[[nodiscard]] std::optional<glm::vec3> WeakPointSeen(daidalos::scene::Scene& scene, const glm::vec3& from,
                                                     const glm::vec3& direction, float reach);

/// Wakes the zombies that wait for this name (ADR-0162): each is seen from then on, where it was told to stand,
/// and comes for the player.
void WakeZombies(daidalos::scene::Scene& scene, daidalos::ecs::Entity player, std::string_view name);

/// The dead that are up within so many metres of a place, on its floor, fall at once, as if shot (ADR-0209): the bot
/// walks the house, and does not fight for it.
void FellZombies(daidalos::scene::Scene& scene, const glm::vec3& place, float within);

/// The house sends one of its dead (ADR-0196): the nearest that idles out of her sight (unseen says what is), from
/// kSentFrom to within meters of her, goes to where she is as to a noise it heard. Whether one was sent.
bool SendZombie(daidalos::scene::Scene& scene, daidalos::ecs::Entity player, float within,
                const std::function<bool(const glm::vec3&)>& unseen);

/// What the zombies see, decide and do, on every fixed step.
void UpdateZombies(daidalos::scene::Scene& scene, daidalos::ecs::Entity player, float step);

/// The legs of a body on the investigator's rig, and the clips it walks and stands in (ADR-0214).
[[nodiscard]] daidalos::animation::FootworkOptions FeetOfPeople();

/// The chest, the head and the arms of a body on that rig, and the clips whose pace is uneven (ADR-0235).
[[nodiscard]] daidalos::animation::LivelinessOptions LifeOfPeople(const glm::vec3& forward, std::uint32_t seed);

/// Draws the zombies between their last two fixed steps.
void PlaceZombies(daidalos::scene::Scene& scene);

/// Where the zombies that are not dead are, at their feet: one in a doorway keeps its leaf open (ADR-0180).
[[nodiscard]] std::vector<glm::vec3> ZombiePlaces(daidalos::scene::Scene& scene);
/// What a gamepad's aim is helped onto (ADR-0192): the chests of the zombies awake and not dead, within
/// kAimAssistRange of the eye and seen from it, past the body ignored (the player's own).
[[nodiscard]] std::vector<AimTarget> AimTargets(daidalos::scene::Scene& scene, const glm::vec3& eye,
                                                daidalos::physics::BodyId ignore);
/// Whether a body is a zombie's: a first person's weapon makes room for a wall, not for what it shoots (ADR-0177).
[[nodiscard]] bool IsZombie(daidalos::scene::Scene& scene, daidalos::physics::BodyId body);
/// Hides the weapons in hand, for a photo (ADR-0077); the next frame of play shows them again.
void HideWeapons(daidalos::scene::Scene& scene, daidalos::ecs::Entity player);

/// How tense the moment is (ADR-0068), from 0 to 1, and how many zombies hunt the player: from the zombies
/// chasing the player, the nearer the tenser, and those waiting nearby.
struct Threat {
    float tension = 0.0f;
    int hunting = 0;
    /// Meters to the nearest that is up and has not found her (ADR-0236).
    std::optional<float> unaware;
};
/// The zombies' part of a saved game (ADR-0072), by their save keys.
void SaveZombies(daidalos::scene::Scene& scene, daidalos::scene::SaveData& data);
void LoadZombies(daidalos::scene::Scene& scene, const daidalos::scene::SaveData& data);

[[nodiscard]] Threat ZombieThreat(daidalos::scene::Scene& scene, const glm::vec3& feet);

} // namespace sandbox
