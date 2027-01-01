// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/ecs/Entity.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/scene/SaveGame.hpp>

#include <glm/vec3.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Inventory.hpp"
#include "Map.hpp"
#include "Use.hpp"

namespace game {

/// Slots of the item box (ADR-0150).
inline constexpr std::size_t kBoxSlots = 48;

/// The inventory's sizes (ADR-0150, ADR-0184): its slots at first, three rows of three; those each hip pouch adds, a
/// row; and the most it grows to.
inline constexpr std::size_t kStartSlots = 9;
inline constexpr std::size_t kPouchSlots = 3;
inline constexpr std::size_t kMostSlots = 15;

/// The slots of an inventory read from a saved game: those a game starts with at least, and whole rows, for a game
/// saved when there were six and a pouch gave two (before ADR-0184).
[[nodiscard]] constexpr std::size_t SavedSlots(std::size_t saved) {
    const std::size_t slots = saved > kStartSlots ? saved : kStartSlots;
    return slots + ((kPouchSlots - (slots % kPouchSlots)) % kPouchSlots);
}

/// Who explores a level (ADR-0202): where they stand, what they carry and know, and what they ask of the screens. A
/// game's player is one, by deriving its own state from this: what a player's body does, how it moves and fights, is
/// the game's.
struct Carrier {
    daidalos::physics::CharacterHandle character;
    glm::vec3 feet{0.0f};
    float yaw = 0.0f;
    bool dead = false;
    /// The action button's press lasts one frame, and fixed steps do not run on every frame: it waits here.
    bool interactPressed = false;
    /// What the action button would be used on now (ADR-0180), and the door it was just used on, which the doors'
    /// step opens or closes.
    Use use;
    daidalos::ecs::Entity usedDoor;
    /// What lies in the level is taken with the action button, not by walking up to it.
    bool takesByHand = false;
    /// A light loose object is lifted with the action button (ADR-0073): else it is only pushed (ADR-0225).
    bool liftsObjects = true;
    /// The loose object in the hands (ADR-0073), carried in front of the eyes.
    daidalos::physics::BodyId held;
    /// Pickups taken, out of those the level had (ADR-0084).
    int items = 0;
    int itemCount = 0;
    /// The red card, which opens the doors that a card reader locks.
    bool hasRedCard = false;
    /// The keys carried, by name (ADR-0141), which open the doors that name them. With an inventory, they are its
    /// keys.
    std::vector<std::string> keys;
    /// The inventory (ADR-0150), or none in a game whose pickups are used as they are taken, as the factory's are.
    std::optional<Inventory> inventory;
    /// What the item boxes hold: one store, whichever box of the level opens it.
    Inventory box{kBoxSlots};
    /// An item box was opened on the last step, or the inventory asked for: the game's screen shows it.
    bool atBox = false;
    bool wantsInventory = false;
    /// The slot to inspect as the inventory opens, for captures that send no input.
    std::optional<std::size_t> inspectSlot;
    /// The map (ADR-0151): the level's rooms, those been in, and the floors whose map was found. It was asked for on
    /// the last step.
    std::vector<MapRoom> mapRooms;
    std::vector<std::string> visitedRooms;
    std::vector<int> maps;
    bool wantsMap = false;
    /// They sat down at a typewriter on the last step (ADR-0152).
    bool atTypewriter = false;
    /// The files read (ADR-0166): notes and letters, by their names, the first found first. They were asked for on
    /// the last step, or one was read, which the files' screen opens on.
    std::vector<std::string> files;
    bool wantsFiles = false;
    std::string openFile;
    /// Seconds a hand takes to what the action button is used on (ADR-0239), 0 for a game that shows none: it is done
    /// when the hand is there. What it reaches for now, and the seconds until it touches it.
    float handReaches = 0.0f;
    /// And seconds it takes to turn a shut door's knob, once it has closed on it (ADR-0241).
    float knobTurns = 0.0f;
    std::optional<Use> reaching;
    float touchesIn = 0.0f;
    /// A drawer or a door of a piece of furniture on its way open: the hand is on its handle, here, and so many seconds
    /// later goes in, having let it go (HandleAt).
    std::optional<glm::vec3> handOn;
    float opensIn = 0.0f;
    /// Doors that do not latch open to a body that walks into them (ADR-0239), in a game that has it so. The way they
    /// try to go, in meters a second, and whether at a run; for how long they have leant on a door; where the hand is
    /// on one that moves, a palm that pushes it or the fingers that have just turned its knob; and that they ran into
    /// one on the last step, until someone reads it.
    bool pushesDoors = false;
    glm::vec3 goes{0.0f};
    bool runs = false;
    float leans = 0.0f;
    std::optional<glm::vec3> handAlong;
    /// Out of the leaf a palm pushes, towards who pushes it; zero for fingers on a knob. And how that knob lies, when a
    /// whole hand goes round it.
    glm::vec3 palmOff{0.0f};
    std::optional<KnobLies> knobAlong;
    /// Both a step before: a door is drawn between its steps, and so is the hand on it.
    std::optional<glm::vec3> handAlongBefore;
    std::optional<KnobLies> knobAlongBefore;
    /// Seconds until a hand that goes with a door lets its knob go, or 0 while it holds on.
    float knobLetsGoIn = 0.0f;
    bool struckDoor = false;
    /// The action button is down: a door whose knob the hand has got to is held, and goes with them, until it is up or
    /// their hand is wanted elsewhere (ADR-0239). And whether they hold one now.
    bool interactHeld = false;
    bool letsGo = false;
    bool holdsDoor = false;
    /// What they push with both hands (HeavyThing), for how many seconds, the speed their feet are taken at for it and
    /// the way they face, and where the left and the right palm are on it.
    daidalos::ecs::Entity pushes;
    float pushing = 0.0f;
    std::optional<glm::vec3> taken;
    glm::vec3 takenTo{0.0f};
    std::optional<std::array<glm::vec3, 2>> palms;
    /// On a ladder (ADR-0240), and what the climb poses: their body, where the game draws it. The way the body faced on
    /// the last frame, and where the eyes are from where one who stands has them.
    bool climbing = false;
    daidalos::ecs::Entity body;
    float climbFacing = 0.0f;
    glm::vec3 climbEyes{0.0f};
    std::optional<glm::vec3> climbSettles;
    /// A blow takes them off it; and the speed they leave it at, in meters a second, until someone reads it.
    bool knockedOff = false;
    std::optional<glm::vec3> thrownOff;
    /// Last thing that happened, how long it stays on screen, and for how long it has been there, in seconds.
    std::string message;
    float messageTime = 0.0f;
    float messageAge = 0.0f;
};

/// Shows a message, a text key, for a few seconds or as many as asked for. The one that shows already stays, and does
/// not come in again.
void Say(Carrier& carrier, std::string message);
void Say(Carrier& carrier, std::string message, float seconds);

/// Whether a key is carried.
[[nodiscard]] inline bool HasKey(const Carrier& carrier, std::string_view key) {
    return std::ranges::find(carrier.keys, key) != carrier.keys.end();
}

/// Whether they have what something asks for (ADR-0208): an item carried, by its id ("key.valve", "crest"), or a file
/// that was read, "file:<name>".
[[nodiscard]] bool Meets(const Carrier& carrier, std::string_view need);
/// The item that opens a door's lock: a key by its name, as "raven" is "key.raven", or an item that is no key, as
/// "crest". A lock that a puzzle opens has a key's name too, which no one carries.
[[nodiscard]] std::string LockItem(std::string_view lock);
/// The hidden side of the item in a slot was seen (ADR-0150): it becomes what it hid. What else it hid goes into the
/// inventory, or the item box when there is no room. Returns the message that says so, or none if it hides nothing.
std::string RevealHidden(Carrier& carrier, std::size_t slot);

/// Whether a point is in a save room (ADR-0152).
[[nodiscard]] bool InSafeRoom(const Carrier& carrier, const glm::vec3& point);

/// The room they are in, or none; and the same, marked as been in on the map from now on (ADR-0151).
[[nodiscard]] const MapRoom* RoomOf(const Carrier& carrier);
void VisitRoom(Carrier& carrier);

/// Puts what they carry and know into a save, under "player.", and back (ADR-0072). LoadCarrier returns whether an
/// inventory was read, after which the game brings what follows from it, as its weapons' rounds, up to date.
void SaveCarrier(const Carrier& carrier, daidalos::scene::SaveData& data);
bool LoadCarrier(Carrier& carrier, const daidalos::scene::SaveData& data);

} // namespace game
