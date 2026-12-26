// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/math/Axes.hpp>
#include <daidalos/scene/Hunters.hpp>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>

namespace daidalos::scene {

namespace {

// The behaviours chosen among, in the order of their scores.
enum Behaviour : std::size_t { kIdle, kInvestigate, kSearch, kStalk, kChase, kAmbush, kHide, kBehaviours };
constexpr std::array<HunterState, kBehaviours> kBehaviourStates{
    HunterState::Waiting, HunterState::Investigating, HunterState::Searching, HunterState::Stalking,
    HunterState::Chasing, HunterState::Ambushing,     HunterState::Hiding};
// Speeds of each behaviour, over a hunter's walk.
constexpr std::array<float, kBehaviours> kBehaviourSpeeds{1.0f, 0.9f, 0.7f, 0.6f, 1.0f, 1.0f, 1.1f};

constexpr float kSearchTime = 9.0f; // Seconds it looks for a prey it lost.
constexpr float kAmbushTime = 10.0f;
// One that walks at less than this share of its pace for that long is against something.
constexpr float kStuckSpeed = 0.3f;
constexpr float kStuckTime = 1.5f;
// Sooner than that it steps so many metres away, for so long at most, and not again for a while.
constexpr float kAwayAfter = 1.0f;
constexpr float kAwayBy = 0.9f;
constexpr float kAwayFor = 1.6f;
constexpr float kAwayRest = 8.0f;
// Among others it stops when they leave it less than the first share of the speed it wants, and walks again over the
// second: no clip that starts and stops as the room before it comes and goes. That share is followed at so much a
// second.
constexpr float kStopsUnder = 0.2f;
constexpr float kWalksOver = 0.35f;
constexpr float kRoomRate = 8.0f;
// Seconds from standing to its pace, and back.
constexpr float kStarts = 0.5f;
constexpr float kStops = 0.3f;
// It turns by the angle left over so many seconds, at most as fast as it can: it does not stop turning at once.
constexpr float kTurnEases = 0.15f;
// At its pace while its way is within the first angle of where it faces, at the slowest share of it by the second. One
// that stands with its way beyond the second turns on the spot, until it is within the third.
constexpr float kStraight = 0.5235988f;     // 30 degrees
constexpr float kBehind = 2.0943951f;       // 120 degrees
constexpr float kTurnedEnough = 0.7853982f; // 45 degrees
constexpr float kTurningPace = 0.3f;

glm::vec3 Flat(const glm::vec3& vector) {
    return {vector.x, 0.0f, vector.z};
}

/// Whether a place is on the floor a body is on.
bool OnItsFloor(const HunterBody& body, const glm::vec3& place) {
    constexpr float kOneFloor = 1.2f;
    return std::abs(place.y - body.feet.y) < kOneFloor;
}

/// Whether it is at a place: under it, one that can climb there is not (ADR-0224).
bool IsAt(const HunterBody& body, const glm::vec3& place, float within) {
    return glm::length(Flat(place - body.feet)) <= within &&
           (body.ways == navigation::kNoWays || OnItsFloor(body, place));
}

glm::vec3 Facing(float yaw) {
    return {-std::sin(yaw), 0.0f, -std::cos(yaw)};
}

bool InRefuge(const Refuge& refuge, const glm::vec3& point) {
    return refuge && refuge(point);
}

/// Turns towards a point and walks the way it faces, at up to a speed; without a point, it comes to a stand.
HunterStride Steer(Hunter& hunter, const HunterBody& body, const std::optional<glm::vec3>& target, float speed,
                   float pace, float step) {
    HunterStride stride{.target = target, .yaw = body.yaw};
    const glm::vec3 toward = target.has_value() ? Flat(*target - body.feet) : glm::vec3(0.0f);
    float wanted = 0.0f;
    if (glm::length(toward) > 0.01f) {
        const float turn = std::remainder(std::atan2(-toward.x, -toward.z) - body.yaw, glm::two_pi<float>());
        const float most = body.turnSpeed * step;
        stride.yaw += std::clamp(turn * std::min(step / kTurnEases, 1.0f), -most, most);
        const float angle = std::abs(turn);
        const bool stands = hunter.stride < 0.1f * pace;
        hunter.turning = angle > kBehind ? hunter.turning || stands : hunter.turning && angle > kTurnedEnough;
        if (!hunter.turning && angle < kBehind) {
            wanted = speed * glm::mix(1.0f, kTurningPace, glm::smoothstep(kStraight, kBehind, angle));
        }
    } else {
        hunter.turning = false;
    }
    // What it walked at before may have been faster than its pace now.
    const float full = std::max(pace, hunter.stride);
    hunter.stride = std::clamp(wanted, hunter.stride - (full * step / kStops), hunter.stride + (pace * step / kStarts));
    if (wanted <= 0.0f && hunter.stride < 0.05f * full) {
        hunter.stride = 0.0f;
    }
    stride.speed = hunter.stride;
    return stride;
}

} // namespace

std::string_view NameOf(HunterState state) {
    static constexpr std::array<std::string_view, 10> kNames{"waiting",  "patrolling", "investigating", "searching",
                                                             "stalking", "chasing",    "attacking",     "ambushing",
                                                             "hiding",   "dying"};
    return kNames.at(static_cast<std::size_t>(state));
}

bool Hunting(HunterState state) {
    return state == HunterState::Chasing || state == HunterState::Attacking || state == HunterState::Stalking;
}

bool Idle(HunterState state) {
    return state == HunterState::Waiting || state == HunterState::Patrolling;
}

bool SeesPrey(const physics::PhysicsWorld& physics, const Hunter& hunter, const HunterTraits& traits,
              const HunterBody& body, const Prey& prey) {
    const glm::vec3 eye = body.feet + math::kUp * traits.eye;
    const glm::vec3 toPrey = prey.eyes - eye;
    const float distance = glm::length(toPrey);
    // In the dark, a prey is seen only up close (ADR-0070), but by what sees in the dark (ADR-0165).
    if (distance > traits.sight * (traits.nightSight ? 1.0f : std::lerp(0.3f, 1.0f, prey.exposure)) ||
        distance < 0.01f) {
        return false;
    }
    if (!Hunting(hunter.state)) {
        const glm::vec3 flat = Flat(toPrey);
        if (glm::length(flat) > 0.01f &&
            glm::dot(Facing(body.yaw), glm::normalize(flat)) < std::cos(traits.viewAngle)) {
            return false;
        }
    }
    const std::optional<physics::RayHit> hit = physics.CastRay(eye, toPrey / distance, distance + 0.5f, body.body);
    return hit.has_value() && hit->body == prey.body;
}

void Sense(Hunter& hunter, const HunterTraits& traits, const HunterBody& body, const Prey& prey,
           const physics::PhysicsWorld& physics, const navigation::NavMesh* mesh, std::span<const Noise> noises,
           const Refuge& refuge, float step, const SoundMaterials& materials) {
    hunter.sees = !prey.dead && !InRefuge(refuge, prey.feet + (math::kUp * 0.5f)) &&
                  SeesPrey(physics, hunter, traits, body, prey);
    if (hunter.sees) {
        hunter.lastSeen = prey.feet;
        hunter.memory = kHunterMemory;
    } else {
        hunter.memory = std::max(hunter.memory - step, 0.0f);
    }
    const SoundSpace space{.physics = &physics, .mesh = mesh, .materials = materials};
    const std::uint64_t judged = hunter.lastNoise;
    for (const Noise& noise : noises) {
        if (noise.number != 0 && noise.number <= judged) {
            continue;
        }
        hunter.lastNoise = std::max(hunter.lastNoise, noise.number);
        if (noise.maker == prey.entity && !InRefuge(refuge, noise.position) && Hears(space, body.feet, noise)) {
            hunter.heard = noise.position;
        }
    }
}

HunterChoice ChooseWhatToDo(Hunter& hunter, const HunterTraits& traits, const HunterBody& body, const Prey& prey,
                            float step) {
    HunterChoice choice;
    choice.wasIdle = Idle(hunter.state);
    const float distance = glm::length(Flat(prey.feet - body.feet));
    // Is the prey looking at it? Then, from afar, it holds still.
    const glm::vec3 toHunter = Flat(body.feet - prey.feet);
    choice.watched = hunter.sees && glm::length(toHunter) > 0.01f &&
                     glm::dot(Facing(prey.yaw), glm::normalize(toHunter)) > std::cos(glm::radians(35.0f));
    const bool remembers = hunter.memory > 0.0f && !prey.dead;
    std::array<float, kBehaviours> scores{};
    scores[kIdle] = 0.1f;
    scores[kInvestigate] = hunter.heard.has_value() && !hunter.sees ? 0.6f : 0.0f;
    scores[kSearch] = remembers && !hunter.sees ? 0.4f * hunter.memory / kHunterMemory + 0.2f : 0.0f;
    scores[kStalk] = traits.cunning && hunter.sees && choice.watched && distance > 6.0f ? 0.85f : 0.0f;
    scores[kChase] = hunter.sees ? 0.8f : 0.0f;
    // One hunter in three would rather wait for a noise to come to it.
    scores[kAmbush] = traits.cunning && hunter.heard.has_value() && !hunter.sees && hunter.seed % 3 == 0 &&
                              glm::distance(*hunter.heard, body.feet) > 10.0f
                          ? 0.65f
                          : (hunter.state == HunterState::Ambushing && hunter.goalTime > 0.0f ? 0.62f : 0.0f);
    scores[kHide] = traits.cunning && body.health <= traits.hideHealth && (hunter.sees || remembers) ? 0.9f : 0.0f;
    if (prey.dead) {
        scores.fill(0.0f);
        scores[kIdle] = 1.0f;
    }
    const std::size_t chosen = hunter.chooser.Choose(scores);
    const HunterState next = kBehaviourStates[chosen];
    choice.changed = next != hunter.state && !(chosen == kIdle && choice.wasIdle);
    if (choice.changed) {
        hunter.state = next;
        hunter.goalTime = 0.0f;
    }
    choice.speed = kBehaviourSpeeds[chosen];
    hunter.goalTime -= step;
    return choice;
}

HunterMove WhereToGo(Hunter& hunter, const HunterChoice& choice, const HunterBody& body, const Prey& prey,
                     const navigation::NavMesh* mesh, float step) {
    HunterMove move;
    switch (hunter.state) {
    case HunterState::Waiting:
    case HunterState::Patrolling:
        if (hunter.state == HunterState::Waiting) {
            hunter.timer -= step;
            if (hunter.timer <= 0.0f && !hunter.patrol.empty()) {
                hunter.state = HunterState::Patrolling;
            }
        } else if (glm::length(Flat(hunter.patrol[hunter.nextPoint] - body.feet)) < 0.4f) {
            hunter.nextPoint = (hunter.nextPoint + 1) % hunter.patrol.size();
            hunter.state = HunterState::Waiting;
            hunter.timer = kPatrolWait;
        } else {
            move.target = hunter.patrol[hunter.nextPoint];
        }
        break;
    case HunterState::Investigating:
        if (hunter.heard.has_value() && !IsAt(body, *hunter.heard, 0.8f)) {
            move.target = hunter.heard;
        } else {
            // Nothing there: it looks around.
            hunter.heard.reset();
            hunter.lastSeen = body.feet;
            hunter.memory = std::max(hunter.memory, kHunterMemory * 0.5f);
        }
        break;
    case HunterState::Searching:
        if (hunter.goalTime <= 0.0f || glm::length(Flat(hunter.goal - body.feet)) < 0.6f) {
            hunter.goal = PointNear(mesh, hunter.lastSeen, 6.0f, hunter.seed);
            hunter.goalTime = 4.0f;
        }
        move.target = hunter.goal;
        break;
    case HunterState::Stalking:
        // Still while watched, closer while not.
        move.facePrey = true;
        if (!choice.watched) {
            move.target = prey.feet;
        }
        break;
    case HunterState::Chasing:
        if (!IsAt(body, hunter.lastSeen, 0.5f)) {
            move.target = hunter.lastSeen;
        } else {
            move.facePrey = hunter.sees;
        }
        break;
    case HunterState::Ambushing:
        if (choice.changed && hunter.heard.has_value()) {
            // The last corner on the way to the noise: a doorway, a turn, where its prey comes from.
            std::vector<glm::vec3> way;
            if (mesh != nullptr) {
                way = mesh->FindPath(body.feet, *hunter.heard, body.ways);
            }
            hunter.goal = way.size() >= 3 ? way[way.size() - 2] : *hunter.heard;
            hunter.goalTime = kAmbushTime;
            hunter.heard.reset();
        }
        if (glm::length(Flat(hunter.goal - body.feet)) > 0.6f) {
            move.target = hunter.goal;
        }
        break;
    case HunterState::Hiding:
        if (choice.changed || hunter.goalTime <= 0.0f) {
            // Away from its prey, as far as the mesh goes.
            const glm::vec3 away = Flat(body.feet - prey.feet);
            const glm::vec3 direction = glm::length(away) > 0.01f ? glm::normalize(away) : glm::vec3(1.0f, 0.0f, 0.0f);
            hunter.goal = PointNear(mesh, body.feet + direction * 10.0f, 3.0f, hunter.seed);
            hunter.goalTime = 6.0f;
        }
        if (glm::length(Flat(hunter.goal - body.feet)) > 0.6f) {
            move.target = hunter.goal;
        }
        break;
    case HunterState::Attacking:
    case HunterState::Dying:
        break;
    }
    return move;
}

void KeepWithin(HunterMove& move, const Hunter& hunter, const HunterTraits& traits, const HunterBody& body,
                const Refuge& refuge) {
    if (move.target.has_value() && InRefuge(refuge, *move.target + (math::kUp * 0.5f))) {
        move.target.reset();
    }
    if (!move.target.has_value() || traits.leash <= 0.0f) {
        return;
    }
    const glm::vec3 out = Flat(*move.target - hunter.home);
    if (glm::length(out) > traits.leash) {
        const glm::vec3 edge = hunter.home + (glm::normalize(out) * traits.leash);
        move.target = glm::vec3(edge.x, move.target->y, edge.z);
        if (glm::length(Flat(*move.target - body.feet)) < 0.5f) {
            move.target.reset();
            move.facePrey = hunter.sees;
        }
    }
}

std::optional<glm::vec3> FollowPath(Hunter& hunter, const HunterBody& body, const std::optional<glm::vec3>& target,
                                    const navigation::NavMesh* mesh, float step) {
    if (!target.has_value()) {
        hunter.path.clear();
        return std::nullopt;
    }
    if (mesh == nullptr) {
        return target;
    }
    hunter.repath -= step;
    if (hunter.path.empty() || hunter.repath <= 0.0f || glm::distance(hunter.pathGoal, *target) > 1.0f) {
        hunter.path = mesh->FindPath(body.feet, *target);
        hunter.pathGoal = *target;
        hunter.repath = 0.5f;
    }
    while (!hunter.path.empty() && glm::length(Flat(hunter.path.front() - body.feet)) < 0.4f) {
        hunter.path.erase(hunter.path.begin());
    }
    return hunter.path.empty() ? target : hunter.path.front();
}

namespace {

/// Where it goes is out of its reach.
void GiveUp(Hunter& hunter, const HunterBody& body) {
    hunter.stuck = 0.0f;
    if (hunter.state == HunterState::Patrolling) {
        hunter.nextPoint = (hunter.nextPoint + 1) % hunter.patrol.size();
        hunter.state = HunterState::Waiting;
        hunter.timer = kPatrolWait;
    } else if (hunter.state == HunterState::Chasing) {
        // Where it saw its prey last is out of reach: it waits there for them to show.
        hunter.lastSeen = body.feet;
    } else {
        // A goal out of reach: another one.
        hunter.goalTime = 0.0f;
        hunter.heard.reset();
    }
}

} // namespace

HunterStride WalkAmongOthers(Hunter& hunter, const HunterBody& body, const std::optional<glm::vec3>& target, float pace,
                             navigation::Crowd* crowd, const navigation::NavMesh* mesh, float step) {
    using State = navigation::CrowdStride::State;
    const bool among = crowd != nullptr && crowd->Place(hunter.crowd, {.feet = body.feet,
                                                                       .velocity = body.velocity,
                                                                       .radius = body.radius,
                                                                       .height = body.height,
                                                                       .ways = body.ways});
    if (!target.has_value()) {
        if (among) {
            crowd->Stop(hunter.crowd);
        }
        hunter.path.clear();
        hunter.room = 0.0f;
        hunter.striding = false;
        return Steer(hunter, body, std::nullopt, 0.0f, pace, step);
    }
    if (hunter.away > 0.0f) {
        hunter.away -= step;
        const float left = glm::length(Flat(hunter.awayTo - body.feet));
        if (left > 0.2f && hunter.away > 0.0f) {
            if (among) {
                crowd->Stop(hunter.crowd);
            }
            return Steer(hunter, body, hunter.awayTo, pace, pace, step);
        }
        hunter.away = 0.0f;
        hunter.path.clear();
    }
    // One that chases runs into who it chases; the others stop where they go.
    const bool stops = hunter.state != HunterState::Chasing;
    const float left = glm::length(Flat(*target - body.feet));
    const float arriving = stops ? std::min(pace, std::sqrt(2.0f * left * pace / kStops)) : pace;
    if (among && crowd->GoTo(hunter.crowd, *target, pace, stops)) {
        const navigation::CrowdStride stride = crowd->StrideOf(hunter.crowd);
        if (stride.crosses.has_value()) {
            // It stands before it for the moment the game needs, and is not stuck.
            HunterStride waits = Steer(hunter, body, std::nullopt, 0.0f, pace, step);
            waits.crosses = stride.crosses;
            return waits;
        }
        if (stride.state == State::Arrived) {
            if (!OnItsFloor(body, *target)) {
                GiveUp(hunter, body); // Nothing leads to that floor.
                return Steer(hunter, body, std::nullopt, 0.0f, pace, step);
            }
            // The mesh ends here: what is left of the way is straight.
            return Steer(hunter, body, target, arriving, pace, step);
        }
        if (stride.state != State::Lost) {
            const float room = stride.wanted > 0.0f ? glm::length(stride.velocity) / stride.wanted : 0.0f;
            hunter.room += (room - hunter.room) * std::min(kRoomRate * step, 1.0f);
            hunter.striding = hunter.room > (hunter.striding ? kStopsUnder : kWalksOver);
            if (!hunter.striding) {
                HunterStride waits = Steer(hunter, body, std::nullopt, 0.0f, pace, step);
                waits.held = stride.state == State::Held;
                return waits;
            }
            return Steer(hunter, body, body.feet + stride.velocity, glm::length(stride.velocity), pace, step);
        }
    }
    return Steer(hunter, body, FollowPath(hunter, body, target, mesh, step), arriving, pace, step);
}

void GiveUpWhenStuck(Hunter& hunter, const HunterBody& body, bool walking, float moved, float pace, float step) {
    hunter.stuck = (walking && moved < kStuckSpeed * pace) ? hunter.stuck + step : 0.0f;
    hunter.awayAgain = std::max(hunter.awayAgain - step, 0.0f);
    if (hunter.stuck >= kAwayAfter && hunter.away <= 0.0f && hunter.awayAgain <= 0.0f &&
        hunter.state != HunterState::Patrolling) {
        // To one side of straight back, another each time.
        hunter.seed = (hunter.seed * 1664525u) + 1013904223u;
        const float aside = (hunter.seed & 0x10000u) != 0 ? 0.7f : -0.7f;
        hunter.awayTo = body.feet - (Facing(body.yaw + aside) * kAwayBy);
        hunter.away = kAwayFor;
        hunter.awayAgain = kAwayRest;
        hunter.stuck = 0.0f;
        return;
    }
    if (hunter.stuck < kStuckTime) {
        return;
    }
    GiveUp(hunter, body);
}

void Alert(Hunter& hunter, const glm::vec3& preyFeet) {
    if (hunter.state == HunterState::Dying || hunter.state == HunterState::Attacking) {
        return;
    }
    hunter.state = HunterState::Chasing;
    hunter.lastSeen = preyFeet;
    hunter.memory = kHunterMemory;
    hunter.timer = kSearchTime;
}

glm::vec3 PointNear(const navigation::NavMesh* mesh, const glm::vec3& center, float radius, std::uint32_t& seed) {
    seed = seed * 1664525u + 1013904223u;
    const float angle = static_cast<float>(seed % 6283u) / 1000.0f;
    seed = seed * 1664525u + 1013904223u;
    const float distance = radius * static_cast<float>(seed % 1000u) / 1000.0f;
    const glm::vec3 point = center + glm::vec3(std::cos(angle), 0.0f, std::sin(angle)) * distance;
    return mesh != nullptr ? mesh->NearestPoint(point).value_or(center) : center;
}

} // namespace daidalos::scene
