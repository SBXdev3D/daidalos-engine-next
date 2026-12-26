// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/ecs/Entity.hpp>
#include <daidalos/navigation/Crowd.hpp>
#include <daidalos/navigation/NavMesh.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/scene/Perception.hpp>

#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace daidalos::scene {

// What hunts someone through a level (ADR-0070, ADR-0202): what it senses, what it chooses to do, and where that takes
// it. The body is the game's: it moves it, plays its clips and strikes its blows. So these are functions a game calls
// for one body after another on its fixed step, in this order, and not a system: a body has moved before the next one
// looks around.
//
//   Sense, ChooseWhatToDo, WhereToGo, KeepWithin, WalkAmongOthers, then once the body has moved, GiveUpWhenStuck.
//
// And once all have, Crowd::Step.

/// What a hunter is doing. Waiting and patrolling, it knows nothing; the others, it hunts.
enum class HunterState : std::uint8_t {
    Waiting,
    Patrolling,
    Investigating, // Going to a noise it heard.
    Searching,     // Looking around where it lost its prey.
    Stalking,      // Watched from afar: it stands still, and creeps closer when its prey looks away.
    Chasing,
    Attacking, // The game's: it strikes, and goes back to chasing.
    Ambushing, // Waiting at the last corner before a noise, for its prey to come through.
    Hiding,    // Badly hurt: it backs away.
    Dying,     // The game's: it thinks no more.
};
/// Its name, for the developer tools.
[[nodiscard]] std::string_view NameOf(HunterState state);
/// Whether it is after someone it sees or saw a moment ago.
[[nodiscard]] bool Hunting(HunterState state);
/// Whether it knows nothing of anyone.
[[nodiscard]] bool Idle(HunterState state);

/// Seconds a hunter remembers a prey it lost; those it waits at each point of its patrol.
inline constexpr float kHunterMemory = 12.0f;
inline constexpr float kPatrolWait = 6.0f;

/// How a kind of body senses and hunts.
struct HunterTraits {
    /// Metres it sees, in the light, and radians to each side of the way it faces; its eyes over its feet.
    float sight = 12.25f;
    float viewAngle = 1.04719755f;
    float eye = 1.45f;
    /// Whether it sees in the dark as far as in the light.
    bool nightSight = false;
    /// Whether it stalks, waits in ambush and hides when hurt; the others only hunt.
    bool cunning = true;
    /// At this health or under, it hides.
    int hideHealth = 15;
    /// Metres from its home it goes (none: anywhere).
    float leash = 0.0f;
};

/// Where a hunter's body is on this step.
struct HunterBody {
    glm::vec3 feet{0.0f};
    float yaw = 0.0f;
    int health = 1;
    physics::BodyId body;
    /// How it moved on the last step, metres a second, and the room it takes, for the others to keep out of its way.
    glm::vec3 velocity{0.0f};
    float radius = 0.3f;
    float height = 1.8f;
    /// Radians a second it turns, at most.
    float turnSpeed = 2.0f;
    /// The ways off the mesh it can take (ADR-0224).
    navigation::NavWays ways = navigation::kNoWays;
};

/// Who is hunted.
struct Prey {
    glm::vec3 feet{0.0f};
    glm::vec3 eyes{0.0f};
    float yaw = 0.0f;
    physics::BodyId body;
    /// Whose noises are theirs.
    ecs::Entity entity;
    /// How lit they are, from 0 in the dark to 1 (Exposure).
    float exposure = 1.0f;
    bool dead = false;
};

/// Whether a point is somewhere nothing hunts: a prey there is neither seen nor heard, and no hunter goes there. May be
/// empty, for a level without such places.
using Refuge = std::function<bool(const glm::vec3& point)>;

/// ECS component: a hunter's mind.
struct Hunter {
    HunterState state = HunterState::Waiting;
    /// The points it walks between while it knows nothing, which is next, and the seconds left of its wait.
    std::vector<glm::vec3> patrol;
    std::size_t nextPoint = 0;
    float timer = 0.0f;
    /// The middle of where a leashed one stays.
    glm::vec3 home{0.0f};
    /// What it senses: whether it sees its prey now, where it last did, the seconds it still remembers them, and the
    /// noise it goes to.
    bool sees = false;
    glm::vec3 lastSeen{0.0f};
    float memory = 0.0f;
    std::optional<glm::vec3> heard;
    /// The last noise it judged, heard or not: each is judged once.
    std::uint64_t lastNoise = 0;
    /// Its choice among behaviours, where it goes for the one it does, and the seconds before it looks for another
    /// place to go.
    UtilityChooser chooser;
    glm::vec3 goal{0.0f};
    float goalTime = 0.0f;
    /// The way there: the corners left, where it leads, and the seconds before it is looked for again.
    std::vector<glm::vec3> path;
    glm::vec3 pathGoal{0.0f};
    float repath = 0.0f;
    /// Its place among the others that walk, the room they leave it, eased, and whether that is enough to walk; its
    /// speed; and whether it turns on the spot.
    navigation::CrowdMember crowd;
    float room = 0.0f;
    bool striding = false;
    float stride = 0.0f;
    bool turning = false;
    /// Seconds spent walking without getting anywhere.
    float stuck = 0.0f;
    /// Held by something, it steps away from it to come at it anew (ADR-0225): where to, the seconds left of that, and
    /// those before it does so again.
    glm::vec3 awayTo{0.0f};
    float away = 0.0f;
    float awayAgain = 0.0f;
    /// Its own, for its choices and where it searches.
    std::uint32_t seed = 0;
};

/// Whether it sees its prey's eyes: near enough for the light they are in, in front of it unless it already hunts, and
/// with nothing in between.
[[nodiscard]] bool SeesPrey(const physics::PhysicsWorld& physics, const Hunter& hunter, const HunterTraits& traits,
                            const HunterBody& body, const Prey& prey);

/// What it senses on this step: its prey in sight, and the noises they made that it hears, muffled by what they go
/// through (Hears).
void Sense(Hunter& hunter, const HunterTraits& traits, const HunterBody& body, const Prey& prey,
           const physics::PhysicsWorld& physics, const navigation::NavMesh* mesh, std::span<const Noise> noises,
           const Refuge& refuge, float step, const SoundMaterials& materials = {});

/// What it chose to do.
struct HunterChoice {
    /// Its state changed on this step, and whether it knew nothing before.
    bool changed = false;
    bool wasIdle = false;
    /// Its prey looks towards it.
    bool watched = false;
    /// Its pace, over its walk.
    float speed = 1.0f;
};
/// Chooses, by utility, from what it senses and its health. Not for one that attacks or dies.
HunterChoice ChooseWhatToDo(Hunter& hunter, const HunterTraits& traits, const HunterBody& body, const Prey& prey,
                            float step);

/// Where it goes on this step, if anywhere, and whether it turns to its prey when it goes nowhere.
struct HunterMove {
    std::optional<glm::vec3> target;
    bool facePrey = false;
};
/// Where its state takes it. A game that strikes from a chase does so instead of asking.
[[nodiscard]] HunterMove WhereToGo(Hunter& hunter, const HunterChoice& choice, const HunterBody& body, const Prey& prey,
                                   const navigation::NavMesh* mesh, float step);

/// Keeps a move out of the refuges, at whose door it stops, and within its leash, where it stands facing its prey.
void KeepWithin(HunterMove& move, const Hunter& hunter, const HunterTraits& traits, const HunterBody& body,
                const Refuge& refuge);

/// The next point on the way to a move's target, corner by corner along the navigation mesh; the target itself without
/// a mesh or a way.
[[nodiscard]] std::optional<glm::vec3> FollowPath(Hunter& hunter, const HunterBody& body,
                                                  const std::optional<glm::vec3>& target,
                                                  const navigation::NavMesh* mesh, float step);

/// How it walks on this step.
struct HunterStride {
    /// The point it steers for, if it goes anywhere.
    std::optional<glm::vec3> target;
    /// The way it faces now, and its speed that way, metres a second: none while it turns on the spot, and still some
    /// once it goes nowhere, until it has stopped.
    float yaw = 0.0f;
    float speed = 0.0f;
    /// It would walk, and others leave it no room: it waits for them.
    bool held = false;
    /// It is where a link of its way starts. The game takes it over, or has it wait while another is on it.
    std::optional<navigation::CrowdCrossing> crosses;
};
/// Its way to a move's target at a pace, out of the others' way (ADR-0210), as a curve (ADR-0212): it turns while it
/// walks, slower the more it has to turn, and on the spot only when it stands and its way is behind it; it does not
/// start or stop at once. Call it on every step, with no target too: one that stands is walked round. Without a crowd,
/// or off the mesh, its way is FollowPath's.
[[nodiscard]] HunterStride WalkAmongOthers(Hunter& hunter, const HunterBody& body,
                                           const std::optional<glm::vec3>& target, float pace, navigation::Crowd* crowd,
                                           const navigation::NavMesh* mesh, float step);

/// After the body moved: one that walked at much less than its pace for a while is against something. It steps away
/// once and tries again (ADR-0225), then gives up on where it was going. moved and pace are metres a second.
void GiveUpWhenStuck(Hunter& hunter, const HunterBody& body, bool walking, float moved, float pace, float step);

/// Sends it after a prey it now knows of, as a shot does. Nothing for one that attacks or dies.
void Alert(Hunter& hunter, const glm::vec3& preyFeet);

/// A point of the navigation mesh within a radius of a center, by a seed that moves on; the center without one.
[[nodiscard]] glm::vec3 PointNear(const navigation::NavMesh* mesh, const glm::vec3& center, float radius,
                                  std::uint32_t& seed);

} // namespace daidalos::scene
