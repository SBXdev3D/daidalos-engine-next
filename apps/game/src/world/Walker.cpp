// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/navigation/NavMesh.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Ladders.hpp>

#include <game/world/FuseBox.hpp>
#include <game/world/HeavyThings.hpp>
#include <game/world/Ladders.hpp>
#include <game/world/Map.hpp>
#include <game/world/Puzzles.hpp>
#include <game/world/Walker.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vec2.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <limits>
#include <span>
#include <utility>

namespace game {

using namespace daidalos;

namespace {

// Its eyes over the floor, for what it would see from a place, and how much nearer than the hands reach it stands.
constexpr float kEyes = 1.5f;
constexpr float kNearer = 0.15f;
// Around a thing, how far it looks for a place to stand, and in how many directions.
constexpr std::array<float, 5> kStandAt{0.45f, 0.8f, 1.2f, 1.7f, 2.2f};
constexpr int kStandAround = 12;
// How high up a ladder it looks to get on it, from its foot.
constexpr float kLadderSeen = 1.25f;
// Two places a thing could not be used from are one, this near.
constexpr float kSamePlace = 0.3f;
// How many of them before it is given up.
constexpr std::size_t kMostTries = 4;
// It is there this near to where it is to stand, and a way that ends this near to a place leads to it.
constexpr float kThere = 0.15f;
constexpr float kLeadsTo = 0.4f;
constexpr float kLeadsUp = 1.2f;
// Seconds between two looks at the way, seconds it looks at a thing before it gives up, and after it pressed.
constexpr float kWayEvery = 0.5f;
constexpr float kLooks = 2.0f;
constexpr float kAfterPress = 0.6f;
// Seconds it pushes something heavy before it gives up.
constexpr float kPushes = 20.0f;
// Held for this long, it steps aside for a moment; for half a minute, it is stuck.
constexpr float kHeld = 0.8f;
constexpr float kStepsAside = 0.5f;
constexpr float kStuck = 30.0f;
// Held for this long beside an open leaf this near, it closes it.
constexpr float kLeafHolds = 3.5f;
constexpr float kLeafNear = 1.8f;
// Beyond the end of a leaf that closes, for its body; and how often it closes the same.
constexpr float kOutOfItsWay = 0.4f;
constexpr float kPastLeaf = 0.38f;
constexpr int kMostShut = 3;
constexpr float kLongestGoal = 240.0f;
// With nowhere to go, it waits for what the house still does.
constexpr float kWaits = 45.0f;
// Metres of a hand, for a body that stays where it is.
constexpr float kHand = 0.12f;
// Metres longer than the least left of a way, that make it another one.
constexpr float kAnotherWay = 4.0f;
// Seconds between two looks for somewhere to go, with nowhere to go: each tries many ways.
constexpr float kLooksAgain = 1.0f;

[[nodiscard]] std::uint64_t KeyOf(ecs::Entity entity) {
    return (static_cast<std::uint64_t>(entity.Generation()) << 32U) | entity.Index();
}

[[nodiscard]] float Flat(const glm::vec3& from, const glm::vec3& to) {
    return glm::distance(glm::vec2(from.x, from.z), glm::vec2(to.x, to.z));
}

[[nodiscard]] float LengthOf(std::span<const glm::vec3> way) {
    float length = 0.0f;
    for (std::size_t index = 1; index < way.size(); ++index) {
        length += glm::distance(way[index - 1], way[index]);
    }
    return length;
}

// The way to a place, or none when it ends elsewhere: at a shut door.
[[nodiscard]] std::vector<glm::vec3> WayTo(const navigation::NavMesh& mesh, const glm::vec3& from,
                                           const glm::vec3& to) {
    std::vector<glm::vec3> way = mesh.FindPath(from, to);
    if (way.empty() || Flat(way.back(), to) > kLeadsTo || std::abs(way.back().y - to.y) > kLeadsUp) {
        return {};
    }
    return way;
}

[[nodiscard]] const Puzzle* PuzzleOf(ecs::World& world, std::string_view id) {
    const Puzzle* found = nullptr;
    world.Each<Puzzle>([&](ecs::Entity /*entity*/, const Puzzle& puzzle) {
        if (puzzle.id == id) {
            found = &puzzle;
        }
    });
    return found;
}

[[nodiscard]] bool Shows(const PuzzleDial& dial, const Puzzle& puzzle) {
    return dial.index < puzzle.solution.size() && puzzle.solution[dial.index] == dial.position;
}

[[nodiscard]] std::string RoomAtPlace(const Carrier& carrier, const glm::vec3& place) {
    const MapRoom* room = RoomAt(carrier.mapRooms, place);
    return room != nullptr ? room->id : std::string("nowhere on the map");
}

// The scenes that play once, when she walks into their place, and have not: each with the middle of its box, and half
// of the box, along the world's axes.
template <typename Function>
void EachSceneToPlay(ecs::World& world, Function&& function) {
    world.Each<scene::Trigger, ecs::WorldTransform>(
        [&](ecs::Entity entity, const scene::Trigger& trigger, const ecs::WorldTransform& placed) {
            const scene::TriggerState* state = world.TryGet<scene::TriggerState>(entity);
            if (!trigger.enabled || !trigger.once || (state != nullptr && state->fired)) {
                return;
            }
            const glm::mat3 turned(placed.matrix);
            glm::vec3 half(0.0f);
            for (int axis = 0; axis < 3; ++axis) {
                half += glm::abs(turned[axis]) * 0.5f;
            }
            function(trigger.sequence, glm::vec3(placed.matrix[3]), half);
        });
}

[[nodiscard]] std::string Called(ecs::World& world, const Usable& thing) {
    switch (thing.kind) {
    case UseKind::Take:
        if (const Pickup* pickup = world.TryGet<Pickup>(thing.entity)) {
            const std::optional<ItemStack> item = ItemOf(*pickup);
            return item.has_value() ? item->id : pickup->kind == PickupKind::Map ? "a map" : "a thing to take";
        }
        return "a thing to take";
    case UseKind::Search:
        return "a piece of furniture";
    case UseKind::Read:
        if (const Examine* examine = world.TryGet<Examine>(thing.entity)) {
            return "file:" + examine->file;
        }
        return "a file";
    case UseKind::Turn:
        if (const PuzzleDial* dial = world.TryGet<PuzzleDial>(thing.entity)) {
            return std::format("dial {} of the puzzle '{}'", dial->index, dial->puzzle);
        }
        return "a dial";
    case UseKind::Open:
        if (const scene::NodeName* name = world.TryGet<scene::NodeName>(thing.entity)) {
            return std::format("the door '{}'", name->value);
        }
        return "a door";
    case UseKind::Push:
        return "something heavy";
    default:
        return "a thing to look at";
    }
}

} // namespace

bool ToBeUsed(ecs::World& world, const Carrier& carrier, const Usable& thing, const glm::vec3& eye) {
    switch (thing.kind) {
    case UseKind::Take:
    case UseKind::PutFuse:
        return true;
    case UseKind::Examine:
        // A fuse box without a fuse for it has nothing to say that helps.
        return !world.Has<FuseBox>(thing.entity);
    case UseKind::Search: {
        const Searchable* furniture = world.TryGet<Searchable>(thing.entity);
        return furniture != nullptr && !furniture->searched;
    }
    case UseKind::Read: {
        const Examine* examine = world.TryGet<Examine>(thing.entity);
        return examine != nullptr && std::ranges::find(carrier.files, examine->file) == carrier.files.end();
    }
    case UseKind::Turn: {
        const PuzzleDial* dial = world.TryGet<PuzzleDial>(thing.entity);
        const Puzzle* puzzle = dial != nullptr ? PuzzleOf(world, dial->puzzle) : nullptr;
        return puzzle != nullptr && !puzzle->solved && !Shows(*dial, *puzzle) &&
               std::ranges::all_of(dial->needs, [&](const std::string& need) { return Meets(carrier, need); });
    }
    case UseKind::Open: {
        const Door* door = world.TryGet<Door>(thing.entity);
        if (door == nullptr || door->open || door->sealed) {
            return false;
        }
        if (!door->locked) {
            return true;
        }
        if (door->boltedFrom.has_value()) {
            return OnBoltSide(*door, eye);
        }
        return door->locks.empty() ? carrier.hasRedCard : MissingLock(*door, carrier).empty();
    }
    case UseKind::Close: {
        const Door* door = world.TryGet<Door>(thing.entity);
        return door != nullptr && door->open && !InDoorsWay(*door, eye - (math::kUp * kEyes));
    }
    case UseKind::Push: {
        const HeavyThing* heavy = world.TryGet<HeavyThing>(thing.entity);
        return heavy != nullptr && !heavy->Done();
    }
    default:
        return false;
    }
}

std::string WhatKeeps(ecs::World& world, const Carrier& carrier, const Usable& thing) {
    if (thing.kind == UseKind::Open) {
        const Door* door = world.TryGet<Door>(thing.entity);
        if (door == nullptr || door->open) {
            return {};
        }
        if (door->sealed) {
            return "it is held shut";
        }
        if (door->locked && door->boltedFrom.has_value()) {
            return "it is bolted from the other side";
        }
        if (const std::string_view missing = MissingLock(*door, carrier); door->locked && !missing.empty()) {
            return std::format("it is locked, and nothing gave '{}'", missing);
        }
    }
    if (const PuzzleDial* dial = thing.kind == UseKind::Turn ? world.TryGet<PuzzleDial>(thing.entity) : nullptr) {
        for (const std::string& need : dial->needs) {
            if (!Meets(carrier, need)) {
                return std::format("it needs '{}', which was not found", need);
            }
        }
    }
    return {};
}

float StillWatch::Update(float left, float delta) {
    // Another way, much longer, since a door was shut: it starts over.
    if (left < m_least - kHand || left > m_least + kAnotherWay) {
        m_least = left;
        m_seconds = 0.0f;
    } else {
        m_seconds += delta;
    }
    return m_seconds;
}

void OpenedDoors::Look(ecs::World& world) {
    world.Each<Door>([this](ecs::Entity entity, const Door& door) {
        if (door.open) {
            m_doors.insert(KeyOf(entity));
        }
    });
}

bool OpenedDoors::Contains(ecs::Entity door) const {
    return m_doors.contains(KeyOf(door));
}

namespace {

// Whether two places are on the same side of a leaf, as it stands open.
bool OnOneSide(const Door& door, const glm::vec3& handle, const glm::vec3& one, const glm::vec3& other) {
    const auto side = [&](const glm::vec3& place) {
        const glm::vec3 leaf = handle - door.closedPosition;
        const glm::vec3 to = place - door.closedPosition;
        return (leaf.x * to.z) - (leaf.z * to.x);
    };
    return side(one) * side(other) > 0.0f;
}

} // namespace

glm::vec3 RoundLeaf(const glm::vec3& feet, const glm::vec3& next, const glm::vec3& hinge, const glm::vec3& handle,
                    float length) {
    const glm::vec2 from(feet.x, feet.z);
    const glm::vec2 way = glm::vec2(next.x, next.z) - from;
    const glm::vec2 root = glm::vec2(hinge.x, hinge.z) - from;
    const glm::vec2 along = glm::vec2(handle.x - hinge.x, handle.z - hinge.z);
    if (glm::length(along) < 1e-3f) {
        return next;
    }
    const glm::vec2 leaf = glm::normalize(along) * (length + kPastLeaf);
    const auto cross = [](const glm::vec2& a, const glm::vec2& b) { return (a.x * b.y) - (a.y * b.x); };
    const float parallel = cross(way, leaf);
    if (std::abs(parallel) < 1e-5f) {
        return next;
    }
    const float onWay = cross(root, leaf) / parallel;
    const float onLeaf = cross(root, way) / parallel;
    if (onWay < 0.0f || onWay > 1.0f || onLeaf < 0.0f || onLeaf > 1.0f) {
        return next;
    }
    const glm::vec2 round = from + root + (glm::normalize(along) * (length + kPastLeaf + 0.1f));
    return {round.x, next.y, round.y};
}

std::optional<std::pair<glm::vec3, float>> Walker::StandFor(scene::Scene& scene, const Carrier& carrier,
                                                            std::span<const Usable> all, const Usable& thing) const {
    const navigation::NavMesh& mesh = *scene.Navigation();
    const physics::BodyId self = scene.Physics().CharacterBody(carrier.character);
    const auto tried = m_tried.find(KeyOf(thing.entity));
    std::optional<std::pair<glm::vec3, float>> best;
    for (const float away : kStandAt) {
        for (int step = 0; step < kStandAround; ++step) {
            const float angle = glm::two_pi<float>() * static_cast<float>(step) / static_cast<float>(kStandAround);
            // On the floor under the thing, or a little over it: from a table's top to a high shelf's.
            const glm::vec3 around = thing.place + glm::vec3(std::cos(angle) * away, -1.0f, std::sin(angle) * away);
            const std::optional<glm::vec3> stand = mesh.NearestPoint(around, {0.2f, 1.2f, 0.2f});
            if (!stand.has_value()) {
                continue;
            }
            const glm::vec3 eye = *stand + (math::kUp * kEyes);
            if (glm::distance(eye, thing.place) > thing.reach - kNearer ||
                !ToBeUsed(scene.World(), carrier, thing, eye) || !InSight(scene.Physics(), thing, eye, self)) {
                continue;
            }
            // What the button takes from there, looking at it: not what lies beside it, nearer.
            const glm::vec3 look = glm::normalize(thing.place - eye);
            const std::vector<std::size_t> reached = InReach(all, eye, look);
            const auto first = std::ranges::find_if(
                reached, [&](std::size_t index) { return InSight(scene.Physics(), all[index], eye, self); });
            if (first == reached.end() || all[*first].entity != thing.entity || all[*first].kind != thing.kind) {
                continue;
            }
            if (tried != m_tried.end() && std::ranges::any_of(tried->second, [&stand](const glm::vec3& place) {
                    return glm::distance(place, *stand) < kSamePlace;
                })) {
                continue;
            }
            // A leaf that holds it is closed from its own side: the mesh knows nothing of open leaves.
            if (const Door* door = scene.World().TryGet<Door>(thing.entity);
                thing.kind == UseKind::Close &&
                (!OnOneSide(*door, thing.place, carrier.feet, *stand) ||
                 Flat(*stand, door->closedPosition) < door->leafLength + kOutOfItsWay)) {
                continue;
            }
            const std::vector<glm::vec3> way = WayTo(mesh, carrier.feet, *stand);
            if (way.empty()) {
                continue;
            }
            if (const float length = LengthOf(way); !best.has_value() || length < best->second) {
                best = {*stand, length};
            }
        }
        // As near as it can.
        if (best.has_value()) {
            return best;
        }
    }
    return best;
}

std::optional<Walker::Goal> Walker::FromLadder(scene::Scene& scene, const Carrier& carrier, std::span<const Usable> all,
                                               std::span<const Usable> things) const {
    using animation::Climb;
    ecs::World& world = scene.World();
    const navigation::NavMesh& mesh = *scene.Navigation();
    const physics::BodyId self = scene.Physics().CharacterBody(carrier.character);
    std::optional<Goal> best;
    float length = std::numeric_limits<float>::max();
    world.Each<scene::Ladder>([&](ecs::Entity entity, const scene::Ladder& ladder) {
        const animation::LadderLine line =
            scene::LadderInWorld(ladder, math::ToMatrix(scene::WorldPose(world, entity)));
        const Climb climb(line, {}, Climb::End::Bottom, {});
        const glm::vec3 foot = climb.StandingAt(Climb::End::Bottom).feet;
        const std::optional<glm::vec3> stand = mesh.NearestPoint(foot, {0.3f, 0.5f, 0.3f});
        const std::vector<glm::vec3> way =
            stand.has_value() ? WayTo(mesh, carrier.feet, *stand) : std::vector<glm::vec3>{};
        if (way.empty() || LengthOf(way) >= length) {
            return;
        }
        // One hand is free there: it takes, and does nothing else.
        for (const Usable& thing : things) {
            if (thing.kind != UseKind::Take || glm::distance(thing.place, foot) > line.rails + thing.reach + kEyes) {
                continue;
            }
            const std::optional<LadderView> view = LowestView(climb, kEyes, thing.place, [&](const glm::vec3& eye) {
                if (glm::distance(eye, thing.place) > thing.reach - kNearer ||
                    !InSight(scene.Physics(), thing, eye, self)) {
                    return false;
                }
                const std::vector<std::size_t> reached = InReach(all, eye, glm::normalize(thing.place - eye));
                const auto first = std::ranges::find_if(reached, [&](std::size_t index) {
                    return all[index].kind == UseKind::Take && InSight(scene.Physics(), all[index], eye, self);
                });
                return first != reached.end() && all[*first].entity == thing.entity;
            });
            if (view.has_value()) {
                length = LengthOf(way);
                best = Goal{
                    .thing = thing,
                    .room = {},
                    .stand = *stand,
                    .perch =
                        Perch{.ladder = entity, .rung = view->rung, .seen = line.foot + (line.along * kLadderSeen)},
                    .pressed = std::nullopt};
                return;
            }
        }
    });
    return best;
}

Walker::Moves Walker::OnItsLadder(const animation::Climb& climb) const {
    Moves moves;
    moves.look = climb.Place().facing;
    if (!m_goal.has_value() || !m_goal->perch.has_value()) {
        // Down: in a hurry it slides.
        moves.back = true;
        moves.run = true;
        return moves;
    }
    // A step it is on is finished without being asked for.
    const int left = static_cast<int>(m_goal->perch->rung) - static_cast<int>(climb.Rung());
    moves.forward = climb.Resting() ? left > 0 : left > 1;
    moves.back = left < 0;
    return moves;
}

Walker::Moves Walker::GetsOn(const Carrier& carrier, const glm::vec3& eye, float delta) {
    Moves moves;
    Perch& perch = *m_goal->perch;
    moves.look = perch.seen - eye;
    perch.standing += delta;
    if (carrier.use.kind == UseKind::Climb && carrier.use.entity == perch.ladder) {
        moves.use = true;
    } else if (perch.standing > kLooks) {
        GiveUp("is up a ladder it could not get on", carrier);
    }
    return moves;
}

std::optional<Walker::Goal> Walker::Choose(scene::Scene& scene, const Carrier& carrier) const {
    const navigation::NavMesh& mesh = *scene.Navigation();
    const std::vector<Usable> all = ThingsToUse(scene, carrier);
    std::vector<Usable> things = all;
    std::erase_if(things, [&](const Usable& thing) {
        const auto tried = m_tried.find(KeyOf(thing.entity));
        return thing.kind == UseKind::Close || (tried != m_tried.end() && tried->second.size() >= kMostTries) ||
               (thing.kind == UseKind::Examine && m_looked.contains(KeyOf(thing.entity)));
    });
    std::ranges::sort(things, {}, [&carrier](const Usable& thing) { return glm::distance(thing.place, carrier.feet); });
    // What is there to be used, the nearest first by the way that leads to it; then the doors, and what is behind them;
    // then the rooms with nothing in them. The way out is so taken last.
    const auto nearest = [&](auto&& among) {
        std::optional<Goal> best;
        float length = std::numeric_limits<float>::max();
        for (const Usable& thing : things) {
            if (!among(thing)) {
                continue;
            }
            if (glm::distance(thing.place, carrier.feet) - thing.reach > length) {
                break;
            }
            if (const auto stand = StandFor(scene, carrier, all, thing); stand.has_value() && stand->second < length) {
                length = stand->second;
                best = Goal{.thing = thing, .room = {}, .stand = stand->first, .pressed = std::nullopt};
            }
        }
        return best;
    };
    // A door it closed because it was held by it is opened again only when there is nothing else to do.
    const auto closedByIt = [this](const Usable& thing) { return m_shut.contains(KeyOf(thing.entity)); };
    if (auto goal = nearest([](const Usable& thing) { return thing.kind != UseKind::Open; }); goal.has_value()) {
        return goal;
    }
    if (auto goal = FromLadder(scene, carrier, all, things); goal.has_value()) {
        return goal;
    }
    // What is heavy is offered only to who stands behind it: that is where it goes.
    std::optional<Goal> pushed;
    scene.World().Each<HeavyThing>([&](ecs::Entity entity, const HeavyThing& heavy) {
        const auto tried = m_tried.find(KeyOf(entity));
        if (heavy.Done() || pushed.has_value() || (tried != m_tried.end() && tried->second.size() >= kMostTries)) {
            return;
        }
        glm::vec3 behind = StandsBehind(heavy, heavy.from);
        behind.y = heavy.from.y;
        const std::optional<glm::vec3> stand = mesh.NearestPoint(behind, {0.3f, 0.5f, 0.3f});
        if (!stand.has_value() || !CanPush(heavy, *stand, heavy.way) || WayTo(mesh, carrier.feet, *stand).empty()) {
            return;
        }
        const std::array<glm::vec3, 2> palms = PalmsOn(heavy, *stand);
        pushed = Goal{.thing = Usable{.kind = UseKind::Push, .place = (palms[0] + palms[1]) * 0.5f, .entity = entity},
                      .room = {},
                      .stand = *stand,
                      .pressed = std::nullopt};
    });
    if (pushed.has_value()) {
        return pushed;
    }
    if (auto goal = nearest([&](const Usable& thing) { return thing.kind == UseKind::Open && !closedByIt(thing); });
        goal.has_value()) {
        return goal;
    }
    std::optional<Goal> best;
    float length = std::numeric_limits<float>::max();
    for (const MapRoom& room : carrier.mapRooms) {
        if (std::ranges::find(carrier.visitedRooms, room.id) != carrier.visitedRooms.end() ||
            m_roomsGivenUp.contains(room.id)) {
            continue;
        }
        const glm::vec3 half = (room.high - room.low) * 0.5f;
        glm::vec3 middle = room.low + half;
        middle.y = room.low.y + 0.5f;
        const std::optional<glm::vec3> stand = mesh.NearestPoint(middle, {half.x, 1.0f, half.z});
        if (!stand.has_value() || !Inside(room, *stand + (math::kUp * 0.5f))) {
            continue;
        }
        const std::vector<glm::vec3> way = WayTo(mesh, carrier.feet, *stand);
        if (const float found = LengthOf(way); !way.empty() && found < length) {
            length = found;
            best = Goal{.thing = std::nullopt, .room = room.id, .stand = *stand, .pressed = std::nullopt};
        }
    }
    if (best.has_value()) {
        return best;
    }
    // Then the scenes it did not walk into yet, the ending's among them.
    EachSceneToPlay(scene.World(), [&](const std::string& sequence, const glm::vec3& middle, const glm::vec3& half) {
        const std::optional<glm::vec3> stand = mesh.NearestPoint(middle, half);
        if (m_roomsGivenUp.contains(sequence) || !stand.has_value()) {
            return;
        }
        const std::vector<glm::vec3> way = WayTo(mesh, carrier.feet, *stand);
        if (const float found = LengthOf(way); !way.empty() && found < length) {
            length = found;
            best = Goal{.thing = std::nullopt, .room = sequence, .stand = *stand, .pressed = std::nullopt};
        }
    });
    return best.has_value() ? best : nearest(closedByIt);
}

std::optional<Walker::Goal> Walker::LeafInTheWay(scene::Scene& scene, const Carrier& carrier) const {
    // A leaf still shut beside its open one, which the mesh takes for one doorway, is opened; one that stands open is
    // closed.
    const std::vector<Usable> all = ThingsToUse(scene, carrier);
    for (const UseKind kind : {UseKind::Open, UseKind::Close}) {
        for (const Usable& thing : all) {
            const Door* door = scene.World().TryGet<Door>(thing.entity);
            if (thing.kind != kind || (kind == UseKind::Open && !door->paired) ||
                Flat(thing.place, carrier.feet) > kLeafNear || std::abs(thing.place.y - carrier.feet.y) > kEyes) {
                continue;
            }
            // It is on its way to this one already.
            if (m_goal.has_value() && m_goal->thing.has_value() && m_goal->thing->entity == thing.entity) {
                continue;
            }
            const auto shut = m_shutTimes.find(KeyOf(thing.entity));
            if (kind == UseKind::Close && shut != m_shutTimes.end() && shut->second >= kMostShut) {
                continue;
            }
            if (const auto stand = StandFor(scene, carrier, all, thing); stand.has_value()) {
                DAI_LOG_INFO("bot", "Held at {:.2f} {:.2f} {:.2f} by a door at {:.2f} {:.2f}: it {} it", carrier.feet.x,
                             carrier.feet.y, carrier.feet.z, thing.place.x, thing.place.z,
                             kind == UseKind::Open ? "opens" : "closes");
                return Goal{.thing = thing, .room = {}, .stand = stand->first, .pressed = std::nullopt};
            }
        }
    }
    return std::nullopt;
}

void Walker::GiveUp(std::string_view why, const Carrier& carrier) {
    if (m_goal->thing.has_value()) {
        std::vector<glm::vec3>& tried = m_tried[KeyOf(m_goal->thing->entity)];
        tried.push_back(m_goal->stand);
        DAI_LOG_INFO("bot", "From {:.2f} {:.2f} {:.2f}, a thing at {:.2f} {:.2f} {:.2f} {}", m_goal->stand.x,
                     m_goal->stand.y, m_goal->stand.z, m_goal->thing->place.x, m_goal->thing->place.y,
                     m_goal->thing->place.z, why);
    } else {
        m_roomsGivenUp.insert(m_goal->room);
        DAI_LOG_INFO("bot", "On its way into the {}, at {:.2f} {:.2f} {:.2f}: it {}", m_goal->room, carrier.feet.x,
                     carrier.feet.y, carrier.feet.z, why);
    }
    m_goal.reset();
}

Walker::Moves Walker::Step(scene::Scene& scene, ecs::Entity entity, Carrier& carrier, float delta) {
    Moves moves;
    if (m_done || scene.Navigation() == nullptr) {
        return moves;
    }
    m_seconds += delta;
    m_opened.Look(scene.World());
    if (m_last.has_value()) {
        m_metres += glm::distance(*m_last, carrier.feet);
    }
    m_last = carrier.feet;
    ecs::World& world = scene.World();
    const glm::vec3 eye = world.Get<ecs::LocalTransform>(entity).translation;

    const scene::Climber* climber = OnLadder(world, entity);
    if (climber != nullptr && (!m_goal.has_value() || !m_goal->perch.has_value())) {
        return OnItsLadder(climber->climb);
    }

    if (!m_goal.has_value()) {
        m_nextLook -= delta;
        if (m_nextLook <= 0.0f) {
            m_goal = Choose(scene, carrier);
            m_nextLook = m_goal.has_value() ? 0.0f : kLooksAgain;
        }
        m_way.clear();
        m_wayAge = kWayEvery;
        m_still.Reset();
        if (!m_goal.has_value()) {
            // What a sequence still does, a door that is let go: it waits before it says that the house is over.
            m_waiting += delta;
            if (m_waiting >= kWaits) {
                Conclude(scene, carrier);
            }
            return moves;
        }
        m_waiting = 0.0f;
    }

    Goal& goal = *m_goal;
    goal.seconds += delta;
    if (goal.seconds > kLongestGoal) {
        GiveUp("is not come to in four minutes", carrier);
        return moves;
    }
    if (goal.thing.has_value() && !goal.pressed.has_value() && goal.thing->kind != UseKind::Close &&
        (!world.IsAlive(goal.thing->entity) ||
         !ToBeUsed(world, carrier, *goal.thing, goal.stand + (math::kUp * kEyes)))) {
        m_goal.reset();
        return moves;
    }
    if (!goal.thing.has_value()) {
        const bool room = std::ranges::find(carrier.mapRooms, goal.room, &MapRoom::id) != carrier.mapRooms.end();
        bool come = room && std::ranges::find(carrier.visitedRooms, goal.room) != carrier.visitedRooms.end();
        if (!room) {
            come = true;
            EachSceneToPlay(world, [&](const std::string& sequence, const glm::vec3&, const glm::vec3&) {
                come = come && sequence != goal.room;
            });
        }
        if (come) {
            m_goal.reset();
            return moves;
        }
    }

    const bool stands = Flat(carrier.feet, goal.stand) < kThere;
    const bool there = goal.perch.has_value()
                           ? climber != nullptr && climber->climb.Resting() && climber->climb.Rung() == goal.perch->rung
                           : stands;
    if (there && !goal.thing.has_value()) {
        GiveUp("stands in its middle, and is not told so", carrier);
        return moves;
    }
    // It stands there, looks, and presses once what it looks at is what the button would be used on.
    if (there || goal.standing > 0.0f) {
        moves.look = goal.thing->place - eye;
        if (goal.pressed.has_value()) {
            *goal.pressed += delta;
            // Something heavy goes on for as long as the button is down.
            if (const HeavyThing* heavy = world.TryGet<HeavyThing>(goal.thing->entity);
                goal.thing->kind == UseKind::Push && heavy != nullptr && !heavy->Done() && *goal.pressed < kPushes) {
                moves.look = heavy->way;
                moves.use = true;
                return moves;
            }
            if (*goal.pressed >= kAfterPress) {
                const bool left = world.IsAlive(goal.thing->entity) &&
                                  ToBeUsed(world, carrier, *goal.thing, goal.stand + (math::kUp * kEyes));
                const PuzzleDial* dial = world.TryGet<PuzzleDial>(goal.thing->entity);
                if (goal.thing->kind == UseKind::Examine) {
                    m_looked.insert(KeyOf(goal.thing->entity));
                }
                if (left && dial == nullptr && goal.thing->kind != UseKind::Examine) {
                    GiveUp("is used, and is as it was", carrier);
                    return moves;
                }
                if (goal.thing->kind == UseKind::Close) {
                    m_shut.insert(KeyOf(goal.thing->entity));
                    ++m_shutTimes[KeyOf(goal.thing->entity)];
                } else {
                    m_shut.erase(KeyOf(goal.thing->entity));
                }
                ++m_used;
                m_goal.reset();
            }
            return moves;
        }
        goal.standing += delta;
        if (carrier.use.kind == goal.thing->kind && carrier.use.entity == goal.thing->entity) {
            moves.use = true;
            goal.pressed = 0.0f;
        } else if (goal.standing > kLooks) {
            GiveUp("is not what the action button would be used on", carrier);
        }
        return moves;
    }

    if (goal.perch.has_value() && climber != nullptr) {
        return OnItsLadder(climber->climb);
    }
    if (goal.perch.has_value() && (stands || goal.perch->standing > 0.0f)) {
        return GetsOn(carrier, eye, delta);
    }

    // On its way.
    m_wayAge += delta;
    if (m_wayAge >= kWayEvery) {
        m_wayAge = 0.0f;
        m_way = WayTo(*scene.Navigation(), carrier.feet, goal.stand);
        if (m_way.empty()) {
            // A door was shut on the way.
            m_goal.reset();
            return moves;
        }
    }
    const float still = m_still.Update(glm::distance(carrier.feet, m_way.front()) + LengthOf(m_way), delta);
    if (still <= 0.0f) {
        m_shutting = false;
    }
    if (still >= kStuck) {
        GiveUp("is not come to: it got no nearer for half a minute", carrier);
        return moves;
    }
    while (m_way.size() > 1 && Flat(m_way.front(), carrier.feet) < 0.2f) {
        m_way.erase(m_way.begin());
    }
    // The mesh knows nothing of the leaves that stand open: it goes round their ends.
    glm::vec3 next = m_way.front();
    for (const Usable& thing : ThingsToUse(scene, carrier)) {
        const Door* door = world.TryGet<Door>(thing.entity);
        if (thing.kind == UseKind::Close && std::abs(door->closedPosition.y - carrier.feet.y) < kEyes) {
            next = RoundLeaf(carrier.feet, next, door->closedPosition, thing.place, door->leafLength);
        }
    }
    glm::vec3 toward = next - carrier.feet;
    toward.y = 0.0f;
    if (glm::length(toward) > 1e-3f) {
        moves.look = glm::normalize(toward);
    }
    moves.forward = true;
    moves.run = Flat(next, carrier.feet) > 1.5f;
    if (m_aside > 0.0f) {
        m_aside -= delta;
        moves.aside = m_side;
        moves.run = false;
    } else if (still > kLeafHolds && !m_shutting) {
        // A leaf left open across a corridor, or the other one of a pair: it uses it, as anyone would.
        m_shutting = true;
        if (std::optional<Goal> leaf = LeafInTheWay(scene, carrier); leaf.has_value()) {
            m_goal = std::move(leaf);
            m_wayAge = kWayEvery;
            m_still.Reset();
            return {};
        }
    } else if (still > kHeld && std::fmod(still, 2.0f * kHeld) < delta) {
        m_aside = kStepsAside;
        m_side = -m_side;
    }
    return moves;
}

void Walker::Conclude(scene::Scene& scene, const Carrier& carrier) {
    if (m_done) {
        return;
    }
    m_done = true;
    ecs::World& world = scene.World();
    for (const MapRoom& room : carrier.mapRooms) {
        if (std::ranges::find(carrier.visitedRooms, room.id) == carrier.visitedRooms.end()) {
            m_problems.push_back(std::format("It did not come to the {}", room.id));
        }
    }
    EachSceneToPlay(world, [&](const std::string& sequence, const glm::vec3& middle, const glm::vec3&) {
        m_problems.push_back(std::format("It did not come to where '{}' plays, at {:.2f} {:.2f} {:.2f}", sequence,
                                         middle.x, middle.y, middle.z));
    });
    for (const Usable& thing : ThingsToUse(scene, carrier)) {
        const std::string keeps = WhatKeeps(world, carrier, thing);
        const bool looked = thing.kind == UseKind::Examine && m_looked.contains(KeyOf(thing.entity));
        const Door* door = world.TryGet<Door>(thing.entity);
        // A door that a scene holds shut behind her was opened before, as was one that the house shut as she left; what
        // is left of the others is said.
        if (looked || thing.kind == UseKind::Close ||
            (door != nullptr && (door->sealed || m_opened.Contains(thing.entity))) ||
            (keeps.empty() && !ToBeUsed(world, carrier, thing, carrier.feet + (math::kUp * kEyes)))) {
            continue;
        }
        const Puzzle* puzzle = nullptr;
        if (const PuzzleDial* dial = world.TryGet<PuzzleDial>(thing.entity)) {
            puzzle = PuzzleOf(world, dial->puzzle);
        }
        if (puzzle != nullptr && puzzle->solved) {
            continue;
        }
        const auto tried = m_tried.find(KeyOf(thing.entity));
        m_problems.push_back(std::format("It did not use {} at {:.2f} {:.2f} {:.2f} in the {}: {}",
                                         Called(world, thing), thing.place.x, thing.place.y, thing.place.z,
                                         RoomAtPlace(carrier, thing.place),
                                         !keeps.empty()           ? keeps
                                         : tried != m_tried.end() ? std::string("it came to it, and could not")
                                                                  : std::string("no way leads to it")));
    }
}

} // namespace game
