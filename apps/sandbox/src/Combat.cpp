// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Combat.hpp"

#include <daidalos/animation/Animation.hpp>
#include <daidalos/audio/Audio.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/scene/AssetLibrary.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Ragdolls.hpp>

#include <glm/common.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <format>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Balance.hpp"
#include "Breeds.hpp"
#include "Wounds.hpp"

using namespace daidalos;

namespace sandbox {

namespace {

// The numbers of the original demo, whose units were 0.35 m, unless said otherwise.
constexpr float kLegacyUnit = 0.35f;

struct WeaponSpec {
    const char* model;
    const char* fireSound;
    const char* reloadSound;
    /// The reload of an empty weapon, whose action is let go at its end (ADR-0192); none plays reloadSound.
    const char* reloadEmptySound;
    /// How loud a shot is heard, over the reference its sound is made at (ADR-0190).
    float fireVolume;
    int magazine;
    int maxReserve;
    int damage;
    int pellets;
    /// Largest change to each axis of the aim, as the legacy game spread its shots.
    float spread;
    /// Seconds between two shots, and of a reload. The original reloaded the handgun in 2 s.
    float fireDelay;
    float reloadTime;
    /// Where the weapon is held, in the camera's space, and its size.
    glm::vec3 offset;
    float scale;
    /// The end of its barrel, in the model's space, where smoke comes out after a shot.
    glm::vec3 muzzle;
    /// Seconds of smoke that a shot adds to the barrel: a rifle's heavy round heats it more.
    float smoke;
    /// Degrees the model turns about up to point its barrel ahead: Poly Haven's weapons point along +x.
    float yaw;
    /// How a shot moves the weapon in hand, besides its own clip: meters back, and degrees up.
    float kickBack;
    float kickPitch;
    /// Its rear sight, in the model's space, and how far from the eye it is held when the weapon is raised to it
    /// (ADR-0177): the sight is then on the centre of the view, and the barrel along it.
    glm::vec3 sight;
    float eyeRelief;
    /// Where its cases leave it, in the model's space.
    glm::vec3 port;
    /// Puffs of smoke a shot leaves at its muzzle: none for a handgun's smokeless rounds, whose barrel gives a
    /// wisp (the barrel's smoke) and no cloud.
    std::uint32_t puffs;
};

// The handgun is the project's own (ADR-0177, daidalos-engine-next-scripts/make_pistol.py): a compact 9 mm pistol
// with a magazine of fifteen, whose slide, trigger and magazine move by its clips. The rifle is Poly Haven's
// (fetch_showcase_props.py), at its real size: a bolt action, which replaced the legacy shotgun. It holds five
// rounds, fires one at a time, slowly, and kills a zombie with one hit. The sounds are still the legacy handgun's and
// shotgun's, but for the handgun's reloads, recorded on the times of its clips (ADR-0192).
constexpr std::array<WeaponSpec, kWeaponKinds> kWeapons{{
    {.model = "Weapons/pistol_9mm/pistol_9mm.gltf",
     .fireSound = "handgun_fire.wav",
     .reloadSound = "handgun_reload.wav",
     .reloadEmptySound = "handgun_reload_empty.wav",
     .fireVolume = 2.24f, // +7 dB
     .magazine = kHandgunMagazine,
     .maxReserve = 108,
     .damage = 10,
     .pellets = 1,
     .spread = 0.025f,
     .fireDelay = 0.35f,
     .reloadTime = 1.5f,
     .offset = glm::vec3(0.095f, -0.112f, -0.34f),
     .scale = 1.0f,
     .muzzle = glm::vec3(0.172f, 0.036f, 0.0f),
     .smoke = 1.5f,
     .yaw = 90.0f,
     .kickBack = 0.025f,
     .kickPitch = 6.0f,
     .sight = glm::vec3(0.009f, 0.0546f, 0.0f),
     .eyeRelief = 0.44f,
     .port = glm::vec3(0.087f, 0.043f, 0.0135f),
     .puffs = 0},
    {.model = "Showcase/bolt_action_rifle_7_62/bolt_action_rifle_7_62.gltf",
     .fireSound = "shotgun_fire.wav",
     .reloadSound = "shotgun_reload.wav",
     .reloadEmptySound = nullptr,
     .fireVolume = 2.8f, // +9 dB
     .magazine = 5,
     .maxReserve = 30,
     .damage = 50,
     .pellets = 1,
     .spread = 0.004f,
     .fireDelay = 1.3f,
     .reloadTime = 3.0f,
     .offset = glm::vec3(0.12f, -0.16f, -0.42f),
     .scale = 1.0f,
     .muzzle = glm::vec3(0.6f, 0.03f, 0.0f),
     .smoke = 2.5f,
     .yaw = 90.0f,
     .kickBack = 0.07f,
     .kickPitch = 5.0f,
     .sight = glm::vec3(-0.205f, 0.118f, -0.007f),
     .eyeRelief = 0.22f,
     .port = glm::vec3(-0.2f, 0.06f, 0.02f),
     .puffs = 6},
}};
// How fast a kick settles: per second.
constexpr float kKickSettle = 9.0f;
// A reload takes the weapon down and turns it, as a hand would to change a magazine.
constexpr float kReloadDrop = 0.12f;  // Meters.
constexpr float kReloadRoll = 30.0f;  // Degrees.
constexpr float kReloadPitch = 15.0f; // Degrees.

constexpr float kWeaponRange = 100.0f * kLegacyUnit;
// Kilogram-meters per second a shot gives a loose object per point of damage (ADR-0127): more than a real round's
// momentum, so that a shot crate is seen to move. The handgun sends a 10 kg crate off at 2 m/s, the rifle at 10.
constexpr float kShotPushPerDamage = 2.0f;
// A killing shot throws the body that much harder, at the part it hits (ADR-0131): the handgun knocks a zombie
// down where it stands, the rifle throws it back.
constexpr float kKillPush = 2.0f;
constexpr float kSwitchTime = 0.4f;    // Seconds for the new weapon to come up.
constexpr float kWeaponDrop = 0.6f;    // Meters below its place, where a weapon is out of view.
constexpr float kGunshotNoise = 30.0f; // Meters a shot carries, walked around walls (ADR-0070).
// How loud each kind is heard (ADR-0190), over the reference its sounds are made at: loudness.py's for a sound played
// once, -30 LUFS at its loudest. With the mix's 6 dB, a handgun's shot is heard at about -17 LUFS and the rifle's at
// -15, a zombie's voice within a few meters at -18, a reload at -26, against rooms at -25 to -29.
constexpr float kReloadVolume = 0.8f; // -2 dB
constexpr float kChangeVolume = 0.8f; // -2 dB
constexpr float kHurtVolume = 2.0f;   // +6 dB
constexpr float kDieVolume = 2.5f;    // +8 dB
// How loud the player's breath is, out of breath (ADR-0192).
constexpr float kBreathVolume = 1.0f;
// A voice's hurt_<n>.wav are looked for up to this one.
constexpr int kMostHurts = 8;
constexpr float kZombieVoiceVolume = 2.0f; // +6 dB
// Smoke from a hot barrel (ADR-0053): wisps per second while it has this many seconds of smoke or more, fewer
// as it cools, and no more than this many seconds of it however fast the shots come.
constexpr float kBarrelSmokeRate = 30.0f;
constexpr float kBarrelSmokeFull = 1.0f;
constexpr float kBarrelSmokeMost = 4.0f;

constexpr float kZombieSight = 35.0f * kLegacyUnit;
constexpr float kZombieViewAngle = glm::radians(60.0f); // From the direction it faces.
// Faster than the original's 0.7 m/s, for a faster game (docs/DEMO.md). The walk clip speeds up with it.
// How fast the zombie's walk clip walks: Quaternius' zombie walk, 1.4 m in 1.33 s, on legs 1.1 times longer
// (daidalos-engine-next-scripts/make_hazmat_zombie.py).
constexpr float kZombieReachMargin = 0.4f; // A strike still lands on a player stepping back this far.
// Seconds per strike: the length of its clip, as the original waited for the clip to end.
constexpr float kZombieSearch = 9.0f; // Seconds it looks for a player it lost.
constexpr float kZombieWait = 6.0f;   // Seconds at each patrol point.
constexpr float kZombieFade = 0.25f;
// A zombie that walks at less than this share of its speed for that long is against a wall: with no
// path finding, it gives up on where it was going.
constexpr float kStuckSpeed = 0.3f;
constexpr float kStuckTime = 1.5f;
constexpr float kGravity = 7.0f;
constexpr float kFloorSearch = 0.5f; // Meters above a zombie where its floor is looked for.
constexpr float kFloorDrop = 20.0f;  // Meters below it.

constexpr float kZombieFlinch = 0.3f; // Seconds a wound stops a zombie.
constexpr float kDeadMessageTime = 3600.0f;
// Seconds the player says why the weapon stays put away (ADR-0191).
constexpr float kHeldMessageTime = 2.5f;

// What a zombie is doing (ADR-0070). Waiting and patrolling, it knows nothing; the others, it hunts.
enum class ZombieState : std::uint8_t {
    Waiting,
    Patrolling,
    Investigating, // Going to a noise it heard.
    Searching,     // Looking around where it lost the player.
    Stalking,      // Watched from afar: it stands still, and creeps closer when the player looks away.
    Chasing,
    Attacking,
    Ambushing, // Waiting at the last corner before a noise, for the player to come through.
    Hiding,    // Badly hurt: it backs away into the dark.
    Dying,
};

/// ECS component on a zombie's level node, whose child is the model.
struct Zombie {
    ecs::Entity model;
    /// What it is (ADR-0149): one of the dead, or a dog.
    const Breed* breed = &BreedOf({});
    /// Its pack: the others it calls when it sees the player (none: it hunts alone).
    std::string pack;
    /// What wakes it, whether it still waits for that, and where it stands when it wakes (ADR-0162).
    std::string wakes;
    bool asleep = false;
    /// Lying on the floor as one of the dead (ADR-0166), and whether the level laid it so; it gets up when the
    /// player comes within risesWithin meters (0: never by that), is shot, or is woken by its name.
    bool lying = false;
    bool lies = false;
    float risesWithin = 0.0f;
    std::optional<glm::vec3> wakesAt;
    /// Whether it called its pack on this step.
    bool calling = false;
    /// Whether its attack is a leap, and seconds before it leaps again.
    bool leaping = false;
    float leapRest = 0.0f;
    /// Its model's .ragdoll.json file, or none (ADR-0131).
    std::string ragdoll;
    physics::CharacterHandle character;
    physics::BodyId body;
    ZombieState state = ZombieState::Waiting;
    int health = 50;
    std::vector<glm::vec3> patrol;
    std::size_t nextPoint = 0;
    /// Seconds left of a wait, or of a search.
    float timer = 0.0f;
    float swing = 0.0f;
    bool struck = false;
    glm::vec3 lastSeen{0.0f};
    float yaw = 0.0f;
    glm::vec3 previousFeet{0.0f};
    glm::vec3 feet{0.0f};
    float verticalSpeed = 0.0f;
    float groanTime = 0.0f;
    /// Seconds spent walking without getting anywhere.
    float stuck = 0.0f;
    /// Seconds left of the stagger of a wound, when it does not walk (ADR-0085).
    float flinch = 0.0f;
    /// From 0 to 1: how much wounds in its legs slow it (ADR-0146).
    float limp = 0.0f;
    /// Wounds shown on its body, at most kMostWounds.
    int wounds = 0;
    /// The wound that bleeds (ADR-0185): the bone it is in and where in that bone, the seconds it still bleeds and
    /// those to its next drop; and, once it has fallen, the seconds until it lies in a pool (below 0: no pool to come).
    ecs::Entity bleedBone;
    glm::vec3 bleedAt{0.0f};
    float bleed = 0.0f;
    float bleedDrop = 0.0f;
    float pool = -1.0f;
    /// Damage each part has taken, and the parts it has lost (ADR-0147).
    std::array<float, kBodyParts> partDamage{};
    std::array<bool, kBodyParts> severed{};
    /// The way to where it goes (ADR-0069): the corners left, where it leads, and when to look again.
    std::vector<glm::vec3> path;
    glm::vec3 pathGoal{0.0f};
    float repath = 0.0f;
    /// Its choice among behaviours (ADR-0070), where it goes for the one it does, and how long it has
    /// remembered the player.
    scene::UtilityChooser chooser;
    glm::vec3 goal{0.0f};
    float memory = 0.0f;
    std::optional<glm::vec3> heard;
    float goalTime = 0.0f;
    std::uint32_t seed = 0;
    /// The middle of where a leashed breed stays (ADR-0165).
    glm::vec3 home{0.0f};
    /// Seconds left of a stagger, or of the breath it takes after a charge: it neither thinks, turns nor walks.
    float stagger = 0.0f;
    /// A weak point (ADR-0165): the node its bone carries, the meshes that show it, whether it faces one way (on the
    /// trunk: a limb turns its own every way), the damage it took, and whether it has burst.
    struct Weak {
        ecs::Entity marker;
        std::vector<ecs::Entity> meshes;
        bool faces = true;
        float taken = 0.0f;
        bool burst = false;
    };
    std::vector<Weak> weak;
    /// The level's entity that lies where it died, how high over the floor, and the sequence its death plays.
    std::string drops;
    float dropsLift = 0.0f;
    std::string dies;
};

// The utility AI's behaviours, in the order of their scores.
enum Behaviour : std::size_t { kIdle, kInvestigate, kSearch, kStalk, kChase, kAmbush, kHide, kBehaviours };
constexpr std::array<ZombieState, kBehaviours> kBehaviourStates{
    ZombieState::Waiting, ZombieState::Investigating, ZombieState::Searching, ZombieState::Stalking,
    ZombieState::Chasing, ZombieState::Ambushing,     ZombieState::Hiding};
// Speeds of each behaviour, over a zombie's walk.
constexpr std::array<float, kBehaviours> kBehaviourSpeeds{1.0f, 0.9f, 0.7f, 0.6f, 1.0f, 1.0f, 1.1f};
// Seconds a zombie remembers a player it lost, and stays at an ambush.
constexpr float kZombieMemory = 12.0f;
constexpr float kAmbushTime = 10.0f;
// Below this health it hides.
constexpr int kHideHealth = 15;
// Metres a dog's call carries to its pack.
constexpr float kPackCall = 30.0f;

// The limp each point of damage to the legs adds, and the most a limp slows a zombie.
constexpr float kLimpPerDamage = 0.02f;
constexpr float kSlowestLimp = 0.45f;

/// How fast its legs still carry it, from its limp (ADR-0146).
[[nodiscard]] float Limping(const Zombie& zombie) {
    return 1.0f - ((1.0f - kSlowestLimp) * zombie.limp);
}

[[nodiscard]] bool Hunting(ZombieState state) {
    return state == ZombieState::Chasing || state == ZombieState::Attacking || state == ZombieState::Stalking;
}

/// ECS component on the player: the sounds of the fight, and the weapons held in view.
struct Arsenal {
    std::array<audio::ClipHandle, kWeaponKinds> fire;
    std::array<audio::ClipHandle, kWeaponKinds> reload;
    std::array<audio::ClipHandle, kWeaponKinds> reloadEmpty;
    audio::ClipHandle change;
    /// The player's voice (ADR-0192): hurt, one of these in turn at random, never the same twice; killed; out of
    /// breath, a loop that plays while the player is winded.
    std::vector<audio::ClipHandle> hurts;
    std::size_t lastHurt = 0;
    audio::ClipHandle die;
    audio::ClipHandle breath;
    audio::VoiceHandle breathing;
    audio::ClipHandle moan;
    std::array<audio::ClipHandle, 3> groans;
    std::array<ecs::Entity, kWeaponKinds> models;
    /// Emits the smoke of a hot barrel at the muzzle of the weapon in hand, as the camera's child.
    ecs::Entity barrelSmoke;
    /// Whether each weapon shows its action held open on an empty magazine (ADR-0177), by its "empty" clip.
    std::array<bool, kWeaponKinds> open{};
    std::minstd_rand random{std::random_device{}()};
};

float Random(std::minstd_rand& random, float low, float high) {
    return std::uniform_real_distribution<float>(low, high)(random);
}

float YawOf(const glm::vec3& direction) {
    return std::atan2(-direction.x, -direction.z);
}

glm::vec3 Flat(const glm::vec3& vector) {
    return {vector.x, 0.0f, vector.z};
}

/// Plays a clip on a model, if the model and the clip are there.
void Play(ecs::World& world, ecs::Entity model, std::string_view clip, animation::PlayOptions options) {
    animation::Animator* animator = world.TryGet<animation::Animator>(model);
    if (animator == nullptr) {
        return;
    }
    if (const std::optional<std::size_t> found = animator->Clips().Find(clip)) {
        animator->Play(clip, options);
    }
}

/// The length of a clip of a model, or 0 without it.
float ClipLength(ecs::World& world, ecs::Entity model, std::string_view clip) {
    const animation::Animator* animator = world.TryGet<animation::Animator>(model);
    if (animator == nullptr) {
        return 0.0f;
    }
    const std::optional<std::size_t> found = animator->Clips().Find(clip);
    return found.has_value() ? animator->Clips().clips[*found].duration : 0.0f;
}

/// "x:y:z|x:y:z", in legacy units from where the zombie stands.
std::vector<glm::vec3> ParsePatrol(std::string_view text, const glm::vec3& origin) {
    std::vector<glm::vec3> points;
    while (!text.empty()) {
        const std::size_t bar = text.find('|');
        const std::string_view point = text.substr(0, bar);
        glm::vec3 legacy{0.0f};
        const char* cursor = point.data();
        const char* const end = cursor + point.size();
        for (int axis = 0; axis < 3 && cursor < end; ++axis) {
            cursor = std::from_chars(cursor, end, legacy[axis]).ptr + 1; // Past the colon.
        }
        // Legacy space is left-handed: Z is mirrored.
        points.push_back(origin + glm::vec3(legacy.x, legacy.y, -legacy.z) * kLegacyUnit);
        text = bar == std::string_view::npos ? std::string_view{} : text.substr(bar + 1);
    }
    return points;
}

void HurtPlayer(scene::Scene& scene, ecs::Entity playerEntity, int damage, std::optional<glm::vec3> from) {
    ecs::World& world = scene.World();
    Player& player = world.Get<Player>(playerEntity);
    if (player.dead) {
        return;
    }
    // On the hard difficulty a blow takes more (ADR-0167).
    damage = BlowTaken(damage, player.hard);
    Arsenal* arsenal = world.TryGet<Arsenal>(playerEntity);
    // Armor takes half of each wound, for as long as it lasts.
    const int absorbed = std::min(player.armor, damage / 2);
    player.armor -= absorbed;
    player.health -= damage - absorbed;
    player.hurtTime = kHurtFlash;
    if (from) {
        player.hurtFrom = *from;
        player.hurtFromKnown = true;
        player.hurtMarker = kHurtMarker;
    }
    Kick(player, 0.9f, 0.4f, 0.35f);
    if (player.health > 0) {
        if (arsenal != nullptr && !arsenal->hurts.empty()) {
            // Never the same twice in a row (ADR-0192).
            std::size_t which = 0;
            if (arsenal->hurts.size() > 1) {
                which = std::uniform_int_distribution<std::size_t>(0, arsenal->hurts.size() - 2)(arsenal->random);
                which += which >= arsenal->lastHurt ? 1 : 0;
            }
            arsenal->lastHurt = which;
            scene.Sounds().Play(arsenal->hurts[which], {.volume = kHurtVolume});
        }
        return;
    }
    player.health = 0;
    player.dead = true;
    Kick(player, 1.0f, 0.8f, 0.9f);
    player.reloading = false;
    player.message = "message.dead";
    player.messageTime = kDeadMessageTime;
    if (arsenal != nullptr) {
        scene.Sounds().Stop(std::exchange(arsenal->breathing, {}));
        scene.Sounds().Play(arsenal->die, {.volume = kDieVolume});
    }
}

/// Wakes a zombie up and sends it to where the player is.
void Alert(Zombie& zombie, const glm::vec3& playerFeet) {
    if (zombie.state == ZombieState::Dying || zombie.state == ZombieState::Attacking) {
        return;
    }
    zombie.state = ZombieState::Chasing;
    zombie.lastSeen = playerFeet;
    zombie.memory = kZombieMemory;
    zombie.timer = kZombieSearch;
}

// Out of its sleep (ADR-0162): seen, and standing where it was told to wake.
void Rouse(scene::Scene& scene, ecs::Entity entity, Zombie& zombie) {
    ecs::World& world = scene.World();
    zombie.asleep = false;
    if (zombie.wakesAt.has_value() && !zombie.character.IsNull()) {
        scene.Physics().SetCharacterPosition(zombie.character, *zombie.wakesAt);
        zombie.feet = *zombie.wakesAt;
        zombie.previousFeet = zombie.feet;
    }
    if (scene::RayVisibility* visibility = world.TryGet<scene::RayVisibility>(entity)) {
        *visibility = {};
    }
}

// One that lay as dead gets up (ADR-0166): it does nothing else for as long as its clip takes, then comes for the
// player.
void Rise(scene::Scene& scene, Zombie& zombie, const glm::vec3& playerFeet) {
    ecs::World& world = scene.World();
    if (!zombie.lying) {
        return;
    }
    zombie.lying = false;
    float seconds = 1.5f;
    if (const auto* animator = world.TryGet<animation::Animator>(zombie.model)) {
        if (const std::optional<std::size_t> clip = animator->Clips().Find("get_up")) {
            seconds = animator->Clips().clips[*clip].duration;
        }
    }
    zombie.stagger = std::max(zombie.stagger, seconds);
    Play(world, zombie.model, "get_up", {.loop = false, .fade = 0.0f, .restart = true});
    Alert(zombie, playerFeet);
    DAI_LOG_INFO("sandbox", "One that lay at {:.1f} {:.1f} {:.1f} gets up", zombie.feet.x, zombie.feet.y,
                 zombie.feet.z);
}

// No longer a walker: it does not block the way or the shots, and it thinks no more.
void StopZombie(scene::Scene& scene, Zombie& zombie) {
    zombie.state = ZombieState::Dying;
    zombie.health = 0;
    if (!zombie.character.IsNull()) {
        scene.Physics().RemoveCharacter(zombie.character);
    }
    zombie.character = {};
    zombie.body = {};
    zombie.previousFeet = zombie.feet;
}

// Blood particles where a sac bursts, and where a shot finds one.
constexpr std::uint32_t kSacSpurt = 70;
constexpr std::uint32_t kSacHit = 12;

// What a dead one drops (ADR-0165) lies where it died.
void PlaceDrop(scene::Scene& scene, const Zombie& zombie) {
    if (zombie.drops.empty()) {
        return;
    }
    ecs::World& world = scene.World();
    // The level's entity of that name, if it is still there: taken, it is gone.
    ecs::Entity dropped;
    world.Each<scene::NodeName>([&](ecs::Entity entity, const scene::NodeName& node) {
        if (dropped.IsNull() && node.value == zombie.drops) {
            dropped = entity;
        }
    });
    if (auto* transform = dropped.IsNull() ? nullptr : world.TryGet<ecs::LocalTransform>(dropped)) {
        transform->translation = zombie.feet + (math::kUp * zombie.dropsLift);
    }
}

// The weak points of a body, where they are now, each facing the way its node's +Y looks (the character's script
// turns it out of the body); one that has burst has no radius, and no shot finds it.
std::vector<WeakPoint> WeakPointsOf(ecs::World& world, const Zombie& zombie) {
    std::vector<WeakPoint> points;
    points.reserve(zombie.weak.size());
    for (const Zombie::Weak& weak : zombie.weak) {
        const auto* placed = world.IsAlive(weak.marker) ? world.TryGet<ecs::WorldTransform>(weak.marker) : nullptr;
        if (placed == nullptr || weak.burst) {
            points.emplace_back();
            continue;
        }
        WeakPoint point{.middle = glm::vec3(placed->matrix[3]), .radius = zombie.breed->weakRadius};
        if (const glm::vec3 out = glm::vec3(placed->matrix[1]); weak.faces && glm::length(out) > 1e-4f) {
            point.out = glm::normalize(out);
        }
        points.push_back(point);
    }
    return points;
}

// A weak point bursts (ADR-0165): its meshes go, and what it held spurts out, away from the body.
void Burst(scene::Scene& scene, Zombie& zombie, std::size_t index, const ParticleEffects* effects) {
    ecs::World& world = scene.World();
    Zombie::Weak& weak = zombie.weak[index];
    if (weak.burst) {
        return;
    }
    weak.burst = true;
    DAI_LOG_INFO("sandbox", "Weak point {} bursts, after {:.0f} of damage", index, weak.taken);
    for (const ecs::Entity mesh : weak.meshes) {
        if (world.IsAlive(mesh)) {
            world.Remove<scene::SkinnedMeshRenderer>(mesh);
        }
    }
    weak.meshes.clear();
    const auto* placed = world.IsAlive(weak.marker) ? world.TryGet<ecs::WorldTransform>(weak.marker) : nullptr;
    if (effects != nullptr && placed != nullptr) {
        const glm::vec3 at = placed->matrix[3];
        const glm::vec3 out = glm::vec3(at.x - zombie.feet.x, 0.0f, at.z - zombie.feet.z);
        scene.SpawnParticles(effects->blood, at, glm::length(out) > 0.01f ? glm::normalize(out) : math::kUp, kSacSpurt);
    }
}

// More blood (ADR-0185). A hit: the mist it raises, the drops thrown back out of the wound, and those thrown on out
// of the body's far side. A wound bleeds for so many seconds, a drop falling so often. A body that fell lies in a
// pool, which starts so long after its death and spreads to so many meters over so many seconds.
constexpr std::uint32_t kHitMist = 36;
constexpr std::uint32_t kHitDrops = 8;
constexpr std::uint32_t kExitDrops = 12;
constexpr float kBleedTime = 6.0f;
constexpr float kBleedEvery = 0.4f;
constexpr float kPoolAfter = 2.5f;
constexpr float kPoolSize = 1.15f;
constexpr float kPoolSpreads = 12.0f;

// The body falls as a ragdoll, going on as it went (ADR-0131), heard as it hits what it falls on; or, for a model
// without one, plays its die clip where it stands. Its weak points burst, what it carried lies where it fell, and
// its death's sequence plays (ADR-0165).
void Kill(scene::Scene& scene, Zombie& zombie, Arsenal* arsenal) {
    const glm::vec3 velocity =
        zombie.character.IsNull() ? glm::vec3(0.0f) : scene.Physics().CharacterVelocity(zombie.character);
    StopZombie(scene, zombie);
    const ParticleEffects* effects = nullptr;
    scene.World().Each<ParticleEffects>([&effects](ecs::Entity, const ParticleEffects& found) { effects = &found; });
    for (std::size_t index = 0; index < zombie.weak.size(); ++index) {
        Burst(scene, zombie, index, effects);
    }
    PlaceDrop(scene, zombie);
    // What bled goes on bleeding as it falls, and it will lie in a pool (ADR-0185).
    if (scene.World().IsAlive(zombie.bleedBone)) {
        zombie.bleed = std::max(zombie.bleed, kPoolAfter + 1.5f);
        zombie.pool = kPoolAfter;
    }
    if (!zombie.drops.empty() || !zombie.dies.empty()) {
        DAI_LOG_INFO("sandbox", "A creature dies at {:.2f} {:.2f} {:.2f}: it drops '{}' and plays '{}'", zombie.feet.x,
                     zombie.feet.y, zombie.feet.z, zombie.drops, zombie.dies);
    }
    if (!zombie.dies.empty()) {
        if (const core::Result<void> played = scene.PlaySequenceFile(zombie.dies); !played) {
            DAI_LOG_WARNING("sandbox", "A death's sequence: {}", core::Format(played.error()));
        }
    }
    core::Result<void> fell = zombie.ragdoll.empty()
                                  ? core::Result<void>(core::MakeError(core::ErrorCode::NotFound, "sandbox", ""))
                                  : scene.StartRagdoll(zombie.model, zombie.ragdoll, velocity);
    if (!fell) {
        if (!zombie.ragdoll.empty()) {
            DAI_LOG_WARNING("sandbox", "A zombie cannot fall: {}", core::Format(fell.error()));
        }
        Play(scene.World(), zombie.model, "die", {.loop = false, .fade = 0.1f, .restart = true});
    }
    if (arsenal != nullptr) {
        scene.ShowCaption({.text = "caption.zombie_fall", .seconds = 2.0f, .position = zombie.feet, .reach = 20.0f});
    }
}

// The bodies of a zombie's ragdoll while it falls; none once it lies still.
std::span<const physics::BodyId> CorpseParts(scene::Scene& scene, const Zombie& zombie) {
    const scene::Ragdoll* ragdoll = scene.World().TryGet<scene::Ragdoll>(zombie.model);
    return ragdoll != nullptr ? scene.Physics().RagdollParts(ragdoll->handle) : std::span<const physics::BodyId>();
}

// A shot that killed throws the part of the body it hits.
void ThrowCorpse(scene::Scene& scene, const Zombie& zombie, const physics::RayHit& hit, const glm::vec3& impulse) {
    physics::PhysicsWorld& physics = scene.Physics();
    physics::BodyId nearest;
    float closest = 0.0f;
    for (const physics::BodyId part : CorpseParts(scene, zombie)) {
        const float distance = glm::distance(physics.BodyPosition(part), hit.position);
        if (!nearest.IsValid() || distance < closest) {
            nearest = part;
            closest = distance;
        }
    }
    if (nearest.IsValid()) {
        physics.AddImpulseAt(nearest, impulse, hit.position);
    }
}

// What a shot throws out where it lands: an effect and how many of its particles.
struct Impact {
    renderer::ParticleEffectHandle effect;
    int count = 0;
};

// What a shot leaves (ADR-0060): a hole where it lands, and, through a zombie, blood on what is behind it.
void LeaveMark(scene::Scene& scene, physics::PhysicsWorld& physics, const ParticleEffects& effects,
               const physics::RayHit& hit, bool flesh, std::string_view surface, const glm::vec3& direction) {
    // A shot into a puddle rings its water (ADR-0061).
    scene.AddRipple(hit.position, 2.0f);
    if (!flesh) {
        // A hole would stay where a loose object was hit, in the air, once it moves: no hole on one.
        if (physics.IsDynamic(hit.body)) {
            return;
        }
        const bool metal = surface == "metal";
        const rhi::TextureHandle albedo = metal ? effects.holeMetal : effects.hole;
        scene.SpawnDecal({.position = hit.position,
                          .normal = hit.normal,
                          .size = metal ? 0.12f : 0.2f,
                          .depth = 0.06f,
                          .albedo = albedo,
                          .normalMap = metal ? rhi::TextureHandle{} : effects.holeNormal,
                          .roughness = metal ? 0.35f : 0.9f,
                          .metallic = metal ? 0.8f : 0.0f,
                          .lifetime = 120.0f,
                          .fade = 10.0f});
        return;
    }
    // Through the zombie, onto the wall or the floor within reach: drawn out along the shot's way where it meets
    // the surface at a slant, a round splash where it meets it square.
    const glm::vec3 through = hit.position + direction * 0.4f;
    const std::optional<physics::RayHit> behind = physics.CastRay(through, direction, 2.5f, hit.body);
    if (behind.has_value()) {
        const bool square = std::abs(glm::dot(behind->normal, direction)) > 0.8f;
        const float size = 0.7f + 0.5f * std::abs(std::sin(behind->position.x * 13.0f + behind->position.z * 7.0f));
        // What is thrown at a slant starts where the shot meets the surface and goes on from there: the image's
        // near edge is there, not its middle.
        glm::vec3 at = behind->position;
        if (!square) {
            at += glm::normalize(direction - (behind->normal * glm::dot(direction, behind->normal))) * (size * 0.3f);
        }
        scene.SpawnDecal({.position = at,
                          .normal = behind->normal,
                          .along = direction,
                          .size = size,
                          .depth = 0.3f,
                          .albedo = square || effects.bloodSpray.IsNull() ? effects.bloodSplatter : effects.bloodSpray,
                          // Wet on a floor, where it lies. Soaked into a wall and dull: a wall is looked at square,
                          // and a lamp held at the eye turns a smooth dark stain there white.
                          .roughness = behind->normal.y > 0.7f ? 0.25f : 0.9f,
                          .lifetime = 180.0f,
                          .fade = 15.0f});
    }
    // And out of its far side (ADR-0185): drops that fly on, fall, and stain where they land. Not into a wall the
    // body stands against.
    if (!behind.has_value() || behind->distance > 0.3f) {
        const float clear = behind.has_value() ? std::min(behind->distance * 0.5f, 0.2f) : 0.2f;
        scene.SpawnParticles(effects.bloodDrops, through + (direction * clear), direction, kExitDrops);
    }
}

// The effects of a shot's impact on a surface (ADR-0053): blood from flesh, sparks from metal, dust and
// chips from stone, dust and splinters from wood, shards from glass, and dust from what has no surface.
std::vector<Impact> ImpactsOf(const ParticleEffects& effects, std::string_view surface) {
    if (surface == "flesh") {
        return {{effects.blood, static_cast<int>(kHitMist)}, {effects.bloodDrops, static_cast<int>(kHitDrops)}};
    }
    if (surface == "metal") {
        return {{effects.sparks, 12}};
    }
    if (surface == "concrete" || surface == "stone") {
        return {{effects.impactDust, 1}, {effects.impactChips, 6}};
    }
    if (surface == "wood") {
        return {{effects.impactDust, 1}, {effects.impactSplinters, 6}};
    }
    if (surface == "glass") {
        return {{effects.impactGlass, 8}};
    }
    return {{effects.impactDust, 1}};
}

// How a weapon is turned in the hand, at rest.
glm::quat HeldRotation(const WeaponSpec& spec) {
    return glm::angleAxis(glm::radians(spec.yaw), math::kUp);
}

// Where a point of a weapon's model is, from the eye: as the weapon is held this frame, at the hip or raised
// (ADR-0177), or at rest without its model.
glm::vec3 HeldPoint(const ecs::World& world, const Arsenal* arsenal, WeaponKind kind, const glm::vec3& point) {
    const WeaponSpec& spec = kWeapons[static_cast<std::size_t>(kind)];
    if (arsenal != nullptr) {
        if (const auto* held = world.TryGet<ecs::LocalTransform>(arsenal->models[static_cast<std::size_t>(kind)])) {
            return held->translation + held->rotation * (point * spec.scale);
        }
    }
    return spec.offset + HeldRotation(spec) * (point * spec.scale);
}

// The way casings go: out of the weapon's right side, up and a little back.
constexpr glm::vec3 kEjectDirection{0.8f, 0.55f, 0.25f};

/// Whether a model has a clip.
bool HasClip(const ecs::World& world, ecs::Entity model, std::string_view clip) {
    const animation::Animator* animator = world.TryGet<animation::Animator>(model);
    return animator != nullptr && animator->Clips().Find(clip).has_value();
}

// How long a shot lights the room, in seconds.
constexpr float kMuzzleFlashTime = 0.06f;

// Where a shot fired from `from` lands: loose objects hit are pushed where it lands, so that they spin (ADR-0127),
// more by the heavier round; and what the surface each pellet hits throws out: blood from a zombie, sparks from
// metal, chips from stone, splinters from wood, glass. The player's shots and the sequences' (ADR-0129).
void LandShot(scene::Scene& scene, ecs::Entity playerEntity, const WeaponSpec& spec, const glm::vec3& from,
              const glm::vec3& aim, const std::vector<physics::RayHit>& hits) {
    ecs::World& world = scene.World();
    physics::PhysicsWorld& physics = scene.Physics();
    for (const physics::RayHit& hit : hits) {
        if (physics.IsDynamic(hit.body)) {
            const glm::vec3 along = glm::normalize(hit.position - from);
            physics.AddImpulseAt(hit.body,
                                 along * (kShotPushPerDamage * static_cast<float>(spec.damage) /
                                          static_cast<float>(std::max(spec.pellets, 1))),
                                 hit.position);
        }
    }
    const ParticleEffects* effects = world.TryGet<ParticleEffects>(playerEntity);
    if (effects == nullptr) {
        return;
    }
    // Living zombies, and the parts of those still falling, bleed (ADR-0131).
    std::vector<physics::BodyId> zombieBodies;
    world.Each<Zombie>([&](ecs::Entity, const Zombie& zombie) {
        zombieBodies.push_back(zombie.body);
        for (const physics::BodyId part : CorpseParts(scene, zombie)) {
            zombieBodies.push_back(part);
        }
    });
    const BodySurfaces* surfaces = world.TryGet<BodySurfaces>(playerEntity);
    bool heard = false;
    for (const physics::RayHit& hit : hits) {
        const bool flesh = std::ranges::find(zombieBodies, hit.body) != zombieBodies.end();
        const std::string_view surface = surfaces != nullptr ? surfaces->Of(hit.body) : std::string_view{};
        for (const Impact& impact : ImpactsOf(*effects, flesh ? "flesh" : surface)) {
            scene.SpawnParticles(impact.effect, hit.position, hit.normal, static_cast<std::uint32_t>(impact.count));
        }
        LeaveMark(scene, physics, *effects, hit, flesh, surface, aim);
        // One impact heard per shot, however many pellets land.
        if (!std::exchange(heard, true)) {
            PlayImpact(scene, playerEntity, flesh ? "flesh" : surface, hit.position);
        }
    }
}

struct Wounds {
    bool hit = false;
    int kills = 0;
};

// Where shots land on bodies (ADR-0146).
constexpr int kMostWounds = 10;
constexpr float kWoundSize = 0.16f;
constexpr float kWoundDepth = 0.14f;

struct Strike {
    BodyZone zone = BodyZone::Torso;
    ecs::Entity bone;
};

/// The part of the body a bone entity of a zombie's model belongs to, by the bone's name.
std::optional<BodyPart> PartOfBoneEntity(ecs::World& world, const Zombie& zombie, ecs::Entity bone) {
    const auto* animator = world.TryGet<animation::Animator>(zombie.model);
    if (animator == nullptr) {
        return std::nullopt;
    }
    const auto& targets = animator->Targets();
    const auto found = std::ranges::find(targets, bone);
    if (found == targets.end()) {
        return std::nullopt;
    }
    return PartOfBone(animator->Clips().names[static_cast<std::size_t>(found - targets.begin())]);
}

/// What a point on a zombie struck: its nearest bone, among those its clips move, in the pose last drawn.
// The nodes of a model that its clips move: its bones.
std::vector<std::uint32_t> AnimatedBones(const animation::ClipSet& clips) {
    std::vector<std::uint32_t> bones;
    for (const animation::Clip& clip : clips.clips) {
        for (const std::uint32_t target : clip.targets) {
            if (std::ranges::find(bones, target) == bones.end()) {
                bones.push_back(target);
            }
        }
    }
    return bones;
}

// Where one that lies on the floor (ADR-0166) can be shot: its capsule stands over it, and a shot at the body on
// the floor would pass it by. Each of its bones, as a point a shot finds from every side.
constexpr float kLyingRadius = 0.2f;

std::vector<WeakPoint> LyingPoints(ecs::World& world, const Zombie& zombie) {
    std::vector<WeakPoint> points;
    const auto* animator = world.TryGet<animation::Animator>(zombie.model);
    const auto* placed = world.TryGet<ecs::WorldTransform>(zombie.model);
    if (animator == nullptr || placed == nullptr || animator->ModelPose().empty()) {
        return points;
    }
    for (const std::uint32_t bone : AnimatedBones(animator->Clips())) {
        points.push_back(
            {.middle = glm::vec3(placed->matrix * animator->ModelPose()[bone][3]), .radius = kLyingRadius});
    }
    return points;
}

Strike StrikeOf(ecs::World& world, const Zombie& zombie, const glm::vec3& point) {
    const auto* animator = world.TryGet<animation::Animator>(zombie.model);
    const auto* placed = world.TryGet<ecs::WorldTransform>(zombie.model);
    if (animator == nullptr || placed == nullptr || animator->ModelPose().empty()) {
        return {};
    }
    const animation::ClipSet& clips = animator->Clips();
    const std::vector<std::uint32_t> bones = AnimatedBones(clips);
    std::vector<glm::vec3> joints;
    joints.reserve(bones.size());
    for (const std::uint32_t bone : bones) {
        joints.emplace_back(placed->matrix * animator->ModelPose()[bone][3]);
    }
    const std::int64_t nearest = NearestJoint(joints, point);
    if (nearest < 0) {
        return {};
    }
    const std::uint32_t node = bones[static_cast<std::size_t>(nearest)];
    return {.zone = ZoneOfBone(clips.names[node]), .bone = animator->Targets()[node]};
}

/// A part taken off a body (ADR-0147): a copy of the model showing only that part, posed as the body was, carried by
/// a falling box.
struct SeveredPiece {
    physics::BodyId body;
    /// Where the copy's root stands in the box's frame.
    glm::mat4 offset{1.0f};
    std::uint64_t order = 0;
};

constexpr std::size_t kMostPieces = 24;
constexpr float kPieceThrow = 4.0f;      // Meters a second, along the shot.
constexpr float kPieceLift = 1.5f;       // Meters a second, up.
constexpr std::uint32_t kGoreSpurt = 60; // Blood particles where a part comes off, and the drops thrown from it.
constexpr std::uint32_t kGoreDrops = 18;

/// The mesh entities of a model instance that show a part: the nodes named "<mesh>.<part>", and what holds their
/// other primitives under them.
std::vector<ecs::Entity> PartEntities(ecs::World& world, ecs::Entity root, std::string_view part) {
    std::vector<ecs::Entity> nodes;
    const std::string suffix = "." + std::string(part);
    world.Each<scene::NodeName>([&](ecs::Entity entity, const scene::NodeName& name) {
        if (name.value.ends_with(suffix) && world.IsDescendantOf(entity, root)) {
            nodes.push_back(entity);
        }
    });
    std::vector<ecs::Entity> shown;
    world.Each<scene::SkinnedMeshRenderer>([&](ecs::Entity entity, const scene::SkinnedMeshRenderer&) {
        if (std::ranges::any_of(
                nodes, [&](ecs::Entity node) { return entity == node || world.IsDescendantOf(entity, node); })) {
            shown.push_back(entity);
        }
    });
    return shown;
}

/// Matrix to the transform of an entity without a parent; no shear.
ecs::LocalTransform TransformOf(const glm::mat4& matrix) {
    ecs::LocalTransform transform;
    const glm::vec3 scale{glm::length(glm::vec3(matrix[0])), glm::length(glm::vec3(matrix[1])),
                          glm::length(glm::vec3(matrix[2]))};
    transform.translation = glm::vec3(matrix[3]);
    transform.rotation = glm::normalize(glm::quat_cast(
        glm::mat3(glm::vec3(matrix[0]) / scale.x, glm::vec3(matrix[1]) / scale.y, glm::vec3(matrix[2]) / scale.z)));
    transform.scale = scale;
    return transform;
}

/// Takes a part, and what hangs from it, off a zombie whose model is cut into parts (ADR-0147): hidden on the body,
/// thrown as a piece along the shot, with a spurt of blood. False when the model has no such part (the hazmat
/// zombie is not cut).
bool Sever(scene::Scene& scene, Zombie& zombie, BodyPart part, const physics::RayHit& hit, const glm::vec3& along,
           const ParticleEffects* effects) {
    ecs::World& world = scene.World();
    const auto* placed = world.TryGet<ecs::WorldTransform>(zombie.model);
    const auto* animator = world.TryGet<animation::Animator>(zombie.model);
    const scene::Model* model = nullptr;
    world.Each<scene::ModelInstance>([&](ecs::Entity, const scene::ModelInstance& instance) {
        if (instance.root == zombie.model) {
            model = instance.model;
        }
    });
    if (placed == nullptr || animator == nullptr || model == nullptr) {
        return false;
    }
    std::vector<BodyPart> parts;
    for (const BodyPart below : PartsFrom(part)) {
        if (!zombie.severed[static_cast<std::size_t>(below)]) {
            parts.push_back(below);
        }
    }
    std::vector<ecs::Entity> hidden;
    for (const BodyPart below : parts) {
        const std::vector<ecs::Entity> shown = PartEntities(world, zombie.model, PartName(below));
        hidden.insert(hidden.end(), shown.begin(), shown.end());
    }
    if (hidden.empty()) {
        return false;
    }
    for (const BodyPart below : parts) {
        zombie.severed[static_cast<std::size_t>(below)] = true;
    }
    for (const ecs::Entity entity : hidden) {
        world.Remove<scene::SkinnedMeshRenderer>(entity);
    }

    // The piece: the same model, posed as the body is, showing only what came off.
    core::Result<ecs::Entity> copy = scene::Instantiate(world, *model);
    if (copy) {
        const ecs::Entity root = *copy;
        if (auto* pieceAnimator = world.TryGet<animation::Animator>(root)) {
            const std::vector<ecs::Entity> targets = pieceAnimator->Targets();
            const std::vector<ecs::Entity>& source = animator->Targets();
            for (std::size_t node = 0; node < targets.size() && node < source.size(); ++node) {
                const auto* from = world.TryGet<ecs::LocalTransform>(source[node]);
                auto* to = world.TryGet<ecs::LocalTransform>(targets[node]);
                if (from != nullptr && to != nullptr) {
                    *to = *from;
                }
            }
            world.Remove<animation::Animator>(root);
        }
        std::vector<ecs::Entity> kept;
        for (const BodyPart below : parts) {
            const std::vector<ecs::Entity> shown = PartEntities(world, root, PartName(below));
            kept.insert(kept.end(), shown.begin(), shown.end());
        }
        std::vector<ecs::Entity> drop;
        world.Each<scene::SkinnedMeshRenderer>([&](ecs::Entity entity, const scene::SkinnedMeshRenderer&) {
            if (world.IsDescendantOf(entity, root) && std::ranges::find(kept, entity) == kept.end()) {
                drop.push_back(entity);
            }
        });
        for (const ecs::Entity entity : drop) {
            world.Remove<scene::SkinnedMeshRenderer>(entity);
        }
        world.Get<ecs::LocalTransform>(root) = TransformOf(placed->matrix);
        // A box where the shot struck, the piece's root kept where it is in the box's frame.
        const bool head = part == BodyPart::Head;
        const glm::vec3 half = head ? glm::vec3(0.1f, 0.12f, 0.1f) : glm::vec3(0.07f, 0.16f, 0.07f);
        physics::PhysicsWorld& physics = scene.Physics();
        if (core::Result<physics::BodyId> body =
                physics.AddDynamicBox(half, head ? 5.0f : 3.0f, math::Transform{.translation = hit.position})) {
            physics.SetBodyVelocity(*body, (along * kPieceThrow) + (math::kUp * kPieceLift),
                                    glm::cross(math::kUp, along) * 6.0f);
            static std::uint64_t order = 0;
            world.Add<SeveredPiece>(
                root,
                SeveredPiece{.body = *body,
                             .offset = glm::inverse(glm::translate(glm::mat4(1.0f), hit.position)) * placed->matrix,
                             .order = ++order});
        }
        // The oldest pieces go, beyond the most kept.
        std::vector<std::pair<std::uint64_t, ecs::Entity>> pieces;
        world.Each<SeveredPiece>(
            [&pieces](ecs::Entity entity, const SeveredPiece& piece) { pieces.emplace_back(piece.order, entity); });
        std::ranges::sort(pieces, {}, &std::pair<std::uint64_t, ecs::Entity>::first);
        for (std::size_t index = 0; index + kMostPieces < pieces.size(); ++index) {
            physics.RemoveBody(world.Get<SeveredPiece>(pieces[index].second).body);
            world.Destroy(pieces[index].second);
        }
    }
    if (effects != nullptr) {
        scene.SpawnParticles(effects->blood, hit.position, math::kUp, kGoreSpurt);
        scene.SpawnParticles(effects->bloodDrops, hit.position + (math::kUp * 0.1f), math::kUp, kGoreDrops);
    }
    DAI_LOG_INFO("sandbox", "A zombie lost its {} ({} meshes)", PartName(part), hidden.size());
    return true;
}

/// A wound where a shot went in: blood on the body, under the bone it struck, so that it moves with it, and falls
/// with it (ADR-0146).
void AddWound(ecs::World& world, Zombie& zombie, const Strike& strike, const physics::RayHit& hit,
              rhi::TextureHandle blood) {
    const auto* bone = world.IsAlive(strike.bone) ? world.TryGet<ecs::WorldTransform>(strike.bone) : nullptr;
    if (bone == nullptr || blood.IsNull() || zombie.wounds >= kMostWounds) {
        return;
    }
    ++zombie.wounds;
    // The decal's box looks into the body along the wound, its -Z the way the shot came.
    const glm::vec3 into = -hit.normal;
    const glm::quat facing = glm::quatLookAtRH(into, std::abs(into.y) > 0.95f ? math::kForward : math::kUp);
    const glm::mat4 placed = glm::translate(glm::mat4(1.0f), hit.position) * glm::mat4_cast(facing) *
                             glm::scale(glm::mat4(1.0f), glm::vec3(kWoundSize, kWoundSize, kWoundDepth));
    const glm::mat4 local = glm::inverse(bone->matrix) * placed;
    // A bone's transform has no shear: translation, then each axis's length and direction.
    const glm::vec3 scale{glm::length(glm::vec3(local[0])), glm::length(glm::vec3(local[1])),
                          glm::length(glm::vec3(local[2]))};
    if (scale.x <= 1e-6f || scale.y <= 1e-6f || scale.z <= 1e-6f) {
        return;
    }
    const ecs::Entity wound = world.Create();
    ecs::LocalTransform transform;
    transform.translation = glm::vec3(local[3]);
    transform.rotation = glm::normalize(glm::quat_cast(
        glm::mat3(glm::vec3(local[0]) / scale.x, glm::vec3(local[1]) / scale.y, glm::vec3(local[2]) / scale.z)));
    transform.scale = scale;
    world.Add<ecs::LocalTransform>(wound, transform);
    world.Add<ecs::WorldTransform>(wound, ecs::WorldTransform{placed});
    if (!world.SetParent(wound, strike.bone)) {
        world.Destroy(wound);
        return;
    }
    world.Add<scene::Decal>(
        wound,
        scene::Decal{.color = glm::vec3(0.55f, 0.08f, 0.06f), .opacity = 0.95f, .roughness = 0.25f, .angleFade = 0.1f});
    world.Add<scene::DecalTextures>(wound, scene::DecalTextures{.albedo = blood});
}

/// A wound bleeds (ADR-0185): from where the shot went in, in the bone it struck, so that the blood falls from the
/// body wherever it goes, for kBleedTime from the last wound.
void StartBleeding(ecs::World& world, Zombie& zombie, ecs::Entity bone, const glm::vec3& at) {
    const auto* placed = world.IsAlive(bone) ? world.TryGet<ecs::WorldTransform>(bone) : nullptr;
    if (placed == nullptr) {
        return;
    }
    zombie.bleedBone = bone;
    zombie.bleedAt = glm::vec3(glm::inverse(placed->matrix) * glm::vec4(at, 1.0f));
    zombie.bleed = kBleedTime;
    zombie.bleedDrop = std::min(zombie.bleedDrop, 0.15f);
}

/// The floor under a wound of a body that fell. Not the body: while it still falls, a ray down meets its own parts
/// first.
std::optional<physics::RayHit> FloorUnder(scene::Scene& scene, const Zombie& zombie, const glm::vec3& wound) {
    const std::span<const physics::BodyId> parts = CorpseParts(scene, zombie);
    glm::vec3 from = wound + (math::kUp * 0.2f);
    float reach = 2.0f;
    physics::BodyId ignore = zombie.body;
    for (int tries = 0; tries < 8 && reach > 0.0f; ++tries) {
        const std::optional<physics::RayHit> hit = scene.Physics().CastRay(from, -math::kUp, reach, ignore);
        if (!hit.has_value() || std::ranges::find(parts, hit->body) == parts.end()) {
            return hit;
        }
        from = hit->position;
        reach -= hit->distance;
        ignore = hit->body;
    }
    return std::nullopt;
}

/// What a wound lets fall this step, and, under a body that fell, the pool it comes to lie in.
void Bleed(scene::Scene& scene, Zombie& zombie, const ParticleEffects& effects, float step) {
    if (zombie.bleed <= 0.0f && zombie.pool < 0.0f) {
        return;
    }
    ecs::World& world = scene.World();
    const auto* bone = world.IsAlive(zombie.bleedBone) ? world.TryGet<ecs::WorldTransform>(zombie.bleedBone) : nullptr;
    if (bone == nullptr) {
        zombie.bleed = 0.0f;
        zombie.pool = -1.0f;
        return;
    }
    const glm::vec3 wound = glm::vec3(bone->matrix * glm::vec4(zombie.bleedAt, 1.0f));
    if (zombie.bleed > 0.0f) {
        zombie.bleed -= step;
        zombie.bleedDrop -= step;
        if (zombie.bleedDrop <= 0.0f) {
            zombie.bleedDrop = kBleedEvery;
            scene.SpawnParticles(effects.bloodDrip, wound, -math::kUp, 2);
        }
    }
    if (zombie.pool >= 0.0f) {
        zombie.pool -= step;
        if (zombie.pool < 0.0f) {
            // On the floor under the wound, as the body lies now, and on what of the body lies in it.
            const std::optional<physics::RayHit> floor = FloorUnder(scene, zombie, wound);
            if (floor.has_value() && !effects.bloodPool.IsNull()) {
                scene.SpawnDecal({.position = floor->position,
                                  .normal = math::kUp,
                                  .size = kPoolSize * zombie.breed->height / 1.6f,
                                  .depth = 0.3f,
                                  .albedo = effects.bloodPool,
                                  .roughness = 0.12f,
                                  .lifetime = 420.0f,
                                  .fade = 30.0f,
                                  .grow = kPoolSpreads,
                                  .from = 0.12f});
            }
        }
    }
}

// It becomes what its health makes it (ADR-0165): for each change the weak point hurt most bursts, and it staggers,
// roaring, out of whatever it was doing.
void Turn(scene::Scene& scene, Zombie& zombie, Arsenal* arsenal, const ParticleEffects* effects) {
    const Breed& now = BreedAt(*zombie.breed, zombie.health);
    for (const Breed* breed = zombie.breed; breed != nullptr && breed != &now; breed = breed->turnsInto) {
        std::optional<std::size_t> worst;
        for (std::size_t index = 0; index < zombie.weak.size(); ++index) {
            if (!zombie.weak[index].burst &&
                (!worst.has_value() || zombie.weak[index].taken > zombie.weak[*worst].taken)) {
                worst = index;
            }
        }
        if (worst.has_value()) {
            Burst(scene, zombie, *worst, effects);
        }
        zombie.stagger = std::max(zombie.stagger, breed->turning);
    }
    zombie.breed = &now;
    if (zombie.state == ZombieState::Attacking) {
        zombie.state = ZombieState::Chasing;
        zombie.leaping = false;
    }
    Play(scene.World(), zombie.model, "hit_head", {.loop = false, .speed = 0.45f, .fade = 0.1f, .restart = true});
    if (arsenal != nullptr) {
        scene.Sounds().Play(arsenal->moan, {.position = zombie.feet,
                                            .volume = kZombieVoiceVolume,
                                            .minDistance = 4.0f,
                                            .maxDistance = 40.0f,
                                            .pitch = now.voicePitch * 0.85f});
        scene.ShowCaption({.text = std::string(now.cry), .seconds = 3.0f, .position = zombie.feet, .reach = 40.0f});
    }
    DAI_LOG_INFO("sandbox", "A creature turns at {} of health", zombie.health);
}

// What a shot fired from `from` does to the zombies it hits: wounds stagger them and bring them to where the
// shooter stands; a killing shot throws the body (ADR-0131). The player's shots and the sequences' (ADR-0129).
Wounds WoundZombies(scene::Scene& scene, const WeaponSpec& spec, const glm::vec3& from,
                    const std::vector<physics::RayHit>& hits, const glm::vec3& shooter, Arsenal* arsenal) {
    Wounds wounds;
    ecs::World& world = scene.World();
    // The blood of wounds is the effects' (ADR-0146), which the player holds.
    const ParticleEffects* effects = nullptr;
    world.Each<ParticleEffects>([&effects](ecs::Entity, const ParticleEffects& found) { effects = &found; });
    world.Each<Zombie>([&](ecs::Entity /*entity*/, Zombie& zombie) {
        // What still sleeps (ADR-0162) is nowhere: no shot finds it where it waits.
        if (zombie.state == ZombieState::Dying || zombie.asleep) {
            return;
        }
        // Each hit by where it landed (ADR-0146): the head takes three times, the limbs less, and the legs limp.
        // A hide lets less through, but for a shot that finds a weak point (ADR-0165).
        const Breed& breed = *zombie.breed;
        const std::vector<WeakPoint> weak = WeakPointsOf(world, zombie);
        // One that lies on the floor (ADR-0166) is shot where its body is, not where its capsule stands.
        const std::vector<WeakPoint> lying = zombie.lying ? LyingPoints(world, zombie) : std::vector<WeakPoint>{};
        float damage = 0.0f;
        float flinch = 0.0f;
        for (const physics::RayHit& struck : hits) {
            const glm::vec3 toward = struck.position - from;
            const float reach = glm::length(toward);
            if (reach < 1e-4f) {
                continue;
            }
            const glm::vec3 along = toward / reach;
            const std::optional<std::size_t> found = WeakPointShot(weak, from, along);
            // A shot that passes the body by still finds a weak point that stands out of it (a sac on a shoulder,
            // on a chest bent forward), if it is before what the shot struck: it lands in that weak point.
            physics::RayHit hit = struck;
            if (zombie.lying) {
                const std::optional<std::size_t> bone = WeakPointShot(lying, from, along);
                if (!bone.has_value() || glm::dot(lying[*bone].middle - from, along) > reach + kLyingRadius) {
                    continue;
                }
                hit = {.position = lying[*bone].middle,
                       .normal = -along,
                       .distance = glm::dot(lying[*bone].middle - from, along),
                       .body = zombie.body};
            } else if (struck.body != zombie.body) {
                if (!found.has_value() || glm::dot(weak[*found].middle - from, along) > reach) {
                    continue;
                }
                hit = {.position = weak[*found].middle,
                       .normal = -along,
                       .distance = glm::dot(weak[*found].middle - from, along),
                       .body = zombie.body};
            }
            const Strike strike = StrikeOf(world, zombie, hit.position);
            float dealt = static_cast<float>(spec.damage) * ZoneDamage(strike.zone) * breed.hide;
            if (found.has_value()) {
                dealt = static_cast<float>(spec.damage) * breed.weakDamage;
                zombie.weak[*found].taken += dealt;
                if (effects != nullptr) {
                    scene.SpawnParticles(effects->blood, weak[*found].middle, -along, kSacHit);
                }
            }
            damage += dealt;
            flinch = std::max(flinch, ZoneFlinch(strike.zone));
            if (strike.zone == BodyZone::Leg) {
                zombie.limp = std::min(zombie.limp + (dealt * kLimpPerDamage), 1.0f);
            }
            // Enough on one part takes it off (ADR-0147): the head kills, a leg leaves it slowest.
            if (const std::optional<BodyPart> part = PartOfBoneEntity(world, zombie, strike.bone)) {
                float& taken = zombie.partDamage[static_cast<std::size_t>(*part)];
                taken += dealt;
                if (taken >= SeverDamage(*part) && !zombie.severed[static_cast<std::size_t>(*part)] &&
                    Sever(scene, zombie, *part, hit, along, effects)) {
                    if (*part == BodyPart::Head) {
                        damage += static_cast<float>(zombie.health);
                    } else if (*part == BodyPart::ThighLeft || *part == BodyPart::ThighRight ||
                               *part == BodyPart::ShinLeft || *part == BodyPart::ShinRight) {
                        zombie.limp = 1.0f;
                    }
                }
            }
            if (effects != nullptr) {
                AddWound(world, zombie, strike, hit, effects->bloodSplatter);
            }
            StartBleeding(world, zombie, strike.bone, hit.position);
        }
        if (damage <= 0.0f) {
            return;
        }
        wounds.hit = true;
        zombie.health -= static_cast<int>(std::lround(damage));
        if (zombie.health <= 0) {
            const physics::BodyId body = zombie.body;
            Kill(scene, zombie, arsenal);
            for (const physics::RayHit& hit : hits) {
                if (hit.body == body) {
                    ThrowCorpse(scene, zombie, hit,
                                glm::normalize(hit.position - from) * kKillPush * kShotPushPerDamage *
                                    static_cast<float>(spec.damage) / static_cast<float>(std::max(spec.pellets, 1)));
                }
            }
            ++wounds.kills;
            return;
        }
        // Hurt enough, it becomes another breed (ADR-0165).
        if (&BreedAt(*zombie.breed, zombie.health) != zombie.breed) {
            Turn(scene, zombie, arsenal, effects);
        }
        // One that lay as dead gets up (ADR-0166).
        if (zombie.lying) {
            Rise(scene, zombie, shooter);
            return;
        }
        // A wound staggers it, a head shot longest: it stops for a moment, and comes for whoever shot it (ADR-0070).
        if (zombie.breed->flinches) {
            zombie.flinch = std::max(kZombieFlinch, flinch);
        }
        Alert(zombie, shooter);
    });
    return wounds;
}

void Shoot(scene::Scene& scene, ecs::Entity playerEntity, Player& player, Arsenal* arsenal) {
    ecs::World& world = scene.World();
    physics::PhysicsWorld& physics = scene.Physics();
    const WeaponSpec& spec = kWeapons[static_cast<std::size_t>(player.weapon)];
    WeaponState& weapon = player.weapons[static_cast<std::size_t>(player.weapon)];
    --weapon.magazine;
    player.weaponBusy = spec.fireDelay;
    player.muzzleFlashTime = kMuzzleFlashTime;
    player.sinceShot = 0.0f;
    // The view kicks up, the rifle much more (ADR-0085).
    player.recoil += glm::radians(player.weapon == WeaponKind::Rifle ? 4.5f : 1.6f);
    // The rifle's blast in the heavy motor, the handgun's crack in the light one.
    if (player.weapon == WeaponKind::Rifle) {
        Kick(player, 0.75f, 0.55f, 0.25f);
    } else {
        Kick(player, 0.15f, 0.5f, 0.12f);
    }
    player.barrelHeat = std::min(player.barrelHeat + spec.smoke, kBarrelSmokeMost);

    std::minstd_rand fallback;
    std::minstd_rand& random = arsenal != nullptr ? arsenal->random : fallback;
    if (arsenal != nullptr) {
        scene.Sounds().Play(arsenal->fire[static_cast<std::size_t>(player.weapon)], {.volume = spec.fireVolume});
        scene.MakeNoise({.position = player.feet, .reach = kGunshotNoise, .maker = playerEntity});
        const ecs::Entity model = arsenal->models[static_cast<std::size_t>(player.weapon)];
        // The last round leaves the action held open (ADR-0177), by the weapon's "empty" clip.
        const bool last = weapon.magazine == 0 && HasClip(world, model, "empty");
        arsenal->open[static_cast<std::size_t>(player.weapon)] = last;
        const std::string_view clip = last ? "empty" : "fire";
        // The clip must end before the next shot.
        const float speed = std::max(1.0f, ClipLength(world, model, clip) / spec.fireDelay);
        Play(world, model, clip, {.loop = false, .speed = speed, .fade = 0.0f, .restart = true});
    }

    const ecs::LocalTransform& eye = world.Get<ecs::LocalTransform>(playerEntity);
    // Along the view, or towards the point a third-person camera's centre sees (ADR-0145).
    const glm::vec3 aim = player.aimPoint.has_value() && glm::distance(*player.aimPoint, eye.translation) > 0.5f
                              ? glm::normalize(*player.aimPoint - eye.translation)
                              : eye.rotation * math::kForward;
    const physics::BodyId self = physics.CharacterBody(player.character);
    std::vector<physics::RayHit> hits;
    for (int pellet = 0; pellet < spec.pellets; ++pellet) {
        const float spread = spec.spread * player.spreadScale;
        const glm::vec3 direction =
            glm::normalize(aim + glm::vec3(Random(random, -spread, spread), Random(random, -spread, spread),
                                           Random(random, -spread, spread)));
        if (const std::optional<physics::RayHit> hit =
                physics.CastRay(eye.translation, direction, kWeaponRange, self)) {
            hits.push_back(*hit);
        }
    }

    // A flash and a puff of smoke at the muzzle.
    if (const ParticleEffects* effects = world.TryGet<ParticleEffects>(playerEntity)) {
        const glm::vec3 muzzle = eye.translation + eye.rotation * HeldPoint(world, arsenal, player.weapon, spec.muzzle);
        scene.SpawnParticles(effects->muzzleFlash, muzzle, aim, 3);
        if (spec.puffs > 0) {
            scene.SpawnParticles(effects->gunSmoke, muzzle, math::kUp, spec.puffs);
        }
        scene.SpawnParticles(effects->casings,
                             eye.translation + eye.rotation * HeldPoint(world, arsenal, player.weapon, spec.port),
                             eye.rotation * glm::normalize(kEjectDirection), 1);
    }
    LandShot(scene, playerEntity, spec, eye.translation, aim, hits);

    // A hit is seen where it lands, in the blood and the flinch, and heard: no marker says it (ADR-0187).
    const Wounds wounds = WoundZombies(scene, spec, eye.translation, hits, player.feet, arsenal);
    player.kills += wounds.kills;
}

} // namespace

std::optional<glm::vec3> WeakPointSeen(scene::Scene& scene, const glm::vec3& from, const glm::vec3& direction,
                                       float reach) {
    ecs::World& world = scene.World();
    std::optional<glm::vec3> seen;
    float nearest = reach;
    world.Each<Zombie>([&](ecs::Entity, const Zombie& zombie) {
        if (zombie.weak.empty() || zombie.asleep || zombie.state == ZombieState::Dying) {
            return;
        }
        const std::vector<WeakPoint> points = WeakPointsOf(world, zombie);
        if (const std::optional<std::size_t> found = WeakPointShot(points, from, direction)) {
            const float along = glm::dot(points[*found].middle - from, direction);
            if (along <= nearest) {
                nearest = along;
                seen = points[*found].middle;
            }
        }
    });
    return seen;
}

void FireCueShots(scene::Scene& scene, ecs::Entity playerEntity) {
    constexpr std::array<std::string_view, kWeaponKinds> kNames{"handgun", "rifle"};
    for (const scene::Scene::CueShot& shot : scene.TakeShots()) {
        const auto kind = std::ranges::find(kNames, shot.weapon);
        if (kind == kNames.end()) {
            DAI_LOG_WARNING("sandbox", "Sequence: no weapon '{}' to shoot with: handgun or rifle", shot.weapon);
            continue;
        }
        const auto index = static_cast<std::size_t>(kind - kNames.begin());
        const glm::vec3 toward = shot.to - shot.from;
        const float distance = glm::length(toward);
        if (distance < 1e-3f) {
            continue;
        }
        // Heard where it is fired; seen only where it lands, with no spread: the same shot every time.
        if (const Arsenal* arsenal = scene.World().TryGet<Arsenal>(playerEntity)) {
            scene.Sounds().Play(arsenal->fire[index], {.position = shot.from, .volume = kWeapons[index].fireVolume});
        }
        const glm::vec3 aim = toward / distance;
        std::vector<physics::RayHit> hits;
        // A little past the point aimed at, so that a point inside the object still finds its surface.
        if (const std::optional<physics::RayHit> hit = scene.Physics().CastRay(shot.from, aim, distance + 1.0f)) {
            hits.push_back(*hit);
        }
        LandShot(scene, playerEntity, kWeapons[index], shot.from, aim, hits);
        // A shot at a point that stands out of a body, such as a weak point (ADR-0165), strikes nothing solid there:
        // it still passed through that point, on its way to wherever it lands.
        if (hits.empty()) {
            hits.push_back({.position = shot.to + aim, .normal = -aim, .distance = distance + 1.0f, .body = {}});
        }
        // It hurts zombies as the player's shots do (ADR-0131).
        WoundZombies(scene, kWeapons[index], shot.from, hits, shot.from, scene.World().TryGet<Arsenal>(playerEntity));
    }
}

namespace {

void StartReload(scene::Scene& scene, Player& player, Arsenal* arsenal) {
    const WeaponSpec& spec = kWeapons[static_cast<std::size_t>(player.weapon)];
    player.reloading = true;
    player.weaponBusy = spec.reloadTime;
    if (arsenal != nullptr) {
        const auto kind = static_cast<std::size_t>(player.weapon);
        const ecs::Entity model = arsenal->models[kind];
        // From an action held open, the clip that lets it go at the end (ADR-0177), and its sound (ADR-0192).
        const bool open = std::exchange(arsenal->open[kind], false) && HasClip(scene.World(), model, "reload_empty");
        scene.Sounds().Play(open && !arsenal->reloadEmpty[kind].IsNull() ? arsenal->reloadEmpty[kind]
                                                                         : arsenal->reload[kind],
                            {.volume = kReloadVolume});
        const std::string_view clip = open ? "reload_empty" : "reload";
        const float length = ClipLength(scene.World(), model, clip);
        const float speed = length > 0.0f ? length / spec.reloadTime : 1.0f;
        Play(scene.World(), model, clip, {.loop = false, .speed = speed, .fade = open ? 0.0f : 0.1f, .restart = true});
    }
}

void PlaceWeapons(ecs::World& world, const Player& player, const Arsenal& arsenal) {
    for (std::size_t kind = 0; kind < kWeaponKinds; ++kind) {
        auto* transform = world.TryGet<ecs::LocalTransform>(arsenal.models[kind]);
        if (transform == nullptr) {
            continue;
        }
        // Put away (ADR-0188): nothing in the hands, nor in a shadow or a mirror.
        if (player.holstered) {
            transform->translation = kWeapons[kind].offset - (math::kUp * kWeaponDrop);
            transform->scale = glm::vec3(0.0f);
            continue;
        }
        float drop = kWeaponDrop;
        if (kind == static_cast<std::size_t>(player.weapon) && !player.dead) {
            drop = kWeaponDrop * (1.0f - std::clamp(player.switching / kSwitchTime, 0.0f, 1.0f));
        }
        const WeaponSpec& spec = kWeapons[kind];
        glm::vec3 translation = spec.offset - math::kUp * drop;
        glm::quat rotation = HeldRotation(spec);
        if (kind == static_cast<std::size_t>(player.weapon) && !player.dead) {
            // Raised to the eye (ADR-0177): its rear sight on the centre of the view, its barrel along it.
            const glm::vec3 raised =
                glm::vec3(0.0f, 0.0f, -spec.eyeRelief) - HeldRotation(spec) * (spec.sight * spec.scale);
            translation = glm::mix(spec.offset, raised, std::clamp(player.hold.aim, 0.0f, 1.0f)) - math::kUp * drop +
                          player.hold.offset;
            // Whatever its clips move, a shot kicks the weapon back and its muzzle up, and it settles; a reload
            // takes it down, turned, and brings it back.
            const float kick = std::exp(-kKickSettle * player.sinceShot);
            float reload = 0.0f;
            if (player.reloading && spec.reloadTime > 0.0f && !player.hold.reloads) {
                reload =
                    std::sin(glm::pi<float>() * std::clamp(1.0f - player.weaponBusy / spec.reloadTime, 0.0f, 1.0f));
            }
            translation += -math::kForward * (spec.kickBack * kick) - math::kUp * (kReloadDrop * reload);
            // And what the player's view adds to it: its sway, its lag behind a turn, the way it is carried at a run.
            rotation = math::FromYawPitchRoll(player.hold.turn.y, player.hold.turn.x, player.hold.turn.z) *
                       glm::angleAxis(glm::radians(spec.kickPitch * kick - kReloadPitch * reload), math::kRight) *
                       glm::angleAxis(glm::radians(kReloadRoll * reload), math::kForward) * rotation;
        }
        transform->translation = translation;
        transform->rotation = rotation;
        transform->scale = glm::vec3(spec.scale);
        if (kind == static_cast<std::size_t>(player.weapon)) {
            // The barrel's smoke comes out of the muzzle of the weapon in hand, wherever it is held.
            if (auto* smoke = world.TryGet<ecs::LocalTransform>(arsenal.barrelSmoke)) {
                smoke->translation = translation + rotation * (spec.scale * spec.muzzle);
            }
        }
    }
    if (auto* emitter = world.TryGet<scene::ParticleEmitter>(arsenal.barrelSmoke)) {
        emitter->emission.rate = player.dead || player.holstered
                                     ? 0.0f
                                     : kBarrelSmokeRate * std::clamp(player.barrelHeat / kBarrelSmokeFull, 0.0f, 1.0f);
    }
}

/// Whether the zombie sees the player's eyes: close enough, in front of it unless it already hunts,
/// and with nothing in between.
bool Sees(const physics::PhysicsWorld& physics, const Zombie& zombie, const glm::vec3& playerEye,
          physics::BodyId playerBody, float exposure) {
    const glm::vec3 eye = zombie.feet + math::kUp * zombie.breed->eye;
    const glm::vec3 toPlayer = playerEye - eye;
    const float distance = glm::length(toPlayer);
    // In the dark, a player is seen only up close (ADR-0070), but by what sees in the dark (ADR-0165).
    if (distance > kZombieSight * (zombie.breed->nightSight ? 1.0f : std::lerp(0.3f, 1.0f, exposure)) ||
        distance < 0.01f) {
        return false;
    }
    const bool hunting = Hunting(zombie.state);
    if (!hunting) {
        const glm::vec3 facing(-std::sin(zombie.yaw), 0.0f, -std::cos(zombie.yaw));
        const glm::vec3 flat = Flat(toPlayer);
        if (glm::length(flat) > 0.01f && glm::dot(facing, glm::normalize(flat)) < std::cos(kZombieViewAngle)) {
            return false;
        }
    }
    const std::optional<physics::RayHit> hit = physics.CastRay(eye, toPlayer / distance, distance + 0.5f, zombie.body);
    return hit.has_value() && hit->body == playerBody;
}

void Groan(scene::Scene& scene, Zombie& zombie, Arsenal* arsenal, float step) {
    zombie.groanTime -= step;
    if (zombie.groanTime > 0.0f || arsenal == nullptr) {
        return;
    }
    zombie.groanTime = Random(arsenal->random, 4.0f, 9.0f);
    const std::size_t which = arsenal->random() % arsenal->groans.size();
    scene.Sounds().Play(arsenal->groans[which], {.position = zombie.feet,
                                                 .volume = kZombieVoiceVolume,
                                                 .minDistance = 2.0f,
                                                 .maxDistance = 25.0f,
                                                 .pitch = zombie.breed->voicePitch});
    scene.ShowCaption(
        {.text = std::string(zombie.breed->groan), .seconds = 2.5f, .position = zombie.feet, .reach = 15.0f});
}

// A point of the navigation mesh within a radius of a center, or the center.
glm::vec3 PointNear(const scene::Scene& scene, const glm::vec3& center, float radius, std::uint32_t& seed) {
    seed = seed * 1664525u + 1013904223u;
    const float angle = static_cast<float>(seed % 6283u) / 1000.0f;
    seed = seed * 1664525u + 1013904223u;
    const float distance = radius * static_cast<float>(seed % 1000u) / 1000.0f;
    const glm::vec3 point = center + glm::vec3(std::cos(angle), 0.0f, std::sin(angle)) * distance;
    if (const navigation::NavMesh* mesh = const_cast<scene::Scene&>(scene).Navigation()) {
        return mesh->NearestPoint(point).value_or(center);
    }
    return center;
}

// The share of its reach at which a charge strikes whoever it runs into.
constexpr float kChargeReach = 0.75f;

// Moves a zombie's capsule across the ground at a velocity, falling as it must, and notes where its feet are.
void MoveZombie(physics::PhysicsWorld& physics, Zombie& zombie, glm::vec3 velocity, float step) {
    if (physics.IsOnGround(zombie.character) && zombie.verticalSpeed <= 0.0f) {
        zombie.verticalSpeed = 0.0f;
    } else {
        zombie.verticalSpeed =
            std::min(zombie.verticalSpeed, physics.CharacterVelocity(zombie.character).y) - kGravity * step;
    }
    velocity.y = zombie.verticalSpeed;
    physics.MoveCharacter(zombie.character, velocity, step);
    zombie.previousFeet = zombie.feet;
    zombie.feet = physics.CharacterPosition(zombie.character);
}

void Think(scene::Scene& scene, ecs::Entity playerEntity, Zombie& zombie, float step, float exposure) {
    ecs::World& world = scene.World();
    physics::PhysicsWorld& physics = scene.Physics();
    Player& player = world.Get<Player>(playerEntity);
    Arsenal* arsenal = world.TryGet<Arsenal>(playerEntity);

    const glm::vec3 playerEye = player.feet + math::kUp * player.eyeHeight;
    // Nothing hunts in a save room (ADR-0152): a player in one is neither seen nor heard.
    const bool sheltered = InSafeRoom(player, player.feet + (math::kUp * 0.5f));
    const bool sees = !player.dead && !sheltered &&
                      Sees(physics, zombie, playerEye, physics.CharacterBody(player.character), exposure);
    const float distance = glm::length(Flat(player.feet - zombie.feet));
    const Breed& breed = *zombie.breed;
    std::optional<glm::vec3> target;
    bool facePlayer = false;
    float speed = 1.0f;
    zombie.leapRest = std::max(zombie.leapRest - step, 0.0f);

    if (zombie.state == ZombieState::Dying) {
        return;
    }
    // Turned into a ragdoll by a sequence (ADR-0132): dead.
    if (world.Has<scene::Ragdoll>(zombie.model)) {
        StopZombie(scene, zombie);
        return;
    }
    // What it senses (ADR-0070): the player in sight, and the player's noises it hears along the way.
    if (sees) {
        zombie.lastSeen = player.feet;
        zombie.memory = kZombieMemory;
    } else {
        zombie.memory = std::max(zombie.memory - step, 0.0f);
    }
    for (const scene::Noise& noise : scene.Noises()) {
        if (noise.maker == playerEntity && !InSafeRoom(player, noise.position) &&
            scene::Hears(scene.Navigation(), zombie.feet, noise)) {
            zombie.heard = noise.position;
        }
    }
    const bool wasIdle = zombie.state == ZombieState::Waiting || zombie.state == ZombieState::Patrolling;

    // Staggered, or winded after a charge (ADR-0165): it stands where it is and does not turn.
    if (zombie.stagger > 0.0f) {
        zombie.stagger -= step;
        zombie.flinch = std::max(zombie.flinch - step, 0.0f);
        MoveZombie(physics, zombie, glm::vec3(0.0f), step);
        return;
    }

    if (zombie.state == ZombieState::Attacking) {
        // A strike, or a leap that bites where it lands (ADR-0149). A charge (ADR-0165) does not turn once it has
        // sprung, and strikes whoever it runs into.
        const bool charging = zombie.leaping && breed.charges;
        const float length = zombie.leaping ? breed.leapTime : breed.swing;
        facePlayer = !charging || zombie.swing < length * breed.leapSprings;
        zombie.swing += step;
        const float landsAt = zombie.leaping ? breed.leapBiteAt : breed.strikeAt;
        if (charging) {
            if (!zombie.struck && LeapPush(breed, zombie.swing / length) > 0.0f &&
                distance < breed.reach * kChargeReach) {
                zombie.struck = true;
                HurtPlayer(scene, playerEntity, breed.damage, zombie.feet);
            }
        } else if (!zombie.struck && zombie.swing >= length * landsAt) {
            zombie.struck = true;
            if (distance < breed.reach + kZombieReachMargin) {
                HurtPlayer(scene, playerEntity, breed.damage, zombie.feet);
            }
        }
        if (zombie.swing >= length) {
            zombie.state = ZombieState::Chasing;
            zombie.lastSeen = player.feet;
            if (zombie.leaping) {
                zombie.leaping = false;
                zombie.leapRest = breed.leapRest;
                // Where its charge ends, it takes its breath: its back is to whoever stepped aside.
                if (breed.winded > 0.0f) {
                    zombie.stagger = breed.winded;
                    Play(world, zombie.model, "wait", {.fade = kZombieFade});
                }
            }
        }
    } else {
        // Is the player looking at it? Then, from afar, it holds still.
        const glm::vec3 forward = glm::vec3(-std::sin(player.yaw), 0.0f, -std::cos(player.yaw));
        const glm::vec3 toZombie = Flat(zombie.feet - player.feet);
        const bool watched = sees && glm::length(toZombie) > 0.01f &&
                             glm::dot(forward, glm::normalize(toZombie)) > std::cos(glm::radians(35.0f));
        const bool remembers = zombie.memory > 0.0f && !player.dead;
        std::array<float, kBehaviours> scores{};
        scores[kIdle] = 0.1f;
        scores[kInvestigate] = zombie.heard.has_value() && !sees ? 0.6f : 0.0f;
        scores[kSearch] = remembers && !sees ? 0.4f * zombie.memory / kZombieMemory + 0.2f : 0.0f;
        scores[kStalk] = breed.cunning && sees && watched && distance > 6.0f ? 0.85f : 0.0f;
        scores[kChase] = sees ? 0.8f : 0.0f;
        // One zombie in three would rather wait for a noise to come to it.
        scores[kAmbush] = breed.cunning && zombie.heard.has_value() && !sees && zombie.seed % 3 == 0 &&
                                  glm::distance(*zombie.heard, zombie.feet) > 10.0f
                              ? 0.65f
                              : (zombie.state == ZombieState::Ambushing && zombie.goalTime > 0.0f ? 0.62f : 0.0f);
        scores[kHide] = breed.cunning && zombie.health <= kHideHealth && (sees || remembers) ? 0.9f : 0.0f;
        if (player.dead) {
            scores.fill(0.0f);
            scores[kIdle] = 1.0f;
        }
        const std::size_t chosen = zombie.chooser.Choose(scores);
        const ZombieState next = kBehaviourStates[chosen];
        const bool changed = next != zombie.state && !(chosen == kIdle && wasIdle);
        if (changed) {
            zombie.state = next;
            zombie.goalTime = 0.0f;
            if (next == ZombieState::Chasing && wasIdle) {
                // A dog that sees the player calls its pack (ADR-0149).
                zombie.calling = !zombie.pack.empty();
                if (arsenal != nullptr) {
                    scene.Sounds().Play(arsenal->moan, {.position = zombie.feet,
                                                        .volume = kZombieVoiceVolume,
                                                        .minDistance = 2.0f,
                                                        .maxDistance = 25.0f,
                                                        .pitch = breed.voicePitch});
                    scene.ShowCaption(
                        {.text = std::string(breed.cry), .seconds = 2.5f, .position = zombie.feet, .reach = 25.0f});
                }
            }
        }
        speed = kBehaviourSpeeds[chosen];
        zombie.goalTime -= step;
        switch (zombie.state) {
        case ZombieState::Waiting:
        case ZombieState::Patrolling:
            if (zombie.state == ZombieState::Waiting) {
                zombie.timer -= step;
                if (zombie.timer <= 0.0f && !zombie.patrol.empty()) {
                    zombie.state = ZombieState::Patrolling;
                }
            } else if (glm::length(Flat(zombie.patrol[zombie.nextPoint] - zombie.feet)) < 0.4f) {
                zombie.nextPoint = (zombie.nextPoint + 1) % zombie.patrol.size();
                zombie.state = ZombieState::Waiting;
                zombie.timer = kZombieWait;
            } else {
                target = zombie.patrol[zombie.nextPoint];
            }
            break;
        case ZombieState::Investigating:
            if (zombie.heard.has_value() && glm::length(Flat(*zombie.heard - zombie.feet)) > 0.8f) {
                target = zombie.heard;
            } else {
                // Nothing there: it looks around.
                zombie.heard.reset();
                zombie.lastSeen = zombie.feet;
                zombie.memory = std::max(zombie.memory, kZombieMemory * 0.5f);
            }
            break;
        case ZombieState::Searching:
            if (zombie.goalTime <= 0.0f || glm::length(Flat(zombie.goal - zombie.feet)) < 0.6f) {
                zombie.goal = PointNear(scene, zombie.lastSeen, 6.0f, zombie.seed);
                zombie.goalTime = 4.0f;
            }
            target = zombie.goal;
            break;
        case ZombieState::Stalking:
            // Still while watched, closer while not.
            facePlayer = true;
            if (!watched) {
                target = player.feet;
            }
            break;
        case ZombieState::Chasing:
            if (sees && distance < breed.reach) {
                zombie.state = ZombieState::Attacking;
                zombie.swing = 0.0f;
                zombie.struck = false;
                zombie.leaping = false;
                const float rate = std::max(ClipLength(world, zombie.model, "attack") / breed.swing, 0.01f);
                Play(world, zombie.model, "attack", {.loop = false, .speed = rate, .fade = 0.1f, .restart = true});
            } else if (sees && distance < breed.leapRange && distance >= breed.chargeFrom && zombie.leapRest <= 0.0f &&
                       zombie.flinch <= 0.0f &&
                       std::abs(std::remainder(YawOf(Flat(player.feet - zombie.feet)) - zombie.yaw,
                                               glm::two_pi<float>())) < glm::radians(20.0f)) {
                // A dog in reach of a leap, facing the player, leaps (ADR-0149); the boss charges (ADR-0165).
                zombie.state = ZombieState::Attacking;
                zombie.swing = 0.0f;
                zombie.struck = false;
                zombie.leaping = true;
                const float rate = std::max(ClipLength(world, zombie.model, "leap") / breed.leapTime, 0.01f);
                Play(world, zombie.model, "leap", {.loop = false, .speed = rate, .fade = 0.08f, .restart = true});
            } else if (glm::length(Flat(zombie.lastSeen - zombie.feet)) > 0.5f) {
                target = zombie.lastSeen;
            } else {
                facePlayer = sees;
            }
            break;
        case ZombieState::Ambushing:
            if (changed && zombie.heard.has_value()) {
                // The last corner on the way to the noise: a doorway, a turn, where the player comes from.
                std::vector<glm::vec3> way;
                if (const navigation::NavMesh* mesh = scene.Navigation()) {
                    way = mesh->FindPath(zombie.feet, *zombie.heard);
                }
                zombie.goal = way.size() >= 3 ? way[way.size() - 2] : *zombie.heard;
                zombie.goalTime = kAmbushTime;
                zombie.heard.reset();
            }
            if (glm::length(Flat(zombie.goal - zombie.feet)) > 0.6f) {
                target = zombie.goal;
            }
            break;
        case ZombieState::Hiding:
            if (changed || zombie.goalTime <= 0.0f) {
                // Away from the player, as far as the mesh goes.
                const glm::vec3 away = Flat(zombie.feet - player.feet);
                const glm::vec3 direction =
                    glm::length(away) > 0.01f ? glm::normalize(away) : glm::vec3(1.0f, 0.0f, 0.0f);
                zombie.goal = PointNear(scene, zombie.feet + direction * 10.0f, 3.0f, zombie.seed);
                zombie.goalTime = 6.0f;
            }
            if (glm::length(Flat(zombie.goal - zombie.feet)) > 0.6f) {
                target = zombie.goal;
            }
            break;
        default:
            break;
        }
        if (Hunting(zombie.state) || zombie.state == ZombieState::Searching) {
            Groan(scene, zombie, arsenal, step);
        }
    }

    // It does not go into a save room (ADR-0152): it stops at the door.
    if (target.has_value() && InSafeRoom(player, *target + (math::kUp * 0.5f))) {
        target.reset();
    }
    // A leashed one goes no further from its home than its leash (ADR-0165): it stops there, facing who it hunts.
    if (target.has_value() && breed.leash > 0.0f) {
        const glm::vec3 out = Flat(*target - zombie.home);
        if (glm::length(out) > breed.leash) {
            const glm::vec3 edge = zombie.home + (glm::normalize(out) * breed.leash);
            target = glm::vec3(edge.x, target->y, edge.z);
            if (glm::length(Flat(*target - zombie.feet)) < 0.5f) {
                target.reset();
                facePlayer = sees;
            }
        }
    }
    // It goes the way the navigation mesh finds (ADR-0069), corner by corner; straight without one.
    if (target.has_value()) {
        if (const navigation::NavMesh* mesh = scene.Navigation()) {
            zombie.repath -= step;
            if (zombie.path.empty() || zombie.repath <= 0.0f || glm::distance(zombie.pathGoal, *target) > 1.0f) {
                zombie.path = mesh->FindPath(zombie.feet, *target);
                zombie.pathGoal = *target;
                zombie.repath = 0.5f;
            }
            while (!zombie.path.empty() && glm::length(Flat(zombie.path.front() - zombie.feet)) < 0.4f) {
                zombie.path.erase(zombie.path.begin());
            }
            if (!zombie.path.empty()) {
                target = zombie.path.front();
            }
        }
    } else {
        zombie.path.clear();
    }

    // It turns first, and walks once it roughly faces where it goes.
    float turn = 0.0f;
    if (target.has_value() || facePlayer) {
        const glm::vec3 toward = Flat((target.has_value() ? *target : player.feet) - zombie.feet);
        if (glm::length(toward) > 0.01f) {
            turn = std::remainder(YawOf(toward) - zombie.yaw, glm::two_pi<float>());
            zombie.yaw += std::clamp(turn, -breed.turnSpeed * step, breed.turnSpeed * step);
        }
    }
    zombie.flinch = std::max(zombie.flinch - step, 0.0f);
    const bool walking = target.has_value() && std::abs(turn) < glm::radians(45.0f) && zombie.flinch <= 0.0f;
    // Its pace: a dog gallops after the player; the dead walk at their behaviour's pace.
    const bool running = breed.runSpeed > 0.0f && zombie.state == ZombieState::Chasing;
    const float pace = (running ? breed.runSpeed : breed.walkSpeed * speed) * Limping(zombie);
    const glm::vec3 facing(-std::sin(zombie.yaw), 0.0f, -std::cos(zombie.yaw));
    glm::vec3 velocity{0.0f};
    if (walking) {
        velocity = facing * pace;
    } else if (zombie.state == ZombieState::Attacking && zombie.leaping) {
        velocity = facing * breed.leapSpeed * LeapPush(breed, zombie.swing / breed.leapTime);
    }
    MoveZombie(physics, zombie, velocity, step);

    const float moved = glm::length(Flat(zombie.feet - zombie.previousFeet)) / step;
    zombie.stuck = (walking && moved < kStuckSpeed * pace) ? zombie.stuck + step : 0.0f;
    if (zombie.stuck >= kStuckTime) {
        zombie.stuck = 0.0f;
        if (zombie.state == ZombieState::Patrolling) {
            zombie.nextPoint = (zombie.nextPoint + 1) % zombie.patrol.size();
            zombie.state = ZombieState::Waiting;
            zombie.timer = kZombieWait;
        } else if (zombie.state == ZombieState::Chasing) {
            // Where it saw the player last is out of reach: it waits there for the player to show.
            zombie.lastSeen = zombie.feet;
        } else {
            // A goal out of reach: another one.
            zombie.goalTime = 0.0f;
            zombie.heard.reset();
        }
    }

    if (zombie.state != ZombieState::Attacking) {
        if (walking && running) {
            Play(world, zombie.model, "run", {.speed = pace / breed.runClipSpeed, .fade = kZombieFade});
        } else if (walking) {
            Play(world, zombie.model, "walk", {.speed = pace / breed.walkClipSpeed, .fade = kZombieFade});
        } else {
            Play(world, zombie.model, "wait", {.fade = kZombieFade});
        }
    }
}

/// A model in the player's hands: an instance of it, as the eyes' child. A null entity when it cannot be.
ecs::Entity HeldModel(scene::Scene& scene, ecs::Entity playerEntity, const std::string& path) {
    ecs::World& world = scene.World();
    core::Result<const scene::Model*> model = scene.Assets().LoadModel(path);
    if (!model) {
        DAI_LOG_WARNING("sandbox", "No model for a weapon: {}", core::Format(model.error()));
        return {};
    }
    core::Result<ecs::Entity> instance = scene::Instantiate(world, **model);
    if (!instance || !world.SetParent(*instance, playerEntity)) {
        DAI_LOG_WARNING("sandbox", "Cannot hold the weapon '{}'", path);
        if (instance) {
            world.Destroy(*instance);
        }
        return {};
    }
    // Held right in front of the flashlight, a weapon would cast a shadow over half the room.
    world.Each<scene::MeshRenderer>([&world, root = *instance](ecs::Entity entity, scene::MeshRenderer& renderer) {
        renderer.castsShadows = renderer.castsShadows && !world.IsDescendantOf(entity, root);
    });
    world.Each<scene::SkinnedMeshRenderer>(
        [&world, root = *instance](ecs::Entity entity, scene::SkinnedMeshRenderer& renderer) {
            renderer.castsShadows = renderer.castsShadows && !world.IsDescendantOf(entity, root);
        });
    return *instance;
}

} // namespace

ecs::Entity HoldWeaponAs(scene::Scene& scene, ecs::Entity playerEntity, WeaponKind weapon, const std::string& path) {
    ecs::World& world = scene.World();
    Arsenal* arsenal = world.TryGet<Arsenal>(playerEntity);
    if (arsenal == nullptr) {
        return {};
    }
    const ecs::Entity model = HeldModel(scene, playerEntity, path);
    if (model.IsNull()) {
        return {};
    }
    // The player's components may have moved as the model's were added.
    arsenal = world.TryGet<Arsenal>(playerEntity);
    const auto kind = static_cast<std::size_t>(weapon);
    world.Destroy(std::exchange(arsenal->models[kind], model));
    arsenal->open[kind] = false;
    PlaceWeapons(world, world.Get<Player>(playerEntity), *arsenal);
    return model;
}

void SetUpCombat(scene::Scene& scene, ecs::Entity playerEntity, const std::string& directory, std::string_view voice) {
    ecs::World& world = scene.World();
    Arsenal arsenal;
    for (std::size_t kind = 0; kind < kWeaponKinds; ++kind) {
        arsenal.fire[kind] = LoadSound(scene, kWeapons[kind].fireSound);
        arsenal.reload[kind] = LoadSound(scene, kWeapons[kind].reloadSound);
        if (kWeapons[kind].reloadEmptySound != nullptr) {
            arsenal.reloadEmpty[kind] = LoadSound(scene, kWeapons[kind].reloadEmptySound);
        }
    }
    arsenal.change = LoadSound(scene, "change_weapon.wav");
    if (voice.empty()) {
        arsenal.hurts = {LoadSound(scene, "hurt.wav")};
        arsenal.die = LoadSound(scene, "die.wav");
    } else {
        // A voice of its own (ADR-0192): its hurt_<n>.wav as many as there are, from 1.
        const auto load = [&](std::string_view name) {
            core::Result<audio::ClipHandle> clip = scene.Sounds().Load(std::format("{}/{}", voice, name));
            return clip ? *clip : audio::ClipHandle{};
        };
        for (int index = 1; index <= kMostHurts; ++index) {
            const audio::ClipHandle hurt = load(std::format("hurt_{}.wav", index));
            if (hurt.IsNull()) {
                break;
            }
            arsenal.hurts.push_back(hurt);
        }
        arsenal.die = load("die.wav");
        arsenal.breath = load("breath_run.wav");
        if (arsenal.hurts.empty() || arsenal.die.IsNull()) {
            DAI_LOG_WARNING("sandbox", "The voice in '{}' has no hurt_1.wav or no die.wav", voice);
        }
    }
    arsenal.moan = LoadSound(scene, "zombie_moan.wav");
    arsenal.groans = {LoadSound(scene, "zombie_groan1.wav"), LoadSound(scene, "zombie_groan2.wav"),
                      LoadSound(scene, "zombie_groan3.wav")};

    for (std::size_t kind = 0; kind < kWeaponKinds; ++kind) {
        const std::string file = kWeapons[kind].model;
        arsenal.models[kind] = HeldModel(scene, playerEntity, directory.empty() ? file : directory + "/" + file);
    }
    if (const ParticleEffects* effects = world.TryGet<ParticleEffects>(playerEntity)) {
        arsenal.barrelSmoke = world.Create();
        world.Add<ecs::LocalTransform>(arsenal.barrelSmoke);
        if (world.SetParent(arsenal.barrelSmoke, playerEntity)) {
            world.Add<scene::ParticleEmitter>(
                arsenal.barrelSmoke,
                scene::ParticleEmitter{.effect = effects->barrelSmoke, .emission = {.rate = 0.0f, .radius = 1.0f}});
        }
    }
    const Arsenal& added = world.Add<Arsenal>(playerEntity, std::move(arsenal));
    PlaceWeapons(world, world.Get<Player>(playerEntity), added);
}

namespace {

// A model's weak points (ADR-0165): for each node "weak_<n>" that a bone carries, the meshes of the node "sac_<n>".
void FindWeakPoints(ecs::World& world, Zombie& zombie) {
    constexpr std::string_view kMarker = "weak_";
    std::vector<std::pair<int, ecs::Entity>> markers;
    std::vector<std::pair<std::string, ecs::Entity>> named;
    world.Each<scene::NodeName>([&](ecs::Entity entity, const scene::NodeName& name) {
        if (!world.IsDescendantOf(entity, zombie.model)) {
            return;
        }
        named.emplace_back(name.value, entity);
        int number = 0;
        const std::string_view digits =
            std::string_view(name.value).substr(std::min(kMarker.size(), name.value.size()));
        if (name.value.starts_with(kMarker) && !digits.empty() &&
            std::from_chars(digits.data(), digits.data() + digits.size(), number).ec == std::errc{}) {
            markers.emplace_back(number, entity);
        }
    });
    std::ranges::sort(markers, {}, &std::pair<int, ecs::Entity>::first);
    for (const auto& [number, marker] : markers) {
        Zombie::Weak weak{.marker = marker};
        // One on an arm or a leg is found from every side: the limb turns it every way.
        if (const auto* bone = world.TryGet<scene::NodeName>(world.Parent(marker))) {
            const BodyZone zone = ZoneOfBone(bone->value);
            weak.faces = zone == BodyZone::Torso || zone == BodyZone::Head;
        }
        const std::string sac = std::format("sac_{}", number);
        world.Each<scene::SkinnedMeshRenderer>([&](ecs::Entity entity, const scene::SkinnedMeshRenderer&) {
            if (std::ranges::any_of(named, [&](const auto& node) {
                    return node.first == sac && (entity == node.second || world.IsDescendantOf(entity, node.second));
                })) {
                weak.meshes.push_back(entity);
            }
        });
        zombie.weak.push_back(std::move(weak));
    }
    DAI_LOG_INFO("sandbox", "A creature with {} weak point(s)", zombie.weak.size());
}

} // namespace

void AddZombie(scene::Scene& scene, ecs::Entity node, ecs::Entity model, std::string_view patrol, ZombieSetup setup) {
    ecs::World& world = scene.World();
    physics::PhysicsWorld& physics = scene.Physics();
    ecs::LocalTransform& transform = world.Get<ecs::LocalTransform>(node);
    // The legacy editor left zombies above the floor, where gravity used to bring them down.
    const glm::vec3 above = transform.translation + math::kUp * kFloorSearch;
    if (const std::optional<physics::RayHit> floor = physics.CastRay(above, -math::kUp, kFloorSearch + kFloorDrop)) {
        transform.translation = floor->position;
    }

    // A model whose root bone carries the travel across the ground (the manor's people, ADR-0148) plays in place:
    // the capsule moves it, as the hazmat zombie's clips, made in place, are.
    if (auto* animator = world.TryGet<animation::Animator>(model)) {
        static_cast<void>(animator->SetRootMotion("Root"));
    }

    Zombie zombie;
    zombie.model = model;
    zombie.ragdoll = std::move(setup.ragdoll);
    zombie.breed = &BreedOf(setup.creature);
    zombie.pack = std::move(setup.pack);
    zombie.wakes = std::move(setup.wakes);
    zombie.wakesAt = setup.wakesAt;
    // One that lies is seen where it lies: its wakes name only gets it up (ADR-0166).
    zombie.lies = setup.lies;
    zombie.lying = setup.lies;
    zombie.risesWithin = setup.risesWithin;
    if (zombie.lying) {
        Play(world, model, "get_up", {.loop = false, .speed = 0.0f, .fade = 0.0f, .restart = true});
    }
    zombie.asleep = !zombie.wakes.empty() && !zombie.lying;
    if (zombie.asleep && !world.Has<scene::RayVisibility>(node)) {
        world.Add<scene::RayVisibility>(node, scene::RayVisibility{false, false, false, false});
    }
    zombie.health = zombie.breed->health;
    zombie.home = setup.home.value_or(transform.translation);
    zombie.drops = std::move(setup.drops);
    zombie.dropsLift = setup.dropsLift;
    zombie.dies = std::move(setup.dies);
    if (zombie.breed->weakDamage > 0.0f) {
        FindWeakPoints(world, zombie);
    }
    // Each zombie its own: its choices, where it searches.
    zombie.seed = static_cast<std::uint32_t>(node.Index()) * 2654435761u + 7u;
    physics::CharacterConfig config;
    config.radius = zombie.breed->radius;
    config.height = zombie.breed->height;
    zombie.character = physics.AddCharacter(config, transform.translation);
    zombie.body = physics.CharacterBody(zombie.character);
    zombie.feet = transform.translation;
    zombie.previousFeet = zombie.feet;
    zombie.yaw = YawOf(transform.rotation * math::kForward);
    zombie.patrol = ParsePatrol(patrol, zombie.feet);
    // Each one starts its patrol at its own time.
    std::minstd_rand random{static_cast<std::uint32_t>(node.Index()) + 1U};
    zombie.timer = Random(random, 0.0f, kZombieWait);
    zombie.groanTime = Random(random, 1.0f, 6.0f);
    world.Add<Zombie>(node, std::move(zombie));
}

WeaponNumbers NumbersOf(WeaponKind weapon) {
    const WeaponSpec& spec = kWeapons[static_cast<std::size_t>(weapon)];
    return {.damage = spec.damage * spec.pellets, .magazine = spec.magazine};
}

void GiveRifle(Player& player) {
    WeaponState& rifle = player.weapons[static_cast<std::size_t>(WeaponKind::Rifle)];
    if (rifle.owned) {
        AddAmmo(player, WeaponKind::Rifle, kWeapons[static_cast<std::size_t>(WeaponKind::Rifle)].magazine);
        return;
    }
    rifle.owned = true;
    rifle.magazine = kWeapons[static_cast<std::size_t>(WeaponKind::Rifle)].magazine;
    if (!player.dead) {
        player.weapon = WeaponKind::Rifle;
        player.reloading = false;
        player.weaponBusy = kSwitchTime;
        player.switching = 0.0f;
    }
}

void AddAmmo(Player& player, WeaponKind weapon, int rounds) {
    WeaponState& state = player.weapons[static_cast<std::size_t>(weapon)];
    state.reserve = std::min(state.reserve + rounds, kWeapons[static_cast<std::size_t>(weapon)].maxReserve);
}

void DrawWeapon(Player& player) {
    if (!player.holstered) {
        return;
    }
    if (player.weaponHeld) {
        player.message = "message.weapon_held";
        player.messageTime = kHeldMessageTime;
        return;
    }
    player.drawWanted = true;
}

void FreeWeapon(Player& player) {
    player.weaponHeld = false;
    DrawWeapon(player);
}

namespace {

/// The player's breath (ADR-0192): winded after 4 s of running and a while after it ends (Wind), the voice's loop as
/// loud as that.
void Breathe(scene::Scene& scene, Player& player, Arsenal* arsenal, float delta) {
    Wind(player, delta);
    if (arsenal == nullptr || arsenal->breath.IsNull()) {
        return;
    }
    audio::SoundWorld& sounds = scene.Sounds();
    if (player.winded <= 0.0f || player.dead) {
        sounds.Stop(std::exchange(arsenal->breathing, {}));
        return;
    }
    if (!sounds.IsPlaying(arsenal->breathing)) {
        arsenal->breathing = sounds.Play(arsenal->breath, {.volume = 0.0f, .loop = true});
    }
    // Eased: it comes on as the run goes on, and dies away slowly once it ends.
    const float level = player.winded * player.winded * (3.0f - (2.0f * player.winded));
    sounds.SetVolume(arsenal->breathing, kBreathVolume * level);
}

} // namespace

void UpdateWeapons(scene::Scene& scene, ecs::Entity playerEntity, const input::InputState& input,
                   const input::ActionMap& actions, float delta) {
    ecs::World& world = scene.World();
    Player& player = world.Get<Player>(playerEntity);
    Arsenal* arsenal = world.TryGet<Arsenal>(playerEntity);
    player.weaponBusy = std::max(player.weaponBusy - delta, 0.0f);
    player.switching = std::min(player.switching + delta, kSwitchTime);
    player.hurtTime = std::max(player.hurtTime - delta, 0.0f);
    player.hurtMarker = std::max(player.hurtMarker - delta, 0.0f);
    Breathe(scene, player, arsenal, delta);
    player.barrelHeat = std::max(player.barrelHeat - delta, 0.0f);
    player.sinceShot = std::min(player.sinceShot + delta, 10.0f);
    const bool trigger = actions.IsDown(input, Fire) || actions.Value(input, FireTrigger) > 0.5f;
    if (!trigger) {
        player.drawnByTrigger = false;
    }
    bool fire = trigger && player.mayFire;
    // Hands full: firing throws what they hold (ADR-0073), and the gun waits for the trigger to come up.
    if (!player.dead && (player.held.IsValid() || player.throwPressed)) {
        player.throwPressed = player.throwPressed || (fire && player.held.IsValid());
        if (!fire) {
            player.throwPressed = false;
        }
        fire = false;
    }
    // The pull that drew the weapon fires nothing.
    fire = fire && !player.drawnByTrigger;
    std::optional<WeaponKind> wanted;
    bool next = false;
    if (actions.WasPressed(input, SelectHandgun)) {
        wanted = WeaponKind::Handgun;
    } else if (actions.WasPressed(input, SelectRifle)) {
        wanted = WeaponKind::Rifle;
    } else if (actions.WasPressed(input, NextWeapon) || input.WheelDelta().y != 0.0f) {
        next = true;
    }

    // Put away (ADR-0188): a pull of the trigger, with the hands free, draws it and fires nothing; so does a
    // weapon's button, which draws the one it names if it is carried, the one put away if not. It comes up as a
    // switch brings a weapon, once the camera is the player's again.
    if (player.holstered && !player.dead) {
        if (trigger && !player.held.IsValid() && !player.throwPressed) {
            DrawWeapon(player);
            player.drawnByTrigger = true;
        }
        if (wanted.has_value() || next) {
            if (wanted.has_value() && player.weapons[static_cast<std::size_t>(*wanted)].owned) {
                player.weapon = *wanted;
            }
            DrawWeapon(player);
            wanted.reset();
            next = false;
        }
        if (player.drawWanted && !scene.InCinematic()) {
            DAI_LOG_INFO("sandbox", "The weapon put away is drawn");
            player.holstered = false;
            player.drawWanted = false;
            player.reloading = false;
            player.weaponBusy = kSwitchTime;
            player.switching = 0.0f;
            if (arsenal != nullptr) {
                scene.Sounds().Play(arsenal->change, {.volume = kChangeVolume});
            }
        }
    }

    if (!player.dead && !player.holstered) {
        if (next) {
            wanted = player.weapon == WeaponKind::Handgun ? WeaponKind::Rifle : WeaponKind::Handgun;
        }
        if (wanted.has_value() && *wanted != player.weapon && player.weapons[static_cast<std::size_t>(*wanted)].owned) {
            player.weapon = *wanted;
            player.reloading = false;
            player.barrelHeat = 0.0f; // The weapon put away takes its smoke with it.
            player.weaponBusy = kSwitchTime;
            player.switching = 0.0f;
            if (arsenal != nullptr) {
                scene.Sounds().Play(arsenal->change, {.volume = kChangeVolume});
            }
        }

        const WeaponSpec& spec = kWeapons[static_cast<std::size_t>(player.weapon)];
        WeaponState& weapon = player.weapons[static_cast<std::size_t>(player.weapon)];
        if (player.reloading && player.weaponBusy <= 0.0f) {
            const int moved = std::min(spec.magazine - weapon.magazine, weapon.reserve);
            weapon.magazine += moved;
            weapon.reserve -= moved;
            player.reloading = false;
        }
        const bool reload = actions.WasPressed(input, Reload) || (fire && weapon.magazine == 0);
        if (player.weaponBusy <= 0.0f && !player.reloading) {
            if (fire && weapon.magazine > 0) {
                Shoot(scene, playerEntity, player, arsenal);
            } else if (reload && weapon.magazine < spec.magazine && weapon.reserve > 0) {
                StartReload(scene, player, arsenal);
            }
        }
        // A weapon found empty, as a save puts it back, shows its action held open (ADR-0177).
        if (arsenal != nullptr && weapon.magazine == 0 && !player.reloading && player.weaponBusy <= 0.0f) {
            const auto kind = static_cast<std::size_t>(player.weapon);
            if (!arsenal->open[kind] && HasClip(world, arsenal->models[kind], "empty")) {
                arsenal->open[kind] = true;
                Play(world, arsenal->models[kind], "empty", {.loop = false, .fade = 0.0f, .restart = true});
            }
        }
    }
    if (arsenal != nullptr) {
        PlaceWeapons(world, player, *arsenal);
    }
}

bool SendZombie(scene::Scene& scene, ecs::Entity playerEntity, float within,
                const std::function<bool(const glm::vec3&)>& unseen) {
    // Not one already in the room with her: it would be seen setting off.
    constexpr float kSentFrom = 8.0f;
    ecs::World& world = scene.World();
    const glm::vec3 feet = world.Get<Player>(playerEntity).feet;
    Zombie* sent = nullptr;
    float nearest = within;
    world.Each<Zombie>([&](ecs::Entity /*entity*/, Zombie& zombie) {
        const bool idle = zombie.state == ZombieState::Waiting || zombie.state == ZombieState::Patrolling;
        const float distance = glm::distance(zombie.feet, feet);
        if (!idle || zombie.asleep || zombie.lying || zombie.heard.has_value() || distance < kSentFrom ||
            distance >= nearest || !unseen(zombie.feet + (math::kUp * 1.2f))) {
            return;
        }
        sent = &zombie;
        nearest = distance;
    });
    if (sent == nullptr) {
        return false;
    }
    sent->heard = feet;
    return true;
}

void WakeZombies(scene::Scene& scene, ecs::Entity playerEntity, std::string_view name) {
    ecs::World& world = scene.World();
    const glm::vec3 playerFeet = world.Get<Player>(playerEntity).feet;
    std::vector<ecs::Entity> waiting;
    world.Each<Zombie>([&](ecs::Entity entity, const Zombie& zombie) {
        if ((zombie.asleep || zombie.lying) && zombie.wakes == name) {
            waiting.push_back(entity);
        }
    });
    DAI_LOG_INFO("sandbox", "'wake {}' wakes {} creature(s)", name, waiting.size());
    // Not inside Each: waking one touches other components.
    for (const ecs::Entity entity : waiting) {
        Zombie& zombie = world.Get<Zombie>(entity);
        // One that lay as dead gets up (ADR-0166).
        if (zombie.lying) {
            Rise(scene, zombie, playerFeet);
            continue;
        }
        Rouse(scene, entity, zombie);
        zombie.yaw = YawOf(playerFeet - zombie.feet);
        Alert(zombie, playerFeet);
        // The boss stands where he woke and roars, before he comes (ADR-0165).
        if (zombie.breed->rouses > 0.0f) {
            zombie.stagger = zombie.breed->rouses;
            Play(world, zombie.model, "wait", {.fade = 0.0f, .restart = true});
            if (const Arsenal* arsenal = world.TryGet<Arsenal>(playerEntity)) {
                scene.Sounds().Play(arsenal->moan, {.position = zombie.feet,
                                                    .volume = kZombieVoiceVolume,
                                                    .minDistance = 4.0f,
                                                    .maxDistance = 40.0f,
                                                    .pitch = zombie.breed->voicePitch});
                scene.ShowCaption(
                    {.text = std::string(zombie.breed->cry), .seconds = 3.0f, .position = zombie.feet, .reach = 40.0f});
            }
        }
    }
}

void UpdateZombies(scene::Scene& scene, ecs::Entity playerEntity, float step) {
    // How lit the player is (ADR-0070): the lamps around, and their own flashlight, which shows them.
    const Player& player = scene.World().Get<Player>(playerEntity);
    const glm::vec3 chest = player.feet + math::kUp * (player.eyeHeight * 0.7f);
    // The rays leave the player's own body out: from inside it, they would all stop there (ADR-0149).
    float exposure = scene::Exposure(scene::Illuminance(scene.World(), &scene.Physics(), chest, player.flashlight,
                                                        scene.Physics().CharacterBody(player.character)));
    if (player.flashlightOn) {
        exposure = std::max(exposure, 0.8f);
    }
    std::vector<ecs::Entity> zombies;
    std::vector<ecs::Entity> rising;
    // Those still asleep (ADR-0162) are not there yet. Those that lie as dead (ADR-0166) do nothing until the
    // player comes near enough, on their floor.
    scene.World().Each<Zombie>([&](ecs::Entity entity, const Zombie& zombie) {
        if (zombie.lying) {
            if (zombie.state != ZombieState::Dying && !player.dead && zombie.risesWithin > 0.0f &&
                std::abs(player.feet.y - zombie.feet.y) < 1.5f &&
                glm::distance(player.feet, zombie.feet) < zombie.risesWithin) {
                rising.push_back(entity);
            }
            return;
        }
        if (!zombie.asleep) {
            zombies.push_back(entity);
        }
    });
    for (const ecs::Entity entity : rising) {
        Rise(scene, scene.World().Get<Zombie>(entity), player.feet);
    }
    // Wounds bleed (ADR-0185), the dead's too, until they lie in their pool.
    const ParticleEffects* effects = nullptr;
    scene.World().Each<ParticleEffects>([&effects](ecs::Entity, const ParticleEffects& found) { effects = &found; });
    if (effects != nullptr) {
        scene.World().Each<Zombie>(
            [&](ecs::Entity /*entity*/, Zombie& zombie) { Bleed(scene, zombie, *effects, step); });
    }
    // Not inside Each: a zombie that hurts the player touches other components.
    for (const ecs::Entity entity : zombies) {
        Think(scene, playerEntity, scene.World().Get<Zombie>(entity), step, exposure);
    }
    // A dog that saw the player brings its pack (ADR-0149): those in earshot come to where it saw them.
    for (const ecs::Entity entity : zombies) {
        Zombie& caller = scene.World().Get<Zombie>(entity);
        if (!caller.calling) {
            continue;
        }
        caller.calling = false;
        for (const ecs::Entity other : zombies) {
            Zombie& member = scene.World().Get<Zombie>(other);
            if (other != entity && member.pack == caller.pack && member.state != ZombieState::Dying &&
                glm::distance(member.feet, caller.feet) < kPackCall) {
                member.lastSeen = caller.lastSeen;
                member.heard = caller.lastSeen;
                member.memory = kZombieMemory;
            }
        }
    }
}

void SaveZombies(scene::Scene& scene, scene::SaveData& data) {
    scene.World().Each<Zombie, scene::SaveKey>([&](ecs::Entity, const Zombie& zombie, const scene::SaveKey& key) {
        const std::string prefix = "zombie." + key.value;
        data.Put(prefix + ".feet", zombie.feet);
        data.Put(prefix + ".yaw", static_cast<double>(zombie.yaw));
        data.Put(prefix + ".health", static_cast<double>(zombie.health));
        data.Put(prefix + ".dead", zombie.state == ZombieState::Dying);
        if (!zombie.wakes.empty()) {
            data.Put(prefix + ".asleep", zombie.asleep);
        }
        if (zombie.lies) {
            data.Put(prefix + ".lying", zombie.lying);
        }
        // A corpse lies as it fell, or as it was falling (ADR-0131).
        const std::vector<math::Transform> bones = scene::RagdollBones(scene.World(), zombie.model);
        for (std::size_t bone = 0; bone < bones.size(); ++bone) {
            data.Put(std::format("{}.bone.{}.at", prefix, bone), bones[bone].translation);
            data.Put(std::format("{}.bone.{}.turn", prefix, bone), bones[bone].rotation);
        }
    });
}

namespace {

// Puts a dead zombie's bones back as a saved game kept them, frozen. False if it kept none.
bool LayCorpse(scene::Scene& scene, const Zombie& zombie, const scene::SaveData& data, const std::string& prefix) {
    ecs::World& world = scene.World();
    std::vector<math::Transform> bones;
    for (std::size_t bone = 0;; ++bone) {
        const std::optional<glm::vec3> at = data.Vector(std::format("{}.bone.{}.at", prefix, bone));
        const std::optional<glm::quat> turn = data.Rotation(std::format("{}.bone.{}.turn", prefix, bone));
        if (!at.has_value() || !turn.has_value()) {
            break;
        }
        bones.push_back({.translation = *at, .rotation = *turn});
    }
    if (bones.empty()) {
        return false;
    }
    const core::Result<void> laid = scene::LayRagdoll(world, zombie.model, bones);
    if (!laid) {
        DAI_LOG_WARNING("sandbox", "A saved corpse cannot lie down: {}", core::Format(laid.error()));
        return false;
    }
    return true;
}

} // namespace

void LoadZombies(scene::Scene& scene, const scene::SaveData& data) {
    ecs::World& world = scene.World();
    std::vector<ecs::Entity> zombies;
    world.Each<Zombie>([&zombies](ecs::Entity entity, const Zombie&) { zombies.push_back(entity); });
    for (const ecs::Entity entity : zombies) {
        const scene::SaveKey* key = world.TryGet<scene::SaveKey>(entity);
        if (key == nullptr) {
            continue;
        }
        Zombie& zombie = world.Get<Zombie>(entity);
        const std::string prefix = "zombie." + key->value;
        // One that had woken when the game was saved is awake (ADR-0162): where the save has it, below.
        if (zombie.asleep && !data.Flag(prefix + ".asleep").value_or(true)) {
            Rouse(scene, entity, zombie);
        }
        // One that had got up (ADR-0166) stands.
        if (zombie.lying && !data.Flag(prefix + ".lying").value_or(true)) {
            zombie.lying = false;
            Play(world, zombie.model, "wait", {.fade = 0.0f, .restart = true});
        }
        const bool dead = data.Flag(prefix + ".dead").value_or(false);
        if (dead) {
            // Dead where it fell, lying as it lay (ADR-0131); a save from before ragdolls plays the die clip.
            StopZombie(scene, zombie);
            if (!LayCorpse(scene, zombie, data, prefix)) {
                Play(world, zombie.model, "die", {.loop = false, .fade = 0.0f, .restart = true});
            }
        } else {
            zombie.health = static_cast<int>(data.Number(prefix + ".health").value_or(zombie.health));
        }
        // The breed its health makes it (ADR-0165), with a weak point burst for each change; a corpse has none.
        const Breed& now = BreedAt(*zombie.breed, zombie.health);
        const std::size_t burst =
            dead ? zombie.weak.size() : static_cast<std::size_t>(ChangesBetween(*zombie.breed, now));
        for (std::size_t index = 0; index < std::min(burst, zombie.weak.size()); ++index) {
            Burst(scene, zombie, index, nullptr);
        }
        zombie.breed = &now;
        zombie.yaw = static_cast<float>(data.Number(prefix + ".yaw").value_or(zombie.yaw));
        if (const std::optional<glm::vec3> feet = data.Vector(prefix + ".feet")) {
            zombie.feet = *feet;
            zombie.previousFeet = *feet;
            if (!zombie.character.IsNull()) {
                scene.Physics().SetCharacterPosition(zombie.character, *feet);
            }
        }
        if (dead) {
            // What it dropped lies where it died, if nobody took it.
            PlaceDrop(scene, zombie);
        }
        zombie.state = zombie.state == ZombieState::Dying ? ZombieState::Dying : ZombieState::Waiting;
        zombie.timer = kZombieWait;
        zombie.memory = 0.0f;
        zombie.path.clear();
    }
}

Threat ZombieThreat(scene::Scene& scene, const glm::vec3& feet) {
    Threat threat;
    scene.World().Each<Zombie>([&](ecs::Entity /*entity*/, const Zombie& zombie) {
        if (zombie.asleep || zombie.lying) {
            return;
        }
        const float distance = glm::distance(zombie.feet, feet);
        float tension = 0.0f;
        if (Hunting(zombie.state)) {
            ++threat.hunting;
            tension = 0.55f + 0.45f * (1.0f - std::clamp(distance / 20.0f, 0.0f, 1.0f));
        } else if (zombie.state != ZombieState::Dying) {
            tension = 0.3f * (1.0f - std::clamp(distance / 15.0f, 0.0f, 1.0f));
        }
        threat.tension = std::max(threat.tension, tension);
    });
    return threat;
}

std::vector<glm::vec3> ZombiePlaces(scene::Scene& scene) {
    std::vector<glm::vec3> places;
    scene.World().Each<Zombie>([&places](ecs::Entity /*entity*/, const Zombie& zombie) {
        if (zombie.state != ZombieState::Dying) {
            places.push_back(zombie.feet);
        }
    });
    return places;
}

std::vector<AimTarget> AimTargets(scene::Scene& scene, const glm::vec3& eye, physics::BodyId ignore) {
    std::vector<AimTarget> targets;
    const physics::PhysicsWorld& physics = scene.Physics();
    scene.World().Each<Zombie>([&](ecs::Entity, const Zombie& zombie) {
        if (zombie.asleep || zombie.state == ZombieState::Dying) {
            return;
        }
        const glm::vec3 point = zombie.feet + (math::kUp * (zombie.breed->height * kAimHeight));
        const glm::vec3 toward = point - eye;
        const float distance = glm::length(toward);
        if (distance < 0.1f || distance > kAimAssistRange) {
            return;
        }
        // Not through a wall, nor through another of them.
        const std::optional<physics::RayHit> hit = physics.CastRay(eye, toward / distance, distance + 0.5f, ignore);
        if (hit.has_value() && hit->body == zombie.body) {
            targets.push_back({.point = point, .radius = zombie.breed->radius});
        }
    });
    return targets;
}

bool IsZombie(scene::Scene& scene, physics::BodyId body) {
    bool found = false;
    scene.World().Each<Zombie>([&](ecs::Entity, const Zombie& zombie) { found = found || zombie.body == body; });
    return found;
}

void HideWeapons(scene::Scene& scene, ecs::Entity playerEntity) {
    ecs::World& world = scene.World();
    const Arsenal* arsenal = world.TryGet<Arsenal>(playerEntity);
    if (arsenal == nullptr) {
        return;
    }
    for (const ecs::Entity model : arsenal->models) {
        if (auto* transform = world.TryGet<ecs::LocalTransform>(model)) {
            transform->scale = glm::vec3(0.0f);
        }
    }
    ecs::PropagateTransforms(world);
}

void PlacePieces(scene::Scene& scene) {
    ecs::World& world = scene.World();
    const physics::PhysicsWorld& physics = scene.Physics();
    world.Each<SeveredPiece, ecs::LocalTransform>(
        [&physics](ecs::Entity, const SeveredPiece& piece, ecs::LocalTransform& transform) {
            const glm::mat4 box = glm::translate(glm::mat4(1.0f), physics.BodyPosition(piece.body)) *
                                  glm::mat4_cast(physics.BodyRotation(piece.body));
            transform = TransformOf(box * piece.offset);
        });
}

void PlaceZombies(scene::Scene& scene) {
    PlacePieces(scene);
    const float alpha = scene.FixedAlpha();
    scene.World().Each<Zombie, ecs::LocalTransform>(
        [alpha](ecs::Entity /*entity*/, const Zombie& zombie, ecs::LocalTransform& transform) {
            transform.translation = glm::mix(zombie.previousFeet, zombie.feet, alpha);
            transform.rotation = glm::angleAxis(zombie.yaw, math::kUp);
        });
}

} // namespace sandbox
