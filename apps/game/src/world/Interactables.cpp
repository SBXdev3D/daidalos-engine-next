// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/core/Profile.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/math/Transform.hpp>
#include <daidalos/scene/Bodies.hpp>
#include <daidalos/scene/MeshPicker.hpp>

#include <game/world/CreakingFloors.hpp>
#include <game/world/Files.hpp>
#include <game/world/FuseBox.hpp>
#include <game/world/HeavyThings.hpp>
#include <game/world/Interactables.hpp>
#include <game/world/Ladders.hpp>
#include <game/world/Lifts.hpp>
#include <game/world/Puzzles.hpp>
#include <game/world/TagValues.hpp>
#include <glm/common.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <limits>
#include <map>
#include <sstream>

namespace game {

using namespace daidalos;

namespace {

constexpr float kPickupRadius = 1.75f;
// Something heavy (ADR-0239): how near the eyes are to it and how big it is for them, and how high it is looked at.
// A ladder: how high up it the eyes look for it, from its foot, and how near.
constexpr float kLadderSeen = 1.25f;
constexpr float kLadderReach = 2.3f;
constexpr float kLadderRadius = 0.4f;
constexpr float kHeavyReach = 1.6f;
constexpr float kHeavyRadius = 0.45f;
constexpr float kHeavySeen = 1.2f;
constexpr float kEyeHeight = 1.5f; // Above the floor.

// Items rest where they are, as they would (daidalos-engine-next-scripts/place_items.py): what shows them in the dark
// is a glint where the flashlight's beam catches them, now and then, the nearer the more often.
constexpr float kGlintRate = 1.2f;     // Glints per second, close up.
constexpr float kGlintRange = 18.0f;   // Meters: farther, none.
constexpr float kGlintScatter = 0.06f; // Meters around the item's glint point.

// Opens this close to a cinematic camera (ADR-0120), which moves faster than the player: up by the time it passes.
constexpr float kCameraDoorRadius = 6.0f;
// A leaf on hinges opens for the camera only if its way goes through the doorway within these seconds (ADR-0192),
// looked at every step of them, and as much wider than the doorway on each side.
constexpr float kCameraDoorAhead = 2.0f;
constexpr float kCameraDoorStep = 0.05f;
constexpr float kCameraDoorMargin = 0.4f;
constexpr float kDoorOpenTime = 6.0f; // Seconds before it closes again.

constexpr float kDoorSpeed = 2.3f; // Meters per second.

// Banged on (ADR-0222): seconds the leaf shakes and radians it does, how much faster than a hand it is burst open, and
// how loud the first blow and the last are.
constexpr float kBangShakes = 0.35f;
constexpr float kBangTurns = 0.022f;
constexpr float kBurstSpeed = 3.0f;
// A door that a body pushes open (ADR-0239): its speed at a walk, how long one leans on it before it gives, how much
// of the way must go into it, how near the leaf the body is, and how far the bang of one run into is heard.
constexpr float kPushedSpeed = 0.55f;
constexpr float kLeansFor = 0.12f;
constexpr float kLeansInto = 0.65f;
constexpr float kLeansFastest = 0.5f;
constexpr float kLeansNear = 0.12f;
constexpr float kLeansAhead = 0.2f;
constexpr float kStrikesAhead = 0.05f;
constexpr float kStruckNoise = 14.0f;
// Where a left palm is on it: this far left of who pushes and from the leaf's edges, up from the floor, and off its
// middle.
constexpr float kPalmLeft = 0.14f;
constexpr float kPalmFromEdge = 0.15f;
constexpr float kPalmHeight = 1.42f;
constexpr float kPalmOff = 0.055f;
constexpr float kPalmReach = 0.95f;
// A door held by its knob (ADR-0239): how near one takes it and until how far it is held, seen from above; a button let
// go sooner than that was only pressed; how fast it follows, a second and in radians a second; how near shut it shuts,
// and how near open it is open; and how much quieter than a door thrown open it is.
constexpr float kHoldReach = 1.25f;
constexpr float kHoldsUntil = 1.55f;
constexpr float kPressed = 0.25f;
constexpr float kHeldFollows = 12.0f;
constexpr float kHeldFastest = 3.0f;
constexpr float kNearlyShut = 0.05f;
constexpr float kNearlyOpen = 0.92f;
constexpr float kHeldLevel = 0.45f;
// How long a hand stays on the knob of a door it has moved.
constexpr float kHandLeads = 0.45f;
// And after a held one is let go, while the fingers open.
constexpr float kHandLeaves = 0.28f;
// Where a leaf's knob is looked for: from its free edge, over the floor, how far out of it of the most that is, and how
// big one is at most.
constexpr float kKnobFromEdge = 0.2f;
constexpr float kKnobLow = 0.9f;
constexpr float kKnobHigh = 1.05f;
constexpr float kKnobOut = 0.6f;
constexpr float kKnobSize = 0.15f;
// A knob whose middle is this far from the middle of its leaf has room for fingers behind it.
constexpr float kKnobWraps = 0.06f;
constexpr float kFirstBang = 0.7f;
constexpr float kLastBang = 1.8f;
// How far to the side of a doorway's middle a way may cross it, more than its half width, and how far under or over.
constexpr float kBangMargin = 0.25f;
constexpr float kBangFloor = 1.2f;

/// A wooden door opening or closing (ADR-0189): its creak and its thud, spread over a second or two, as loud as the
/// old motor's sounds were.
constexpr float kHingedDoorVolume = 2.0f;
/// Its handle tried while locked, and its key: short and sharp, they stand out at far less.
constexpr float kDoorHandleVolume = 0.7f;

/// A door's motor as a wooden door, and a switch's click as a step (ADR-0190), over the reference their sounds are made
/// at: loudness.py's for a sound played once, -30 LUFS at its loudest, to which the mix adds 6 dB.
constexpr float kMotorDoorVolume = 2.0f;
constexpr float kClickVolume = 0.5f;
/// Seconds a key takes to turn in a wooden door's lock before the door opens (ADR-0189): the recordings' length.
constexpr float kKeyTurnSeconds = 1.0f;

constexpr float kDialReach = 1.6f;
// How near the eyes a thing must be for the action button (ADR-0180), and how big it counts as.
constexpr float kTakeReach = 2.1f;
// How fast the clip of a drawer or a door plays, pulled by a hand (ADR-0239), and seconds past the end of any of them.
constexpr float kOpensAt = 0.65f;
constexpr float kOpened = 10.0f;
// How far a hand goes with a door or a lid, which swings on by itself.
constexpr float kLetsGo = 0.20f;
/// Seconds past its end for which the hand is still on it, letting go, and seconds it takes to do so; and for how long
/// it feels about inside.
constexpr float kStillOn = 0.10f;
constexpr float kLets = 0.18f;
constexpr float kFeels = 0.25f;
constexpr float kTakeRadius = 0.2f;
constexpr float kTableReach = 2.2f;
constexpr float kTableRadius = 0.6f;
constexpr float kHandDoorReach = 2.6f;
constexpr float kHandDoorRadius = 0.6f;
constexpr float kHandleHeight = 1.1f;
/// How far along a leaf from its hinge its handle is.
constexpr float kHandleAlong = 0.8f;
/// Meters before a door's handle that something may stand and still not hide it: the leaf's own face.
constexpr float kHandleInSight = 0.2f;
// How wide someone standing in a leaf's way is.
constexpr float kBodyRadius = 0.3f;

// Things lie on what is drawn under them (ADR-0181), whatever height their level gave them: a ray down the middle
// of each, from 15 cm over its lowest point, so that one a little sunk into a table comes back up, and for a meter
// and a half. One with nothing under it stays where it is, and the log says so.
constexpr float kRestFrom = 0.15f;
constexpr float kRestWithin = 1.5f;

/// What a door is heard doing (ADR-0189).
enum class DoorSound { Open, Close, Locked, Unlock };

/// Which way round a leaf swings to open away from a place: about its upright, a positive turn takes its free
/// edge towards its own -Z.
float SwingAwayFrom(const glm::vec3& from, const glm::vec3& hinge, const glm::quat& closedRotation) {
    return glm::dot(from - hinge, closedRotation * glm::vec3(0.0f, 0.0f, 1.0f)) >= 0.0f ? 1.0f : -1.0f;
}

/// A leaf's turn at a fraction of its way open: it starts and stops gently.
glm::quat SwungRotation(const glm::quat& closedRotation, float swing, float fraction) {
    const float eased = fraction * fraction * (3.0f - 2.0f * fraction);
    return closedRotation * glm::angleAxis(swing * eased, glm::vec3(0.0f, 1.0f, 0.0f));
}

/// A door's leaf on hinges as it stands now, seen from above.
OpenLeaf LeafOf(const glm::vec3& hinge, const glm::vec3& middle, float length, float turned) {
    glm::vec3 shut = middle - hinge;
    shut.y = 0.0f;
    const float width = glm::length(shut);
    return {.hinge = hinge, .shut = width > 0.0f ? shut / width : math::kRight, .length = length, .turned = turned};
}

/// Where a door is used by hand, on the floor (ADR-0199): a leaf on hinges at its handle, near its free edge, as it
/// stands now; a door that rises or slides at its doorway's middle.
glm::vec3 HandleOf(const Door& door) {
    if (door.swing <= 0.0f) {
        return door.middle;
    }
    const OpenLeaf leaf = LeafOf(door.closedPosition, door.middle, door.leafLength,
                                 door.swingSign * TurnedBy(door.swing, door.rise / kDoorRise));
    return leaf.hinge + (glm::angleAxis(leaf.turned, math::kUp) * leaf.shut) * (leaf.length * kHandleAlong);
}

/// The text key of what a pickup is, for the prompt that offers it; empty for one that has none.
std::string NameOf(const Pickup& pickup) {
    if (const std::optional<ItemStack> item = ItemOf(pickup)) {
        return "item." + item->id;
    }
    return {};
}

/// The leaf of a door as it stands now.
OpenLeaf LeafNow(const Door& door) {
    return LeafOf(door.closedPosition, door.middle, door.leafLength,
                  door.swingSign * TurnedBy(door.swing, door.rise / kDoorRise));
}

/// A time that lights switched then no longer show.
double LongAgo(const scene::Scene& scene) {
    constexpr double kLongAgo = 60.0;
    return scene.LightClock() - kLongAgo;
}

/// The fuses in a box, seen in their ways: one not there yet is not drawn.
void ShowFuses(ecs::World& world, const FuseBox& box) {
    std::vector<std::pair<ecs::Entity, bool>> fuses;
    world.Each<FuseInBox>(
        [&](ecs::Entity entity, const FuseInBox& fuse) { fuses.emplace_back(entity, fuse.way < box.fuses); });
    for (const auto& [entity, shown] : fuses) {
        const scene::RayVisibility visibility{shown, shown, shown, shown};
        if (scene::RayVisibility* had = world.TryGet<scene::RayVisibility>(entity)) {
            *had = visibility;
        } else {
            world.Add<scene::RayVisibility>(entity, visibility);
        }
    }
}

/// The action button at a fuse box (ADR-0216): a fuse goes in, and its wing lights up; or it is only looked at.
void UseFuseBox(scene::Scene& scene, ecs::Entity entity, Carrier& carrier, ecs::Entity used,
                const InteractionRules& rules) {
    ecs::World& world = scene.World();
    FuseBox& box = world.Get<FuseBox>(used);
    const FuseBox::Wing* wing = PutFuse(box, carrier);
    if (wing == nullptr) {
        Say(carrier, box.Full() ? "message.fuse_box.full" : "message.fuse_box.empty");
        return;
    }
    Say(carrier, "message.fuse." + wing->id);
    Feed(box, scene.Power(), scene.LightClock());
    ShowFuses(world, box);
    const glm::vec3 place(world.Get<ecs::WorldTransform>(used).matrix[3]);
    if (const InteractionSounds* sounds = world.TryGet<InteractionSounds>(entity)) {
        scene.Sounds().Play(sounds->click, {.position = place, .volume = kClickVolume * 2.0f});
    }
    if (rules.knock) {
        rules.knock("metal", place);
    }
    if (rules.changed) {
        rules.changed();
    }
}

// A power circuit is switched (ADR-0183), and every switch on it turned to say so. Seen, the lights stutter out
// or blink on (scene::PowerCircuits); unseen, as a level starts or a game is loaded, they are as if long switched.
void SetCircuit(scene::Scene& scene, std::string_view circuit, bool on, bool seen) {
    if (seen || scene.Power().IsSwitchedOn(circuit) != on) {
        scene.Power().Set(circuit, on, seen ? scene.LightClock() : LongAgo(scene));
    }
    scene.World().Each<LightSwitch, ecs::LocalTransform>([&](ecs::Entity, const LightSwitch& lightSwitch,
                                                             ecs::LocalTransform& transform) {
        if (lightSwitch.circuit == circuit) {
            transform.rotation =
                on ? lightSwitch.off * glm::angleAxis(glm::pi<float>(), glm::vec3(0.0f, 0.0f, 1.0f)) : lightSwitch.off;
        }
    });
}

/// Takes a pickup into the inventory (ADR-0150). False, and it stays where it is, when there is no room.
bool Carry(Carrier& carrier, const Pickup& pickup, const InteractionRules& rules) {
    Inventory& bag = *carrier.inventory;
    if (pickup.kind == PickupKind::Pouch) {
        if (bag.Capacity() >= kMostSlots) {
            Say(carrier, "message.no_more_pouches");
            return false;
        }
        bag.Grow(kPouchSlots);
        Say(carrier, "message.pouch");
        return true;
    }
    const std::optional<ItemStack> item = ItemOf(pickup);
    if (!item.has_value()) {
        return false;
    }
    if (bag.Room(item->id) < item->count) {
        Say(carrier, "message.no_room");
        return false;
    }
    static_cast<void>(bag.Add(item->id, item->count));
    carrier.keys = bag.Keys();
    // The rounds are the weapon's reserve as soon as they are carried.
    if (rules.changed) {
        rules.changed();
    }
    Say(carrier, pickup.kind == PickupKind::Key ? "message.key." + pickup.key : "message.took." + item->id);
    return true;
}

/// Takes what a pickup gives; false when it is left where it is.
bool Collect(Carrier& carrier, const Pickup& pickup, const InteractionRules& rules) {
    switch (pickup.kind) {
    case PickupKind::Map:
        // A floor's map is known, not carried (ADR-0151).
        if (std::ranges::find(carrier.maps, pickup.floor) == carrier.maps.end()) {
            carrier.maps.push_back(pickup.floor);
        }
        Say(carrier, "message.took.map");
        return true;
    case PickupKind::RedCard:
        carrier.hasRedCard = true;
        Say(carrier, "message.red_card");
        return true;
    case PickupKind::Flashlight:
    case PickupKind::Armor:
        // Used as they are taken; the rest is carried, with an inventory.
        break;
    default:
        if (carrier.inventory.has_value()) {
            return Carry(carrier, pickup, rules);
        }
        break;
    }
    if (pickup.kind == PickupKind::Key) {
        // Named in the level's text: message.key.<name> (ADR-0141).
        if (!HasKey(carrier, pickup.key)) {
            carrier.keys.push_back(pickup.key);
        }
        Say(carrier, "message.key." + pickup.key);
        return true;
    }
    // A pouch and an item have nothing to be carried in.
    if (pickup.kind != PickupKind::Pouch && pickup.kind != PickupKind::Item && rules.collect) {
        rules.collect(pickup);
    }
    return true;
}

/// Takes a pickup, which leaves the level. False, and it stays where it is, when the player cannot take it.
bool TakePickup(scene::Scene& scene, ecs::Entity carrierEntity, Carrier& carrier, ecs::Entity entity,
                const InteractionRules& rules) {
    ecs::World& world = scene.World();
    const Pickup* pickup = world.TryGet<Pickup>(entity);
    if (pickup == nullptr || !Collect(carrier, *pickup, rules)) {
        return false;
    }
    ++carrier.items;
    if (const InteractionSounds* sounds = world.TryGet<InteractionSounds>(carrierEntity)) {
        scene.Sounds().Play(sounds->pickups[static_cast<std::size_t>(pickup->kind)]);
    }
    world.Destroy(entity);
    return true;
}

/// The action button at a puzzle's dial or at something to examine (ADR-0153).
void UsePuzzle(scene::Scene& scene, Carrier& carrier, ecs::Entity used, const InteractionSounds* sounds,
               const InteractionRules& rules) {
    ecs::World& world = scene.World();
    if (const Examine* examine = world.TryGet<Examine>(used)) {
        if (examine->file.empty()) {
            Say(carrier, examine->text);
            return;
        }
        // A note or a letter (ADR-0166): read on the files' screen, and kept.
        if (AddFile(carrier.files, examine->file) && sounds != nullptr) {
            scene.Sounds().Play(sounds->pickups[static_cast<std::size_t>(PickupKind::Key)], {.volume = 0.5f});
        }
        carrier.openFile = examine->file;
        carrier.wantsFiles = true;
        return;
    }
    if (world.Has<HeavyThing>(used)) {
        Say(carrier, "message.heavy");
        return;
    }
    if (!world.Has<PuzzleDial>(used)) {
        return;
    }
    const DialTurn turn = TurnDial(world, carrier, used);
    if (!turn.said.empty()) {
        Say(carrier, turn.said);
    }
    if (turn.turned && sounds != nullptr) {
        scene.Sounds().Play(sounds->doorStop, {.position = glm::vec3(world.Get<ecs::WorldTransform>(used).matrix[3]),
                                               .volume = kMotorDoorVolume * 0.6f});
    }
    if (turn.solved && rules.changed) {
        rules.changed();
    }
    // What a solved puzzle does in the level: the doors its key names open, and its sequence plays.
    if (!turn.unlocks.empty()) {
        world.Each<Door>([&turn](ecs::Entity /*entity*/, Door& door) { OpenLock(door, turn.unlocks); });
    }
    if (!turn.sequence.empty()) {
        if (const core::Result<void> played = scene.PlaySequenceFile(turn.sequence); !played) {
            DAI_LOG_WARNING("game", "Puzzle sequence: {}", core::Format(played.error()));
        }
    }
}

/// What the action button would be used on (ADR-0180): of the things in reach, the one nearest the middle of the
/// view that nothing stands before.
Use FindUse(scene::Scene& scene, ecs::Entity carrierEntity, const Carrier& carrier) {
    ecs::World& world = scene.World();
    physics::PhysicsWorld& physics = scene.Physics();
    if (carrier.dead || scene.InCinematic()) {
        return {};
    }
    if (carrier.held.IsValid()) {
        return {.kind = UseKind::Drop, .entity = {}, .name = {}};
    }
    if (!carrier.pushes.IsNull()) {
        return {};
    }
    // On a ladder one hand takes what is in reach, while the rest of them is at rest (ADR-0240).
    const scene::Climber* climber = OnLadder(world, carrierEntity);
    if (climber != nullptr && !climber->climb.Resting()) {
        return {};
    }
    const ecs::LocalTransform& view = world.Get<ecs::LocalTransform>(carrierEntity);
    const glm::vec3 eye = view.translation;
    const glm::vec3 look = view.rotation * math::kForward;
    const physics::BodyId self = physics.CharacterBody(carrier.character);

    std::vector<Usable> things = ThingsToUse(scene, carrier);
    // A loose object in front of the eyes, light enough to lift (ADR-0073).
    if (const std::optional<physics::RayHit> hit =
            carrier.liftsObjects && climber == nullptr ? physics.CastRay(eye, look, kLiftReach, self) : std::nullopt;
        hit.has_value() && physics.IsDynamic(hit->body) && physics.BodyMass(hit->body) <= kMostLifted) {
        things.push_back(
            {.kind = UseKind::Lift, .place = hit->position, .reach = kLiftReach, .radius = 0.1f, .entity = {}});
    }

    for (const std::size_t index : InReach(things, eye, look)) {
        const Usable& thing = things[index];
        if (climber != nullptr && thing.kind != UseKind::Take) {
            continue;
        }
        // The loose object was found by a ray: the rest must be in sight. A door's handle is on its leaf, which the
        // ray meets there (ADR-0199): only what stands before it hides it, a jamb as an open leaf lies behind it.
        if (thing.kind != UseKind::Lift && !InSight(physics, thing, eye, self)) {
            continue;
        }
        Use use{.kind = thing.kind, .entity = thing.entity, .name = {}, .place = thing.place};
        if (const Pickup* pickup = thing.kind == UseKind::Take ? world.TryGet<Pickup>(thing.entity) : nullptr) {
            use.name = NameOf(*pickup);
        } else if (const LiftButton* button = world.TryGet<LiftButton>(thing.entity)) {
            use.name = button->label;
        }
        return use;
    }
    return {};
}

// The drawer or the door the eyes look at of a piece still shut (ADR-0239), by its place in the piece's list.
std::optional<std::size_t> OpeningFor(const Searchable& furniture, const ecs::LocalTransform& view) {
    if (furniture.open.has_value()) {
        return std::nullopt;
    }
    std::vector<glm::vec3> places;
    for (const Opening& opening : furniture.openings) {
        // A door's edge is beside the other's knob: it is looked at a little into the door.
        places.push_back(opening.grip == Grip::Edge ? glm::mix(opening.place, opening.inside, 0.3f) : opening.place);
    }
    return LookedAt(places, view.translation, view.rotation * math::kForward);
}

// It opens; at once, for a game just loaded.
void OpenPiece(ecs::World& world, ecs::Entity entity, std::size_t which, bool atOnce) {
    Searchable& furniture = world.Get<Searchable>(entity);
    if (which >= furniture.openings.size()) {
        return;
    }
    furniture.open = which;
    world.Each<animation::Animator>([&](ecs::Entity model, animation::Animator& animator) {
        if (model == entity || world.IsDescendantOf(model, entity)) {
            animator.Play(furniture.openings[which].clip,
                          {.loop = false, .speed = kOpensAt, .fade = 0.0f, .startTime = atOnce ? kOpened : 0.0f});
        }
    });
}

// How a hand takes a handle, from where its knob's rim is over the front it stands on (open_furniture.py).
Grip GripOf(const std::optional<glm::vec3>& rim) {
    constexpr float kStandsOut = 0.01f;
    constexpr float kSmall = 0.0175f;
    constexpr float kLong = 0.015f;
    if (!rim.has_value()) {
        return Grip::Lid;
    }
    if (rim->y > kLong) {
        return Grip::Cup;
    }
    return -rim->z < kStandsOut ? Grip::Edge : rim->x < kSmall ? Grip::Small : Grip::Wide;
}

// What opens of a piece: its model's clips by their names, and its handles.
std::vector<Opening> OpeningsOf(ecs::World& world, ecs::Entity piece) {
    std::vector<Opening> openings;
    world.Each<animation::Animator>([&](ecs::Entity model, const animation::Animator& animator) {
        if (model != piece && !world.IsDescendantOf(model, piece)) {
            return;
        }
        const animation::ClipSet& clips = animator.Clips();
        const auto named = [&](const std::string& name) -> std::optional<ecs::Entity> {
            const auto found = std::ranges::find(clips.names, name);
            if (found == clips.names.end()) {
                return std::nullopt;
            }
            return animator.Targets()[static_cast<std::size_t>(std::distance(clips.names.begin(), found))];
        };
        for (std::size_t number = 1; clips.Find(std::format("open_{}", number)).has_value(); ++number) {
            const std::optional<ecs::Entity> handle = named(std::format("handle_{}", number));
            const std::optional<ecs::Entity> inside = named(std::format("inside_{}", number));
            if (!handle.has_value() || !inside.has_value()) {
                break;
            }
            const std::optional<ecs::Entity> rim = named(std::format("rim_{}", number));
            const auto placeIn = [&world](ecs::Entity node) {
                return world.Get<ecs::LocalTransform>(node).translation;
            };
            openings.push_back(
                {.clip = std::format("open_{}", number),
                 .handle = *handle,
                 .place = glm::vec3(world.Get<ecs::WorldTransform>(*handle).matrix[3]),
                 .inside = glm::vec3(world.Get<ecs::WorldTransform>(*inside).matrix[3]),
                 .grip = GripOf(rim.has_value() ? std::optional(placeIn(*rim) - placeIn(*handle)) : std::nullopt),
                 .seconds = clips.clips[*clips.Find(std::format("open_{}", number))].duration / kOpensAt});
        }
    });
    return openings;
}

// A piece of furniture is searched (ADR-0182): what is in it is taken as a thing lying there is, and says so as it
// does. What there is no room for stays in it, and it can be searched again.
void Search(scene::Scene& scene, ecs::Entity carrierEntity, Carrier& carrier, ecs::Entity entity,
            const InteractionRules& rules) {
    ecs::World& world = scene.World();
    const Searchable* furniture = world.TryGet<Searchable>(entity);
    if (furniture == nullptr) {
        return;
    }
    if (rules.knock) {
        rules.knock("wood", furniture->place);
    }
    std::vector<ecs::Entity> holds = furniture->holds;
    std::erase_if(holds, [&world](ecs::Entity held) { return !world.IsAlive(held); });
    const bool empty = holds.empty();
    bool all = true;
    while (all && !holds.empty()) {
        all = TakePickup(scene, carrierEntity, carrier, holds.back(), rules);
        if (all) {
            holds.pop_back();
        }
    }
    Searchable& searched = world.Get<Searchable>(entity);
    searched.holds = std::move(holds);
    searched.searched = all;
    if (empty) {
        Say(carrier, "message.search.nothing");
    }
}

// The furniture that is searched (ADR-0182): where the action button is used on each piece, the middle of its box;
// and what is in it, the things whose origin is inside that box, which are no longer drawn.
void FillFurniture(ecs::World& world, const scene::MeshPicker& picker) {
    std::vector<std::pair<ecs::Entity, glm::vec3>> things;
    world.Each<Pickup, ecs::WorldTransform>(
        [&things](ecs::Entity entity, const Pickup& /*pickup*/, const ecs::WorldTransform& placed) {
            things.emplace_back(entity, glm::vec3(placed.matrix[3]));
        });
    std::vector<ecs::Entity> pieces;
    world.Each<Searchable>(
        [&pieces](ecs::Entity entity, const Searchable& /*furniture*/) { pieces.push_back(entity); });
    for (const ecs::Entity piece : pieces) {
        const scene::Bounds box = picker.WorldBounds(world, piece);
        Searchable furniture;
        if (box.Empty()) {
            furniture.place = glm::vec3(world.Get<ecs::WorldTransform>(piece).matrix[3]) + math::kUp * 0.7f;
        } else {
            furniture.place = (box.min + box.max) * 0.5f;
            furniture.radius =
                std::clamp(std::max(box.max.x - box.min.x, box.max.z - box.min.z) * 0.5f, kTakeRadius, kTableRadius);
            furniture.openings = OpeningsOf(world, piece);
            for (const auto& [thing, at] : things) {
                // What lies on its top is not in it.
                if (world.Has<PutAway>(thing) || !InFurniture(at, box.min, box.max)) {
                    continue;
                }
                furniture.holds.push_back(thing);
                world.Add<PutAway>(thing);
                for (const ecs::Entity drawn : scene::MeshPicker::Drawn(world, thing)) {
                    world.Remove<scene::MeshRenderer>(drawn);
                }
                // A flashlight put away does not shine out of its drawer (ADR-0189).
                if (Pickup* pickup = world.TryGet<Pickup>(thing); pickup != nullptr) {
                    world.Destroy(std::exchange(pickup->beam, {}));
                }
            }
        }
        world.Get<Searchable>(piece) = std::move(furniture);
    }
}

void RestPickups(ecs::World& world) {
    DAI_PROFILE_SCOPE("game::RestPickups");
    const auto start = std::chrono::steady_clock::now();
    scene::MeshPicker picker;
    picker.Rebuild(world);
    FillFurniture(world, picker);
    std::vector<ecs::Entity> things;
    world.Each<Pickup>([&](ecs::Entity entity, const Pickup& pickup) {
        if (pickup.rests && !world.Has<PutAway>(entity)) {
            things.push_back(entity);
        }
    });
    if (things.empty()) {
        return;
    }
    // A thing does not lie on another: which of two would be laid first is not the level's to say.
    const auto ofAThing = [&world](ecs::Entity drawn) {
        for (ecs::Entity at = drawn; !at.IsNull(); at = world.Parent(at)) {
            if (world.Has<Pickup>(at)) {
                return true;
            }
        }
        return false;
    };
    int moved = 0;
    float furthest = 0.0f;
    for (const ecs::Entity entity : things) {
        const std::optional<float> drop = picker.DropOnto(world, entity, kRestFrom, kRestWithin, ofAThing);
        if (!drop.has_value()) {
            if (const scene::Bounds bounds = picker.WorldBounds(world, entity); !bounds.Empty()) {
                const glm::vec3 at = (bounds.min + bounds.max) * 0.5f;
                DAI_LOG_INFO("game", "Nothing under the thing at {:.2f} {:.2f} {:.2f}: it stays where it is", at.x,
                             at.y, at.z);
            }
            continue;
        }
        if (std::abs(*drop) < 1e-4f) {
            continue;
        }
        glm::vec3 down(0.0f, -*drop, 0.0f);
        if (const ecs::Entity parent = world.Parent(entity); !parent.IsNull()) {
            if (const ecs::WorldTransform* placed = world.TryGet<ecs::WorldTransform>(parent)) {
                down = glm::vec3(glm::inverse(placed->matrix) * glm::vec4(down, 0.0f));
            }
        }
        world.Get<ecs::LocalTransform>(entity).translation += down;
        ++moved;
        furthest = std::max(furthest, std::abs(*drop));
    }
    if (moved > 0) {
        ecs::PropagateTransforms(world);
    }
    const std::chrono::duration<double, std::milli> elapsed = std::chrono::steady_clock::now() - start;
    DAI_LOG_INFO("game", "{} of {} things laid on what is under them in {:.0f} ms, the furthest by {:.3f} m", moved,
                 things.size(), elapsed.count(), furthest);
}

} // namespace

std::vector<Usable> ThingsToUse(scene::Scene& scene, const Carrier& carrier) {
    ecs::World& world = scene.World();
    const auto placeOf = [](const ecs::WorldTransform& placed) { return glm::vec3(placed.matrix[3]); };

    std::vector<Usable> things;
    if (carrier.takesByHand) {
        world.Each<Pickup, ecs::WorldTransform>(
            [&](ecs::Entity entity, const Pickup& pickup, const ecs::WorldTransform& placed) {
                if (world.Has<PutAway>(entity)) {
                    return;
                }
                things.push_back({.kind = UseKind::Take,
                                  .place = placeOf(placed) + math::kUp * pickup.glint,
                                  .reach = kTakeReach,
                                  .radius = kTakeRadius,
                                  .entity = entity});
            });
    }
    const auto table = [&](UseKind kind, ecs::Entity entity, const ecs::WorldTransform& placed) {
        things.push_back({.kind = kind,
                          .place = placeOf(placed) + math::kUp * 0.7f,
                          .reach = kTableReach,
                          .radius = kTableRadius,
                          .entity = entity});
    };
    if (carrier.inventory.has_value()) {
        world.Each<ItemBox, ecs::WorldTransform>(
            [&](ecs::Entity entity, const ItemBox& /*box*/, const ecs::WorldTransform& placed) {
                table(UseKind::ItemBox, entity, placed);
            });
    }
    world.Each<Typewriter, ecs::WorldTransform>(
        [&](ecs::Entity entity, const Typewriter& /*typewriter*/, const ecs::WorldTransform& placed) {
            table(UseKind::Typewriter, entity, placed);
        });
    world.Each<Searchable>([&](ecs::Entity entity, const Searchable& furniture) {
        if (!furniture.searched) {
            things.push_back({.kind = UseKind::Search,
                              .place = furniture.place,
                              .reach = kTableReach,
                              .radius = furniture.radius,
                              .entity = entity});
        }
    });
    world.Each<LightSwitch, ecs::WorldTransform>(
        [&](ecs::Entity entity, const LightSwitch& lightSwitch, const ecs::WorldTransform& placed) {
            const bool on = scene.Power().IsSwitchedOn(lightSwitch.circuit);
            things.push_back({.kind = on ? UseKind::SwitchOff : UseKind::SwitchOn,
                              .place = placeOf(placed),
                              .reach = kTakeReach,
                              .radius = kTakeRadius,
                              .entity = entity});
        });
    world.Each<FuseBox, ecs::WorldTransform>(
        [&](ecs::Entity entity, const FuseBox& box, const ecs::WorldTransform& placed) {
            things.push_back({.kind = CanPutFuse(box, carrier) ? UseKind::PutFuse : UseKind::Examine,
                              .place = placeOf(placed),
                              .reach = kTakeReach,
                              .radius = kTakeRadius,
                              .entity = entity});
        });
    const float dialReach = kDialReach + kEyeHeight * 0.5f;
    world.Each<PuzzleDial, ecs::WorldTransform>([&](ecs::Entity entity, const PuzzleDial& /*dial*/,
                                                    const ecs::WorldTransform& placed) {
        things.push_back(
            {.kind = UseKind::Turn, .place = placeOf(placed), .reach = dialReach, .radius = 0.25f, .entity = entity});
    });
    world.Each<Examine, ecs::WorldTransform>(
        [&](ecs::Entity entity, const Examine& examine, const ecs::WorldTransform& placed) {
            things.push_back({.kind = examine.file.empty() ? UseKind::Examine : UseKind::Read,
                              .place = placeOf(placed),
                              .reach = dialReach,
                              .radius = 0.25f,
                              .entity = entity});
        });
    // A lift's buttons (ADR-0219).
    world.Each<LiftButton, ecs::WorldTransform>(
        [&](ecs::Entity entity, const LiftButton& button, const ecs::WorldTransform& placed) {
            things.push_back({.kind = button.inside ? UseKind::RideLift : UseKind::CallLift,
                              .place = placeOf(placed),
                              .reach = kTakeReach,
                              .radius = kTakeRadius,
                              .entity = entity});
        });
    // Something heavy: pushed from behind it, and from elsewhere looked at.
    const glm::vec3 look = math::FromYawPitchRoll(carrier.yaw, 0.0f, 0.0f) * math::kForward;
    world.Each<HeavyThing>([&](ecs::Entity entity, const HeavyThing& thing) {
        if (thing.Done()) {
            return;
        }
        if (CanPush(thing, carrier.feet, look)) {
            const std::array<glm::vec3, 2> palms = PalmsOn(thing, carrier.feet);
            things.push_back({.kind = UseKind::Push,
                              .place = (palms[0] + palms[1]) * 0.5f,
                              .reach = kHeavyReach,
                              .radius = kHeavyRadius,
                              .entity = entity});
            return;
        }
        const glm::vec3 across = glm::cross(thing.way, math::kUp);
        const glm::vec3 front = thing.from + (thing.way * thing.moved) + (across * thing.high.z);
        things.push_back({.kind = UseKind::Examine,
                          .place = front + (math::kUp * kHeavySeen),
                          .reach = kHeavyReach,
                          .radius = kHeavyRadius,
                          .entity = entity});
    });
    // A ladder: from its foot, or from the floor at its top.
    if (const std::optional<scene::LadderEnd> end =
            carrier.climbing ? std::nullopt : scene::LadderInReach(world, {carrier.feet, look})) {
        const animation::LadderLine line = scene::LadderInWorld(world.Get<scene::Ladder>(end->ladder),
                                                                math::ToMatrix(scene::WorldPose(world, end->ladder)));
        const float seen = end->end == animation::Climb::End::Top ? line.FloorAlong() : kLadderSeen;
        things.push_back({.kind = UseKind::Climb,
                          .place = line.foot + (line.along * seen),
                          .reach = kLadderReach,
                          .radius = kLadderRadius,
                          .entity = end->ladder});
    }
    // The doors used by hand: on the leaf, at its handle, where it stands now (ADR-0199), never on the frame of a
    // doorway it stands open from; each leaf of a pair on its own. One that rises or slides closes by itself.
    world.Each<Door>([&](ecs::Entity entity, const Door& door) {
        if (door.radius >= 0.0f || (door.open && door.swing <= 0.0f)) {
            return;
        }
        things.push_back({.kind = door.open && !door.ajar.has_value() ? UseKind::Close : UseKind::Open,
                          .place = HandleOf(door) + math::kUp * kHandleHeight,
                          .reach = kHandDoorReach,
                          .radius = door.paired ? kHandDoorRadius * 0.5f : kHandDoorRadius,
                          .entity = entity});
    });
    return things;
}

bool InSight(const physics::PhysicsWorld& physics, const Usable& thing, const glm::vec3& eye, physics::BodyId self) {
    const bool door = thing.kind == UseKind::Open || thing.kind == UseKind::Close;
    const glm::vec3 to = thing.place - eye;
    const float distance = glm::length(to);
    const std::optional<physics::RayHit> hit =
        distance > 0.01f ? physics.CastRay(eye, to / distance, distance, self) : std::nullopt;
    return !hit.has_value() || hit->distance >= distance - (door ? kHandleInSight : thing.radius + 0.3f);
}

InteractionSounds LoadInteractionSounds(scene::Scene& scene, std::string_view directory) {
    const auto load = [&](std::string_view name) {
        core::Result<audio::ClipHandle> clip = scene.Sounds().Load(std::string(directory) + std::string(name));
        if (!clip) {
            DAI_LOG_WARNING("game", "{}", core::Format(clip.error()));
            return audio::ClipHandle{};
        }
        return *clip;
    };
    const auto doorSounds = [&load](std::string_view kind, int count) {
        std::vector<audio::ClipHandle> clips;
        for (int n = 1; n <= count; ++n) {
            clips.push_back(load(std::format("Doors/{}_{}.wav", kind, n)));
        }
        return clips;
    };
    static constexpr std::array<std::pair<PickupKind, std::string_view>, kPickupKinds> kPickups{
        {{PickupKind::Health, "health_bonus.wav"},
         {PickupKind::Armor, "armor_bonus.wav"},
         {PickupKind::HandgunAmmo, "handgun_ammo.wav"},
         {PickupKind::RifleAmmo, "shotgun_ammo.wav"},
         {PickupKind::Flashlight, "flashlight_bonus.wav"},
         {PickupKind::RedCard, "misc_bonus.wav"},
         {PickupKind::Rifle, "weapon_bonus.wav"},
         {PickupKind::Key, "misc_bonus.wav"},
         {PickupKind::Pouch, "armor_bonus.wav"},
         {PickupKind::Item, "misc_bonus.wav"},
         {PickupKind::Map, "misc_bonus.wav"}}};
    InteractionSounds sounds;
    sounds.random.seed(scene.NextSeed());
    for (const auto& [kind, name] : kPickups) {
        sounds.pickups[static_cast<std::size_t>(kind)] = load(name);
    }
    sounds.hingedOpen = doorSounds("open", 3);
    sounds.hingedClose = doorSounds("close", 4);
    sounds.hingedLocked = doorSounds("locked", 4);
    sounds.hingedUnlock = doorSounds("unlock", 2);
    sounds.slam = load("Doors/slam.wav");
    sounds.doorStart = load("door_start.wav");
    sounds.doorStop = load("door_stop.wav");
    sounds.click = load("flashlight.wav");
    sounds.scrape = load("Physics/scrape_wood.wav");
    sounds.thud = load("Physics/hit_wood_heavy_2.wav");
    return sounds;
}

std::optional<PickupKind> PickupOf(std::string_view kind) {
    if (kind == "health") {
        return PickupKind::Health;
    }
    if (kind == "armor") {
        return PickupKind::Armor;
    }
    if (kind == "handgun_ammo") {
        return PickupKind::HandgunAmmo;
    }
    if (kind == "rifle_ammo") {
        return PickupKind::RifleAmmo;
    }
    if (kind == "flashlight") {
        return PickupKind::Flashlight;
    }
    if (kind == "card") {
        return PickupKind::RedCard;
    }
    if (kind == "rifle") {
        return PickupKind::Rifle;
    }
    if (kind == "key") {
        return PickupKind::Key;
    }
    if (kind == "pouch") {
        return PickupKind::Pouch;
    }
    if (kind == "item") {
        return PickupKind::Item;
    }
    if (kind == "map") {
        return PickupKind::Map;
    }
    return std::nullopt;
}

/// The item a pickup is in an inventory, and how many (ADR-0150); none for what is used at once.
std::optional<ItemStack> ItemOf(const Pickup& pickup) {
    switch (pickup.kind) {
    case PickupKind::Health:
        return ItemStack{.id = "first_aid", .count = 1};
    case PickupKind::HandgunAmmo:
        return ItemStack{.id = "handgun_ammo", .count = pickup.count};
    case PickupKind::RifleAmmo:
        return ItemStack{.id = "rifle_ammo", .count = pickup.count};
    case PickupKind::Rifle:
        return ItemStack{.id = "rifle", .count = 1};
    case PickupKind::Key:
        return ItemStack{.id = "key." + pickup.key, .count = 1};
    case PickupKind::Item:
        return ItemStack{.id = pickup.item, .count = 1};
    default:
        return std::nullopt;
    }
}

void UseLiftButton(scene::Scene& scene, ecs::Entity entity, Carrier& carrier, ecs::Entity button) {
    ecs::World& world = scene.World();
    if (const LiftSounds* sounds = world.TryGet<LiftSounds>(entity); sounds != nullptr && sounds->button) {
        scene.Sounds().Play(sounds->button, {.volume = kClickVolume});
    }
    switch (PressLiftButton(world, button, carrier, scene.Power())) {
    case LiftAnswer::NoPower:
        Say(carrier, "message.no_power");
        break;
    case LiftAnswer::Locked:
        Say(carrier, "message.locked." + world.Get<Lift>(world.Get<LiftButton>(button).lift).key);
        break;
    case LiftAnswer::Called:
        break;
    }
}

std::optional<HandleLies> HandleAt(const ecs::World& world, ecs::Entity piece, std::size_t which, float ahead) {
    const Searchable* furniture = world.TryGet<Searchable>(piece);
    if (furniture == nullptr || which >= furniture->openings.size()) {
        return std::nullopt;
    }
    const Opening& opening = furniture->openings[which];
    // The model that the handle is a node of: what it hangs on that an animator moves.
    ecs::Entity model = opening.handle;
    while (world.IsAlive(model) && !world.Has<animation::Animator>(model)) {
        model = world.Parent(model);
    }
    const auto* animator = world.TryGet<animation::Animator>(model);
    const auto* placed = world.TryGet<ecs::WorldTransform>(model);
    if (animator == nullptr || placed == nullptr) {
        return std::nullopt;
    }
    const animation::ClipSet& clips = animator->Clips();
    const std::optional<std::size_t> clip = clips.Find(opening.clip);
    const auto node = std::ranges::find(animator->Targets(), opening.handle);
    if (!clip.has_value() || node == animator->Targets().end()) {
        return std::nullopt;
    }
    std::vector<math::Transform> pose = clips.restPose;
    const bool opens = furniture->open == which;
    animation::SamplePose(clips.clips[*clip], opens ? animator->Time() + (ahead * kOpensAt) : 0.0f, pose);
    glm::mat4 lies(1.0f);
    for (auto at = static_cast<std::int32_t>(std::distance(animator->Targets().begin(), node));
         at != animation::kNoParent; at = clips.parents[static_cast<std::size_t>(at)]) {
        lies = math::ToMatrix(pose[static_cast<std::size_t>(at)]) * lies;
    }
    lies = placed->matrix * lies;
    return HandleLies{.place = glm::vec3(lies[3]), .out = glm::normalize(glm::vec3(lies[2]))};
}

bool Slides(const Opening& opening, const HandleLies& handle) {
    const glm::vec3 gone = handle.place - opening.place;
    return glm::dot(gone, handle.out) > 0.985f * glm::length(gone) && opening.grip != Grip::Lid;
}

/// The action button (ADR-0180): finds what it would be used on, for the prompt, and on a press does it.
void UpdateUse(scene::Scene& scene, ecs::Entity entity, Carrier& carrier, const InteractionRules& rules, float step) {
    ecs::World& world = scene.World();
    const bool pressed = std::exchange(carrier.interactPressed, false);
    Use use;
    if (carrier.handOn.has_value() && carrier.reaching.has_value()) {
        // A drawer comes open with the hand on it; then the hand goes in, unless she has gone.
        carrier.use = {};
        const Searchable* furniture = world.TryGet<Searchable>(carrier.reaching->entity);
        const ecs::LocalTransform& view = world.Get<ecs::LocalTransform>(entity);
        if (furniture == nullptr || !furniture->open.has_value() ||
            glm::distance(view.translation, carrier.reaching->place) > kTableReach + 0.4f) {
            carrier.handOn.reset();
            carrier.reaching.reset();
            return;
        }
        const Opening& opening = furniture->openings[*furniture->open];
        const auto handle = HandleAt(world, carrier.reaching->entity, *furniture->open);
        if (handle.has_value()) {
            carrier.handOn = handle->place;
        }
        carrier.opensIn -= step;
        // She lets a door go before it takes her hand too far aside, and is by then past its edge.
        const bool slides = handle.has_value() && Slides(opening, *handle);
        if (!slides && glm::distance(*carrier.handOn, opening.place) > kLetsGo) {
            carrier.opensIn = std::min(carrier.opensIn, kLets);
        }
        if (carrier.opensIn > 0.0f) {
            return;
        }
        carrier.handOn.reset();
        carrier.reaching->place = opening.inside;
        carrier.reaching->handle = false;
        carrier.reaching->knob.reset();
        carrier.touchesIn = carrier.handReaches + kFeels;
        return;
    }
    if (carrier.reaching.has_value()) {
        // A hand is on its way (ADR-0239): the thing is used when it is there, if it still is.
        carrier.use = {};
        carrier.touchesIn -= step;
        if (carrier.touchesIn > 0.0f) {
            return;
        }
        use = *std::exchange(carrier.reaching, std::nullopt);
        if (!world.IsAlive(use.entity)) {
            return;
        }
    } else {
        carrier.use = FindUse(scene, entity, carrier);
        if (!pressed) {
            return;
        }
        use = std::exchange(carrier.use, {});
        if (carrier.handReaches > 0.0f && IsTouched(use.kind)) {
            // The hand goes to the handle it looks at, of furniture that opens.
            if (const Searchable* furniture = world.TryGet<Searchable>(use.entity)) {
                if (const auto which = OpeningFor(*furniture, world.Get<ecs::LocalTransform>(entity))) {
                    const auto handle = HandleAt(world, use.entity, *which);
                    use.place = furniture->openings[*which].place;
                    use.handle = true;
                    use.knob =
                        KnobLies{.grip = furniture->openings[*which].grip, .out = handle.value_or(HandleLies{}).out};
                }
            }
            if (const Door* door = world.TryGet<Door>(use.entity)) {
                if (const auto knob = KnobOf(*door, world.Get<ecs::LocalTransform>(use.entity),
                                             world.Get<ecs::LocalTransform>(entity).translation)) {
                    use.place = *knob;
                    use.handle = true;
                    use.knob = KnobLiesOf(*door, world.Get<ecs::LocalTransform>(use.entity),
                                          world.Get<ecs::LocalTransform>(entity).translation);
                    use.turns = use.knob.has_value() && !door->open && door->rise <= 0.0f;
                }
            }
            carrier.touchesIn = carrier.handReaches + (use.turns ? carrier.knobTurns : 0.0f);
            carrier.reaching = std::move(use);
            return;
        }
    }
    if (const Searchable* furniture = world.TryGet<Searchable>(use.entity);
        use.kind == UseKind::Search && furniture != nullptr) {
        if (const auto which = OpeningFor(*furniture, world.Get<ecs::LocalTransform>(entity))) {
            if (rules.knock) {
                rules.knock("wood", furniture->openings[*which].place);
            }
            use.place = furniture->openings[*which].place;
            OpenPiece(world, use.entity, *which, false);
            if (carrier.handReaches > 0.0f) {
                carrier.handOn = use.place;
                carrier.opensIn = furniture->openings[*which].seconds + kStillOn;
                carrier.reaching = std::move(use);
                return;
            }
        }
    }
    switch (use.kind) {
    case UseKind::Take:
        static_cast<void>(TakePickup(scene, entity, carrier, use.entity, rules));
        break;
    case UseKind::Search:
        Search(scene, entity, carrier, use.entity, rules);
        break;
    case UseKind::SwitchOn:
    case UseKind::SwitchOff:
        if (const LightSwitch* lightSwitch = world.TryGet<LightSwitch>(use.entity)) {
            const std::string circuit = lightSwitch->circuit;
            SetCircuit(scene, circuit, use.kind == UseKind::SwitchOn, true);
            if (const InteractionSounds* sounds = world.TryGet<InteractionSounds>(entity)) {
                scene.Sounds().Play(sounds->click, {.volume = kClickVolume});
            }
            if (!scene.Power().IsSupplied(circuit)) {
                Say(carrier, "message.no_power");
            }
        }
        break;
    case UseKind::PutFuse:
        UseFuseBox(scene, entity, carrier, use.entity, rules);
        break;
    case UseKind::ItemBox:
        carrier.atBox = true;
        break;
    case UseKind::Typewriter:
        carrier.atTypewriter = true;
        break;
    case UseKind::Turn:
    case UseKind::Examine:
    case UseKind::Read:
        if (world.Has<FuseBox>(use.entity)) {
            UseFuseBox(scene, entity, carrier, use.entity, rules);
            break;
        }
        UsePuzzle(scene, carrier, use.entity, world.TryGet<InteractionSounds>(entity), rules);
        break;
    case UseKind::Open:
    case UseKind::Close:
        // The doors' step opens it or closes it.
        carrier.usedDoor = use.entity;
        break;
    case UseKind::CallLift:
    case UseKind::RideLift:
        UseLiftButton(scene, entity, carrier, use.entity);
        break;
    case UseKind::Lift: {
        const ecs::LocalTransform& view = world.Get<ecs::LocalTransform>(entity);
        physics::PhysicsWorld& physics = scene.Physics();
        if (const std::optional<physics::RayHit> hit = physics.CastRay(
                view.translation, view.rotation * math::kForward, kLiftReach, physics.CharacterBody(carrier.character));
            hit.has_value() && physics.IsDynamic(hit->body) && physics.BodyMass(hit->body) <= kMostLifted) {
            carrier.held = hit->body;
        }
        break;
    }
    case UseKind::Push:
        // The step of what is heavy goes on with it while the button is down.
        carrier.pushes = use.entity;
        carrier.pushing = 0.0f;
        break;
    case UseKind::Climb:
        static_cast<void>(GetOnLadder(world, entity, carrier));
        break;
    case UseKind::None:
    case UseKind::Drop:
        break;
    }
}

void UpdatePickups(scene::Scene& scene, ecs::Entity entity, Carrier& carrier, const InteractionRules& rules,
                   const GlintBeam& glints, float delta) {
    ecs::World& world = scene.World();
    const glm::vec3 eye = world.Get<ecs::LocalTransform>(entity).translation;

    // The flashlight's beam, while it shines: where it starts and where it points.
    const scene::Light* torch = world.TryGet<scene::Light>(glints.light);
    const ecs::WorldTransform* torchTransform = world.TryGet<ecs::WorldTransform>(glints.light);
    const bool beam = !glints.spark.IsNull() && torch != nullptr && torch->enabled && torch->intensity > 0.0f &&
                      torchTransform != nullptr;
    const glm::vec3 beamOrigin = beam ? glm::vec3(torchTransform->matrix[3]) : glm::vec3(0.0f);
    const glm::vec3 beamAxis =
        beam ? glm::normalize(glm::vec3(torchTransform->matrix * glm::vec4(math::kForward, 0.0f))) : math::kForward;
    const physics::BodyId playerBody = scene.Physics().CharacterBody(carrier.character);
    // Glints are flickers, not part of the game's state (ADR-0205): their chance is their own.
    static std::minstd_rand random{std::random_device{}()};
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);

    // What the beam finds glints, now and then: nothing but the thing itself between the flashlight and the point.
    const auto glint = [&](const glm::vec3& point) {
        if (!beam) {
            return;
        }
        const glm::vec3 toPoint = point - beamOrigin;
        const float distance = glm::length(toPoint);
        const float chance = kGlintRate * delta * (1.0f - distance / kGlintRange);
        if (distance > 0.01f && glm::dot(toPoint / distance, beamAxis) > std::cos(glints.outerAngle) &&
            unit(random) < chance) {
            const std::optional<physics::RayHit> hit =
                scene.Physics().CastRay(beamOrigin, toPoint / distance, distance, playerBody);
            if (!hit.has_value() || hit->distance > distance - 0.3f) {
                const glm::vec3 scatter{unit(random) - 0.5f, unit(random) - 0.5f, unit(random) - 0.5f};
                scene.SpawnParticles(glints.spark, point + scatter * (2.0f * kGlintScatter), -toPoint / distance, 1);
            }
        }
    };
    // A file not yet read (ADR-0166) glints as an item does: a sheet among a table's things is found by it.
    world.Each<Examine, ecs::WorldTransform>(
        [&](ecs::Entity /*entity*/, const Examine& examine, const ecs::WorldTransform& placed) {
            if (!examine.file.empty() && std::ranges::find(carrier.files, examine.file) == carrier.files.end()) {
                glint(glm::vec3(placed.matrix[3]) + math::kUp * 0.05f);
            }
        });

    // Taken in passing, unless the hand takes them (ADR-0180).
    std::vector<ecs::Entity> near;
    world.Each<Pickup, ecs::LocalTransform>(
        [&](ecs::Entity lying, const Pickup& pickup, const ecs::LocalTransform& transform) {
            if (world.Has<PutAway>(lying)) {
                return;
            }
            glint(transform.translation + math::kUp * pickup.glint);
            if (!carrier.takesByHand && glm::distance(transform.translation, eye) < kPickupRadius + kEyeHeight * 0.5f) {
                near.push_back(lying);
            }
        });
    for (const ecs::Entity lying : near) {
        static_cast<void>(TakePickup(scene, entity, carrier, lying, rules));
    }
}

std::string_view MissingLock(const Door& door, const Carrier& carrier) {
    const auto missing = std::ranges::find_if(
        door.locks, [&carrier](const std::string& lock) { return !Meets(carrier, LockItem(lock)); });
    return missing != door.locks.end() ? std::string_view(*missing) : std::string_view{};
}

void OpenLock(Door& door, std::string_view lock) {
    if (std::erase(door.locks, lock) > 0 && door.locks.empty()) {
        door.locked = false;
    }
}

bool InDoorsWay(const Door& door, const glm::vec3& feet) {
    return InLeafsWay(LeafNow(door), feet, kBodyRadius);
}

std::optional<glm::vec3> KnobOf(const Door& door, const ecs::LocalTransform& hung, const glm::vec3& from) {
    if (!door.knob.has_value()) {
        return std::nullopt;
    }
    glm::vec3 knob = *door.knob;
    if ((glm::inverse(hung.rotation) * (from - hung.translation)).z < 0.0f) {
        knob.z = -knob.z;
    }
    return hung.translation + (hung.rotation * (knob * hung.scale));
}

std::optional<KnobLies> KnobLiesOf(const Door& door, const ecs::LocalTransform& hung, const glm::vec3& from) {
    if (!door.knob.has_value() || door.knob->z < kKnobWraps) {
        return std::nullopt;
    }
    const float side = (glm::inverse(hung.rotation) * (from - hung.translation)).z < 0.0f ? -1.0f : 1.0f;
    // Seen from its +Z, a leaf's free edge is on the right.
    return KnobLies{.out = hung.rotation * glm::vec3(0.0f, 0.0f, side), .edgeLeft = side < 0.0f};
}

std::optional<glm::vec3> FindKnob(std::span<const glm::vec3> corners) {
    float edge = 0.0f;
    for (const glm::vec3& corner : corners) {
        edge = std::max(edge, corner.x);
    }
    const auto near = [edge](const glm::vec3& corner) {
        return corner.x > edge - kKnobFromEdge && corner.y > kKnobLow && corner.y < kKnobHigh;
    };
    float out = 0.0f;
    for (const glm::vec3& corner : corners) {
        out = near(corner) ? std::max(out, corner.z) : out;
    }
    glm::vec3 low(std::numeric_limits<float>::max());
    glm::vec3 high(std::numeric_limits<float>::lowest());
    for (const glm::vec3& corner : corners) {
        if (near(corner) && corner.z > out * kKnobOut) {
            low = glm::min(low, corner);
            high = glm::max(high, corner);
        }
    }
    if (out <= 0.0f || std::max(high.x - low.x, high.y - low.y) > kKnobSize) {
        return std::nullopt;
    }
    return (low + high) * 0.5f;
}

bool LeansOn(const Door& door, const glm::vec3& feet, const glm::vec3& goes, bool runs) {
    const bool shut = !door.open && door.rise <= 0.0f;
    if (door.swing <= 0.0f || door.held || (!shut && !door.ajar.has_value()) ||
        std::abs(feet.y - door.middle.y) > kBangFloor) {
        return false;
    }
    const OpenLeaf leaf = LeafNow(door);
    const glm::quat turned = glm::angleAxis(leaf.turned, math::kUp);
    const glm::vec3 across = turned * door.closedRotation * glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 from = feet - leaf.hinge;
    const float depth = glm::dot(from, across);
    const float along = glm::dot(from, turned * leaf.shut);
    // One that is ajar opens only the way it does.
    if (!shut && depth * door.swingSign <= 0.0f) {
        return false;
    }
    const float into = glm::dot(goes, across) * (depth > 0.0f ? -1.0f : 1.0f);
    const float speed = glm::length(glm::vec2(goes.x, goes.z));
    return along > 0.0f && along < leaf.length && into > kLeansFastest && into > speed * kLeansInto &&
           std::abs(depth) < kBodyRadius + kLeansNear + (into * (runs ? kStrikesAhead : kLeansAhead));
}

/// Whether no one walks through as it stands: shut, or left ajar by less than a body needs.
bool Bars(const Door& door) {
    return door.ajar.has_value() ? door.rise < kDoorRise * 0.5f : !door.open && door.rise <= 0.0f;
}

ecs::Entity ShutDoorBetween(ecs::World& world, const glm::vec3& from, const glm::vec3& to, float reach) {
    ecs::Entity found;
    float nearest = reach;
    const std::array<glm::vec3, 2> way{from, to};
    world.Each<Door>([&](ecs::Entity entity, const Door& door) {
        const glm::vec3 off = door.middle - from;
        const float distance = glm::length(glm::vec2(off.x, off.z));
        if (door.swing <= 0.0f || !Bars(door) || distance > nearest || std::abs(off.y) > kBangFloor ||
            !GoesThrough(way, door.closedPosition, door.middle, 0.0f)) {
            return;
        }
        found = entity;
        nearest = distance;
    });
    if (!found.IsNull()) {
        return found;
    }
    // A way that crosses the frame's edge still comes to that door.
    world.Each<Door>([&](ecs::Entity entity, const Door& door) {
        const glm::vec3 off = door.middle - from;
        const float distance = glm::length(glm::vec2(off.x, off.z));
        const glm::vec3 across = door.closedRotation * glm::vec3(0.0f, 0.0f, 1.0f);
        if (door.swing > 0.0f && Bars(door) && distance <= nearest && std::abs(off.y) <= kBangFloor &&
            glm::dot(from - door.closedPosition, across) * glm::dot(to - door.closedPosition, across) < 0.0f &&
            GoesThrough(way, door.closedPosition, door.middle, kBangMargin)) {
            found = entity;
            nearest = distance;
        }
    });
    return found;
}

LeafInTheWay LeafStands(const Door& door, bool pairOpen) {
    if (door.swing <= 0.0f) {
        return LeafInTheWay::Not;
    }
    if (door.rise >= kDoorRise) {
        return door.swingSign >= 0.0f ? LeafInTheWay::OpenOneWay : LeafInTheWay::OpenTheOther;
    }
    if (door.rise <= 0.0f) {
        // Both shut, the doorway itself is.
        return door.paired && pairOpen ? LeafInTheWay::Shut : LeafInTheWay::Not;
    }
    return door.navLeafIs;
}

navigation::NavObstacle LeafObstacle(const Door& door, LeafInTheWay stands) {
    constexpr float kHalfThick = 0.03f;
    constexpr float kTall = 1.8f;
    const float turned = stands == LeafInTheWay::OpenOneWay     ? door.swing
                         : stands == LeafInTheWay::OpenTheOther ? -door.swing
                                                                : 0.0f;
    const OpenLeaf leaf = LeafOf(door.closedPosition, door.middle, door.leafLength, turned);
    const glm::vec3 along = glm::angleAxis(leaf.turned, math::kUp) * leaf.shut;
    const glm::vec3 across = glm::cross(math::kUp, along) * kHalfThick;
    const glm::vec3 end = leaf.hinge + (along * leaf.length);
    const float floor = door.middle.y;
    std::array<glm::vec3, 4> corners{leaf.hinge - across, leaf.hinge + across, end + across, end - across};
    navigation::NavObstacle obstacle = navigation::NavObstacle::Around(corners);
    obstacle.low = floor;
    obstacle.high = floor + kTall;
    obstacle.gives = true;
    return obstacle;
}

bool PushLeafShut(ecs::World& world, const glm::vec3& feet, float reach) {
    Door* found = nullptr;
    float nearest = reach;
    world.Each<Door>([&](ecs::Entity, Door& door) {
        if (door.swing <= 0.0f || door.radius >= 0.0f || !door.open || door.rise < kDoorRise ||
            std::abs(door.middle.y - feet.y) > kBangFloor || InDoorsWay(door, feet)) {
            return;
        }
        const OpenLeaf leaf = LeafNow(door);
        const glm::vec3 along = glm::angleAxis(leaf.turned, math::kUp) * leaf.shut;
        glm::vec3 from = feet - leaf.hinge;
        from.y = 0.0f;
        const float at = std::clamp(glm::dot(from, along), 0.0f, leaf.length);
        if (const float distance = glm::length(from - (along * at)); distance < nearest) {
            nearest = distance;
            found = &door;
        }
    });
    if (found != nullptr) {
        found->houseWants = false;
    }
    return found != nullptr;
}

bool BangOnDoor(scene::Scene& scene, ecs::Entity player, ecs::Entity entity, const glm::vec3& from) {
    ecs::World& world = scene.World();
    Door* door = world.IsAlive(entity) ? world.TryGet<Door>(entity) : nullptr;
    if (door == nullptr || (door->open && !door->ajar.has_value())) {
        return false;
    }
    if (door->ajar.has_value()) {
        // Nothing holds one that is ajar: whoever comes throws it open.
        door->ajar.reset();
        door->held = false;
        door->burst = true;
        if (const InteractionSounds* sounds = world.TryGet<InteractionSounds>(player);
            sounds != nullptr && sounds->slam) {
            scene.Sounds().Play(sounds->slam, {.position = door->middle + (math::kUp * 1.2f), .volume = kFirstBang});
        }
        return true;
    }
    const bool gives = !door->locked && !door->sealed;
    const float worn =
        std::clamp(1.0f - (static_cast<float>(door->holds - 1) / static_cast<float>(kDoorHolds - 1)), 0.0f, 1.0f);
    door->shakes = kBangShakes;
    door->holds = std::max(door->holds - 1, gives ? 0 : 1);
    if (const InteractionSounds* sounds = world.TryGet<InteractionSounds>(player); sounds != nullptr && sounds->slam) {
        scene.Sounds().Play(sounds->slam, {.position = door->middle + (math::kUp * 1.2f),
                                           .volume = glm::mix(kFirstBang, kLastBang, worn),
                                           .pitch = glm::mix(0.8f, 0.95f, worn)});
    }
    const bool bursts = door->holds <= 0;
    scene.ShowCaption({.text = bursts ? "caption.door_bursts" : "caption.door_banged",
                       .seconds = 2.0f,
                       .position = door->middle,
                       .reach = 20.0f});
    if (!bursts) {
        return false;
    }
    door->open = true;
    door->openedForCamera = false;
    door->burst = true;
    door->openedFrom = from;
    door->holds = kDoorHoldsAgain;
    door->shakes = 0.0f;
    DAI_LOG_INFO("game", "A door gives at {:.1f} {:.1f} {:.1f}", door->middle.x, door->middle.y, door->middle.z);
    return true;
}

bool OnBoltSide(const Door& door, const glm::vec3& point) {
    if (!door.boltedFrom.has_value()) {
        return false;
    }
    // Across the leaf, as it stands closed: its own z.
    const glm::vec3 across = door.closedRotation * glm::vec3(0.0f, 0.0f, 1.0f);
    const float bolt = glm::dot(*door.boltedFrom - door.closedPosition, across);
    return glm::dot(point - door.closedPosition, across) * bolt > 0.0f;
}

void UpdateDoors(scene::Scene& scene, ecs::Entity entity, Carrier& carrier, std::span<const glm::vec3> standing,
                 float delta) {
    ecs::World& world = scene.World();
    InteractionSounds* sounds = world.TryGet<InteractionSounds>(entity);
    // A wooden leaf on hinges is heard as one (ADR-0189), recorded: its latch and hinges as it opens, the frame it
    // meets as it closes (the recording a second long to it, as the leaf), its handle tried while locked, its key.
    // A door that rises or slides is heard by its motor as it starts and as it stops.
    const auto play = [&](const Door& door, DoorSound sound, float delay = 0.0f, float level = 1.0f) {
        if (sounds == nullptr) {
            return;
        }
        const auto any = [sounds](const std::vector<audio::ClipHandle>& clips) {
            return clips.empty() ? audio::ClipHandle{} : clips[sounds->random() % clips.size()];
        };
        const bool wooden = door.swing > 0.0f;
        audio::ClipHandle clip;
        switch (sound) {
        case DoorSound::Open:
            clip = wooden ? any(sounds->hingedOpen) : sounds->doorStart;
            break;
        case DoorSound::Close:
            clip = wooden ? any(sounds->hingedClose) : sounds->doorStart;
            break;
        case DoorSound::Locked:
            clip = wooden ? any(sounds->hingedLocked) : audio::ClipHandle{};
            break;
        case DoorSound::Unlock:
            clip = wooden ? any(sounds->hingedUnlock) : audio::ClipHandle{};
            break;
        }
        if (clip) {
            const bool handle = sound == DoorSound::Locked || sound == DoorSound::Unlock;
            const float volume = !wooden ? kMotorDoorVolume : handle ? kDoorHandleVolume : kHingedDoorVolume;
            scene.Sounds().Play(clip, {.position = door.middle, .volume = volume * level, .delay = delay});
        }
        // Each with its caption (ADR-0075).
        static constexpr std::array<std::string_view, 4> kCaptions{"caption.door_open", "caption.door_close",
                                                                   "caption.door_locked", "caption.door_unlock"};
        if (clip || sound == DoorSound::Open || sound == DoorSound::Close) {
            scene.ShowCaption({.text = std::string(kCaptions.at(static_cast<std::size_t>(sound))),
                               .seconds = 2.0f,
                               .position = door.middle,
                               .reach = 15.0f});
        }
    };
    const glm::vec3 eye = world.Get<ecs::LocalTransform>(entity).translation;
    // The door the action button was used on (ADR-0180), if any.
    const ecs::Entity usedDoor = std::exchange(carrier.usedDoor, {});
    const std::optional<glm::vec3> camera = scene.CinematicPosition();
    // Where the camera goes next: a door it only passes stays shut (ADR-0192).
    std::vector<glm::vec3> cameraWay;
    if (camera.has_value()) {
        const auto steps = static_cast<int>(std::lround(kCameraDoorAhead / kCameraDoorStep));
        for (int step = 0; step <= steps; ++step) {
            cameraWay.push_back(scene.CinematicPosition(static_cast<float>(step) * kCameraDoorStep).value_or(*camera));
        }
    }
    // Who stands in a leaf's way keeps it open: the carrier, and the others.
    const auto inTheWay = [&](const Door& door) {
        const auto blocks = [&door](const glm::vec3& place) { return InDoorsWay(door, place); };
        return blocks(carrier.feet) || std::ranges::any_of(standing, blocks);
    };
    // Keys the doors still locked name: a key none names is thrown away once it opened its last (ADR-0150). A pair
    // is one door.
    std::vector<std::string> stillLocked;
    world.Each<Door>([&stillLocked](ecs::Entity /*entity*/, const Door& door) {
        if (door.locked && !door.second) {
            stillLocked.insert(stillLocked.end(), door.locks.begin(), door.locks.end());
        }
    });

    // A pair's key unlocks both its leaves.
    std::vector<int> unlockedPairs;
    bool leans = false;
    carrier.handAlongBefore = std::exchange(carrier.handAlong, std::nullopt);
    carrier.palmOff = glm::vec3(0.0f);
    carrier.knobAlongBefore = std::exchange(carrier.knobAlong, std::nullopt);
    const bool lets = std::exchange(carrier.letsGo, false) || carrier.dead || !carrier.interactHeld;
    carrier.holdsDoor = false;
    carrier.knobLetsGoIn = 0.0f;
    // The way they face on the floor, and where they stand: a door they hold goes with these, not with the head's.
    const glm::vec3 look = world.Get<ecs::LocalTransform>(entity).rotation * math::kForward;
    const glm::quat facing = glm::angleAxis(std::atan2(-look.x, -look.z), math::kUp);
    // Whether a hand that has got to a door's knob keeps it, as the button is still down.
    const auto takes = [&](const Door& door, const ecs::LocalTransform& transform) {
        const std::optional<glm::vec3> knob = KnobOf(door, transform, eye);
        return knob.has_value() && carrier.handReaches > 0.0f && !lets && !camera.has_value() &&
               glm::length(glm::vec2(knob->x - carrier.feet.x, knob->z - carrier.feet.z)) < kHoldReach;
    };
    const auto hold = [&](Door& door, const ecs::LocalTransform& transform, bool wasOpen) {
        door.held = true;
        door.heldFor = 0.0f;
        door.heldOpen = wasOpen;
        door.heldTurned = TurnedBy(door.swing, door.rise / kDoorRise);
        door.heldFrom = *KnobOf(door, transform, eye);
        door.heldAt = glm::inverse(facing) * (door.heldFrom - carrier.feet);
        door.pushed = false;
        door.burst = false;
    };
    world.Each<Door, ecs::LocalTransform>([&](ecs::Entity hung, Door& door, ecs::LocalTransform& transform) {
        const float distance = glm::distance(door.middle, eye);
        const bool byHand = door.radius < 0.0f;
        const bool used = byHand && hung == usedDoor;
        // A leaf on hinges that a hand opened stays open until a hand closes it (ADR-0180).
        const bool hinged = byHand && door.swing > 0.0f;
        // The house moves it (ADR-0195), as a hand would, but none: never onto someone, never a lock.
        if (const std::optional<bool> wants = std::exchange(door.houseWants, std::nullopt); wants.has_value()) {
            const bool slam = std::exchange(door.houseSlam, false);
            if (!*wants && door.open && !door.held && !inTheWay(door)) {
                door.open = false;
                door.unlatched = door.unlatched && !slam;
                door.openedForCamera = false;
                if (slam && sounds != nullptr && sounds->slam) {
                    // The recording's blow when the leaf meets the frame.
                    scene.Sounds().Play(sounds->slam, {.position = door.middle,
                                                       .volume = kHingedDoorVolume,
                                                       .delay = std::max((door.rise / kDoorSpeed) - 0.1f, 0.0f)});
                } else {
                    play(door, DoorSound::Close);
                }
            } else if (*wants && !door.open && !door.locked && !door.sealed) {
                door.open = true;
                door.openedForCamera = false;
                door.timeLeft = kDoorOpenTime;
                door.openedFrom = eye;
                play(door, DoorSound::Open);
            }
        }
        // One that does not latch opens to a body: slowly at a walk, and with a bang at a run.
        if (carrier.pushesDoors && !carrier.dead && hinged && door.unlatched && !door.locked && !door.sealed && !used &&
            !camera.has_value() && LeansOn(door, carrier.feet, carrier.goes, carrier.runs)) {
            leans = true;
            if (carrier.runs || carrier.leans >= kLeansFor) {
                // One left ajar goes on the way it opened, with no latch to hear.
                const bool wasAjar = std::exchange(door.ajar, std::nullopt).has_value();
                door.open = true;
                door.openedForCamera = false;
                door.openedFrom = wasAjar ? door.openedFrom : eye;
                door.pushed = !carrier.runs;
                const OpenLeaf leaf = LeafNow(door);
                const float left = glm::dot(glm::cross(math::kUp, carrier.goes), leaf.shut) > 0.0f ? 1.0f : -1.0f;
                door.palm = std::clamp(glm::dot(carrier.feet - leaf.hinge, leaf.shut) + (left * kPalmLeft),
                                       kPalmFromEdge, std::max(leaf.length - kPalmFromEdge, kPalmFromEdge));
                door.burst = carrier.runs;
                play(door, DoorSound::Open, 0.0f, wasAjar ? kHeldLevel : 1.0f);
                if (carrier.runs) {
                    carrier.struckDoor = true;
                    scene.MakeNoise({.position = door.middle, .reach = kStruckNoise, .maker = entity});
                    if (sounds != nullptr && sounds->slam) {
                        scene.Sounds().Play(sounds->slam, {.position = door.middle + (math::kUp * kPalmHeight),
                                                           .volume = kHingedDoorVolume,
                                                           .pitch = 1.1f});
                    }
                }
            }
        }
        if (door.open && used && hinged && takes(door, transform)) {
            hold(door, transform, !door.ajar.has_value());
        } else if (door.open && used && hinged && door.ajar.has_value()) {
            // On from where it was left.
            door.ajar.reset();
            play(door, DoorSound::Open, 0.0f, kHeldLevel);
        } else if (door.open && used && hinged) {
            if (inTheWay(door)) {
                Say(carrier, "message.door_blocked");
            } else {
                door.open = false;
                door.openedForCamera = false;
                play(door, DoorSound::Close);
            }
        } else if (!door.open && (byHand ? used : distance < door.radius)) {
            const bool bolted = door.locked && door.boltedFrom.has_value();
            const bool boltDrawn = bolted && OnBoltSide(door, eye);
            const std::string_view missing = MissingLock(door, carrier);
            const bool opens = bolted ? boltDrawn : door.locks.empty() ? carrier.hasRedCard : missing.empty();
            const bool shut = door.sealed || (door.locked && !opens);
            if (shut && used) {
                // Its handle, tried (ADR-0189).
                play(door, DoorSound::Locked);
            }
            if (door.sealed) {
                Say(carrier, "message.sealed");
            } else if (shut) {
                // A door with a key says which: message.locked.<key> (ADR-0141), the first that is missing.
                Say(carrier, bolted            ? std::string("message.bolted")
                             : missing.empty() ? std::string("message.locked")
                                               : "message.locked." + std::string(missing));
            } else {
                if (boltDrawn) {
                    Say(carrier, "message.bolt_drawn");
                }
                for (const std::string& lock : door.locks) {
                    if (carrier.inventory.has_value() && std::ranges::count(stillLocked, lock) <= 1) {
                        static_cast<void>(carrier.inventory->Take(LockItem(lock), 1));
                        carrier.keys = carrier.inventory->Keys();
                        Say(carrier, "message.key_discarded." + lock);
                    }
                }
                door.locks.clear();
                // A wooden door's key turns before it opens (ADR-0189).
                const bool keyTurns = door.locked && door.swing > 0.0f;
                if (keyTurns) {
                    play(door, DoorSound::Unlock);
                    door.wait = kKeyTurnSeconds;
                }
                if (door.locked && door.paired) {
                    unlockedPairs.push_back(door.id);
                }
                door.locked = false;
                door.open = true;
                door.openedForCamera = false;
                door.timeLeft = kDoorOpenTime;
                if (door.rise == 0.0f) {
                    door.openedFrom = eye;
                }
                const bool held = hinged && !keyTurns && takes(door, transform);
                if (held) {
                    door.swingSign = SwingAwayFrom(eye, door.closedPosition, door.closedRotation);
                    hold(door, transform, false);
                }
                play(door, DoorSound::Open, keyTurns ? kKeyTurnSeconds : 0.0f, held ? kHeldLevel : 1.0f);
            }
        }
        // A cinematic camera flies through the doors a player walks through (ADR-0120): those that open by
        // themselves, and the card reader's; the doors with a red lamp stay shut, and so do those held shut, even
        // with the camera on them as they slam (ADR-0188). A leaf on hinges opens only if the camera's way goes
        // through its doorway, not for a camera that passes it (ADR-0192).
        const bool cameraComes =
            camera.has_value() &&
            (door.swing > 0.0f ? GoesThrough(cameraWay, door.closedPosition, door.middle, kCameraDoorMargin)
                               : glm::distance(door.middle, *camera) < kCameraDoorRadius);
        if (cameraComes && !door.sealed && (!byHand || door.cardReader || (door.swing > 0.0f && !door.locked))) {
            door.ajar.reset();
            if (!door.open) {
                door.open = true;
                door.openedForCamera = true;
                if (door.rise == 0.0f) {
                    door.openedFrom = *camera;
                }
                play(door, DoorSound::Open);
            }
            door.timeLeft = std::max(door.timeLeft, door.openedForCamera ? 1.0f : kDoorOpenTime);
        }
        if (door.open && ((door.closable && !hinged) || door.openedForCamera)) {
            door.timeLeft -= delta;
            // Never down on the carrier.
            if (door.timeLeft <= 0.0f && distance >= kDoorRadius) {
                door.open = false;
                door.openedForCamera = false;
                play(door, DoorSound::Close);
            }
        }
        if (door.wait > 0.0f) {
            door.wait = std::max(door.wait - delta, 0.0f);
            return;
        }
        door.burst = door.burst && door.open;
        door.pushed = door.pushed && door.open && door.rise < kDoorRise;
        door.unlatched = door.unlatched || (door.open && door.rise > 0.0f);
        door.shakes = std::max(door.shakes - delta, 0.0f);
        const float step = kDoorSpeed * delta * (door.burst ? kBurstSpeed : door.pushed ? kPushedSpeed : 1.0f);
        door.held = door.held && door.open && !door.sealed;
        if (!door.open) {
            door.ajar.reset();
        }
        float rise = std::clamp(door.rise + (door.open ? step : -step), 0.0f, kDoorRise);
        if (door.held) {
            door.heldFor += delta;
            const glm::vec3 wanted = carrier.feet + (facing * door.heldAt);
            const std::optional<glm::vec3> knob = KnobOf(door, transform, eye);
            const bool gone = !knob.has_value() ||
                              glm::length(glm::vec2(knob->x - carrier.feet.x, knob->z - carrier.feet.z)) > kHoldsUntil;
            const float turned = TurnedBy(door.swing, door.rise / kDoorRise);
            if (lets || gone || camera.has_value()) {
                door.held = false;
                door.led = gone ? 0.0f : std::max(door.led, kHandLeaves);
                door.ajar.reset();
                if (door.heldFor < kPressed) {
                    // The button was only pressed: it shuts one that stood open, and opens any other.
                    if (door.heldOpen && inTheWay(door)) {
                        Say(carrier, "message.door_blocked");
                    } else if (door.heldOpen) {
                        door.open = false;
                        play(door, DoorSound::Close);
                    }
                } else if (turned < kNearlyShut * door.swing) {
                    door.open = false;
                    play(door, DoorSound::Close, 0.0f, kHeldLevel);
                } else if (turned < kNearlyOpen * door.swing) {
                    door.ajar = door.rise;
                }
                rise = door.rise;
            } else {
                carrier.holdsDoor = true;
                const float goal =
                    HeldTurn(door.closedPosition, door.heldFrom, wanted, door.heldTurned, door.swingSign, door.swing);
                const float follows = (goal - turned) * (1.0f - std::exp(-kHeldFollows * delta));
                rise = kDoorRise * FractionTurned(door.swing, turned + std::clamp(follows, -kHeldFastest * delta,
                                                                                  kHeldFastest * delta));
            }
        } else if (door.ajar.has_value()) {
            rise = door.rise;
        }
        // It never goes through who stands before it: it waits for them.
        if (hinged && door.open && !door.burst && !door.openedForCamera && rise != door.rise) {
            const OpenLeaf now = LeafNow(door);
            OpenLeaf next = now;
            next.turned = door.swingSign * TurnedBy(door.swing, rise / kDoorRise);
            const auto meets = [&](const glm::vec3& place) {
                const float after = FromLeaf(next, place);
                return std::abs(place.y - door.middle.y) < kBangFloor && after < kBodyRadius &&
                       after < FromLeaf(now, place);
            };
            if (meets(carrier.feet) || std::ranges::any_of(standing, meets)) {
                rise = door.rise;
            }
        }
        // A motor stops; a wooden leaf's recordings end where it does.
        if (rise != door.rise && (rise == 0.0f || rise == kDoorRise) && door.swing <= 0.0f && sounds != nullptr) {
            scene.Sounds().Play(sounds->doorStop, {.position = door.middle, .volume = kMotorDoorVolume});
        }
        if (door.swing > 0.0f) {
            // A leaf on hinges (ADR-0170): it swings away from who opened it.
            if (door.rise == 0.0f && rise > 0.0f) {
                door.swingSign = SwingAwayFrom(door.openedFrom, door.closedPosition, door.closedRotation);
            }
            door.rise = rise;
            transform.rotation = SwungRotation(door.closedRotation, door.swingSign * door.swing, door.rise / kDoorRise);
            if (used && carrier.handReaches > 0.0f && !door.locked) {
                door.led = kHandLeads;
            }
            if (door.held || door.led > 0.0f) {
                door.led = door.held ? door.led : std::max(door.led - delta, 0.0f);
                carrier.handAlong = KnobOf(door, transform, eye);
                carrier.knobAlong = KnobLiesOf(door, transform, eye);
                carrier.knobLetsGoIn = door.held ? 0.0f : door.led;
            }
            if (door.pushed) {
                // On the side of the leaf that who pushes it is on.
                const OpenLeaf leaf = LeafNow(door);
                const glm::quat turned = glm::angleAxis(leaf.turned, math::kUp);
                const glm::vec3 side = turned * door.closedRotation * glm::vec3(0.0f, 0.0f, door.swingSign);
                const glm::vec3 palm = glm::vec3(leaf.hinge.x, door.middle.y + kPalmHeight, leaf.hinge.z) +
                                       (turned * leaf.shut * door.palm) + (side * kPalmOff);
                if (glm::distance(palm, eye) < kPalmReach && glm::dot(eye - palm, side) > 0.0f) {
                    carrier.handAlong = palm;
                    carrier.palmOff = side;
                    carrier.knobAlong.reset();
                }
            }
            if (door.shakes > 0.0f) {
                const float left = door.shakes / kBangShakes;
                transform.rotation =
                    transform.rotation *
                    glm::angleAxis(kBangTurns * left * left * std::sin((kBangShakes - door.shakes) * 60.0f), math::kUp);
            }
            return;
        }
        door.rise = rise;
        transform.translation = door.closedPosition + door.travel * (door.rise / kDoorRise);
    });
    carrier.leans = leans ? carrier.leans + delta : 0.0f;
    if (!unlockedPairs.empty()) {
        world.Each<Door>([&unlockedPairs](ecs::Entity /*entity*/, Door& door) {
            if (door.paired && std::ranges::find(unlockedPairs, door.id) != unlockedPairs.end()) {
                door.locks.clear();
                door.locked = false;
            }
        });
    }
}

void UpdateDoorways(scene::Scene& scene) {
    ecs::World& world = scene.World();
    // An open door lets those who walk through (ADR-0069).
    if (navigation::NavMesh* mesh = scene.Navigation()) {
        // How far each leaf of a pair stands open.
        std::map<std::pair<int, bool>, float> leaves;
        world.Each<Door>([&leaves](ecs::Entity, const Door& door) {
            if (door.paired) {
                leaves[{door.id, door.second}] = door.rise;
            }
        });
        const auto othersRise = [&leaves](const Door& door) {
            const auto other = door.paired ? leaves.find({door.id, !door.second}) : leaves.end();
            return other != leaves.end() ? other->second : 0.0f;
        };
        world.Each<Door, ecs::LocalTransform>([&](ecs::Entity, Door& door, const ecs::LocalTransform& transform) {
            // A pair's doorway is shut while both its leaves are.
            const bool shut = door.swing > 0.0f ? std::max(door.rise, othersRise(door)) < kDoorRise * 0.5f
                                                : glm::distance(transform.translation, door.closedPosition) < 0.3f;
            if (door.navBox.has_value() && shut != door.navShut) {
                door.navShut = shut;
                mesh->SetBlocked(door.navBox->low, door.navBox->high, shut);
            }
        });
        // An open leaf stands in the way, and so does the shut one of a pair whose other is open (ADR-0225).
        world.Each<Door>([&](ecs::Entity, Door& door) {
            const bool pairOpen = othersRise(door) > 0.0f;
            const LeafInTheWay stands = door.navBox.has_value() ? LeafStands(door, pairOpen) : LeafInTheWay::Not;
            if (stands == door.navLeafIs) {
                return;
            }
            door.navLeafIs = stands;
            if (door.navLeaf != 0) {
                mesh->RemoveObstacle(door.navLeaf);
                door.navLeaf = 0;
            }
            if (stands != LeafInTheWay::Not) {
                door.navLeaf = mesh->AddObstacle(LeafObstacle(door, stands));
            }
        });
    }
    // Doors that moved move in the acoustic scene too.
    world.Each<DoorAcoustics, ecs::WorldTransform>(
        [&scene](ecs::Entity /*door*/, DoorAcoustics& acoustics, const ecs::WorldTransform& transform) {
            if (transform.matrix != acoustics.placed) {
                acoustics.placed = transform.matrix;
                scene.Sounds().MoveAcousticMesh(acoustics.mesh, transform.matrix);
            }
        });
}

void SealDoors(scene::Scene& scene, std::string_view key, bool seal) {
    ecs::World& world = scene.World();
    DAI_LOG_INFO("game", "The doors of '{}' are {}", key, seal ? "held shut" : "let go");
    // A pair's two leaves together (ADR-0199), whichever one is named.
    std::vector<int> pairs;
    world.Each<Door>([&](ecs::Entity entity, const Door& door) {
        const scene::NodeName* name = world.TryGet<scene::NodeName>(entity);
        if (door.paired && name != nullptr && name->value == key) {
            pairs.push_back(door.id);
        }
    });
    world.Each<Door>([&](ecs::Entity entity, Door& door) {
        const scene::NodeName* name = world.TryGet<scene::NodeName>(entity);
        if (std::ranges::find(door.keys, key) != door.keys.end() || (name != nullptr && name->value == key) ||
            (door.paired && std::ranges::find(pairs, door.id) != pairs.end())) {
            door.sealed = seal;
            if (seal) {
                door.open = false;
                door.openedForCamera = false;
            }
        }
    });
}

void SwitchCircuit(scene::Scene& scene, std::string_view circuit, bool on) {
    SetCircuit(scene, circuit, on, true);
}

std::optional<HandDoor> HandDoorOf(scene::Scene& scene, ecs::Entity entity) {
    const Door* door = scene.World().IsAlive(entity) ? scene.World().TryGet<Door>(entity) : nullptr;
    if (door == nullptr || door->radius >= 0.0f || door->swing <= 0.0f) {
        return std::nullopt;
    }
    return HandDoor{.middle = door->middle, .open = door->open, .shut = door->locked || door->sealed};
}

void MoveDoor(scene::Scene& scene, ecs::Entity entity, bool open, bool slam) {
    const Door* moved = scene.World().TryGet<Door>(entity);
    if (moved == nullptr) {
        return;
    }
    // The house moves a pair's two leaves together (ADR-0199).
    const ecs::Entity only = entity;
    const bool paired = moved->paired;
    const int id = moved->id;
    scene.World().Each<Door>([&](ecs::Entity other, Door& door) {
        if (other == only || (paired && door.paired && door.id == id)) {
            door.houseWants = open;
            door.houseSlam = slam && !open;
        }
    });
}

std::vector<MapDoor> MapDoors(scene::Scene& scene) {
    std::vector<MapDoor> doors;
    scene.World().Each<Door>([&doors](ecs::Entity /*entity*/, const Door& door) {
        if (door.second) {
            return;
        }
        doors.push_back({.position = door.middle,
                         .locked = door.locked,
                         .lock = door.locks.empty() ? std::string{} : door.locks.front()});
    });
    return doors;
}

std::vector<glm::vec3> PickupPlaces(scene::Scene& scene) {
    std::vector<glm::vec3> places;
    ecs::World& world = scene.World();
    world.Each<Pickup, ecs::LocalTransform>(
        [&places](ecs::Entity /*entity*/, const Pickup& /*pickup*/, const ecs::LocalTransform& transform) {
            places.push_back(transform.translation);
        });
    // A puzzle not yet solved is something left in its room too (ADR-0153).
    std::vector<std::string> unsolved;
    world.Each<Puzzle>([&unsolved](ecs::Entity /*entity*/, const Puzzle& puzzle) {
        if (!puzzle.solved) {
            unsolved.push_back(puzzle.id);
        }
    });
    world.Each<PuzzleDial, ecs::WorldTransform>(
        [&](ecs::Entity /*entity*/, const PuzzleDial& dial, const ecs::WorldTransform& placed) {
            if (std::ranges::find(unsolved, dial.puzzle) != unsolved.end()) {
                places.emplace_back(placed.matrix[3]);
            }
        });
    return places;
}

namespace {

std::string JoinWords(const std::vector<std::string>& words) {
    std::string text;
    for (const std::string& word : words) {
        text += (text.empty() ? "" : " ") + word;
    }
    return text;
}

} // namespace

void SaveDoor(const Door& door, const std::string& prefix, scene::SaveData& data) {
    data.Put(prefix + ".locked", door.locked);
    if (door.keys.size() > 1) {
        data.Put(prefix + ".locks", JoinWords(door.locks));
    }
    data.Put(prefix + ".sealed", door.sealed);
    data.Put(prefix + ".open", door.open);
    data.Put(prefix + ".rise", static_cast<double>(door.rise));
    data.Put(prefix + ".unlatched", door.unlatched);
    data.Put(prefix + ".ajar", door.held || door.ajar.has_value());
}

void LoadDoor(Door& door, const std::string& prefix, const scene::SaveData& data) {
    const std::optional<bool> locked = data.Flag(prefix + ".locked");
    door.locked = locked.value_or(door.locked);
    if (const std::optional<std::string> locks = data.Text(prefix + ".locks")) {
        door.locks = Words(*locks);
    } else if (locked.has_value() && door.locks.size() > 1) {
        // Saved while the door had one lock (ADR-0208): it keeps that one, its first. What the others take may have
        // been thrown away by then.
        door.locks.resize(1);
    }
    if (!door.locked) {
        door.locks.clear();
    }
    door.sealed = data.Flag(prefix + ".sealed").value_or(false);
    door.open = data.Flag(prefix + ".open").value_or(door.open);
    door.rise = static_cast<float>(data.Number(prefix + ".rise").value_or(door.rise));
    door.unlatched = data.Flag(prefix + ".unlatched").value_or(door.open);
    if (data.Flag(prefix + ".ajar").value_or(false) && door.open) {
        door.ajar = door.rise;
    }
}

namespace {

/// The wings lit as their boxes have them, as if long since.
void FeedAll(scene::Scene& scene) {
    ecs::World& world = scene.World();
    std::vector<FuseBox> boxes;
    world.Each<FuseBox>([&boxes](ecs::Entity, const FuseBox& box) { boxes.push_back(box); });
    for (const FuseBox& box : boxes) {
        Feed(box, scene.Power(), LongAgo(scene));
        ShowFuses(world, box);
    }
}

} // namespace

void SaveInteractables(scene::Scene& scene, scene::SaveData& data) {
    ecs::World& world = scene.World();
    // The pickups still there, and the doors as they are.
    data.Put("pickups.saved", true);
    world.Each<Pickup, scene::SaveKey>(
        [&data](ecs::Entity, const Pickup&, const scene::SaveKey& key) { data.Put("pickup." + key.value, true); });
    world.Each<Door, scene::SaveKey>([&data](ecs::Entity, const Door& door, const scene::SaveKey& key) {
        SaveDoor(door, "door." + key.value, data);
    });
    // The circuits someone switched (ADR-0183).
    for (const auto& [circuit, on] : scene.Power().Switched()) {
        data.Put("power." + circuit, on);
    }
    world.Each<FuseBox, scene::SaveKey>([&data](ecs::Entity, const FuseBox& box, const scene::SaveKey& key) {
        data.Put("fuses." + key.value, static_cast<double>(box.fuses));
    });
    world.Each<HeavyThing, scene::SaveKey>([&data](ecs::Entity, const HeavyThing& thing, const scene::SaveKey& key) {
        data.Put("heavy." + key.value, static_cast<double>(thing.moved));
    });
    world.Each<Lift, scene::SaveKey>([&data](ecs::Entity, const Lift& lift, const scene::SaveKey& key) {
        SaveLift(lift, "lift." + key.value, data);
    });
    // The furniture already searched (ADR-0182).
    world.Each<Searchable, scene::SaveKey>(
        [&data](ecs::Entity, const Searchable& furniture, const scene::SaveKey& key) {
            data.Put("search." + key.value, furniture.searched);
            if (furniture.open.has_value()) {
                data.Put("open." + key.value, static_cast<double>(*furniture.open));
            }
        });
    // The puzzles (ADR-0153): each dial's position, and which are solved.
    world.Each<PuzzleDial, scene::SaveKey>([&data](ecs::Entity, const PuzzleDial& dial, const scene::SaveKey& key) {
        data.Put("dial." + key.value, static_cast<double>(dial.position));
    });
    world.Each<Puzzle, scene::SaveKey>([&data](ecs::Entity, const Puzzle& puzzle, const scene::SaveKey& key) {
        data.Put("puzzle." + key.value, puzzle.solved);
    });
}

void LoadInteractables(scene::Scene& scene, const scene::SaveData& data) {
    ecs::World& world = scene.World();
    // The pickups taken are gone.
    if (data.Flag("pickups.saved").value_or(false)) {
        std::vector<ecs::Entity> taken;
        world.Each<Pickup, scene::SaveKey>([&](ecs::Entity entity, const Pickup&, const scene::SaveKey& key) {
            // One the level has only since the save was made was never taken (ADR-0204).
            if (!data.Has("pickup." + key.value) && !data.IsNew(key.value)) {
                taken.push_back(entity);
            }
        });
        for (const ecs::Entity entity : taken) {
            world.Destroy(entity);
        }
    }
    world.Each<Door, scene::SaveKey>(
        [&data](ecs::Entity, Door& door, const scene::SaveKey& key) { LoadDoor(door, "door." + key.value, data); });
    world.Each<Lift, scene::SaveKey>(
        [&data](ecs::Entity, Lift& lift, const scene::SaveKey& key) { LoadLift(lift, "lift." + key.value, data); });
    world.Each<HeavyThing, scene::SaveKey>([&](ecs::Entity entity, HeavyThing& thing, const scene::SaveKey& key) {
        SetMoved(world, entity, thing, static_cast<float>(data.Number("heavy." + key.value).value_or(0.0)));
    });
    world.Each<PuzzleDial, scene::SaveKey>([&](ecs::Entity entity, PuzzleDial& dial, const scene::SaveKey& key) {
        if (const std::optional<double> position = data.Number("dial." + key.value)) {
            SetDial(world, entity, dial, static_cast<int>(*position));
        }
    });
    world.Each<Puzzle, scene::SaveKey>([&data](ecs::Entity, Puzzle& puzzle, const scene::SaveKey& key) {
        puzzle.solved = data.Flag("puzzle." + key.value).value_or(puzzle.solved);
    });
    std::vector<std::pair<ecs::Entity, std::size_t>> open;
    world.Each<Searchable, scene::SaveKey>([&](ecs::Entity entity, Searchable& furniture, const scene::SaveKey& key) {
        furniture.searched = data.Flag("search." + key.value).value_or(furniture.searched);
        if (const std::optional<double> which = data.Number("open." + key.value); which && *which >= 0.0) {
            open.emplace_back(entity, static_cast<std::size_t>(*which));
        }
    });
    for (const auto& [entity, which] : open) {
        OpenPiece(world, entity, which, true);
    }
    std::vector<std::string> circuits;
    world.Each<LightSwitch>(
        [&circuits](ecs::Entity, const LightSwitch& lightSwitch) { circuits.push_back(lightSwitch.circuit); });
    for (const std::string& circuit : circuits) {
        if (const std::optional<bool> on = data.Flag("power." + circuit)) {
            SetCircuit(scene, circuit, *on, false);
        }
    }
    // A save from before the fuses has none in the box: they still lie in the level. Its dark rooms were switched off,
    // where the level's are now without power: their switches stand at on, for the fuses to light them.
    std::vector<std::string> unlit;
    world.Each<FuseBox, scene::SaveKey>([&](ecs::Entity, FuseBox& box, const scene::SaveKey& key) {
        const std::optional<double> fuses = data.Number("fuses." + key.value);
        box.fuses =
            static_cast<std::size_t>(std::clamp(fuses.value_or(0.0), 0.0, static_cast<double>(box.wings.size())));
        for (const FuseBox::Wing& wing : box.wings) {
            if (!fuses.has_value()) {
                unlit.insert(unlit.end(), wing.circuits.begin(), wing.circuits.end());
            }
        }
    });
    for (const std::string& circuit : unlit) {
        SetCircuit(scene, circuit, true, false);
    }
    FeedAll(scene);
}

InteractableBuilder::InteractableBuilder(scene::Scene& scene, Carrier& carrier, SaveNames& names,
                                         BodySurfaces& surfaces, const Tagged& tagged, Options options)
    : m_scene(scene), m_carrier(carrier), m_names(names), m_surfaces(surfaces), m_options(std::move(options)) {
    for (const auto& [entity, tags] : tagged) {
        if (tags.kind == "card_reader") {
            m_lockedDoors.push_back(Number(tags, "id", 0));
        }
    }
}

void InteractableBuilder::SetDoorShape(ecs::Entity door, const scene::Model& model, const scene::Model::Node& node) {
    m_doorShapes[door.Index()] = {&model, &node};
}

core::Result<bool> InteractableBuilder::Add(ecs::Entity entity, const scene::Tags& tags) {
    ecs::World& world = m_scene.World();

    if (tags.kind == "search") {
        world.Add<Searchable>(entity);
        world.Add<scene::SaveKey>(entity, m_names.Of(world, entity));
    } else if (tags.kind == "switch") {
        world.Add<LightSwitch>(entity, LightSwitch{.circuit = std::string(tags.Value("circuit")),
                                                   .off = world.Get<ecs::LocalTransform>(entity).rotation});
        if (tags.Value("on") == "false") {
            m_darkCircuits.emplace_back(tags.Value("circuit"));
        }
    } else if (tags.kind == "fuse_box") {
        world.Add<FuseBox>(entity, MakeFuseBox(tags));
        world.Add<scene::SaveKey>(entity, m_names.Of(world, entity));
    } else if (tags.kind == "fuse_in_box") {
        world.Add<FuseInBox>(entity, FuseInBox{Number(tags, "way", std::size_t{0})});
    } else if (tags.kind == "item_box") {
        world.Add<ItemBox>(entity);
    } else if (tags.kind == "typewriter") {
        world.Add<Typewriter>(entity);
    } else if (tags.kind == "puzzle") {
        Puzzle puzzle{.id = std::string(tags.Value("id")),
                      .gives = std::string(tags.Value("gives")),
                      .unlocks = std::string(tags.Value("unlocks")),
                      .sequence = std::string(tags.Value("sequence")),
                      .message = std::string(tags.Value("message"))};
        std::istringstream solution{std::string(tags.Value("solution"))};
        for (int step = 0; solution >> step;) {
            puzzle.solution.push_back(step);
        }
        world.Add<Puzzle>(entity, std::move(puzzle));
        world.Add<scene::SaveKey>(entity, m_names.Of(world, entity));
    } else if (tags.kind == "puzzle_dial") {
        const std::string_view axis = tags.Value("axis");
        PuzzleDial dial{.puzzle = std::string(tags.Value("puzzle")),
                        .index = static_cast<std::size_t>(std::max(Number(tags, "index", 0), 0)),
                        .positions = std::max(Number(tags, "positions", 4), 1),
                        .axis = axis == "x"   ? glm::vec3(1.0f, 0.0f, 0.0f)
                                : axis == "z" ? glm::vec3(0.0f, 0.0f, 1.0f)
                                              : glm::vec3(0.0f, 1.0f, 0.0f),
                        .rest = world.Get<ecs::LocalTransform>(entity).rotation,
                        .needs = Words(tags.Value("needs"))};
        dial.names = Words(tags.Value("names"));
        SetDial(world, entity, dial, Number(tags, "position", 0));
        world.Add<PuzzleDial>(entity, std::move(dial));
        world.Add<scene::SaveKey>(entity, m_names.Of(world, entity));
    } else if (tags.kind == "examine") {
        world.Add<Examine>(entity, Examine{std::string(tags.Value("text")), std::string(tags.Value("file"))});
    } else if (tags.kind == "map_room") {
        // A box of the level: its entity's place and size, as a unit cube scaled (ADR-0151).
        const glm::mat4& matrix = world.Get<ecs::WorldTransform>(entity).matrix;
        const glm::vec3 middle(matrix[3]);
        const glm::vec3 half = glm::vec3(glm::length(glm::vec3(matrix[0])), glm::length(glm::vec3(matrix[1])),
                                         glm::length(glm::vec3(matrix[2]))) *
                               0.5f;
        MapRoom room{.id = std::string(tags.Value("room")),
                     .low = middle - half,
                     .high = middle + half,
                     .safe = tags.Value("safe") == "1",
                     .music = std::string(tags.Value("music")),
                     .secret = tags.Value("secret") == "true"};
        std::istringstream floors{std::string(tags.Value("floors"))};
        for (int floor = 0; floors >> floor;) {
            room.floors.push_back(floor);
        }
        if (room.floors.empty()) {
            room.floors.push_back(0);
        }
        m_carrier.mapRooms.push_back(std::move(room));
    } else if (AddLiftPart(world, entity, tags)) {
        if (world.Has<Lift>(entity)) {
            world.Add<scene::SaveKey>(entity, m_names.Of(world, entity));
        }
    } else if (tags.kind == "creak") {
        world.Add<CreakingFloor>(entity, MakeCreakingFloor(world.Get<ecs::WorldTransform>(entity).matrix));
    } else if (tags.kind == "heavy") {
        DAI_TRY(AddHeavyThing(entity, tags));
    } else if (tags.kind == "door" || tags.kind == "door_leaf") {
        DAI_TRY(AddDoor(entity, tags));
    } else if (const std::optional<PickupKind> pickup = PickupOf(tags.kind)) {
        if (OnDifficulty(tags.Value("difficulty"), m_options.hard)) {
            AddPickup(entity, tags, *pickup);
        } else {
            // Only on the other difficulty (ADR-0167): the ink ribbons on the hard one, more rounds and first aid
            // on the normal one.
            world.Destroy(entity);
        }
    } else {
        return false;
    }
    return true;
}

void InteractableBuilder::AddPickup(ecs::Entity entity, const scene::Tags& tags, PickupKind kind) {
    ecs::World& world = m_scene.World();
    world.Add<Pickup>(entity, Pickup{.kind = kind,
                                     .glint = Number(tags, "glint", 0.1f),
                                     .lens = {0.0f, Number(tags, "lens_up", 0.106f), Number(tags, "lens_out", 0.165f)},
                                     .key = std::string(tags.Value("key")),
                                     .item = std::string(tags.Value("item")),
                                     .floor = static_cast<int>(Number(tags, "floor", 0.0f)),
                                     .rests = tags.Value("rests") != "false",
                                     .count = kind == PickupKind::HandgunAmmo ? m_options.handgunRounds
                                              : kind == PickupKind::RifleAmmo ? m_options.rifleRounds
                                                                              : 1});
    ++m_carrier.itemCount;
    // A flashlight left anywhere is on (ADR-0189): it is found by its own beam, in the dark, until taken.
    if (kind == PickupKind::Flashlight && m_options.lightFlashlight) {
        const ecs::Entity beam = m_options.lightFlashlight(entity);
        world.Get<Pickup>(entity).beam = beam;
    }
    world.Add<scene::SaveKey>(entity, m_names.Of(world, entity));
}

core::Result<void> InteractableBuilder::AddDoor(ecs::Entity entity, const scene::Tags& tags) {
    ecs::World& world = m_scene.World();
    // A door, or the second leaf of a pair (ADR-0170), which swings with the door of its id.
    const bool secondLeaf = tags.kind == "door_leaf";
    const ecs::LocalTransform hung = world.Get<ecs::LocalTransform>(entity);
    const float swing = glm::radians(Number(tags, "swing", 0.0f));
    Door door;
    door.id = Number(tags, "id", 0);
    door.closedPosition = hung.translation;
    door.middle = hung.translation;
    door.closedRotation = hung.rotation;
    door.swing = swing;
    door.radius = Number(tags, "radius", 1.0f) < 0.0f ? -1.0f : kDoorRadius;
    door.closable = tags.Value("closable") != "false";
    door.unlatched = tags.Value("latched") == "false";
    door.locked = std::ranges::find(m_lockedDoors, door.id) != m_lockedDoors.end();
    door.cardReader = door.locked;
    // A door with a key is locked until the player has it, and one that slides goes into the wall on its
    // left, along its own -X (ADR-0141).
    door.keys = Words(tags.Value("key"));
    door.locks = door.keys;
    if (tags.Has("bolted_from")) {
        door.boltedFrom = Vector(tags, "bolted_from");
    }
    door.locked = door.locked || !door.locks.empty() || door.boltedFrom.has_value();
    if (const float slide = Number(tags, "slide", 0.0f); slide > 0.0f) {
        door.travel = hung.rotation * (-math::kRight * slide);
    }
    // The second leaf of a pair is a door of its own (ADR-0199), with its first's id: it takes the first's
    // lock and key once both are made.
    if (secondLeaf) {
        door.id = Number(tags, "door", 0);
        door.second = true;
    }
    world.Add<Door>(entity, door);
    world.Add<scene::SaveKey>(entity, m_names.Of(world, entity));

    DAI_TRY_ASSIGN(const std::optional<Box> box, AddMovingSolid(entity));
    if (box.has_value()) {
        // The door's box where it stands closed, grown across its thickness to cover the doorway.
        const glm::mat4& doorWorld = world.Get<ecs::WorldTransform>(entity).matrix;
        glm::vec3 boxLow(std::numeric_limits<float>::max());
        glm::vec3 boxHigh(std::numeric_limits<float>::lowest());
        for (int corner = 0; corner < 8; ++corner) {
            const glm::vec3 local((corner & 1) != 0 ? box->high.x : box->low.x,
                                  (corner & 2) != 0 ? box->high.y : box->low.y,
                                  (corner & 4) != 0 ? box->high.z : box->low.z);
            const glm::vec3 at = math::TransformPoint(doorWorld, local);
            boxLow = glm::min(boxLow, at);
            boxHigh = glm::max(boxHigh, at);
        }
        m_doorBoxes.push_back({boxLow - glm::vec3(0.6f, 0.5f, 0.6f), boxHigh + glm::vec3(0.6f, 0.0f, 0.6f)});
        Door& made = world.Get<Door>(entity);
        made.navBox = m_doorBoxes.back();
        if (swing > 0.0f) {
            // A leaf's position is its hinge: its doorway's middle is its box's.
            made.middle =
                glm::vec3((boxLow.x + boxHigh.x) * 0.5f, door.closedPosition.y, (boxLow.z + boxHigh.z) * 0.5f);
            const DoorShape& shape = m_doorShapes.at(entity.Index());
            std::vector<glm::vec3> positions;
            for (const std::uint32_t index : shape.node->parts) {
                const std::vector<glm::vec3>& part = shape.model->parts[index].positions;
                positions.insert(positions.end(), part.begin(), part.end());
            }
            made.knob = FindKnob(positions);
        }
    }
    return {};
}

core::Result<void> InteractableBuilder::AddHeavyThing(ecs::Entity entity, const scene::Tags& tags) {
    ecs::World& world = m_scene.World();
    DAI_TRY_ASSIGN(const std::optional<Box> box, AddMovingSolid(entity));
    if (!box.has_value()) {
        DAI_LOG_WARNING("game", "A heavy thing has no model: nothing to push");
        return {};
    }
    const ecs::LocalTransform stands = world.Get<ecs::LocalTransform>(entity);
    // Its way is its own X; the other way for a slide below 0. Its box is told along its way.
    const float slide = Number(tags, "slide", 1.0f);
    const float sign = slide < 0.0f ? -1.0f : 1.0f;
    HeavyThing thing{.from = stands.translation,
                     .way = stands.rotation * (math::kRight * sign),
                     .slides = std::abs(slide),
                     .low = box->low,
                     .high = box->high};
    if (sign < 0.0f) {
        thing.low.x = -box->high.x;
        thing.high.x = -box->low.x;
        thing.low.z = -box->high.z;
        thing.high.z = -box->low.z;
    }
    world.Add<HeavyThing>(entity, thing);
    world.Add<scene::SaveKey>(entity, m_names.Of(world, entity));
    return {};
}

core::Result<std::optional<InteractableBuilder::Box>> InteractableBuilder::AddMovingSolid(ecs::Entity entity) {
    const auto found = m_doorShapes.find(entity.Index());
    if (found == m_doorShapes.end()) {
        return std::nullopt;
    }
    ecs::World& world = m_scene.World();
    const scene::Model& model = *found->second.model;
    const std::vector<std::uint32_t>& parts = found->second.node->parts;
    // In the acoustic scene, it moves with its entity: a door closed muffles what is behind.
    std::vector<glm::vec3> positions;
    std::vector<std::uint32_t> indices;
    // It is made of what its first part with a surface is made of.
    std::string_view surface;
    for (const std::uint32_t index : parts) {
        const scene::Model::Part& part = model.parts[index];
        const auto first = static_cast<std::uint32_t>(positions.size());
        positions.insert(positions.end(), part.positions.begin(), part.positions.end());
        for (const std::uint32_t vertex : part.indices) {
            indices.push_back(first + vertex);
        }
        if (surface.empty()) {
            surface = part.surface;
        }
    }
    if (positions.empty()) {
        return std::nullopt;
    }
    Box box{.low = positions.front(), .high = positions.front()};
    for (const glm::vec3& vertex : positions) {
        box.low = glm::min(box.low, vertex);
        box.high = glm::max(box.high, vertex);
    }
    math::Transform transform = scene::WorldPose(world, entity);
    transform.scale = glm::vec3(1.0f);
    const glm::vec3 halfExtents = glm::max((box.high - box.low) * 0.5f, glm::vec3(0.05f));
    DAI_TRY_ASSIGN(physics::BodyId body,
                   m_scene.Physics().AddKinematicBox(halfExtents, (box.low + box.high) * 0.5f, transform));
    world.Add<scene::KinematicBody>(entity, body);
    if (!surface.empty()) {
        m_surfaces.surfaces.emplace(body.value, surface);
    }
    const glm::mat4& placement = world.Get<ecs::WorldTransform>(entity).matrix;
    world.Add<DoorAcoustics>(
        entity, DoorAcoustics{
                    m_scene.Sounds().AddMovableAcousticMesh(
                        positions, indices, audio::AcousticMaterialOf(surface.empty() ? "metal" : surface), placement),
                    placement});
    return box;
}

void InteractableBuilder::LayPickups() {
    RestPickups(m_scene.World());
}

void InteractableBuilder::Finish() {
    JoinLifts(m_scene.World());
    ecs::World& world = m_scene.World();
    // The rooms whose light is off as the game starts (ADR-0183); the others' switches stand at on.
    std::vector<std::string> allCircuits;
    world.Each<LightSwitch>(
        [&allCircuits](ecs::Entity, const LightSwitch& lightSwitch) { allCircuits.push_back(lightSwitch.circuit); });
    for (const std::string& circuit : allCircuits) {
        SetCircuit(m_scene, circuit, std::ranges::find(m_darkCircuits, circuit) == m_darkCircuits.end(), false);
    }
    FeedAll(m_scene);
    // A pair's doorway is between its two hinges (ADR-0170); its second leaf is locked and keyed as its first.
    struct Leaf {
        int id = 0;
        bool second = false;
        glm::vec3 hinge{0.0f};
        Door first;
    };
    std::vector<Leaf> hinged;
    world.Each<Door>([&hinged](ecs::Entity /*entity*/, const Door& door) {
        if (door.swing > 0.0f) {
            hinged.push_back({.id = door.id, .second = door.second, .hinge = door.closedPosition, .first = door});
        }
    });
    world.Each<Door>([&hinged](ecs::Entity /*entity*/, Door& door) {
        for (const Leaf& other : hinged) {
            if (door.swing <= 0.0f || other.id != door.id || other.second == door.second) {
                continue;
            }
            door.middle = (door.closedPosition + other.hinge) * 0.5f;
            door.paired = true;
            if (door.second) {
                door.radius = other.first.radius;
                door.locked = other.first.locked;
                door.keys = other.first.keys;
                door.locks = other.first.locks;
                door.boltedFrom = other.first.boltedFrom;
                door.cardReader = other.first.cardReader;
                door.closable = other.first.closable;
            }
        }
        // A leaf alone spans its doorway, from its hinge through the middle; each leaf of a pair, half of it.
        const glm::vec3 toMiddle = door.middle - door.closedPosition;
        door.leafLength = glm::length(glm::vec2(toMiddle.x, toMiddle.z)) * (door.paired ? 1.0f : 2.0f);
    });
}

} // namespace game
