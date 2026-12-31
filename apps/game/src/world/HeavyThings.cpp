// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/math/Axes.hpp>

#include <game/world/HeavyThings.hpp>
#include <game/world/Interactables.hpp>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace game {

using namespace daidalos;

namespace {

// From the thing's back to the feet that push it, with the arms nearly straight; how fast they get there.
constexpr float kStandsOff = 0.60f;
constexpr float kStepsUp = 5.0f;
constexpr float kStepsUpFastest = 1.1f;
// How near one must be to begin, how far to its side, and how much of the look must go its way.
constexpr float kNearest = 1.15f;
constexpr float kAside = 0.35f;
constexpr float kFaces = 0.75f;
// The palms: above the feet, apart, and off the thing by the thickness of a hand.
constexpr float kPalmsUp = 1.27f;
constexpr float kPalmsApart = 0.30f;
constexpr float kPalmsOff = 0.055f;
// How much of its fastest is left between two steps, steps a second, and how long it takes to get going.
constexpr float kBetweenSteps = 0.35f;
constexpr float kStepsPerSecond = 0.9f;
constexpr float kGetsGoing = 0.7f;
// Someone this near what it moves into stops it.
constexpr float kBody = 0.3f;
constexpr float kScrapeVolume = 0.85f;
constexpr float kScrapeRate = 6.0f;
// How far it is heard by those who listen, and how much of its way between two such noises.
constexpr float kHeavyNoise = 9.0f;
constexpr float kNoiseEvery = 0.3f;

glm::vec3 Across(const HeavyThing& thing) {
    return glm::cross(thing.way, math::kUp);
}

/// Whether someone stands where its front is about to be.
bool RunsInto(const HeavyThing& thing, std::span<const glm::vec3> standing) {
    return std::ranges::any_of(standing, [&](const glm::vec3& feet) {
        const glm::vec3 to = feet - thing.from - (thing.way * thing.moved);
        const float along = glm::dot(to, thing.way);
        const float aside = glm::dot(to, Across(thing));
        return along > 0.0f && along < thing.high.x + kBody && aside > thing.low.z - kBody &&
               aside < thing.high.z + kBody && std::abs(to.y) < thing.high.y;
    });
}

void Place(ecs::World& world, ecs::Entity entity, const HeavyThing& thing) {
    world.Get<ecs::LocalTransform>(entity).translation = thing.from + (thing.way * thing.moved);
}

/// The dead go around it, wherever it is.
void PutInTheWay(navigation::NavMesh& mesh, HeavyThing& thing) {
    if (thing.obstacle.has_value() && thing.obstacleAt == thing.moved) {
        return;
    }
    const glm::vec3 at = thing.from + (thing.way * thing.moved);
    std::array<glm::vec3, 8> corners{};
    for (std::size_t corner = 0; corner < corners.size(); ++corner) {
        corners[corner] = at + (thing.way * ((corner & 1U) != 0 ? thing.high.x : thing.low.x)) +
                          (math::kUp * ((corner & 2U) != 0 ? thing.high.y : thing.low.y)) +
                          (Across(thing) * ((corner & 4U) != 0 ? thing.high.z : thing.low.z));
    }
    const auto around = navigation::NavObstacle::Around(corners);
    if (thing.obstacle.has_value()) {
        mesh.MoveObstacle(*thing.obstacle, around);
    } else {
        thing.obstacle = mesh.AddObstacle(around);
    }
    thing.obstacleAt = thing.moved;
}

} // namespace

glm::vec3 StandsBehind(const HeavyThing& thing, const glm::vec3& feet) {
    const glm::vec3 across = Across(thing);
    const glm::vec3 at = thing.from + (thing.way * thing.moved);
    const float half = (thing.high.z - thing.low.z) * 0.5f;
    const float middle = (thing.high.z + thing.low.z) * 0.5f;
    // Both palms have to find room on it.
    const float room = std::max(half - (kPalmsApart * 0.5f) - 0.06f, 0.0f);
    const float aside = std::clamp(glm::dot(feet - at, across), middle - room, middle + room);
    glm::vec3 place = at + (thing.way * (thing.low.x - kStandsOff)) + (across * aside);
    place.y = feet.y;
    return place;
}

bool CanPush(const HeavyThing& thing, const glm::vec3& feet, const glm::vec3& look) {
    if (thing.Done()) {
        return false;
    }
    const glm::vec3 to = feet - thing.from - (thing.way * thing.moved);
    const float behind = thing.low.x - glm::dot(to, thing.way);
    const float aside = glm::dot(to, Across(thing));
    const glm::vec2 facing(look.x, look.z);
    const float ahead =
        glm::length(facing) > 1e-3f ? glm::dot(glm::normalize(facing), glm::vec2(thing.way.x, thing.way.z)) : 0.0f;
    return behind > 0.0f && behind < kNearest && aside > thing.low.z - kAside && aside < thing.high.z + kAside &&
           std::abs(to.y) < 0.5f && ahead > kFaces;
}

std::array<glm::vec3, 2> PalmsOn(const HeavyThing& thing, const glm::vec3& feet) {
    const glm::vec3 across = Across(thing);
    glm::vec3 middle = StandsBehind(thing, feet) + (thing.way * (kStandsOff - kPalmsOff));
    middle.y = feet.y + kPalmsUp;
    // Across is to the right of who faces its way.
    return {middle - (across * kPalmsApart * 0.5f), middle + (across * kPalmsApart * 0.5f)};
}

float HeavySpeed(float seconds) {
    if (seconds <= 0.0f) {
        return 0.0f;
    }
    // It gives as a foot pushes off, and nearly rests between two steps.
    const float step = 0.5f - (0.5f * std::cos(seconds * kStepsPerSecond * glm::two_pi<float>()));
    const float going = std::min(seconds / kGetsGoing, 1.0f);
    return kHeavyFastest * going * glm::mix(kBetweenSteps, 1.0f, step);
}

void SetMoved(ecs::World& world, ecs::Entity entity, HeavyThing& thing, float moved) {
    thing.moved = std::clamp(moved, 0.0f, thing.slides);
    Place(world, entity, thing);
}

void UpdateHeavyThings(scene::Scene& scene, ecs::Entity entity, Carrier& carrier, std::span<const glm::vec3> standing,
                       float step) {
    ecs::World& world = scene.World();
    carrier.taken.reset();
    carrier.palms.reset();
    if (navigation::NavMesh* mesh = scene.Navigation()) {
        world.Each<HeavyThing>([mesh](ecs::Entity, HeavyThing& thing) { PutInTheWay(*mesh, thing); });
    }
    if (carrier.pushes.IsNull()) {
        return;
    }
    HeavyThing* thing = world.IsAlive(carrier.pushes) ? world.TryGet<HeavyThing>(carrier.pushes) : nullptr;
    const auto* sounds = world.TryGet<InteractionSounds>(entity);
    if (thing == nullptr) {
        carrier.pushes = {};
        return;
    }
    const glm::vec3 look = world.Get<ecs::LocalTransform>(entity).rotation * math::kForward;
    const auto stop = [&] {
        if (scene.Sounds().IsPlaying(thing->scrape)) {
            scene.Sounds().Stop(thing->scrape);
        }
        thing->scrape = {};
        carrier.pushes = {};
        carrier.pushing = 0.0f;
    };
    if (carrier.dead || !carrier.interactHeld || carrier.letsGo || scene.InCinematic() ||
        !CanPush(*thing, carrier.feet, look)) {
        stop();
        return;
    }
    carrier.pushing += step;
    const bool stuck = RunsInto(*thing, standing);
    const float speed = stuck ? 0.0f : HeavySpeed(carrier.pushing - kHeavyGivesAfter);
    const float before = thing->moved;
    SetMoved(world, carrier.pushes, *thing, thing->moved + (speed * step));
    // Their feet get behind it, and go with it.
    glm::vec3 to = (StandsBehind(*thing, carrier.feet) - carrier.feet) * kStepsUp;
    if (const float length = glm::length(to); length > kStepsUpFastest) {
        to *= kStepsUpFastest / length;
    }
    carrier.taken = to + (thing->way * ((thing->moved - before) / std::max(step, 1e-4f)));
    carrier.takenTo = thing->way;
    carrier.palms = PalmsOn(*thing, carrier.feet);
    const glm::vec3 foot = thing->from + (thing->way * thing->moved);
    if (sounds != nullptr && sounds->scrape) {
        if (speed > 0.0f && !scene.Sounds().IsPlaying(thing->scrape)) {
            thing->scrape = scene.Sounds().Play(sounds->scrape, {.position = foot, .volume = 0.0f, .loop = true});
            thing->loud = 0.0f;
        }
        thing->loud = glm::mix(kScrapeVolume * speed / kHeavyFastest, thing->loud, std::exp(-kScrapeRate * step));
        scene.Sounds().SetVolume(thing->scrape, thing->loud);
        scene.Sounds().SetPosition(thing->scrape, foot);
    }
    if (std::floor(before / kNoiseEvery) != std::floor(thing->moved / kNoiseEvery)) {
        scene.MakeNoise({.position = foot, .reach = kHeavyNoise, .maker = entity});
    }
    if (thing->Done()) {
        DAI_LOG_INFO("game", "A heavy thing is pushed all of its way");
        if (sounds != nullptr && sounds->thud) {
            scene.Sounds().Play(sounds->thud, {.position = foot + (math::kUp * 0.3f), .volume = kScrapeVolume});
        }
        stop();
    }
}

} // namespace game
