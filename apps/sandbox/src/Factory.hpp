// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/ecs/World.hpp>
#include <daidalos/input/ActionMap.hpp>
#include <daidalos/input/Rumble.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/scene/AssetLibrary.hpp>
#include <daidalos/scene/Level.hpp>
#include <daidalos/scene/Scene.hpp>

#include <game/Flashlight.hpp>
#include <game/House.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Controls.hpp"
#include "Inventory.hpp"
#include "Map.hpp"
#include "Use.hpp"

namespace sandbox {

// The flashlight's beam is the shared game library's (ADR-0140).
using game::DrainFlashlight;
using game::FlashlightAim;
using game::FlashlightBrightness;
using game::FlashlightState;
using game::kLowBattery;
using game::SwayFlashlight;

// The demo game, on the level of the original Daidalos demo (docs/DEMO.md). What is here belongs to
// this game, not to the engine.

enum class WeaponKind : std::uint8_t { Handgun, Rifle };
inline constexpr std::size_t kWeaponKinds = 2;

/// Rounds the handgun's magazine holds: a compact 9 mm pistol's (ADR-0177).
inline constexpr int kHandgunMagazine = 15;

/// Rounds in the weapon, and the ones the player carries for it.
struct WeaponState {
    bool owned = false;
    int magazine = 0;
    int reserve = 0;
};

/// The particle effects that the game's code spawns, loaded from their files with the level's assets
/// (ADR-0053), as a component of the camera entity. The level's emitters name their own files.
struct ParticleEffects {
    daidalos::renderer::ParticleEffectHandle blood;
    /// Drops thrown out of a wound, and those that fall from one that bleeds (ADR-0185): they stain where they land,
    /// by their files' "hitDecal".
    daidalos::renderer::ParticleEffectHandle bloodDrops;
    daidalos::renderer::ParticleEffectHandle bloodDrip;
    daidalos::renderer::ParticleEffectHandle sparks;
    daidalos::renderer::ParticleEffectHandle gunSmoke;
    daidalos::renderer::ParticleEffectHandle muzzleFlash;
    /// Thrown out of the weapon's side at each shot (ADR-0053).
    daidalos::renderer::ParticleEffectHandle casings;
    /// Where a shot lands, by what it hits (ADR-0053): dust, and chips of stone, splinters of wood, glass.
    daidalos::renderer::ParticleEffectHandle impactDust;
    daidalos::renderer::ParticleEffectHandle impactChips;
    daidalos::renderer::ParticleEffectHandle impactSplinters;
    daidalos::renderer::ParticleEffectHandle impactGlass;
    /// Curling out of a hot barrel after a shot, at a rate the game sets (ADR-0053).
    daidalos::renderer::ParticleEffectHandle barrelSmoke;
    /// A spark of light where the flashlight's beam catches an item, to find it by in the dark.
    daidalos::renderer::ParticleEffectHandle glint;
    /// What shots leave on surfaces (ADR-0060): holes in stone and metal, and blood behind what they go through.
    daidalos::rhi::TextureHandle hole;
    daidalos::rhi::TextureHandle holeNormal;
    daidalos::rhi::TextureHandle holeMetal;
    daidalos::rhi::TextureHandle bloodSplatter;
    /// What a shot throws on a wall behind, drawn out along its way, and what a body that fell lies in (ADR-0185).
    daidalos::rhi::TextureHandle bloodSpray;
    daidalos::rhi::TextureHandle bloodPool;
};

/// What the level's bodies are made of, by body, from their materials' surface (ADR-0053): "concrete",
/// "metal", "wood", "glass". A body that is not here is of no known surface. A component of the camera entity.
/// Saves the factory as it is: the engine's part, then the player, the pickups left, the doors and the zombies
/// (ADR-0072).
[[nodiscard]] daidalos::core::Result<void> SaveGame(daidalos::scene::Scene& scene, const std::filesystem::path& file);
/// Puts a factory just made back to a save.
[[nodiscard]] daidalos::core::Result<void> LoadGame(daidalos::scene::Scene& scene, const std::filesystem::path& file);

/// The sound of a shot landing on a surface (ADR-0067), where it lands; the player holds the sounds.
void PlayImpact(daidalos::scene::Scene& scene, daidalos::ecs::Entity player, std::string_view surface,
                const glm::vec3& position);

struct BodySurfaces {
    std::unordered_map<std::uint32_t, std::string> surfaces;

    [[nodiscard]] std::string_view Of(daidalos::physics::BodyId body) const {
        const auto found = surfaces.find(body.value);
        return found == surfaces.end() ? std::string_view{} : std::string_view(found->second);
    }
};

/// Slots of the item box (ADR-0150).
inline constexpr std::size_t kBoxSlots = 48;

/// Meters walked between two footsteps, unless a view sets its own stride: the original demo's.
inline constexpr float kStepDistance = 2.45f;

/// Seconds a wound's flash lasts, the world muffled meanwhile, and the side it came from shows (ADR-0085, ADR-0187).
inline constexpr float kHurtFlash = 0.35f;
inline constexpr float kHurtMarker = 1.2f;

/// What a first-person view adds to the player's eyes (ADR-0177): the head's own motion as the body walks, lands,
/// breathes and is hit. The offset is in the space of the way the player faces: x to the right, y up, z back.
/// Shots follow it, since they go where the eyes look.
struct ViewMotion {
    glm::vec3 offset{0.0f};
    float yaw = 0.0f;
    float pitch = 0.0f;
    float roll = 0.0f;
};

/// What it adds to the weapon in hand, in the camera's space: meters, and radians of pitch, yaw and roll. aim is how
/// far the weapon is raised to the eye, from 0 at the hip to 1 with its sights on the centre of the view.
struct HoldMotion {
    glm::vec3 offset{0.0f};
    glm::vec3 turn{0.0f};
    float aim = 0.0f;
    /// The view takes the weapon through a reload itself (ADR-0178), where its hands are seen at work: the game adds
    /// no dip of its own.
    bool reloads = false;
};

/// How the player's body moves. The defaults are the factory's, after the original demo: a Doom pace, a speed reached
/// at once and a slow fall.
struct Movement {
    /// Meters a second at a walk, and how much faster running is.
    float walkSpeed = 3.5f;
    float runFactor = 1.7f;
    /// Meters a second gained each second towards the speed asked for, and lost when stopping (ADR-0177); 0 for at
    /// once. airControl is the share of both in the air.
    float acceleration = 0.0f;
    float braking = 0.0f;
    float airControl = 1.0f;
    /// The speed a jump starts up at, what pulls it down, and the speed of a fall that is heard to land.
    float jumpSpeed = 3.5f;
    float gravity = 7.0f;
    float landingSpeed = 4.0f;
    /// Running goes forward: sideways it is slower, and backwards it is a walk.
    bool runsForward = false;
};

/// The player's state, as a component of the camera entity.
struct Player {
    daidalos::physics::CharacterHandle character;
    /// Where the feet were after the last two fixed steps: the camera draws in between.
    glm::vec3 previousFeet{0.0f};
    glm::vec3 feet{0.0f};
    float verticalSpeed = 0.0f;
    float eyeHeight = 1.5f;
    bool crouching = false;
    /// Presses last one frame, and fixed steps do not run on every frame: they wait here.
    bool jumpPressed = false;
    bool interactPressed = false;
    /// What the action button would be used on now (ADR-0180), and the door it was just used on, which the doors'
    /// step opens or closes.
    Use use;
    daidalos::ecs::Entity usedDoor;
    /// What lies in the level is taken with the action button, not by walking up to it.
    bool takesByHand = false;
    float yaw = 0.0f;
    float pitch = 0.0f;
    int health = 80;
    int armor = 0;
    /// The hard difficulty (ADR-0167): a blow takes more. The level is built for it, and a save keeps it.
    bool hard = false;
    /// The handgun comes loaded, with nothing to reload it.
    std::array<WeaponState, kWeaponKinds> weapons{{{true, kHandgunMagazine, 0}, {}}};
    WeaponKind weapon = WeaponKind::Handgun;
    /// Seconds before the weapon can fire again, or finishes its reload or its switch.
    float weaponBusy = 0.0f;
    bool reloading = false;
    /// Seconds into the switch to the current weapon: the old one goes down, the new one comes up.
    float switching = 0.0f;
    /// The weapon is put away (ADR-0188): none is in the hands and none fires until it is drawn (DrawWeapon).
    bool holstered = false;
    /// The weapon put away is held there (ADR-0191): the player cannot draw it until the game lets it go, when the
    /// first of the dead shows (FreeWeapon). The manor starts so; the factory with the weapon in hand.
    bool weaponHeld = false;
    /// It was asked to be drawn: it comes up once no cinematic has the camera, so that it is seen to.
    bool drawWanted = false;
    /// The trigger that drew it is still held: it fires once let go and pulled again.
    bool drawnByTrigger = false;
    bool dead = false;
    /// Seconds left of the flash of a wound.
    float hurtTime = 0.0f;
    /// Where the last wound came from, in the world, while its side shows (ADR-0085, ADR-0187).
    glm::vec3 hurtFrom{0.0f};
    bool hurtFromKnown = false;
    float hurtMarker = 0.0f;
    /// Radians the last shots kicked the view up, which spring back (ADR-0085).
    float recoil = 0.0f;
    /// Seconds since the last shot: the weapon in hand kicks back, and settles.
    float sinceShot = 10.0f;
    int kills = 0;
    int zombieCount = 0;
    /// Pickups taken, out of those the level had (ADR-0084).
    int items = 0;
    int itemCount = 0;
    /// The player reached the way out: a sequence's "exit" event (ADR-0084).
    bool escaped = false;
    bool hasFlashlight = false;
    bool flashlightOn = false;
    /// Its sway, battery and faults (ADR-0058).
    FlashlightState torch;
    /// Its beam's candela on a full battery: the game's (ADR-0187).
    float flashlightCandela = 0.0f;
    /// The loose object in the player's hands (ADR-0073), carried in front of the eyes; firing throws it.
    daidalos::physics::BodyId held;
    /// Fire was pressed while holding: the object is thrown, and the weapon waits for the next press.
    bool throwPressed = false;
    /// Where the camera looked last frame, from which the beam's lag follows a turn.
    glm::vec2 lastLook{0.0f};
    /// Lights that follow the camera, as its children.
    daidalos::ecs::Entity flashlight;
    daidalos::ecs::Entity muzzleFlash;
    /// Seconds left of the light of the last shot.
    float muzzleFlashTime = 0.0f;
    /// Seconds of smoke left in the barrel of the weapon in hand: each shot adds some, and it cools.
    float barrelHeat = 0.0f;
    bool hasRedCard = false;
    /// What another game's view changes (ADR-0145): the manor's third person fires only while aiming, at the point its
    /// camera's centre sees, with a spread its reticle sets, and walks slower while it aims. The factory leaves them.
    bool mayFire = true;
    std::optional<glm::vec3> aimPoint;
    float spreadScale = 1.0f;
    float speedScale = 1.0f;
    bool showCrosshair = true;
    /// What a first-person view changes (ADR-0177): the head's motion and the weapon's, how the body moves, running
    /// or not, how fast the view turns, and how loud a step is. The factory leaves them.
    ViewMotion view;
    HoldMotion hold;
    /// How the eyes come to a stance's height: as by a spring of this many turns a second (SettleEyes), or at the
    /// factory's steady pace at 0. eyeVelocity is the spring's.
    float eyeSpring = 0.0f;
    float eyeVelocity = 0.0f;
    /// Meters the eyes are still under, or over, where a stair's step put the feet: as after the last two fixed
    /// steps, like the feet, so that the two cancel on the frame the step is taken.
    float previousEyeLag = 0.0f;
    float eyeLag = 0.0f;
    std::optional<Movement> movement;
    bool mayRun = true;
    /// Whether the player can jump (ADR-0192, FactoryOptions::jumps): the manor's cannot.
    bool mayJump = true;
    /// A run the button switched on, when it switches (RunMode::Toggle, ADR-0192): until the player stops, crouches
    /// or presses it again.
    bool runToggled = false;
    /// Whether the player runs, as the last fixed step moved them: for the view, the breath, the steps.
    bool running = false;
    /// How out of breath the player is, from 0 to 1 (ADR-0192): up once the player has run a while, down a while
    /// after. runTime is the seconds run, less what rest gave back.
    float winded = 0.0f;
    float runTime = 0.0f;
    float lookScale = 1.0f;
    float stepVolume = 1.0f;
    /// Steps walked: the whole part counts the footsteps, the rest is how far through the next one the feet are, each
    /// stride meters long. As it was after the last two fixed steps, like the feet.
    double previousGait = 0.0;
    double gait = 0.0;
    float stride = kStepDistance;
    /// How fast the body goes across the ground, which Movement::acceleration brings to the speed asked for.
    glm::vec3 walkVelocity{0.0f};
    /// The keys the player carries, by name (ADR-0141), which open the doors that name them. With an inventory, they
    /// are its keys.
    std::vector<std::string> keys;
    /// The manor's inventory (ADR-0150), or none in the factory, whose pickups are used as they are taken. The
    /// weapons it holds are the ones owned, its rounds their reserves.
    std::optional<Inventory> inventory;
    /// What the item boxes hold: one store, whichever box of the house opens it.
    Inventory box{kBoxSlots};
    /// The player opened an item box on the last step, or asked for the inventory: the game's screen shows it.
    bool atBox = false;
    bool wantsInventory = false;
    /// The slot to inspect as the inventory opens, for captures that send no input.
    std::optional<std::size_t> inspectSlot;
    /// The map (ADR-0151): the level's rooms, those the player has been in, and the floors whose map they found. The
    /// player asked for it on the last step.
    std::vector<MapRoom> mapRooms;
    std::vector<std::string> visitedRooms;
    std::vector<int> maps;
    bool wantsMap = false;
    /// The player sat down at a typewriter on the last step (ADR-0152).
    bool atTypewriter = false;
    /// The files read (ADR-0166): notes and letters, by their names, the first found first. The player asked for
    /// them on the last step, or read one, which the files' screen opens on.
    std::vector<std::string> files;
    bool wantsFiles = false;
    std::string openFile;
    /// Last thing that happened, and how long it stays on screen, in seconds.
    std::string message;
    float messageTime = 0.0f;
    /// A shake of the gamepad asked for since the last frame (ADR-0076): a shot, a wound. The strongest wins.
    struct Kick {
        float low = 0.0f;
        float high = 0.0f;
        float seconds = 0.0f;
    } kick;
    /// Where the heartbeat the gamepad gives under tension is in its beat, from 0 to 1.
    float heartbeat = 0.0f;
    /// How afraid she is, from 0 to 1 (ADR-0194): the dead about, the dark, her wounds, what startled her. Kept in a
    /// game whose house has a mind.
    float fear = 0.0f;
};

/// The house's mind (ADR-0194), on the player's entity in a game that has one, the manor: what it measures of her,
/// and when it last did what.
struct House {
    game::HouseMind mind;
    /// The house has woken: a sequence's "house" event, in the manor the front door's slam. Saved.
    bool woken = false;
    /// Seconds to the next measure of how dark it is where she stands, and the last: by the lamps alone, from 0 to 1.
    float measureIn = 0.0f;
    float darkness = 0.0f;
    /// Her health last step, so that a blow startles her.
    int health = -1;
    /// For the developer tools: her share of the rooms entered, her noise, and the mood last logged.
    float progress = 0.0f;
    float noise = 0.0f;
    game::HouseMood logged = game::HouseMood::Dormant;
    /// Seconds to the next time the house looks for something to do (ADR-0195), and a startle it gave her, for her
    /// fear's next step.
    float decideIn = 0.0f;
    float startle = 0.0f;
    /// The house breathes (ADR-0195): the seconds into its slow breath, which swells the draughts, and the seconds
    /// left of an exhale, which blows them harder.
    float breath = 0.0f;
    float exhaleLeft = 0.0f;
    /// In the quiet: awake, with no dead about, out of the safe rooms. The score falls to a murmur, and only the house
    /// is heard.
    bool quiet = false;
    /// For a developer's test (ADR-0195): as if she had been through the whole house, so that every stage may come.
    bool restless = false;
    /// For the random choices: which event, which target, which side.
    std::uint32_t seed = 0x9E3779B9u;
};

/// The speed across the ground after a fixed step, from the one before towards the one asked for: at once without an
/// acceleration, else by it, by the braking when slowing down, and by their share in the air.
[[nodiscard]] glm::vec3 WalkVelocity(const glm::vec3& current, const glm::vec3& wanted, const Movement& movement,
                                     bool grounded, float step);
/// The eyes' height a moment later, pulled to a stance's as by a spring of frequency turns a second, damped enough
/// to settle a little past it and come back (ADR-0177).
void SettleEyes(float& height, float& velocity, float target, float frequency, float delta);
/// The share of the run's extra speed a direction gets, from where the body faces: all of it everywhere, or, when
/// running goes forward, all of it ahead and none sideways or back.
[[nodiscard]] float RunShare(const glm::vec3& wish, const glm::vec3& facing, const Movement& movement);

/// Whether the player carries a key.
[[nodiscard]] inline bool HasKey(const Player& player, std::string_view key) {
    return std::ranges::find(player.keys, key) != player.keys.end();
}

/// The inventory's sizes (ADR-0150, ADR-0184): its slots at first, three rows of three; those each hip pouch adds, a
/// row; the most it grows to; and the item box's.
inline constexpr std::size_t kStartSlots = 9;
inline constexpr std::size_t kPouchSlots = 3;
inline constexpr std::size_t kMostSlots = 15;

/// The slots of an inventory read from a saved game: those a game starts with at least, and whole rows, for a game
/// saved when there were six and a pouch gave two (before ADR-0184).
[[nodiscard]] constexpr std::size_t SavedSlots(std::size_t saved) {
    const std::size_t slots = saved > kStartSlots ? saved : kStartSlots;
    return slots + ((kPouchSlots - (slots % kPouchSlots)) % kPouchSlots);
}

/// Keeps the player's weapons and keys to what the inventory holds (ADR-0150): the rounds a reload took from a
/// weapon's reserve leave the inventory, a weapon is owned while it is carried, and the keys are its keys. Nothing
/// without an inventory.
void SyncInventory(Player& player);
/// After the inventory changed by hand, on its screen: the reserves become the rounds carried.
void ReadInventory(Player& player);
/// Uses the item in a slot: heals, or takes up a weapon. False when it does nothing.
bool UseItem(Player& player, std::size_t slot);
/// Puts items in the inventory from a list, "id" or "id:count" separated by spaces or commas, as the manor.give setting
/// does for tests; returns what did not fit. "map.<floor>" gives a floor's map, "room.<id>" a room been in
/// (ADR-0151), and "pouch" a hip pouch's slots.
std::string GiveItems(Player& player, std::string_view list);

/// A door as the map shows it (ADR-0151): where it is, and the key that still locks it, if any.
struct MapDoor {
    glm::vec3 position{0.0f};
    bool locked = false;
    std::string key;
};
/// The level's doors, and where its pickups still are, for the map.
[[nodiscard]] std::vector<MapDoor> MapDoors(daidalos::scene::Scene& scene);
[[nodiscard]] std::vector<glm::vec3> PickupPlaces(daidalos::scene::Scene& scene);

/// Asks for a shake of the gamepad, unless a stronger one is asked for already this frame.
void Kick(Player& player, float low, float high, float seconds);

/// How the run button runs (input.run, ADR-0192): while it is held; pressed once, until the player stops, crouches or
/// presses it again; or always, the button held then walking.
enum class RunMode : std::uint8_t { Hold, Toggle, Always };
/// input.run's value, "hold", "toggle" or "always"; anything else holds.
[[nodiscard]] RunMode RunModeOf(std::string_view value);
/// Whether the player runs, by the way the button runs, whether it is held and whether a toggled run is on.
[[nodiscard]] bool Runs(RunMode mode, bool held, bool toggled);

/// The player's breath over a frame (ADR-0192): running counts up to 4 s, and only then is the player winded, fully
/// 1.5 s later; at rest the breath and the run come back over 6 s.
void Wind(Player& player, float delta);

/// Settings of the game, which must outlive the scene.
struct Settings {
    float mouseSensitivity = 0.0025f;
    /// How the run button runs (ADR-0192).
    RunMode runMode = RunMode::Hold;
    /// How much a gamepad's aim is helped onto the dead (ADR-0192), from 0, none, to 1; the mouse's never is.
    float aimAssist = 0.0f;
    /// 1 is the factory's darkness, and 0 shows it much brighter, without its haze.
    float darkness = 1.0f;
    /// Starts with the flashlight on, for tests, instead of finding it in the east wing.
    bool startWithFlashlight = false;
    /// Seconds a full flashlight battery lasts; 0 never runs down (ADR-0058).
    float flashlightBattery = 900.0f;
    /// The old demo's music track alone at full volume, instead of low under the layered score (ADR-0068).
    bool classicMusic = false;
    /// The old demo's track under the score at all: another game's levels have none (ADR-0193).
    bool demoTrack = true;
    /// The level starts with the tour (ADR-0120), which flies to the old demo's track.
    bool tour = false;
    /// A saved game to put the factory back to once it is made (ADR-0072); empty to start anew.
    std::filesystem::path loadSave;
    /// Where checkpoints save.
    std::filesystem::path checkpointSave;
    /// The player's camera's lens (ADR-0063): an f-number, 0 for everything sharp, and its focus in meters.
    float aperture = 0.0f;
    float focusDistance = 3.0f;
    /// How the player's body moves, unless the player's own view says (Player::movement).
    Movement movement;
    /// The gamepads' motors (ADR-0076), or none for a game without them, as in tests.
    daidalos::input::RumbleMixer* rumble = nullptr;
    /// Each save at a typewriter takes an ink ribbon, on the hard difficulty (ADR-0152).
    bool savesTakeRibbons = false;
};

/// Whether a point is in a save room (ADR-0152).
[[nodiscard]] bool InSafeRoom(const Player& player, const glm::vec3& point);

/// What a saved game says of itself, for a list of saves: the room it was made in, and when.
struct SaveSummary {
    std::string room;
    std::string when;
    /// The difficulty it was played on (ADR-0167): the level is built for it before the save is put back.
    bool hard = false;
};
[[nodiscard]] std::optional<SaveSummary> ReadSaveSummary(const std::filesystem::path& file);

/// Makes the flashlight fail for this long: it stutters and dies at random, as scripted scares want.
void FailFlashlight(Player& player, float seconds);

/// What the house's events (ADR-0195) do with the factory's rules: a circuit switched as if seen (ADR-0183); a door on
/// hinges opened by hand, where it is, whether it is open and whether a lock or a scene holds it; and such a door
/// moved by no one, on the doors' next step, as a hand would but onto no one: opened, closed, or slammed.
void SwitchCircuit(daidalos::scene::Scene& scene, std::string_view circuit, bool on);
struct HandDoor {
    glm::vec3 middle{0.0f};
    bool open = false;
    bool shut = false;
};
[[nodiscard]] std::optional<HandDoor> HandDoorOf(daidalos::scene::Scene& scene, daidalos::ecs::Entity entity);
void MoveDoor(daidalos::scene::Scene& scene, daidalos::ecs::Entity entity, bool open, bool slam);

/// A sound that does not stop the game when it is missing, because the game can be played without it.
/// The name is a file of Factory/Sounds.
[[nodiscard]] daidalos::audio::ClipHandle LoadSound(daidalos::scene::Scene& scene, std::string_view name,
                                                    const daidalos::audio::ClipOptions& options = {});

/// Places the player's eyes, for example from sandbox.start.
void Teleport(daidalos::scene::Scene& scene, daidalos::ecs::Entity entity, const glm::vec3& eye);

/// Creates the entities of a level file (ADR-0054), then the game's on its tagged entities: the player's
/// start, the doors, the ladders, the pickups, the alarms, the zombies and the fans. The model nodes tagged
/// "level" are what the player walks on. levelPath is the level file's path under the asset root, whose
/// directory holds the weapons and the effects the game spawns, unless the options name another directory for them,
/// as the manor's grey rooms do (ADR-0140). Returns the player's entity.
struct BuildOptions {
    /// Where the weapons and effects are, when not beside the level.
    std::string_view content;
    /// Keep the sound paths' bake beside the level, <name>.paths, and read it back while the level does not change
    /// (ADR-0141).
    bool cachePaths = false;
    /// The player carries what they pick up in an inventory, and uses it from there (ADR-0150).
    bool inventory = false;
    /// The hard difficulty (ADR-0167): the pickups tagged "difficulty": "hard" are only there then, those tagged
    /// "normal" are not, and a blow takes more from the player.
    bool hard = false;
    /// What lies in the level is taken with the action button (ADR-0180), not by walking up to it.
    bool takeByHand = false;
    /// The flashlight's candela on a full battery; 0 for the factory's, made for its exposure (ADR-0187).
    float flashlightCandela = 0.0f;
    /// The player starts with the weapon put away, until the first zombie hunts them (ADR-0188).
    bool startHolstered = false;
    /// The player's voice (ADR-0192): a directory under the assets, as FactoryOptions::voice.
    std::string_view voice;
    /// Whether the player can jump (ADR-0192), as FactoryOptions::jumps.
    bool jumps = true;
    /// The house has a mind (ADR-0194), as FactoryOptions::house; restless, for a developer's test of what it does
    /// (ADR-0195), it hardly rests and does not wait for her to go further.
    bool house = false;
    bool restlessHouse = false;
    /// For a look at what the house does to its rooms (ADR-0196): every stage made as the level starts.
    bool allStages = false;
};
[[nodiscard]] daidalos::core::Result<daidalos::ecs::Entity> BuildLevel(daidalos::scene::Scene& scene,
                                                                       const daidalos::scene::Level& level,
                                                                       std::string_view levelPath,
                                                                       const BuildOptions& options = {});

/// Puts the effects of mesh particles and ribbons in front of a place (ADR-0053), for sandbox.showcase: an
/// electric arc, a laser, lightning, breaking glass, papers in the air and a wisp that circles. Their files
/// are in the level's directory. yaw is the way the place looks, as sandbox.start gives it, in radians.
void AddEffectShowcase(daidalos::scene::Scene& scene, std::string_view levelPath, const glm::vec3& eye, float yaw);

/// What the input does to the world. The input and the actions must outlive the scene.
void AddSystems(daidalos::scene::Scene& scene, const daidalos::input::InputState& input,
                const daidalos::input::ActionMap& actions, const Settings& settings);

} // namespace sandbox
