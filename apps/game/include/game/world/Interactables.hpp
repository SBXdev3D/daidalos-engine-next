// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/audio/Audio.hpp>
#include <daidalos/core/Result.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/navigation/NavMesh.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/renderer/Particles.hpp>
#include <daidalos/scene/AssetLibrary.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/SaveGame.hpp>
#include <daidalos/scene/Scene.hpp>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "Carrier.hpp"
#include "Saves.hpp"

// The things of a level that someone who explores it uses (ADR-0202): its doors, what lies there to be taken, the
// furniture to search, the switches, the item boxes and the typewriters. Each is a level entity tagged
// with its kind. A game builds them with an InteractableBuilder, runs them on its steps, and says what is its own by
// InteractionRules.
namespace game {

enum class PickupKind { Health, Armor, HandgunAmmo, RifleAmmo, Flashlight, RedCard, Rifle, Key, Pouch, Item, Map };
inline constexpr std::size_t kPickupKinds = 11;

/// Something lying in the level, which is taken.
struct Pickup {
    PickupKind kind = PickupKind::Item;
    /// Meters above its origin where the flashlight's glint shows: the level's "glint" tag.
    float glint = 0.1f;
    /// Where a flashlight's light leaves it, shining along its +Z (ADR-0189): the level's "lens_up" and "lens_out"
    /// tags.
    glm::vec3 lens{0.0f, 0.106f, 0.165f};
    /// A key's name, which the doors it opens name too (ADR-0141): the level's "key" tag.
    std::string key;
    /// An item's id, for an "item" (ADR-0150): the level's "item" tag.
    std::string item;
    /// The floor a "map" shows (ADR-0151): the level's "floor" tag.
    int floor = 0;
    /// Whether it is laid on what is drawn under it when the level is built (ADR-0181): not with the level's
    /// "rests" tag at "false", for what is pinned to a wall or kept out of the level until it is given.
    bool rests = true;
    /// The light of a flashlight left on (ADR-0189), a child of the pickup's entity; null for the rest.
    daidalos::ecs::Entity beam;
    /// How many of its item it is: a box's rounds.
    int count = 1;
};

/// The kind of pickup a level's tag names, or none.
[[nodiscard]] std::optional<PickupKind> PickupOf(std::string_view kind);
/// The item a pickup is in an inventory, and how many (ADR-0150); none for what is used at once.
[[nodiscard]] std::optional<ItemStack> ItemOf(const Pickup& pickup);

/// Where the item boxes are (ADR-0150): an entity tagged "item_box", opened with the action button.
struct ItemBox {};
/// Where the typewriters are (ADR-0152): an entity tagged "typewriter", which saves on the action button.
struct Typewriter {};

/// What opens of it (ADR-0239): each clip of its model named "open_<n>", the node "handle_<n>" where a hand takes it,
/// and the node "inside_<n>" where the hand then goes.
struct Opening {
    std::string clip;
    daidalos::ecs::Entity handle;
    /// Where the handle is while it is shut.
    glm::vec3 place{0.0f};
    glm::vec3 inside{0.0f};
    /// What a hand closes on, and how many seconds it takes to open.
    Grip grip = Grip::Lid;
    float seconds = 0.5f;
};

/// A piece of furniture that is searched with the action button (ADR-0182): an entity tagged "search". The things
/// that lie inside its box when the level is built are in it: not seen and not taken until it is searched.
struct Searchable {
    /// Where the action button is used on it, and how big it is there.
    glm::vec3 place{0.0f};
    float radius = 0.4f;
    std::vector<daidalos::ecs::Entity> holds;
    bool searched = false;
    std::vector<Opening> openings;
    /// Which of them is open.
    std::optional<std::size_t> open;
};
/// A thing in a piece of furniture (ADR-0182): it is not drawn, not laid and does not glint, and is taken by
/// searching the furniture.
struct PutAway {};

/// Where a handle of furniture is and the way out of its front, so many seconds from now on its way open.
struct HandleLies {
    glm::vec3 place{0.0f};
    glm::vec3 out{0.0f, 0.0f, 1.0f};
};
/// The handle of what a piece opens: as it lies before the animators of this frame move it, or ahead of that, as they
/// are about to have it.
[[nodiscard]] std::optional<HandleLies> HandleAt(const daidalos::ecs::World& world, daidalos::ecs::Entity piece,
                                                 std::size_t which, float ahead = 0.0f);
/// Whether what it opens came straight out, as a drawer does, and did not turn, as a door and a lid do.
[[nodiscard]] bool Slides(const Opening& opening, const HandleLies& handle);

/// A switch on a wall (ADR-0183): an entity tagged "switch" that names a power circuit, which the lights of a room
/// name too (scene::LightAnimation::circuit). The action button cuts the circuit and restores it.
struct LightSwitch {
    std::string circuit;
    /// How the level turned it, which is how it stands when off. On, it is turned half round about the way it
    /// looks out of its wall, its own z: its dolly is up.
    glm::quat off{1.0f, 0.0f, 0.0f, 0.0f};
};

inline constexpr float kDoorRadius = 3.5f; // Opens by itself this close.
inline constexpr float kDoorRise = 2.3f;   // Meters.

/// The blows a door shut in the face of one of the dead takes before it gives (ADR-0222), and once it gave before.
inline constexpr int kDoorHolds = 5;
inline constexpr int kDoorHoldsAgain = 2;

/// How a leaf on hinges is in the way of those who walk (ADR-0225): open, it stands out into the room; shut beside the
/// open one of its pair, it is half a doorway.
enum class LeafInTheWay : std::uint8_t { Not, Shut, OpenOneWay, OpenTheOther };

struct Door {
    int id = 0;
    glm::vec3 closedPosition{0.0f};
    /// Below 0, the door waits for the player to use it.
    float radius = kDoorRadius;
    bool closable = true;
    bool locked = false;
    /// Held shut by what happens in the room (ADR-0165): no key opens it until a sequence lets it go.
    bool sealed = false;
    bool open = false;
    /// How far it has opened, from 0 to kDoorRise meters: up, or along travel.
    float rise = 0.0f;
    /// Where it is when open, from where it stands closed: up by kDoorRise, or sideways into the wall for a door
    /// that slides (ADR-0141), which a house of two floors needs.
    glm::vec3 travel{0.0f, kDoorRise, 0.0f};
    float timeLeft = 0.0f;
    /// Opened for a cinematic camera (ADR-0120): it closes again after, even a door that stays open once the
    /// player opens it, and stays locked.
    bool openedForCamera = false;
    /// A card reader opens it (its lamp is green): the only door a player opens by hand that a cinematic camera
    /// opens too. The others opened by hand have a red lamp, and stay shut for the camera.
    bool cardReader = false;
    /// What opens it (ADR-0141), all of it needed (ADR-0208): keys by their names, items, or locks that puzzles open.
    /// None: the red card opens a locked door then. And those of them still shut.
    std::vector<std::string> keys;
    std::vector<std::string> locks;
    /// It is bolted on the side this point is on (ADR-0208): locked, until someone there draws the bolt.
    std::optional<glm::vec3> boltedFrom;
    /// Its box in the navigation mesh (ADR-0069), and whether the mesh has it shut.
    std::optional<daidalos::navigation::NavBox> navBox;
    bool navShut = true;
    /// Its leaf as something in the way on that mesh (ADR-0225), and how it stands there.
    daidalos::navigation::NavObstacleId navLeaf = 0;
    LeafInTheWay navLeafIs = LeafInTheWay::Not;
    /// Radians a leaf hung on hinges swings open (ADR-0170), about the upright through its entity; 0 for a door
    /// that rises or slides.
    float swing = 0.0f;
    /// Which way round it swings this time: away from who opened it.
    float swingSign = 1.0f;
    glm::quat closedRotation{1.0f, 0.0f, 0.0f, 0.0f};
    /// The middle of its doorway, on the floor: where it is used and heard, and where the map shows it. A leaf's
    /// own position is its hinge.
    glm::vec3 middle{0.0f};
    /// Where who opened it stood.
    glm::vec3 openedFrom{0.0f};
    /// Meters from its hinge to its free edge, for a leaf on hinges: what stands there keeps it from closing
    /// (ADR-0180).
    float leafLength = 0.0f;
    /// Seconds before an opened leaf moves: its key turns first (ADR-0189).
    float wait = 0.0f;
    /// The house moves it (ADR-0195): opened or closed by no one, on the doors' next step, or slammed shut.
    std::optional<bool> houseWants;
    bool houseSlam = false;
    /// One leaf of a pair (ADR-0170, ADR-0199), each opened by its own hand: the two share their id, lock, key and
    /// seal. The second is the one the level hangs as a door_leaf; the map shows the first.
    bool paired = false;
    bool second = false;
    /// The blows it still takes from outside before it gives (ADR-0222), the seconds it still shakes from the last, and
    /// whether one burst it open: it swings faster.
    int holds = kDoorHolds;
    float shakes = 0.0f;
    bool burst = false;
    /// It was opened once, and does not latch when it is pulled shut: a body pushes it open (ADR-0239). And one does
    /// now, at a walk: it goes slowly.
    bool unlatched = false;
    bool pushed = false;
    /// How far along the leaf from its hinge the palm that pushes it is.
    float palm = 0.0f;
    /// Its knob on the side of its own +Z, in the space of its leaf; it has the same on the other. And the seconds a
    /// hand stays on it once it has moved it.
    std::optional<glm::vec3> knob;
    float led = 0.0f;
    /// It was left there, neither shut nor open: how far it had risen (ADR-0239).
    std::optional<float> ajar;
    /// A hand holds it by the knob: since when, how far it was turned then, and where the knob was, and from who holds
    /// it in the space of the way they face. And whether it was shut, or ajar, before.
    bool held = false;
    float heldFor = 0.0f;
    float heldTurned = 0.0f;
    glm::vec3 heldFrom{0.0f};
    glm::vec3 heldAt{0.0f};
    bool heldOpen = false;
};

/// Where a door's knob is now, on the side of a place, or nothing for one without.
[[nodiscard]] std::optional<glm::vec3> KnobOf(const Door& door, const daidalos::ecs::LocalTransform& hung,
                                              const glm::vec3& from);
/// How it lies, when it stands far enough out of the leaf for a hand to go round it: a ring does not.
[[nodiscard]] std::optional<KnobLies> KnobLiesOf(const Door& door, const daidalos::ecs::LocalTransform& hung,
                                                 const glm::vec3& from);
/// The knob of a leaf from its corners: what stands out most by its free edge, at a hand's height.
[[nodiscard]] std::optional<glm::vec3> FindKnob(std::span<const glm::vec3> corners);

/// Whether who stands there and goes that way, in meters a second, has a shut leaf on hinges before them: near
/// enough for a hand at a walk, against them at a run.
[[nodiscard]] bool LeansOn(const Door& door, const glm::vec3& feet, const glm::vec3& goes, bool runs = false);

/// The door on hinges that stands shut between two places, seen from above, within reach meters of the first and on
/// its floor: what is banged on there (ADR-0222). Null without one.
[[nodiscard]] daidalos::ecs::Entity ShutDoorBetween(daidalos::ecs::World& world, const glm::vec3& from,
                                                    const glm::vec3& to, float reach);
/// How each leaf stands in the way now, its pair's considered. A leaf between open and shut is as it was.
[[nodiscard]] LeafInTheWay LeafStands(const Door& door, bool pairOpen);
/// The outline of a leaf that stands so, up to a head's height.
[[nodiscard]] daidalos::navigation::NavObstacle LeafObstacle(const Door& door, LeafInTheWay stands);
/// Has the open leaf that a body is held by shut (ADR-0225): the nearest whose edge is within reach, metres, of its
/// feet, and that it does not stand in the sweep of. As a hand would, without one. Whether there was one.
bool PushLeafShut(daidalos::ecs::World& world, const glm::vec3& feet, float reach);
/// A blow on a shut door from a place (ADR-0222), heard louder each time, by the sounds a player carries. The door
/// shakes, and gives with the last one it holds: it bursts open, away from there, and holds fewer once shut again. One
/// locked or held shut never gives. Whether it gave.
bool BangOnDoor(daidalos::scene::Scene& scene, daidalos::ecs::Entity player, daidalos::ecs::Entity door,
                const glm::vec3& from);

/// The first of a door's locks that someone cannot open, or empty when they have what all of them take.
[[nodiscard]] std::string_view MissingLock(const Door& door, const Carrier& carrier);
/// A puzzle opened a lock (ADR-0153): the door is locked no more once none of its locks is shut.
void OpenLock(Door& door, std::string_view lock);
/// Whether a point is on the side of a door that its bolt is on. False for one without.
[[nodiscard]] bool OnBoltSide(const Door& door, const glm::vec3& point);
/// Whether someone standing there keeps an open leaf from closing (ADR-0180).
[[nodiscard]] bool InDoorsWay(const Door& door, const glm::vec3& feet);
/// How a door stands, into a save under a prefix, and back into one just built. A door saved before it had several
/// locks keeps the first alone.
void SaveDoor(const Door& door, const std::string& prefix, daidalos::scene::SaveData& data);
void LoadDoor(Door& door, const std::string& prefix, const daidalos::scene::SaveData& data);

/// A door's geometry in the acoustic scene (ADR-0065), moved where the door is.
struct DoorAcoustics {
    std::size_t mesh = 0;
    glm::mat4 placed{1.0f};
};

/// What the level's bodies are made of, by body, from their materials' surface (ADR-0053): "concrete",
/// "metal", "wood", "glass". A body that is not here is of no known surface. A component of the player's entity.
struct BodySurfaces {
    std::unordered_map<std::uint32_t, std::string> surfaces;

    [[nodiscard]] std::string_view Of(daidalos::physics::BodyId body) const {
        const auto found = surfaces.find(body.value);
        return found == surfaces.end() ? std::string_view{} : std::string_view(found->second);
    }
};

/// The sounds of the things used, as a component of the player's entity; without it, they are silent.
struct InteractionSounds {
    /// A wooden door on hinges (ADR-0189), recorded: opening, closing (it meets the frame 1 s in, as a leaf
    /// does), tried while locked, unlocked by its key, and slammed by a scene.
    std::vector<daidalos::audio::ClipHandle> hingedOpen;
    std::vector<daidalos::audio::ClipHandle> hingedClose;
    std::vector<daidalos::audio::ClipHandle> hingedLocked;
    std::vector<daidalos::audio::ClipHandle> hingedUnlock;
    /// A door the house slams (ADR-0195).
    daidalos::audio::ClipHandle slam;
    daidalos::audio::ClipHandle doorStart;
    daidalos::audio::ClipHandle doorStop;
    /// Something heavy pushed along the floor, and come to its stop (ADR-0239).
    daidalos::audio::ClipHandle scrape;
    daidalos::audio::ClipHandle thud;
    /// A switch on a wall.
    daidalos::audio::ClipHandle click;
    std::array<daidalos::audio::ClipHandle, kPickupKinds> pickups;
    std::minstd_rand random;
};
/// Loads them from a directory under the assets, which ends in a slash. One that is missing is not heard: a game can be
/// played without it.
[[nodiscard]] InteractionSounds LoadInteractionSounds(daidalos::scene::Scene& scene, std::string_view directory);

/// What a game says of its own when things are used: each may be left out.
struct InteractionRules {
    /// Takes what is not carried or known, as the health, the rounds and the weapons of a game without an inventory,
    /// and the flashlight and the armor of any. Says what it was.
    std::function<void(const Pickup& pickup)> collect;
    /// The inventory was changed by what was used: what follows from it, as a weapon's rounds, is the game's.
    std::function<void()> changed;
    /// The sound of something hit or handled, by its surface, where it is.
    std::function<void(std::string_view surface, const glm::vec3& place)> knock;
};

/// All that the action button may be used on in the level, wherever it is, but the loose objects.
[[nodiscard]] std::vector<Usable> ThingsToUse(daidalos::scene::Scene& scene, const Carrier& carrier);
/// Whether nothing stands before a thing, seen from an eye; self is the body the eye is in.
[[nodiscard]] bool InSight(const daidalos::physics::PhysicsWorld& physics, const Usable& thing, const glm::vec3& eye,
                           daidalos::physics::BodyId self);

/// How far the hands reach a loose object to lift it, and how heavy it may be (ADR-0073).
inline constexpr float kLiftReach = 2.2f;
inline constexpr float kMostLifted = 40.0f;

/// The action button (ADR-0180): finds what it would be used on, for the prompt, and on a press does it. entity is
/// the player's, whose place is their eyes'.
///
/// With hands that are seen (Carrier::handReaches), it is done as the hand touches it.
void UpdateUse(daidalos::scene::Scene& scene, daidalos::ecs::Entity entity, Carrier& carrier,
               const InteractionRules& rules, float step);

/// The light whose beam makes things glint: the flashlight's entity, how far from its axis it reaches, in radians, and
/// the spark it draws.
struct GlintBeam {
    daidalos::ecs::Entity light;
    float outerAngle = 0.0f;
    daidalos::renderer::ParticleEffectHandle spark;
};
/// What lies in the level glints in the beam, and is taken in passing unless the hand takes it.
void UpdatePickups(daidalos::scene::Scene& scene, daidalos::ecs::Entity entity, Carrier& carrier,
                   const InteractionRules& rules, const GlintBeam& beam, float delta);

/// The doors' step: opened by the player, by the house and for a cinematic's camera, closed after. standing is where
/// the others stand, whom a leaf does not close onto.
void UpdateDoors(daidalos::scene::Scene& scene, daidalos::ecs::Entity entity, Carrier& carrier,
                 std::span<const glm::vec3> standing, float delta);
/// After the doors' step: what they shut, for those who walk (ADR-0069) and for sound (ADR-0065).
void UpdateDoorways(daidalos::scene::Scene& scene);

/// The doors a key names, or of that name in the level (ADR-0165, ADR-0188), shut and held so, or let go.
void SealDoors(daidalos::scene::Scene& scene, std::string_view key, bool seal);

/// Switches a circuit as if seen (ADR-0183), and every switch on it.
void SwitchCircuit(daidalos::scene::Scene& scene, std::string_view circuit, bool on);

/// A door on hinges opened by hand: where it is, whether it is open, and whether a lock or a scene holds it.
struct HandDoor {
    glm::vec3 middle{0.0f};
    bool open = false;
    bool shut = false;
};
[[nodiscard]] std::optional<HandDoor> HandDoorOf(daidalos::scene::Scene& scene, daidalos::ecs::Entity entity);
/// Such a door moved by no one (ADR-0195), on the doors' next step, as a hand would but onto no one: opened, closed,
/// or slammed.
void MoveDoor(daidalos::scene::Scene& scene, daidalos::ecs::Entity entity, bool open, bool slam);

/// A door as the map shows it (ADR-0151): where it is, and the first lock that is still shut, if any.
struct MapDoor {
    glm::vec3 position{0.0f};
    bool locked = false;
    std::string lock;
};
/// The level's doors, and where its pickups and unsolved puzzles still are, for the map.
[[nodiscard]] std::vector<MapDoor> MapDoors(daidalos::scene::Scene& scene);
[[nodiscard]] std::vector<glm::vec3> PickupPlaces(daidalos::scene::Scene& scene);

/// Puts the level's things into a save as they are: the pickups still there, the doors, the circuits switched, the
/// furniture searched and the puzzles (ADR-0072); and back, into a level just built.
void SaveInteractables(daidalos::scene::Scene& scene, daidalos::scene::SaveData& data);
void LoadInteractables(daidalos::scene::Scene& scene, const daidalos::scene::SaveData& data);

/// Makes a level's things from its tagged entities. A game goes through the tagged entities itself, in order, and
/// gives each to Add: those that are its own it makes itself, and names for saves by the same SaveNames.
class InteractableBuilder {
public:
    struct Options {
        /// The difficulty the level is built for (ADR-0167).
        bool hard = false;
        /// What a box of rounds holds.
        int handgunRounds = 0;
        int rifleRounds = 0;
        /// Lights a flashlight left in the level (ADR-0189), and returns the light's entity.
        std::function<daidalos::ecs::Entity(daidalos::ecs::Entity pickup)> lightFlashlight;
    };
    using Tagged = std::vector<std::pair<daidalos::ecs::Entity, daidalos::scene::Tags>>;

    /// tagged is all of the level's; names and surfaces are the game's, which it goes on using.
    InteractableBuilder(daidalos::scene::Scene& scene, Carrier& carrier, SaveNames& names, BodySurfaces& surfaces,
                        const Tagged& tagged, Options options);

    /// The geometry of a door, by its entity: a model's node. Before Add.
    void SetDoorShape(daidalos::ecs::Entity door, const daidalos::scene::Model& model,
                      const daidalos::scene::Model::Node& node);
    /// Makes the thing an entity's tags say it is. False when it is none of these.
    [[nodiscard]] daidalos::core::Result<bool> Add(daidalos::ecs::Entity entity, const daidalos::scene::Tags& tags);
    /// Once all are made: what is in the furniture, and the rest laid on what is under it (ADR-0181).
    void LayPickups();
    /// Last: the circuits as the level starts, and the pairs of leaves.
    void Finish();

    /// The doors' boxes, which cut the navigation mesh and shut it while they are closed.
    [[nodiscard]] std::span<const daidalos::navigation::NavBox> DoorBoxes() const { return m_doorBoxes; }

private:
    [[nodiscard]] daidalos::core::Result<void> AddDoor(daidalos::ecs::Entity entity, const daidalos::scene::Tags& tags);
    [[nodiscard]] daidalos::core::Result<void> AddHeavyThing(daidalos::ecs::Entity entity,
                                                             const daidalos::scene::Tags& tags);
    /// The box of what a model's node makes a door or a heavy thing look like, in its own space, and a body and a shape
    /// for sound that move with it. None for one without geometry.
    struct Box {
        glm::vec3 low{0.0f};
        glm::vec3 high{0.0f};
    };
    [[nodiscard]] daidalos::core::Result<std::optional<Box>> AddMovingSolid(daidalos::ecs::Entity entity);
    void AddPickup(daidalos::ecs::Entity entity, const daidalos::scene::Tags& tags, PickupKind kind);

    struct DoorShape {
        const daidalos::scene::Model* model = nullptr;
        const daidalos::scene::Model::Node* node = nullptr;
    };

    daidalos::scene::Scene& m_scene;
    Carrier& m_carrier;
    SaveNames& m_names;
    BodySurfaces& m_surfaces;
    Options m_options;
    std::map<std::uint64_t, DoorShape> m_doorShapes;
    std::vector<daidalos::navigation::NavBox> m_doorBoxes;
    /// The doors a card reader locks, and the circuits whose switch the level leaves at off (ADR-0183).
    std::vector<int> m_lockedDoors;
    std::vector<std::string> m_darkCircuits;
};

} // namespace game
