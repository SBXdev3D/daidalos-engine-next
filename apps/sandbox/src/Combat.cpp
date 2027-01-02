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
#include <daidalos/scene/Hair.hpp>
#include <daidalos/scene/Hunters.hpp>
#include <daidalos/scene/Ladders.hpp>
#include <daidalos/scene/Links.hpp>
#include <daidalos/scene/Ragdolls.hpp>

#include <game/world/Ladders.hpp>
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
#include <functional>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "Balance.hpp"
#include "Breeds.hpp"
#include "Grab.hpp"
#include "HerBody.hpp"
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
    /// Its action worked by hand after each shot (ADR-0237), as long as the "fire" clip that shows it; none is part of
    /// the shot.
    const char* boltSound;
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
    /// Seconds from a shot to its case leaving, where hands work the action (ADR-0237): the bolt drawn back throws it.
    /// Without hands, and with an action that works itself, it leaves at the shot.
    float ejects;
};

// The handgun is the project's own (ADR-0177, daidalos-engine-next-scripts/make_pistol.py): a compact 9 mm pistol
// with a magazine of fifteen, whose slide, trigger and magazine move by its clips. The rifle is Poly Haven's
// (fetch_showcase_props.py), at its real size: a bolt action, which replaced the legacy shotgun. It holds five
// rounds, fires one at a time, slowly, and kills a zombie with one hit. The shots are still the legacy handgun's and
// shotgun's; the handgun's reloads (ADR-0192), the rifle's bolt and its reload (ADR-0237) are recorded, on the times of
// their clips.
constexpr std::array<WeaponSpec, kWeaponKinds> kWeapons{{
    {.model = "Shared/Weapons/pistol_9mm/pistol_9mm.gltf",
     .fireSound = "handgun_fire.wav",
     .reloadSound = "handgun_reload.wav",
     .reloadEmptySound = "handgun_reload_empty.wav",
     .boltSound = nullptr,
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
     .puffs = 0,
     .ejects = 0.0f},
    {.model = "Shared/Props/bolt_action_rifle_7_62/bolt_action_rifle_7_62.gltf",
     .fireSound = "rifle_fire.wav",
     .reloadSound = "rifle_reload.wav",
     .reloadEmptySound = "rifle_reload_empty.wav",
     .boltSound = "rifle_bolt.wav",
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
     .puffs = 6,
     .ejects = 0.64f},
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
// A voice's hurt_<n>.wav are looked for up to this one.
constexpr int kMostHurts = 8;
constexpr float kZombieVoiceVolume = 2.0f; // +6 dB
// Smoke from a hot barrel (ADR-0053): wisps per second while it has this many seconds of smoke or more, fewer
// as it cools, and no more than this many seconds of it however fast the shots come.
constexpr float kBarrelSmokeRate = 30.0f;
constexpr float kBarrelSmokeFull = 1.0f;
constexpr float kBarrelSmokeMost = 4.0f;

// Faster than the original's 0.7 m/s, for a faster game (docs/DEMO.md). The walk clip speeds up with it.
// How fast the zombie's walk clip walks: Quaternius' zombie walk, 1.4 m in 1.33 s, on legs 1.1 times longer
// (daidalos-engine-next-scripts/make_hazmat_zombie.py).
constexpr float kZombieReachMargin = 0.4f; // A strike still lands on a player stepping back this far.
// Seconds per strike: the length of its clip, as the original waited for the clip to end.
constexpr float kZombieFade = 0.25f;
// The head (ADR-0214): seconds to turn to something, and to follow what moves; how far it turns, and how far behind it
// something is left to the body, in radians.
constexpr float kLookSeconds = 0.45f;
constexpr float kLookEven = 0.12f;
constexpr float kLookMost = 1.05f;
constexpr float kLookBehind = 1.9f;
constexpr float kGravity = 7.0f;
constexpr float kFloorSearch = 0.5f; // Meters above a zombie where its floor is looked for.
constexpr float kFloorDrop = 20.0f;  // Meters below it.

constexpr float kZombieFlinch = 0.3f; // Seconds a wound stops a zombie.
constexpr float kDeadMessageTime = 3600.0f;
// Seconds the player says why the weapon stays put away (ADR-0191).
constexpr float kHeldMessageTime = 2.5f;
// And what she says of one that gets up again (ADR-0221).
constexpr float kRisesMessage = 4.0f;

/// A cut end of a model, and what shows it (ADR-0227): the renderer is kept here while it is out of sight.
struct CutMesh {
    ecs::Entity entity;
    CutEnd end;
    scene::SkinnedMeshRenderer renderer;
};

/// ECS component on a zombie's level node, whose child is the model: its body. Its mind is the engine's scene::Hunter
/// (ADR-0202), on the same node.
struct Zombie {
    ecs::Entity model;
    /// What it is (ADR-0149): one of the dead, or a dog.
    const Breed* breed = &BreedOf({});
    /// Its pack: the others it calls when it sees the player (none: it hunts alone).
    std::string pack;
    /// What wakes it, whether it still waits for that, and where it stands when it wakes (ADR-0162).
    std::string wakes;
    bool asleep = false;
    /// A scene has it (ADR-0246): it neither thinks nor moves by itself.
    bool acting = false;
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
    int health = 50;
    float swing = 0.0f;
    bool struck = false;
    /// What its head turns to, and how much.
    glm::vec3 lookAt{0.0f};
    float look = 0.0f;
    float yaw = 0.0f;
    /// The way it faced before the last fixed step: it is drawn turning in between (ADR-0214).
    float previousYaw = 0.0f;
    glm::vec3 previousFeet{0.0f};
    glm::vec3 feet{0.0f};
    /// As the player's (ADR-0217): how far it went by itself in the last fixed step, and how far floors carried it.
    glm::vec3 walked{0.0f};
    glm::vec3 carried{0.0f};
    glm::vec3 previousCarried{0.0f};
    float verticalSpeed = 0.0f;
    float groanTime = 0.0f;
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
    /// Seconds since its head burst, below 0 with its head on or once its neck bleeds no more; and the parts of a drop
    /// that its neck owes (ADR-0232).
    float headless = -1.0f;
    float jetOwed = 0.0f;
    float wellOwed = 0.0f;
    /// Seconds a body whose head burst still stands before it falls; 0 with none to come (ADR-0232).
    float topples = 0.0f;
    /// Damage each part has taken, and the parts it has lost (ADR-0147).
    std::array<float, kBodyParts> partDamage{};
    std::array<bool, kBodyParts> severed{};
    /// The flesh at its cuts, shown once what was beyond it is gone (ADR-0227).
    std::vector<CutMesh> cuts;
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
    /// Felled, the seconds until it gets up again (ADR-0221; below 0: it stays down), and whether it fell before: it
    /// counts among the dead the first time only.
    float rests = -1.0f;
    std::optional<float> restsFor;
    bool fell = false;
    /// It holds the player (ADR-0222). Thrown off, the seconds it still goes backwards.
    bool holds = false;
    /// Its arms, for an ankle it catches (ADR-0243): their IK chains, where it is or was, and how much they are there.
    std::array<std::optional<std::size_t>, 2> arms;
    glm::vec3 clasped{0.0f};
    float clasps = 0.0f;
    float thrown = 0.0f;
    /// The door it bangs on, and how far through a blow it is; below 0 it draws back for the next.
    ecs::Entity door;
    float bang = 0.0f;
    bool banged = false;
    int blows = 0;
    /// The ways off the mesh its body can take (ADR-0224); whether it is on one now, and where that one starts: a save
    /// made meanwhile has it there. On a ladder, whether it goes up.
    navigation::NavWays ways = navigation::kNoWays;
    bool crossing = false;
    glm::vec3 crossesFrom{0.0f};
    bool goesUp = true;
};

// The grab (ADR-0222): from how near it takes hold, how near it stands holding, how fast it comes that near, and the
// seconds before anything takes hold of her again.
constexpr float kGrabReach = 1.25f;
constexpr float kGrabFacing = 0.7f;
constexpr float kHoldsAt = 0.62f; // Against her: the two bodies touch at 0.6.
constexpr float kHoldsPull = 5.0f;
// Forced back by a push (ADR-0238), and by how far she is from free, in metres, and the seconds a push lasts.
constexpr float kForcedBack = 0.11f;
constexpr float kFreeBack = 0.07f;
constexpr float kForcedFor = 0.3f;
// The seconds between two efforts of hers that are heard, however fast she pushes.
constexpr float kStrainEvery = 0.55f;
constexpr float kGrabRest = 4.0f;
// An ankle caught from under a ladder (ADR-0243): how near it stands to who hangs over it, the share of a bite that its
// pulls take, how fast its hands get there and let go, as rates, and how far its shoulders go after them.
constexpr float kPullsAt = 0.3f;
constexpr float kPullHurts = 0.5f;
constexpr float kClaspRate = 9.0f;
constexpr float kClaspShoulders = 0.14f;
// Thrown off it goes back, and staggers: long enough to run, or for two shots. When it lets go by itself, less.
constexpr float kThrownFor = 0.35f;
constexpr float kThrownSpeed = 2.6f;
constexpr float kThrownStagger = 1.8f;
constexpr float kLetsGoStagger = 1.1f;
// The blade in its neck, and the flash: how long each stops it, and how far a flash blinds.
constexpr float kStabbed = 2.8f;
constexpr float kBlinded = 5.0f;
constexpr float kBlinds = 5.0f;
constexpr float kFlashShines = 0.22f;
constexpr float kFlashNoise = 20.0f;
// Losing a leg, it goes down on its hands.
constexpr float kDropsFor = 1.0f;
// A door shut in its face (ADR-0222): from how near it bangs, the seconds a blow takes and those to the next, and how
// long it remembers why it stands there, a door that will not give apart.
constexpr float kBangReach = 1.15f;
constexpr float kBangSwing = 1.0f;
constexpr float kBangRest = 0.45f;
constexpr float kBangAt = 0.5f;
constexpr float kBangKeeps = 8.0f;
// Blows it strikes on a door for a noise alone, before it gives up.
constexpr int kNoiseBangs = 3;

// Metres a dog's call carries to its pack.
constexpr float kPackCall = 30.0f;

// The limp each point of damage to the legs adds, and the most a limp slows a zombie.
constexpr float kLimpPerDamage = 0.02f;
constexpr float kSlowestLimp = 0.45f;

/// How fast its legs still carry it, from its limp (ADR-0146).
[[nodiscard]] float Limping(const Zombie& zombie) {
    return 1.0f - ((1.0f - kSlowestLimp) * zombie.limp);
}

/// How its breed senses and hunts (ADR-0202).
[[nodiscard]] scene::HunterTraits TraitsOf(const Breed& breed) {
    return {.eye = breed.eye, .nightSight = breed.nightSight, .cunning = breed.cunning, .leash = breed.leash};
}

/// ECS component on the player: the sounds of the fight, and the weapons held in view.
struct Arsenal {
    std::array<audio::ClipHandle, kWeaponKinds> fire;
    std::array<audio::ClipHandle, kWeaponKinds> reload;
    std::array<audio::ClipHandle, kWeaponKinds> reloadEmpty;
    std::array<audio::ClipHandle, kWeaponKinds> bolt;
    /// Seconds to a case that the bolt will throw (ADR-0237); below 0, none.
    float caseIn = -1.0f;
    audio::ClipHandle change;
    /// The player's voice (ADR-0192): hurt, one of these in turn at random, never the same twice; killed. Her breath is
    /// her body's (ADR-0236).
    std::vector<audio::ClipHandle> hurts;
    std::size_t lastHurt = 0;
    audio::ClipHandle die;
    audio::ClipHandle moan;
    /// A body that drops from above onto the floor (ADR-0224).
    audio::ClipHandle land;
    /// Heavy, wet hits: a head that bursts (ADR-0232).
    std::array<audio::ClipHandle, 3> bursts;
    std::array<audio::ClipHandle, 3> groans;
    std::array<ecs::Entity, kWeaponKinds> models;
    /// Emits the smoke of a hot barrel at the muzzle of the weapon in hand, as the camera's child.
    ecs::Entity barrelSmoke;
    /// Whether each weapon shows its action held open on an empty magazine (ADR-0177), by its "empty" clip.
    std::array<bool, kWeaponKinds> open{};
    std::minstd_rand random;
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

/// The animator of a model, one that fell too: its ragdoll keeps it.
const animation::Animator* AnimatorOf(const ecs::World& world, ecs::Entity model) {
    if (const auto* animator = world.TryGet<animation::Animator>(model)) {
        return animator;
    }
    const auto* ragdoll = world.TryGet<scene::Ragdoll>(model);
    return ragdoll != nullptr && ragdoll->animator.has_value() ? &*ragdoll->animator : nullptr;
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

/// How fast a body wanders: as its walk was made, not too slow to get anywhere.
float StrollsAt(const ecs::World& world, ecs::Entity model, const Breed& breed) {
    constexpr float kSlowest = 0.3f;
    const animation::Animator* animator = AnimatorOf(world, model);
    const animation::Footwork* footwork = animator != nullptr ? animator->Feet() : nullptr;
    const float made = footwork != nullptr ? footwork->SpeedOf(breed.walks) : 0.0f;
    return made > 0.0f ? std::clamp(made, kSlowest, breed.strollSpeed) : breed.strollSpeed;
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
    if (player.dead || player.unharmed) {
        return;
    }
    // On the hard difficulty a blow takes more (ADR-0167).
    damage = BlowTaken(damage, player.hard);
    Arsenal* arsenal = world.TryGet<Arsenal>(playerEntity);
    // Armor takes half of each wound, for as long as it lasts.
    const int absorbed = std::min(player.armor, damage / 2);
    player.armor -= absorbed;
    player.health -= damage - absorbed;
    // Nobody holds on to a ladder through a blow (ADR-0240).
    // One that pulls at her ankle has to pull her off (ADR-0243).
    player.knockedOff = player.climbing && !(player.grab.has_value() && player.grab->foot.has_value());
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
    Say(player, "message.dead", kDeadMessageTime);
    if (arsenal != nullptr) {
        SilenceHerBody(scene, playerEntity);
        scene.Sounds().Play(arsenal->die, {.volume = kDieVolume});
    }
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

/// Whether a model has a clip.
bool HasClip(const ecs::World& world, ecs::Entity model, std::string_view clip) {
    const animation::Animator* animator = world.TryGet<animation::Animator>(model);
    return animator != nullptr && animator->Clips().Find(clip).has_value();
}

// The seconds the dead take to gather themselves from how they lie.
constexpr float kGathers = 0.6f;

/// How one that the level laid down lies, and how it gets up from there.
struct Lying {
    std::string_view clip;
    std::string_view up;
};

/// By its model's clips (ADR-0233): limp on its front or on its back, or else as its get-up clip begins.
Lying LyingOf(const ecs::World& world, ecs::Entity model) {
    if (HasClip(world, model, "lie_front") && HasClip(world, model, "get_up_front")) {
        return {.clip = "lie_front", .up = "get_up_front"};
    }
    return {.clip = HasClip(world, model, "lie") ? "lie" : "get_up", .up = "get_up"};
}

// One that lay as dead gets up (ADR-0166): it does nothing else for as long as its clip takes, then comes for the
// player.
void Rise(scene::Scene& scene, Zombie& zombie, scene::Hunter& hunter, const glm::vec3& playerFeet) {
    ecs::World& world = scene.World();
    if (!zombie.lying) {
        return;
    }
    zombie.lying = false;
    float seconds = 1.5f;
    const Lying lay = LyingOf(world, zombie.model);
    if (const auto* animator = world.TryGet<animation::Animator>(zombie.model)) {
        if (const std::optional<std::size_t> clip = animator->Clips().Find(lay.up)) {
            seconds = animator->Clips().clips[*clip].duration;
        }
    }
    zombie.stagger = std::max(zombie.stagger, seconds);
    Play(world, zombie.model, lay.up, {.loop = false, .fade = lay.clip == lay.up ? 0.0f : kGathers, .restart = true});
    scene::Alert(hunter, playerFeet);
    DAI_LOG_INFO("sandbox", "One that lay at {:.1f} {:.1f} {:.1f} gets up", zombie.feet.x, zombie.feet.y,
                 zombie.feet.z);
}

// No longer a walker: it does not block the way or the shots, and it thinks no more.
void StopZombie(scene::Scene& scene, Zombie& zombie, scene::Hunter& hunter) {
    hunter.state = scene::HunterState::Dying;
    zombie.health = 0;
    zombie.holds = false;
    zombie.door = {};
    if (!zombie.character.IsNull()) {
        scene.Physics().RemoveCharacter(zombie.character);
    }
    zombie.character = {};
    zombie.body = {};
    zombie.previousFeet = zombie.feet;
    zombie.walked = glm::vec3(0.0f);
    zombie.previousCarried = zombie.carried;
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

// How a body that lies gets up: on its back, and on its front (ADR-0221).
constexpr std::array<std::string_view, 2> kWaysUp{"get_up", "get_up_front"};
// How fast the dead get up, over their clips.
constexpr float kRisesAt = 0.75f;

/// Whether it can go on without a leg (ADR-0222): its breed does, and its model has the clips for it.
bool Crawls(const ecs::World& world, const Zombie& zombie) {
    const Breed* legless = zombie.breed->legless;
    const animation::Animator* animator = AnimatorOf(world, zombie.model);
    return legless != nullptr && animator != nullptr && animator->Clips().Find(legless->walks).has_value();
}

navigation::NavWays WaysFor(ecs::World& world, const Zombie& zombie);

/// It goes down on its hands, and is another breed from here on.
void GoDown(scene::Scene& scene, Zombie& zombie, scene::Hunter& hunter) {
    zombie.breed = zombie.breed->legless;
    zombie.ways = WaysFor(scene.World(), zombie);
    zombie.lying = false;
    zombie.leaping = false;
    zombie.holds = false;
    zombie.door = {};
    zombie.limp = 0.0f;
    zombie.flinch = 0.0f;
    if (!zombie.character.IsNull()) {
        static_cast<void>(scene.Physics().SetCharacterHeight(zombie.character, zombie.breed->height));
    }
    if (hunter.state == scene::HunterState::Attacking) {
        hunter.state = scene::HunterState::Chasing;
    }
    zombie.stagger = std::max(kDropsFor, ClipLength(scene.World(), zombie.model, "fall_front"));
    Play(scene.World(), zombie.model, "fall_front", {.loop = false, .fade = 0.15f, .restart = true});
    DAI_LOG_INFO("sandbox", "One without a leg crawls on at {:.1f} {:.1f} {:.1f}", zombie.feet.x, zombie.feet.y,
                 zombie.feet.z);
}

/// Whether one that falls now gets up again: it has its head and its legs, and a body that can.
bool GetsUpAgain(const ecs::World& world, const Zombie& zombie) {
    const auto lost = [&zombie](BodyPart part) { return zombie.severed[static_cast<std::size_t>(part)]; };
    if (zombie.restsFor.value_or(zombie.breed->restsFor) <= 0.0f || zombie.ragdoll.empty() || lost(BodyPart::Head) ||
        lost(BodyPart::ThighLeft) || lost(BodyPart::ThighRight) || lost(BodyPart::ShinLeft) ||
        lost(BodyPart::ShinRight)) {
        return false;
    }
    const animation::Animator* animator = AnimatorOf(world, zombie.model);
    return animator != nullptr && std::ranges::all_of(kWaysUp, [animator](std::string_view clip) {
               return animator->Clips().Find(clip).has_value();
           });
}

/// The ways its breed takes that its body has the bones and the clips for (ADR-0224).
navigation::NavWays WaysFor(ecs::World& world, const Zombie& zombie) {
    using navigation::NavWay;
    auto* animator = world.TryGet<animation::Animator>(zombie.model);
    if (animator == nullptr || zombie.breed->ways == navigation::kNoWays) {
        return navigation::kNoWays;
    }
    const auto has = [animator](std::initializer_list<std::string_view> clips) {
        return std::ranges::all_of(
            clips, [animator](std::string_view clip) { return animator->Clips().Find(clip).has_value(); });
    };
    navigation::NavWays able = navigation::kNoWays;
    able |= animator->Climber() != nullptr || animator->SetClimber() ? navigation::WayBit(NavWay::Ladder) : 0;
    able |= has({"climb_over"}) ? navigation::WayBit(NavWay::Window) : 0;
    able |= has({"climb_over", "fall", "land"}) ? navigation::WayBit(NavWay::Drop) : 0;
    able |= has({"fall_front", "crawl", "get_up_front"}) ? navigation::WayBit(NavWay::Crawl) : 0;
    return able & zombie.breed->ways;
}

/// It is on no link any more: it stands, or falls, where it is.
void LeaveLink(scene::Scene& scene, ecs::Entity entity, Zombie& zombie) {
    ecs::World& world = scene.World();
    if (world.Has<scene::Climber>(entity)) {
        world.Remove<scene::Climber>(entity);
        if (auto* animator = world.TryGet<animation::Animator>(zombie.model)) {
            animator->SetClimb({});
        }
    }
    if (world.Has<scene::Crosser>(entity)) {
        world.Remove<scene::Crosser>(entity);
        if (!zombie.character.IsNull()) {
            static_cast<void>(scene.Physics().SetCharacterHeight(zombie.character, zombie.breed->height));
        }
    }
    zombie.crossing = false;
}

// How long a body stands once its head has burst (ADR-0232), and what keeps one from it.
constexpr float kStandsHeadless = 1.1f;

bool StandsHeadless(const ecs::World& world, const Zombie& zombie, const glm::vec3& velocity) {
    const auto lost = [&zombie](BodyPart part) { return zombie.severed[static_cast<std::size_t>(part)]; };
    return zombie.headless >= 0.0f && !zombie.ragdoll.empty() && !zombie.fell && !zombie.lying && !zombie.asleep &&
           !zombie.crossing && !zombie.leaping && !zombie.breed->prone && std::abs(velocity.y) < 0.5f &&
           !lost(BodyPart::ThighLeft) && !lost(BodyPart::ThighRight) && !lost(BodyPart::ShinLeft) &&
           !lost(BodyPart::ShinRight) && HasClip(world, zombie.model, "hit_head");
}

/// The body goes limp, or plays its death if it has nothing to fall with.
void GoLimp(scene::Scene& scene, const Zombie& zombie, const glm::vec3& velocity) {
    core::Result<void> fell = zombie.ragdoll.empty()
                                  ? core::Result<void>(core::MakeError(core::ErrorCode::NotFound, "sandbox", ""))
                                  : scene.StartRagdoll(zombie.model, zombie.ragdoll, velocity);
    if (!fell) {
        if (!zombie.ragdoll.empty()) {
            DAI_LOG_WARNING("sandbox", "A zombie cannot fall: {}", core::Format(fell.error()));
        }
        Play(scene.World(), zombie.model, "die", {.loop = false, .fade = 0.1f, .restart = true});
    }
}

/// A headless body that stands falls once its time is up.
void Topple(scene::Scene& scene, Zombie& zombie, float step) {
    if (zombie.topples <= 0.0f) {
        return;
    }
    zombie.topples -= step;
    if (zombie.topples <= 0.0f && !scene.World().Has<scene::Ragdoll>(zombie.model)) {
        GoLimp(scene, zombie, glm::vec3(0.0f));
    }
}

// The body falls as a ragdoll, going on as it went (ADR-0131), heard as it hits what it falls on; or, for a model
// without one, plays its die clip where it stands. Its weak points burst, what it carried lies where it fell, and
// its death's sequence plays (ADR-0165).
// One of the dead gets up again after a while, unless it falls for good (ADR-0221).
void Kill(scene::Scene& scene, Zombie& zombie, scene::Hunter& hunter, Arsenal* arsenal, bool forGood = false) {
    const glm::vec3 velocity = zombie.character.IsNull() ? glm::vec3(0.0f)
                                                         : scene.Physics().CharacterVelocity(zombie.character) +
                                                               scene.Physics().CharacterCarry(zombie.character);
    const bool stands = StandsHeadless(scene.World(), zombie, velocity);
    StopZombie(scene, zombie, hunter);
    if (!forGood && GetsUpAgain(scene.World(), zombie)) {
        // Each its own time, from who it is and where it falls.
        const std::uint32_t seed =
            hunter.seed + static_cast<std::uint32_t>(std::lround(std::abs(zombie.feet.x) * 1000.0f));
        std::minstd_rand random{seed}; // NOSONAR
        zombie.rests =
            zombie.restsFor.has_value() ? *zombie.restsFor : zombie.breed->restsFor * Random(random, 1.0f, 2.0f);
    }
    const ParticleEffects* effects = nullptr;
    scene.World().Each<ParticleEffects>([&effects](ecs::Entity, const ParticleEffects& found) { effects = &found; });
    for (std::size_t index = 0; index < zombie.weak.size(); ++index) {
        Burst(scene, zombie, index, effects);
    }
    // What it carried and what its death plays, the first time only.
    if (std::exchange(zombie.fell, true)) {
        zombie.drops.clear();
        zombie.dies.clear();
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
    if (stands) {
        // The neck spurts over a body still on its feet, which reels.
        zombie.topples = kStandsHeadless;
        Play(scene.World(), zombie.model, "hit_head", {.loop = false, .speed = 0.6f, .fade = 0.1f, .restart = true});
    } else {
        GoLimp(scene, zombie, velocity);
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
    const auto* animator = AnimatorOf(world, zombie.model);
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

// Where a bone was last drawn, whether its clips or a ragdoll put it there.
glm::vec3 BonePlace(const ecs::World& world, const animation::Animator& animator, std::uint32_t bone) {
    const ecs::Entity target = animator.Targets()[bone];
    const auto* placed = world.IsAlive(target) ? world.TryGet<ecs::WorldTransform>(target) : nullptr;
    return placed != nullptr ? glm::vec3(placed->matrix[3]) : glm::vec3(0.0f, -1000.0f, 0.0f);
}

// Where one that lies on the floor (ADR-0166) can be shot: its capsule stands over it, and a shot at the body on
// the floor would pass it by. Each of its bones, as a point a shot finds from every side.
constexpr float kLyingRadius = 0.2f;

std::vector<WeakPoint> LyingPoints(ecs::World& world, const Zombie& zombie) {
    std::vector<WeakPoint> points;
    const auto* animator = AnimatorOf(world, zombie.model);
    if (animator == nullptr) {
        return points;
    }
    for (const std::uint32_t bone : AnimatedBones(animator->Clips())) {
        points.push_back({.middle = BonePlace(world, *animator, bone), .radius = kLyingRadius});
    }
    return points;
}

Strike StrikeOf(ecs::World& world, const Zombie& zombie, const glm::vec3& point, const glm::vec3& along) {
    const auto* animator = AnimatorOf(world, zombie.model);
    if (animator == nullptr) {
        return {};
    }
    const animation::ClipSet& clips = animator->Clips();
    const std::vector<std::uint32_t> bones = AnimatedBones(clips);
    std::vector<glm::vec3> joints;
    joints.reserve(bones.size());
    for (const std::uint32_t bone : bones) {
        joints.push_back(BonePlace(world, *animator, bone));
    }
    const std::int64_t nearest = JointShot(joints, point, along);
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

// A head that bursts (ADR-0232): what flies out of it, some of it on along the shot; and what its neck lets out a
// second, at a beat of the heart and between them.
constexpr std::uint32_t kBurstMist = 45;
constexpr std::uint32_t kBurstBlood = 160;
constexpr std::uint32_t kBurstDrops = 140;
constexpr std::uint32_t kBurstFlesh = 44;
constexpr std::uint32_t kBurstSkull = 14;
constexpr float kJetDrops = 1600.0f;
constexpr float kWellDrops = 90.0f;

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

/// Takes the cut ends of a model instance (ADR-0227) out of sight, and gives them, to show those that are to be seen.
std::vector<CutMesh> TakeCutEnds(ecs::World& world, ecs::Entity root) {
    std::vector<std::pair<ecs::Entity, CutEnd>> nodes;
    world.Each<scene::NodeName>([&](ecs::Entity entity, const scene::NodeName& name) {
        if (const std::optional<CutEnd> end = CutEndOf(name.value); end && world.IsDescendantOf(entity, root)) {
            nodes.emplace_back(entity, *end);
        }
    });
    std::vector<CutMesh> cuts;
    if (nodes.empty()) {
        return cuts;
    }
    world.Each<scene::SkinnedMeshRenderer>([&](ecs::Entity entity, const scene::SkinnedMeshRenderer& renderer) {
        for (const auto& [node, end] : nodes) {
            if (entity == node || world.IsDescendantOf(entity, node)) {
                cuts.push_back({.entity = entity, .end = end, .renderer = renderer});
                break;
            }
        }
    });
    for (const CutMesh& cut : cuts) {
        world.Remove<scene::SkinnedMeshRenderer>(cut.entity);
    }
    return cuts;
}

/// Shows the cut ends that something with these parts has, and no others.
void ShowCutEnds(ecs::World& world, std::span<const CutMesh> cuts, bool torso,
                 const std::array<bool, kBodyParts>& there) {
    for (const CutMesh& cut : cuts) {
        const bool shown = world.Has<scene::SkinnedMeshRenderer>(cut.entity);
        const bool shows = ShowsCutEnd(cut.end, torso, there);
        if (shows && !shown) {
            world.Add<scene::SkinnedMeshRenderer>(cut.entity, cut.renderer);
        } else if (!shows && shown) {
            world.Remove<scene::SkinnedMeshRenderer>(cut.entity);
        }
    }
}

/// The parts a zombie still has.
std::array<bool, kBodyParts> PartsLeft(const Zombie& zombie) {
    std::array<bool, kBodyParts> there{};
    std::ranges::transform(zombie.severed, there.begin(), std::logical_not<>());
    return there;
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

/// A neck: its bone, where it is and which way it leaves the body, and the middle of the head on it.
struct Neck {
    ecs::Entity bone;
    glm::vec3 at{0.0f};
    glm::vec3 out{0.0f, 1.0f, 0.0f};
    glm::vec3 head{0.0f};
};

std::optional<Neck> NeckOf(const ecs::World& world, const Zombie& zombie) {
    const animation::Animator* animator = AnimatorOf(world, zombie.model);
    if (animator == nullptr) {
        return std::nullopt;
    }
    // Among the bones its clips move: a mesh of its model may have such a name too, and be at its feet.
    const std::vector<std::uint32_t> bones = AnimatedBones(animator->Clips());
    const auto find = [&](std::string_view part) -> std::optional<std::uint32_t> {
        const auto& names = animator->Clips().names;
        for (const std::uint32_t node : bones) {
            if (node >= names.size() || node >= animator->Targets().size()) {
                continue;
            }
            std::string lower(names[node]);
            std::ranges::transform(lower, lower.begin(),
                                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (lower.find(part) != std::string::npos && world.IsAlive(animator->Targets()[node]) &&
                world.Has<ecs::WorldTransform>(animator->Targets()[node])) {
                return node;
            }
        }
        return std::nullopt;
    };
    const std::optional<std::uint32_t> head = find("head");
    const std::optional<std::uint32_t> neck = find("neck");
    if (!head.has_value() || !neck.has_value()) {
        return std::nullopt;
    }
    constexpr float kMiddle = 0.08f; // Above the joint the head turns on.
    const glm::vec3 from = BonePlace(world, *animator, *neck);
    const glm::vec3 to = BonePlace(world, *animator, *head);
    const glm::vec3 out = glm::distance(from, to) > 1e-3f ? glm::normalize(to - from) : math::kUp;
    return Neck{.bone = animator->Targets()[*neck], .at = from, .out = out, .head = to + (out * kMiddle)};
}

/// A head bursts (ADR-0232): nothing of it is left but what flies, and its neck bleeds from now on.
void BurstHead(scene::Scene& scene, Zombie& zombie, const glm::vec3& along, const physics::RayHit& hit,
               const ParticleEffects* effects) {
    ecs::World& world = scene.World();
    world.Remove<scene::Hair>(zombie.model);
    const std::optional<Neck> neck = NeckOf(world, zombie);
    zombie.headless = neck.has_value() ? 0.0f : -1.0f;
    if (effects == nullptr) {
        return;
    }
    const glm::vec3 middle = neck.has_value() ? neck->head : hit.position;
    const glm::vec3 up = neck.has_value() ? neck->out : math::kUp;
    // Half goes up and out, and half on the way the shot went.
    const glm::vec3 on = glm::normalize(along + (math::kUp * 0.4f));
    scene.SpawnParticles(effects->goreMist, middle, up, kBurstMist);
    scene.SpawnParticles(effects->blood, middle, up, kBurstBlood);
    for (const glm::vec3& way : {up, on}) {
        scene.SpawnParticles(effects->bloodDrops, middle, way, kBurstDrops / 2);
        scene.SpawnParticles(effects->goreFlesh, middle, way, kBurstFlesh / 2);
    }
    scene.SpawnParticles(effects->goreSkull, middle, on, kBurstSkull);
}

/// Takes a part, and what hangs from it, off a zombie whose model is cut into parts (ADR-0147): hidden on the body,
/// thrown as a piece along the shot, with a spurt of blood; a head bursts instead (ADR-0232). False when the model has
/// no such part (the hazmat zombie is not cut).
bool Sever(scene::Scene& scene, Zombie& zombie, BodyPart part, const physics::RayHit& hit, const glm::vec3& along,
           const ParticleEffects* effects) {
    ecs::World& world = scene.World();
    const auto* placed = world.TryGet<ecs::WorldTransform>(zombie.model);
    const auto* animator = AnimatorOf(world, zombie.model);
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
    ShowCutEnds(world, zombie.cuts, true, PartsLeft(zombie));
    if (part == BodyPart::Head) {
        BurstHead(scene, zombie, along, hit, effects);
        DAI_LOG_INFO("sandbox", "The head of a zombie bursts ({} meshes)", hidden.size());
        return true;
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
        const std::vector<CutMesh> cuts = TakeCutEnds(world, root);
        std::array<bool, kBodyParts> came{};
        std::vector<ecs::Entity> kept;
        for (const BodyPart below : parts) {
            came[static_cast<std::size_t>(below)] = true;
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
        ShowCutEnds(world, cuts, false, came);
        world.Get<ecs::LocalTransform>(root) = TransformOf(placed->matrix);
        world.Remove<scene::Hair>(root);
        // A box where the shot struck, the piece's root kept where it is in the box's frame.
        constexpr glm::vec3 kHalf{0.07f, 0.16f, 0.07f};
        physics::PhysicsWorld& physics = scene.Physics();
        if (core::Result<physics::BodyId> body =
                physics.AddDynamicBox(kHalf, 3.0f, math::Transform{.translation = hit.position})) {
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

/// What a neck without a head lets out this step (ADR-0232), from where it is as the body falls and lies.
void BleedNeck(scene::Scene& scene, Zombie& zombie, const ParticleEffects& effects, float step) {
    if (zombie.headless < 0.0f) {
        return;
    }
    const float jet = NeckJet(zombie.headless);
    const float left = 1.0f - (zombie.headless / kNeckBleeds);
    zombie.headless += step;
    const std::optional<Neck> neck = NeckOf(scene.World(), zombie);
    if (!neck.has_value() || zombie.headless >= kNeckBleeds) {
        zombie.headless = -1.0f;
        return;
    }
    // The dead stoop: what the heart drives out goes up more than their neck points.
    const glm::vec3 raised = neck->out + (math::kUp * (zombie.topples > 0.0f ? 1.4f : 0.0f));
    const glm::vec3 way = glm::length(raised) > 1e-3f ? glm::normalize(raised) : math::kUp;
    const auto let = [&](renderer::ParticleEffectHandle effect, float& owed, float drops) {
        owed += drops * step;
        const auto count = static_cast<std::uint32_t>(owed);
        owed -= static_cast<float>(count);
        if (count > 0) {
            scene.SpawnParticles(effect, neck->at + (neck->out * 0.02f), way, count);
        }
    };
    let(effects.bloodJet, zombie.jetOwed, kJetDrops * jet);
    let(effects.bloodWell, zombie.wellOwed, kWellDrops * left);
}

/// What a wound lets fall this step, and, under a body that fell, the pool it comes to lie in.
void Bleed(scene::Scene& scene, Zombie& zombie, const ParticleEffects& effects, float step) {
    BleedNeck(scene, zombie, effects, step);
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
void Turn(scene::Scene& scene, Zombie& zombie, scene::Hunter& hunter, Arsenal* arsenal,
          const ParticleEffects* effects) {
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
    if (hunter.state == scene::HunterState::Attacking) {
        hunter.state = scene::HunterState::Chasing;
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

/// A head that bursts is heard (ADR-0232): two of the wet hits at once, one of them deep.
void SoundBurst(scene::Scene& scene, Arsenal* arsenal, const glm::vec3& at) {
    if (arsenal == nullptr) {
        return;
    }
    const auto first = std::uniform_int_distribution<std::size_t>(0, arsenal->bursts.size() - 1)(arsenal->random);
    const std::size_t second = (first + 1) % arsenal->bursts.size();
    for (const auto& [clip, pitch] : {std::pair{first, 0.6f}, std::pair{second, 1.05f}}) {
        scene.Sounds().Play(arsenal->bursts[clip], {.position = at,
                                                    .volume = 1.0f,
                                                    .minDistance = 2.5f,
                                                    .maxDistance = 25.0f,
                                                    .pitch = pitch * Random(arsenal->random, 0.94f, 1.06f)});
    }
}

// What a shot fired from `from` does to the zombies it hits: wounds stagger them and bring them to where the
// shooter stands; a killing shot throws the body (ADR-0131). The player's shots and the sequences' (ADR-0129).
Wounds WoundZombies(scene::Scene& scene, const WeaponSpec& spec, const glm::vec3& from,
                    const std::vector<physics::RayHit>& hits, const glm::vec3& shooter, Arsenal* arsenal) {
    struct Blow {
        ecs::Entity model;
        std::string_view ragdoll;
        glm::vec3 at{0.0f};
        glm::vec3 impulse{0.0f};
    };
    struct Hanging {
        ecs::Entity model;
        std::string_view ragdoll;
        std::string_view bone;
    };
    std::vector<Blow> struckLiving;
    std::vector<Hanging> hanging;
    Wounds wounds;
    ecs::World& world = scene.World();
    // The blood of wounds is the effects' (ADR-0146), which the player holds.
    const ParticleEffects* effects = nullptr;
    world.Each<ParticleEffects>([&effects](ecs::Entity, const ParticleEffects& found) { effects = &found; });
    world.Each<Zombie, scene::Hunter>([&](ecs::Entity /*entity*/, Zombie& zombie, scene::Hunter& hunter) {
        // What still sleeps (ADR-0162) is nowhere: no shot finds it where it waits.
        if (zombie.asleep) {
            return;
        }
        // One that fell and will get up is stopped for good by its head, or by a leg (ADR-0221).
        const bool fallen = hunter.state == scene::HunterState::Dying;
        if (fallen && zombie.rests < 0.0f) {
            return;
        }
        // Each hit by where it landed (ADR-0146): the head takes three times, the limbs less, and the legs limp.
        // A hide lets less through, but for a shot that finds a weak point (ADR-0165).
        const Breed& breed = *zombie.breed;
        const std::vector<WeakPoint> weak = WeakPointsOf(world, zombie);
        // One that lies on the floor (ADR-0166) is shot where its body is, not where its capsule stands.
        const bool down = zombie.lying || fallen || breed.prone;
        const std::vector<WeakPoint> lying = down ? LyingPoints(world, zombie) : std::vector<WeakPoint>{};
        float damage = 0.0f;
        float flinch = 0.0f;
        std::string_view hangs;
        bool legless = false;
        std::vector<Blow> blows;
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
            if (down) {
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
            const Strike strike = StrikeOf(world, zombie, hit.position, along);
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
                        SoundBurst(scene, arsenal, hit.position);
                    } else if (*part == BodyPart::ThighLeft || *part == BodyPart::ThighRight ||
                               *part == BodyPart::ShinLeft || *part == BodyPart::ShinRight) {
                        zombie.limp = 1.0f;
                        legless = true;
                    } else if (!fallen && (*part == BodyPart::ForearmLeft || *part == BodyPart::ForearmRight)) {
                        // What is left of the arm hangs (ADR-0221).
                        hangs = *part == BodyPart::ForearmLeft ? "upperarm_l" : "upperarm_r";
                    }
                }
            }
            if (effects != nullptr) {
                AddWound(world, zombie, strike, hit, effects->bloodSplatter);
            }
            // Without a head it is its neck that bleeds, and whose blood it will lie in.
            const std::optional<Neck> neck = zombie.headless >= 0.0f ? NeckOf(world, zombie) : std::nullopt;
            StartBleeding(world, zombie, neck ? neck->bone : strike.bone, neck ? neck->at : hit.position);
            blows.push_back({.model = zombie.model,
                             .ragdoll = zombie.ragdoll,
                             .at = hit.position,
                             .impulse = along * kShotPushPerDamage * static_cast<float>(spec.damage)});
        }
        if (damage <= 0.0f) {
            return;
        }
        wounds.hit = true;
        if (fallen) {
            if (!GetsUpAgain(world, zombie)) {
                zombie.rests = -1.0f;
                DAI_LOG_INFO("sandbox", "A fallen one will not get up again");
            }
            return;
        }
        zombie.health -= static_cast<int>(std::lround(damage));
        if (zombie.health <= 0) {
            const physics::BodyId body = zombie.body;
            const bool first = !zombie.fell;
            Kill(scene, zombie, hunter, arsenal);
            for (const physics::RayHit& hit : hits) {
                if (hit.body == body) {
                    ThrowCorpse(scene, zombie, hit,
                                glm::normalize(hit.position - from) * kKillPush * kShotPushPerDamage *
                                    static_cast<float>(spec.damage) / static_cast<float>(std::max(spec.pellets, 1)));
                }
            }
            wounds.kills += first ? 1 : 0;
            return;
        }
        // Hurt enough, it becomes another breed (ADR-0165).
        if (&BreedAt(*zombie.breed, zombie.health) != zombie.breed) {
            Turn(scene, zombie, hunter, arsenal, effects);
        }
        // Without a leg it goes on along the floor (ADR-0222), even one that lay as dead.
        if (legless && Crawls(world, zombie)) {
            GoDown(scene, zombie, hunter);
            scene::Alert(hunter, shooter);
            return;
        }
        // One that lay as dead gets up (ADR-0166).
        if (zombie.lying) {
            Rise(scene, zombie, hunter, shooter);
            return;
        }
        // A wound staggers it, a head shot longest: it stops for a moment, and comes for whoever shot it (ADR-0070).
        if (zombie.breed->flinches) {
            zombie.flinch = std::max(kZombieFlinch, flinch);
        }
        scene::Alert(hunter, shooter);
        // Its body gives where it is struck, and its clips take it back (ADR-0221).
        if (!zombie.ragdoll.empty()) {
            struckLiving.insert(struckLiving.end(), blows.begin(), blows.end());
            if (!hangs.empty()) {
                hanging.push_back({.model = zombie.model, .ragdoll = zombie.ragdoll, .bone = hangs});
            }
        }
    });
    // Not inside Each: a body that reacts gains a component.
    const auto told = [](const core::Result<void>& reacted) {
        if (!reacted) {
            DAI_LOG_WARNING("sandbox", "A body cannot react: {}", core::Format(reacted.error()));
        }
    };
    for (const Hanging& limb : hanging) {
        told(scene.LetLimbHang(limb.model, limb.ragdoll, limb.bone));
    }
    for (const Blow& blow : struckLiving) {
        told(scene.StrikeBody(blow.model, blow.ragdoll, blow.at, blow.impulse));
    }
    return wounds;
}

/// The case of a round fired, out of the port of the weapon in hand.
void ThrowCase(scene::Scene& scene, ecs::Entity playerEntity, const Player& player, const Arsenal* arsenal) {
    ecs::World& world = scene.World();
    const ParticleEffects* effects = world.TryGet<ParticleEffects>(playerEntity);
    if (effects == nullptr) {
        return;
    }
    const ecs::LocalTransform& eye = world.Get<ecs::LocalTransform>(playerEntity);
    const WeaponSpec& spec = kWeapons[static_cast<std::size_t>(player.weapon)];
    scene.SpawnParticles(effects->casings,
                         eye.translation + eye.rotation * HeldPoint(world, arsenal, player.weapon, spec.port),
                         eye.rotation * glm::normalize(kEjectDirection), 1);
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
    ++player.shots;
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
        scene.Sounds().Play(arsenal->bolt[static_cast<std::size_t>(player.weapon)], {.volume = kReloadVolume});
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
        if (arsenal != nullptr && spec.ejects > 0.0f &&
            HasClip(world, arsenal->models[static_cast<std::size_t>(player.weapon)], "fire")) {
            arsenal->caseIn = spec.ejects;
        } else {
            ThrowCase(scene, playerEntity, player, arsenal);
        }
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
    world.Each<Zombie, scene::Hunter>([&](ecs::Entity, const Zombie& zombie, const scene::Hunter& hunter) {
        if (zombie.weak.empty() || zombie.asleep || hunter.state == scene::HunterState::Dying) {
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
        // One whose bolt is worked by hand (ADR-0237) is empty behind a closed one.
        const bool empty = std::exchange(arsenal->open[kind], false) || player.weapons[kind].magazine == 0;
        const bool open = empty && HasClip(scene.World(), model, "reload_empty");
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
    zombie.walked = physics.CharacterVelocity(zombie.character) * step;
    zombie.previousCarried = zombie.carried;
    zombie.carried += physics.CharacterCarry(zombie.character) * step;
}

/// What it pushed is not heard until it lies still (ADR-0225): a chair one of the dead walks into is only seen.
void HushWhatItPushes(scene::Scene& scene, const Zombie& zombie) {
    constexpr float kHush = 0.6f;
    const std::vector<physics::BodyId> pushed = scene.Physics().CharacterPushes(zombie.character);
    if (pushed.empty()) {
        return;
    }
    const ecs::World& world = scene.World();
    scene.World().Each<scene::RigidBody>([&](ecs::Entity entity, scene::RigidBody& body) {
        if (std::ranges::find(pushed, body.body) != pushed.end()) {
            if (const auto* name = world.TryGet<scene::NodeName>(entity); name != nullptr && body.hush <= 0.0f) {
                DAI_LOG_INFO("sandbox", "One of the dead pushes '{}'", name->value);
            }
            body.hush = kHush;
        }
    });
}

/// Its head turns to who it sees or to what it heard, before its body does (ADR-0214).
void LookTowards(ecs::World& world, Zombie& zombie, const scene::Hunter& hunter, const glm::vec3& eyes, float step) {
    auto* animator = world.TryGet<animation::Animator>(zombie.model);
    if (animator == nullptr) {
        return;
    }
    animator->SetGrounded(!zombie.crossing && hunter.state != scene::HunterState::Dying && !zombie.leaping &&
                          !zombie.lying && !zombie.breed->prone);
    // One that lies in wait is still as the dead are; a fall, a leap and a hold are their clips' own.
    const bool still = hunter.state == scene::HunterState::Dying || zombie.lying || zombie.leaping || zombie.holds;
    const bool busy = zombie.breed->prone || hunter.state == scene::HunterState::Attacking || !zombie.door.IsNull();
    animator->SetLivelinessWeights({.body = still ? 0.0f : 1.0f,
                                    .arms = still || busy ? 0.0f : 1.0f,
                                    .effort = scene::Hunting(hunter.state) ? 1.0f : 0.0f});
    std::optional<glm::vec3> at;
    if (zombie.holds || zombie.breed->prone) {
        // Its clips turn its head.
    } else if (hunter.state != scene::HunterState::Dying && hunter.sees) {
        at = eyes;
    } else if (hunter.state == scene::HunterState::Investigating && hunter.heard.has_value()) {
        at = *hunter.heard + (math::kUp * zombie.breed->eye);
    }
    // Not over its shoulder: what is behind it, it turns to.
    if (at.has_value() &&
        std::abs(std::remainder(YawOf(Flat(*at - zombie.feet)) - zombie.yaw, glm::two_pi<float>())) > kLookBehind) {
        at.reset();
    }
    if (at.has_value()) {
        zombie.lookAt = zombie.look > 0.0f ? glm::mix(zombie.lookAt, *at, 1.0f - std::exp(-step / kLookEven)) : *at;
    }
    zombie.look = std::clamp(zombie.look + ((at.has_value() ? step : -step) / kLookSeconds), 0.0f, 1.0f);
    animator->SetLookTarget(zombie.lookAt, zombie.look * zombie.look * (3.0f - (2.0f * zombie.look)));
}

/// Whether a lunge that reaches her takes hold (ADR-0222): it is at her, before her, on her floor, nothing has hold of
/// her nor had a moment ago, and its body has the clip.
bool MayGrab(ecs::World& world, const Player& player, const Zombie& zombie) {
    const glm::vec3 to = player.feet - zombie.feet;
    const float distance = glm::length(Flat(to));
    if (player.dead || player.unharmed || player.grab.has_value() || player.climbing || player.grabRest > 0.0f ||
        distance > kGrabReach || std::abs(to.y) > 0.5f || !HasClip(world, zombie.model, "grab")) {
        return false;
    }
    return distance < 0.05f ||
           glm::dot(Flat(to) / distance, glm::vec3(-std::sin(zombie.yaw), 0.0f, -std::cos(zombie.yaw))) > kGrabFacing;
}

/// The foot it can catch from under a ladder (ADR-0243): she climbs, over it, and the foot that stands is in its reach.
std::optional<animation::Limb> MayCatch(const ecs::World& world, ecs::Entity playerEntity, const Player& player,
                                        const Zombie& zombie) {
    const scene::Climber* climber = game::OnLadder(world, playerEntity);
    const auto lost = [&zombie](BodyPart part) { return zombie.severed[static_cast<std::size_t>(part)]; };
    if (climber == nullptr || climber->climb.Where() != animation::Climb::Phase::Climbing || player.dead ||
        player.unharmed || player.grab.has_value() || player.grabRest > 0.0f || !zombie.breed->grabs || zombie.lying ||
        !HasClip(world, zombie.model, "grab") || lost(BodyPart::ForearmLeft) || lost(BodyPart::ForearmRight) ||
        lost(BodyPart::UpperArmLeft) || lost(BodyPart::UpperArmRight)) {
        return std::nullopt;
    }
    const animation::Limb foot = climber->climb.StandingFoot();
    return ReachesAnkle(AnkleOf(climber->climb, foot), zombie.feet, zombie.yaw) ? std::optional(foot) : std::nullopt;
}

/// Its hands go round her ankle, one over the other, and come back once it has let go.
void Clasp(ecs::World& world, Zombie& zombie, const std::optional<glm::vec3>& ankle, float step) {
    if (!ankle.has_value() && zombie.clasps <= 0.0f) {
        return;
    }
    auto* animator = world.TryGet<animation::Animator>(zombie.model);
    if (animator == nullptr) {
        return;
    }
    if (!zombie.arms[0].has_value()) {
        zombie.arms = {animator->AddTwoBoneIk("upperarm_l", "lowerarm_l", "hand_l"),
                       animator->AddTwoBoneIk("upperarm_r", "lowerarm_r", "hand_r")};
    }
    if (!zombie.arms[0].has_value() || !zombie.arms[1].has_value()) {
        return;
    }
    zombie.clasped = ankle.value_or(zombie.clasped);
    zombie.clasps = glm::mix(ankle.has_value() ? 1.0f : 0.0f, zombie.clasps, std::exp(-kClaspRate * step));
    if (!ankle.has_value() && zombie.clasps < 0.02f) {
        zombie.clasps = 0.0f;
    }
    const glm::vec3 facing(-std::sin(zombie.yaw), 0.0f, -std::cos(zombie.yaw));
    const glm::vec3 right(std::cos(zombie.yaw), 0.0f, -std::sin(zombie.yaw));
    for (std::size_t side = 0; side < zombie.arms.size(); ++side) {
        const float aside = side == 0 ? -1.0f : 1.0f;
        // The wrist, a palm's length short of what the hand goes round.
        const glm::vec3 wrist =
            zombie.clasped + (right * aside * 0.05f) - (facing * 0.07f) + (math::kUp * (side == 0 ? -0.05f : 0.04f));
        const glm::vec3 elbow = zombie.feet + (right * aside * 0.7f) + (math::kUp * 0.9f) - (facing * 0.1f);
        animator->SetIkTarget(*zombie.arms[side], wrist, elbow, zombie.clasps, kClaspShoulders);
    }
}

void TakeHold(scene::Scene& scene, ecs::Entity playerEntity, Zombie& zombie,
              std::optional<animation::Limb> foot = std::nullopt) {
    ecs::World& world = scene.World();
    Player& player = world.Get<Player>(playerEntity);
    ecs::Entity owner;
    world.Each<Zombie>([&](ecs::Entity entity, const Zombie& other) {
        if (&other == &zombie) {
            owner = entity;
        }
    });
    ecs::Entity head;
    world.Each<scene::NodeName>([&](ecs::Entity entity, const scene::NodeName& name) {
        if (name.value == "head" && world.IsDescendantOf(entity, zombie.model)) {
            head = entity;
        }
    });
    // Its weight throws her on to the side of it she is on (ADR-0238).
    const glm::vec3 right{std::cos(player.yaw), 0.0f, -std::sin(player.yaw)};
    const int thrown = glm::dot(player.feet - zombie.feet, right) > 0.0f ? 1 : -1;
    player.grab = Grab{.by = owner,
                       .head = head,
                       .face = zombie.feet + (math::kUp * zombie.breed->eye),
                       .struggle = {.thrown = thrown},
                       .foot = foot};
    player.reloading = false;
    player.runToggled = false;
    player.held = {};
    zombie.holds = true;
    zombie.leaping = false;
    zombie.struck = true;
    Play(world, zombie.model, "grab", {.fade = 0.25f, .restart = true});
    Kick(player, 1.0f, 0.6f, 0.3f);
    if (const Arsenal* arsenal = world.TryGet<Arsenal>(playerEntity)) {
        scene.Sounds().Play(arsenal->moan, {.position = zombie.feet + (math::kUp * zombie.breed->eye),
                                            .volume = kZombieVoiceVolume,
                                            .minDistance = 2.0f,
                                            .maxDistance = 25.0f,
                                            .pitch = zombie.breed->voicePitch * 1.15f});
    }
    scene.ShowCaption({.text = "caption.zombie_grabs", .seconds = 2.0f, .position = zombie.feet, .reach = 10.0f});
    DAI_LOG_INFO("sandbox", "One of the dead {}", foot ? "catches her ankle" : "takes hold of the player");
}

/// It lets go: thrown off, or by itself.
void LoseHold(ecs::World& world, Player& player, Zombie& zombie, scene::Hunter& hunter, float stagger, bool thrown) {
    player.grab.reset();
    player.grabRest = kGrabRest;
    zombie.holds = false;
    zombie.leapRest = zombie.breed->leapRest;
    if (hunter.state == scene::HunterState::Dying) {
        return;
    }
    hunter.state = scene::HunterState::Chasing;
    hunter.lastSeen = player.feet;
    hunter.memory = scene::kHunterMemory;
    zombie.stagger = stagger;
    zombie.thrown = thrown ? kThrownFor : 0.0f;
    // Its clip lasts about as long as the stagger does.
    const std::string_view clip = thrown && HasClip(world, zombie.model, "hit_head") ? "hit_head" : "wait";
    const float length = ClipLength(world, zombie.model, clip);
    const bool reels = clip != "wait" && length > 0.0f;
    Play(world, zombie.model, clip,
         {.loop = !reels, .speed = reels ? std::max(length / stagger, 0.75f) : 1.0f, .fade = 0.12f, .restart = true});
}

/// What she carries frees her at once (ADR-0222): the flash when others are near, else the blade. Whether it did.
bool Defends(scene::Scene& scene, ecs::Entity playerEntity, Zombie& zombie, scene::Hunter& hunter) {
    ecs::World& world = scene.World();
    Player& player = world.Get<Player>(playerEntity);
    if (!player.inventory.has_value()) {
        return false;
    }
    const bool blade = player.inventory->Has("knife");
    const bool flash = player.inventory->Has("flash_grenade");
    if (!blade && !flash) {
        return false;
    }
    Arsenal* arsenal = world.TryGet<Arsenal>(playerEntity);
    std::vector<std::pair<Zombie*, scene::Hunter*>> near;
    world.Each<Zombie, scene::Hunter>([&](ecs::Entity, Zombie& other, scene::Hunter& mind) {
        if (&other != &zombie && !other.asleep && !other.lying && mind.state != scene::HunterState::Dying &&
            glm::distance(other.feet, player.feet) < kBlinds) {
            near.emplace_back(&other, &mind);
        }
    });
    if (flash && (!blade || !near.empty())) {
        static_cast<void>(player.inventory->Take("flash_grenade", 1));
        LoseHold(world, player, zombie, hunter, kBlinded, true);
        for (const auto& [other, mind] : near) {
            // One that charges or turns goes on: only what flinches is blinded.
            if (other->breed->flinches) {
                other->stagger = std::max(other->stagger, kBlinded);
                other->leaping = false;
                if (mind->state == scene::HunterState::Attacking) {
                    mind->state = scene::HunterState::Chasing;
                }
                Play(world, other->model, other->breed->waits, {.fade = kZombieFade});
            }
        }
        player.muzzleFlashTime = std::max(player.muzzleFlashTime, kFlashShines);
        Kick(player, 0.8f, 1.0f, 0.4f);
        if (arsenal != nullptr) {
            scene.Sounds().Play(
                arsenal->fire[static_cast<std::size_t>(WeaponKind::Rifle)],
                {.volume = kWeapons[static_cast<std::size_t>(WeaponKind::Rifle)].fireVolume, .pitch = 1.4f});
        }
        scene.MakeNoise({.position = player.feet, .reach = kFlashNoise, .maker = playerEntity});
        Say(player, "message.used.flash_grenade");
        DAI_LOG_INFO("sandbox", "A flash grenade frees the player, and blinds {} more", near.size());
        return true;
    }
    static_cast<void>(player.inventory->Take("knife", 1));
    const glm::vec3 face = player.grab->face;
    const game::ItemDef* knife = game::FindItem("knife");
    LoseHold(world, player, zombie, hunter, kStabbed, true);
    world.Each<ParticleEffects>([&](ecs::Entity, const ParticleEffects& effects) {
        scene.SpawnParticles(effects.blood, face - (math::kUp * 0.15f), Flat(player.feet - zombie.feet), kGoreSpurt);
    });
    zombie.health -= knife != nullptr ? knife->amount : 0;
    Say(player, "message.used.knife");
    DAI_LOG_INFO("sandbox", "A knife frees the player");
    if (zombie.health <= 0) {
        const bool first = !zombie.fell;
        Kill(scene, zombie, hunter, arsenal);
        player.kills += first ? 1 : 0;
    }
    return true;
}

/// A step with her held: it stands at her and bites, until she is free, or it has had enough.
void HoldHer(scene::Scene& scene, ecs::Entity playerEntity, Zombie& zombie, scene::Hunter& hunter, float step) {
    ecs::World& world = scene.World();
    Player& player = world.Get<Player>(playerEntity);
    if (!player.grab.has_value() || player.dead) {
        LoseHold(world, player, zombie, hunter, kLetsGoStagger, false);
        return;
    }
    if (player.grab->struggle.free >= 1.0f) {
        DAI_LOG_INFO("sandbox", "The player shakes free after {:.1f} s", player.grab->held);
        player.knowsGrab = true;
        LoseHold(world, player, zombie, hunter, kThrownStagger, true);
        return;
    }
    const float before = player.grab->held;
    player.grab->held += step;
    if (before < kDefends && player.grab->held >= kDefends && Defends(scene, playerEntity, zombie, hunter)) {
        return;
    }
    // From under a ladder (ADR-0243), it pulls at the foot it has; once she is off it has nothing.
    const scene::Climber* climber = game::OnLadder(world, playerEntity);
    const bool pulls = player.grab->foot.has_value();
    if (pulls) {
        if (climber == nullptr) {
            LoseHold(world, player, zombie, hunter, kLetsGoStagger, false);
            return;
        }
        const glm::vec3 ankle = AnkleOf(climber->climb, *player.grab->foot);
        player.grab->ankle = ankle + AnklePulled(*player.grab, zombie.feet + (math::kUp * zombie.breed->eye) - ankle);
        Clasp(world, zombie, player.grab->ankle, step);
    }
    // Before her, as near as its arms ask, and facing her.
    const glm::vec3 to = Flat(player.feet - zombie.feet);
    const float distance = glm::length(to);
    glm::vec3 velocity{0.0f};
    if (distance > 0.05f) {
        zombie.yaw += std::remainder(YawOf(to) - zombie.yaw, glm::two_pi<float>()) * std::min(step * 10.0f, 1.0f);
        const float at = (pulls ? kPullsAt : kHoldsAt) + (kForcedBack * player.grab->forced) +
                         (kFreeBack * player.grab->struggle.free);
        velocity = to / distance * std::clamp((distance - at) / step, -kHoldsPull, kHoldsPull);
    }
    zombie.flinch = 0.0f;
    static_cast<void>(scene::WalkAmongOthers(hunter,
                                             {.feet = zombie.feet,
                                              .yaw = zombie.yaw,
                                              .health = zombie.health,
                                              .body = zombie.body,
                                              .radius = zombie.breed->radius,
                                              .height = zombie.breed->height,
                                              .turnSpeed = zombie.breed->turnSpeed},
                                             std::nullopt, 0.0f, scene.Walkers(), scene.Navigation(), step));
    MoveZombie(scene.Physics(), zombie, velocity, step);
    const auto* head =
        world.IsAlive(player.grab->head) ? world.TryGet<ecs::WorldTransform>(player.grab->head) : nullptr;
    // Between its eyes and its mouth: before the bone, which is at the top of the neck.
    const glm::vec3 ahead = distance > 0.05f ? to / distance * 0.09f : glm::vec3(0.0f);
    player.grab->face = head != nullptr ? glm::vec3(head->matrix[3]) + (math::kUp * 0.02f) + ahead
                                        : zombie.feet + (math::kUp * zombie.breed->eye);
    const int bites = BitesBetween(before, player.grab->held);
    for (int bite = 0; bite < bites; ++bite) {
        ++player.grab->bites;
        const float share = pulls ? kPullHurts : 1.0f;
        HurtPlayer(scene, playerEntity, static_cast<int>(std::ceil(static_cast<float>(zombie.breed->bite) * share)),
                   zombie.feet);
    }
    if (player.grab->bites >= kMostBites || player.dead) {
        if (pulls && !player.dead) {
            DAI_LOG_INFO("sandbox", "One of the dead pulls the player off the ladder");
            player.knockedOff = true;
        }
        LoseHold(world, player, zombie, hunter, kLetsGoStagger, true);
    }
}

/// Whether it stands at a door shut between it and where it last saw her, or a noise it goes to, and bangs on it
/// (ADR-0222): its step there.
bool BangsOnDoor(scene::Scene& scene, ecs::Entity playerEntity, Zombie& zombie, scene::Hunter& hunter,
                 const scene::Refuge& refuge, float step) {
    ecs::World& world = scene.World();
    const bool noise = hunter.state == scene::HunterState::Investigating && hunter.heard.has_value();
    const bool after = hunter.memory > 0.0f &&
                       (hunter.state == scene::HunterState::Chasing || hunter.state == scene::HunterState::Searching);
    const glm::vec3 goal = noise ? *hunter.heard : hunter.lastSeen;
    if (!zombie.breed->bangs || (!after && !noise) || refuge(goal + (math::kUp * 0.5f))) {
        zombie.door = {};
        return false;
    }
    const game::Door* at = world.IsAlive(zombie.door) ? world.TryGet<game::Door>(zombie.door) : nullptr;
    if (at == nullptr || (at->open && !at->ajar.has_value())) {
        zombie.door = game::ShutDoorBetween(world, zombie.feet, goal, kBangReach);
        if (zombie.door.IsNull()) {
            return false;
        }
        at = &world.Get<game::Door>(zombie.door);
        zombie.bang = -0.3f;
        zombie.blows = 0;
    }
    // It sees her, so no door is shut between them; but one may stand ajar, by less than it needs (ADR-0239).
    if (hunter.sees && !at->ajar.has_value()) {
        zombie.door = {};
        return false;
    }
    if (zombie.flinch > 0.0f) {
        return true;
    }
    const float before = zombie.bang;
    zombie.bang += step;
    if (before < 0.0f && zombie.bang >= 0.0f) {
        zombie.banged = false;
        const float rate = std::max(ClipLength(world, zombie.model, zombie.breed->strikes) / kBangSwing, 0.01f);
        Play(world, zombie.model, zombie.breed->strikes,
             {.loop = false, .speed = rate, .fade = 0.15f, .restart = true});
    } else if (zombie.bang < 0.0f) {
        Play(world, zombie.model, zombie.breed->waits, {.fade = kZombieFade});
    }
    if (!zombie.banged && zombie.bang >= kBangSwing * kBangAt) {
        zombie.banged = true;
        const game::Door& door = world.Get<game::Door>(zombie.door);
        // A door that will not give is left when it has forgotten why it stands there.
        const bool holds = door.locked || door.sealed;
        ++zombie.blows;
        if (game::BangOnDoor(scene, playerEntity, zombie.door, zombie.feet)) {
            // Through it, after her.
            hunter.path.clear();
            if (!noise) {
                hunter.memory = scene::kHunterMemory;
                hunter.state = scene::HunterState::Chasing;
            }
        } else if (noise && zombie.blows >= kNoiseBangs) {
            // Nothing answers: it looks around on its own side.
            hunter.heard.reset();
            hunter.lastSeen = zombie.feet;
            hunter.memory = scene::kHunterMemory * 0.5f;
        } else if (!noise && !holds) {
            hunter.memory = std::max(hunter.memory, kBangKeeps);
        }
    }
    if (zombie.bang >= kBangSwing) {
        zombie.bang = -kBangRest;
    }
    return true;
}

/// The clips of a body on a link, as each step of its way begins (ADR-0224).
constexpr float kOverTime = 2.6f;
constexpr float kLandTime = 1.5f;
constexpr float kLowerTime = 1.15f;
constexpr float kRiseTime = 2.2f;
constexpr float kLandNoise = 9.0f;
constexpr float kLinkFade = 0.2f;
// Seconds against an open leaf, and metres from it, before it pushes it shut.
constexpr float kLeafHolds = 0.6f;
constexpr float kLeafReach = 0.6f;
// Metres between its feet and hers, up or down, within which it can strike her.
constexpr float kStrikesWithin = 1.4f;

void PlayStep(scene::Scene& scene, ecs::Entity playerEntity, Zombie& zombie, const scene::Crossing& crossing) {
    ecs::World& world = scene.World();
    const auto once = [&](std::string_view clip, float seconds, float fade) {
        Play(world, zombie.model, clip,
             {.loop = false,
              .speed = std::max(ClipLength(world, zombie.model, clip) / seconds, 0.01f),
              .fade = fade,
              .restart = true});
    };
    switch (crossing.Step()) {
    case scene::CrossingStep::Nears:
        Play(world, zombie.model, zombie.breed->walks, {.fade = kZombieFade});
        break;
    case scene::CrossingStep::Over:
        once("climb_over", kOverTime, kLinkFade);
        break;
    case scene::CrossingStep::Falls:
        Play(world, zombie.model, "fall", {.fade = kLinkFade});
        break;
    case scene::CrossingStep::Lands:
        once("land", kLandTime, 0.05f);
        if (const Arsenal* arsenal = world.TryGet<Arsenal>(playerEntity)) {
            scene.Sounds().Play(arsenal->land, {.position = zombie.feet, .minDistance = 2.0f, .maxDistance = 25.0f});
        }
        scene.ShowCaption({.text = "caption.zombie_lands", .seconds = 2.5f, .position = zombie.feet, .reach = 15.0f});
        scene.MakeNoise({.position = zombie.feet, .reach = kLandNoise});
        break;
    case scene::CrossingStep::Lowers:
        if (zombie.breed->legless != nullptr) {
            once("fall_front", kLowerTime, kLinkFade);
            static_cast<void>(scene.Physics().SetCharacterHeight(zombie.character, zombie.breed->legless->height));
        }
        break;
    case scene::CrossingStep::Crawls:
        Play(world, zombie.model, "crawl", {.fade = kLinkFade});
        break;
    case scene::CrossingStep::Rises:
        if (!zombie.breed->prone) {
            static_cast<void>(scene.Physics().SetCharacterHeight(zombie.character, zombie.breed->height));
            once("get_up_front", kRiseTime, kLinkFade);
        }
        break;
    case scene::CrossingStep::Done:
        break;
    }
}

/// It gets on a link or a ladder it stands at, if nobody is on it.
bool TakeLink(scene::Scene& scene, ecs::Entity playerEntity, ecs::Entity entity, Zombie& zombie, scene::Hunter& hunter,
              const navigation::CrowdCrossing& at) {
    ecs::World& world = scene.World();
    if (at.link >= scene.Ways().size() || zombie.flinch > 0.0f) {
        return false;
    }
    const scene::WayOff& way = scene.Ways()[at.link];
    if (scene::IsTaken(world, way.entity, entity)) {
        return false;
    }
    const animation::Standing standing{.feet = zombie.feet,
                                       .facing = {-std::sin(zombie.yaw), 0.0f, -std::cos(zombie.yaw)}};
    if (way.link.way == navigation::NavWay::Ladder) {
        using End = animation::Climb::End;
        if (!scene::StartClimbing(world, entity, zombie.model, {way.entity, at.backwards ? End::Top : End::Bottom},
                                  standing, zombie.character)) {
            return false;
        }
        zombie.goesUp = !at.backwards;
        Play(world, zombie.model, zombie.breed->waits, {.fade = kZombieFade});
    } else {
        // One without a leg is down on its hands already.
        const bool prone = zombie.breed->prone;
        const Breed& crawls = zombie.breed->legless != nullptr ? *zombie.breed->legless : *zombie.breed;
        const scene::Crossing crossing(way, at.backwards, standing,
                                       {.walks = zombie.breed->walkSpeed,
                                        .over = kOverTime,
                                        .lands = kLandTime,
                                        .lowers = prone ? 0.0f : kLowerTime,
                                        .crawls = crawls.walkSpeed,
                                        .rises = prone ? 0.0f : kRiseTime});
        world.Add<scene::Crosser>(entity, scene::Crosser{.link = way.entity, .crossing = crossing});
        PlayStep(scene, playerEntity, zombie, crossing);
    }
    zombie.crossing = true;
    zombie.crossesFrom = at.backwards ? way.link.to : way.link.from;
    hunter.path.clear();
    hunter.stride = 0.0f;
    hunter.stuck = 0.0f;
    const scene::NodeName* name = world.TryGet<scene::NodeName>(way.entity);
    DAI_LOG_INFO("sandbox", "One of the dead takes '{}' at {:.1f} {:.1f} {:.1f}",
                 name != nullptr ? std::string_view(name->value) : std::string_view("a link"), zombie.feet.x,
                 zombie.feet.y, zombie.feet.z);
    return true;
}

/// A step of one that is on a link or a ladder (ADR-0224). False once it is on none.
bool StayOnLink(scene::Scene& scene, ecs::Entity playerEntity, ecs::Entity entity, Zombie& zombie,
                const scene::Hunter& hunter, float step) {
    ecs::World& world = scene.World();
    const auto place = [&](const animation::Standing& at) {
        zombie.previousFeet = zombie.feet;
        zombie.feet = at.feet;
        zombie.yaw = YawOf(at.facing);
        zombie.walked = glm::vec3(0.0f);
        zombie.previousCarried = zombie.carried;
        zombie.verticalSpeed = 0.0f;
        scene.Physics().SetCharacterPosition(zombie.character, at.feet);
    };
    zombie.flinch = std::max(zombie.flinch - step, 0.0f);
    if (auto* climber = world.TryGet<scene::Climber>(entity)) {
        if ((zombie.ways & navigation::WayBit(navigation::NavWay::Ladder)) == 0) {
            LeaveLink(scene, entity, zombie); // It cannot hold on.
            return false;
        }
        const animation::Climb& climb = climber->climb;
        place(climb.Place());
        if (climb.Where() == animation::Climb::Phase::Done) {
            DAI_LOG_INFO("sandbox", "One of the dead is off the ladder, at its {}",
                         climb.At() == animation::Climb::End::Top ? "top" : "foot");
            LeaveLink(scene, entity, zombie);
            return false;
        }
        // To whichever end is on the floor of who or what it is after: she may have gone down again meanwhile.
        const std::optional<glm::vec3> after = hunter.memory > 0.0f ? std::optional(hunter.lastSeen) : hunter.heard;
        if (after.has_value()) {
            const float top = climb.StandingAt(animation::Climb::End::Top).feet.y;
            const float foot = climb.StandingAt(animation::Climb::End::Bottom).feet.y;
            zombie.goesUp = std::abs(after->y - top) < std::abs(after->y - foot);
        }
        // A wound has it hold on where it is.
        const float speed = zombie.flinch > 0.0f ? 0.0f : zombie.breed->climbSpeed;
        climber->wanted = zombie.goesUp ? speed : -speed;
        return true;
    }
    auto* crosser = world.TryGet<scene::Crosser>(entity);
    if (crosser == nullptr) {
        LeaveLink(scene, entity, zombie);
        return false;
    }
    scene::Crossing& crossing = crosser->crossing;
    crossing.Advance(step);
    place(crossing.Place());
    if (crossing.Step() == scene::CrossingStep::Done) {
        LeaveLink(scene, entity, zombie);
        return false;
    }
    if (crossing.Began()) {
        PlayStep(scene, playerEntity, zombie, crossing);
    }
    return true;
}

void Think(scene::Scene& scene, ecs::Entity playerEntity, ecs::Entity entity, Zombie& zombie, scene::Hunter& hunter,
           float step, float exposure) {
    ecs::World& world = scene.World();
    physics::PhysicsWorld& physics = scene.Physics();
    Player& player = world.Get<Player>(playerEntity);
    Arsenal* arsenal = world.TryGet<Arsenal>(playerEntity);

    const scene::Prey prey{.feet = player.feet,
                           .eyes = player.feet + (math::kUp * player.eyeHeight),
                           .yaw = player.yaw,
                           .body = physics.CharacterBody(player.character),
                           .entity = playerEntity,
                           .exposure = exposure,
                           .dead = player.dead};
    // Nothing hunts in a save room (ADR-0152): a player in one is neither seen nor heard.
    const scene::Refuge refuge = [&player](const glm::vec3& point) { return InSafeRoom(player, point); };
    const auto body = [&zombie, step] {
        return scene::HunterBody{.feet = zombie.feet,
                                 .yaw = zombie.yaw,
                                 .health = zombie.health,
                                 .body = zombie.body,
                                 .velocity = Flat(zombie.walked) / step,
                                 .radius = zombie.breed->radius,
                                 .height = zombie.breed->height,
                                 .turnSpeed = zombie.breed->turnSpeed,
                                 .ways = zombie.ways};
    };
    const float distance = glm::length(Flat(player.feet - zombie.feet));
    const Breed& breed = *zombie.breed;
    const scene::HunterTraits traits = TraitsOf(breed);
    scene::HunterMove move;
    float speed = 1.0f;
    zombie.leapRest = std::max(zombie.leapRest - step, 0.0f);

    zombie.previousYaw = zombie.yaw;
    if (hunter.state == scene::HunterState::Dying) {
        if (zombie.crossing) {
            LeaveLink(scene, entity, zombie);
        }
        LookTowards(world, zombie, hunter, prey.eyes, step);
        Topple(scene, zombie, step);
        return;
    }
    LookTowards(world, zombie, hunter, prey.eyes, step);
    // Turned into a ragdoll by a sequence (ADR-0132): dead.
    if (world.Has<scene::Ragdoll>(zombie.model)) {
        StopZombie(scene, zombie, hunter);
        return;
    }
    // It has hold of her (ADR-0222): until she is free, it does nothing else.
    if (zombie.holds) {
        HoldHer(scene, playerEntity, zombie, hunter, step);
        return;
    }
    Clasp(world, zombie, std::nullopt, step);
    // What it senses (ADR-0070): the player in sight, and the player's noises it hears.
    // The walls and doors muffle those as they do for the player's ears (ADR-0211).
    const scene::SoundMaterials materials = [surfaces = world.TryGet<BodySurfaces>(playerEntity)](physics::BodyId of) {
        return audio::AcousticMaterialOf(surfaces != nullptr ? surfaces->Of(of) : std::string_view{});
    };
    scene::Sense(hunter, traits, body(), prey, physics, scene.Navigation(), scene.Noises(), refuge, step, materials);

    // On a ladder or a link (ADR-0224) it does nothing else.
    if (zombie.crossing && StayOnLink(scene, playerEntity, entity, zombie, hunter, step)) {
        Groan(scene, zombie, arsenal, step);
        return;
    }

    // Who climbs over it has an ankle in its reach (ADR-0243).
    const bool reachesOut = hunter.state == scene::HunterState::Chasing ||
                            (hunter.state == scene::HunterState::Attacking && !zombie.struck);
    if (reachesOut && zombie.stagger <= 0.0f && zombie.flinch <= 0.0f) {
        if (const std::optional<animation::Limb> foot = MayCatch(world, playerEntity, player, zombie)) {
            TakeHold(scene, playerEntity, zombie, foot);
            HoldHer(scene, playerEntity, zombie, hunter, step);
            return;
        }
    }

    // It strikes nobody on the floor above, up a ladder, or below (ADR-0224).
    const bool level = std::abs(player.feet.y - zombie.feet.y) < kStrikesWithin;

    // Staggered, or winded after a charge (ADR-0165): it stands where it is and does not turn.
    if (zombie.stagger > 0.0f) {
        zombie.stagger -= step;
        zombie.flinch = std::max(zombie.flinch - step, 0.0f);
        // The others walk round it.
        static_cast<void>(
            scene::WalkAmongOthers(hunter, body(), std::nullopt, 0.0f, scene.Walkers(), scene.Navigation(), step));
        // Thrown off her (ADR-0222), it goes backwards first.
        const float back = zombie.thrown > 0.0f ? kThrownSpeed * (zombie.thrown / kThrownFor) : 0.0f;
        zombie.thrown = std::max(zombie.thrown - step, 0.0f);
        MoveZombie(physics, zombie, glm::vec3(std::sin(zombie.yaw), 0.0f, std::cos(zombie.yaw)) * back, step);
        return;
    }

    if (hunter.state == scene::HunterState::Attacking) {
        // A strike, or a leap that bites where it lands (ADR-0149). A charge (ADR-0165) does not turn once it has
        // sprung, and strikes whoever it runs into.
        const bool charging = zombie.leaping && breed.charges;
        const float length = zombie.leaping ? breed.leapTime : breed.swing;
        move.facePrey = !charging || zombie.swing < length * breed.leapSprings;
        zombie.swing += step;
        const float landsAt = zombie.leaping ? breed.leapBiteAt : breed.strikeAt;
        if (charging) {
            if (!zombie.struck && level && LeapPush(breed, zombie.swing / length) > 0.0f &&
                distance < breed.reach * kChargeReach) {
                zombie.struck = true;
                HurtPlayer(scene, playerEntity, breed.damage, zombie.feet);
            }
        } else if (zombie.leaping && breed.grabs && zombie.swing >= length * breed.leapSprings &&
                   zombie.swing < length * landsAt && MayGrab(world, player, zombie)) {
            // The lunge takes hold of whom it reaches (ADR-0222).
            TakeHold(scene, playerEntity, zombie);
            HoldHer(scene, playerEntity, zombie, hunter, step);
            return;
        } else if (!zombie.struck && zombie.swing >= length * landsAt) {
            zombie.struck = true;
            if (level && distance < breed.reach + kZombieReachMargin) {
                HurtPlayer(scene, playerEntity, breed.damage, zombie.feet);
            }
        }
        if (zombie.swing >= length) {
            hunter.state = scene::HunterState::Chasing;
            hunter.lastSeen = player.feet;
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
        const scene::HunterChoice choice = scene::ChooseWhatToDo(hunter, traits, body(), prey, step);
        speed = choice.speed;
        if (choice.changed && choice.wasIdle && hunter.state == scene::HunterState::Chasing) {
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
        const bool chasing = hunter.state == scene::HunterState::Chasing && hunter.sees && level;
        if (chasing && distance < breed.reach) {
            hunter.state = scene::HunterState::Attacking;
            zombie.swing = 0.0f;
            zombie.struck = false;
            zombie.leaping = false;
            const float rate = std::max(ClipLength(world, zombie.model, breed.strikes) / breed.swing, 0.01f);
            Play(world, zombie.model, breed.strikes, {.loop = false, .speed = rate, .fade = 0.1f, .restart = true});
        } else if (chasing && distance < breed.leapRange && distance >= breed.chargeFrom && zombie.leapRest <= 0.0f &&
                   zombie.flinch <= 0.0f && HasClip(world, zombie.model, "leap") &&
                   std::abs(std::remainder(YawOf(Flat(player.feet - zombie.feet)) - zombie.yaw, glm::two_pi<float>())) <
                       glm::radians(20.0f)) {
            // A dog in reach of a leap, facing the player, leaps (ADR-0149); the boss charges (ADR-0165).
            hunter.state = scene::HunterState::Attacking;
            zombie.swing = 0.0f;
            zombie.struck = false;
            zombie.leaping = true;
            const float rate = std::max(ClipLength(world, zombie.model, "leap") / breed.leapTime, 0.01f);
            Play(world, zombie.model, "leap", {.loop = false, .speed = rate, .fade = 0.08f, .restart = true});
        } else {
            move = scene::WhereToGo(hunter, choice, body(), prey, scene.Navigation(), step);
        }
        if (scene::Hunting(hunter.state) || hunter.state == scene::HunterState::Searching) {
            Groan(scene, zombie, arsenal, step);
        }
    }

    // A door shut in its face (ADR-0222): it stands before it and bangs.
    if (BangsOnDoor(scene, playerEntity, zombie, hunter, refuge, step)) {
        const glm::vec3 toDoor = Flat(world.Get<game::Door>(zombie.door).middle - zombie.feet);
        static_cast<void>(
            scene::WalkAmongOthers(hunter, body(), std::nullopt, 0.0f, scene.Walkers(), scene.Navigation(), step));
        if (glm::length(toDoor) > 0.01f) {
            const float turn = std::remainder(YawOf(toDoor) - zombie.yaw, glm::two_pi<float>());
            zombie.yaw += std::clamp(turn, -breed.turnSpeed * step, breed.turnSpeed * step);
        }
        zombie.flinch = std::max(zombie.flinch - step, 0.0f);
        MoveZombie(physics, zombie, glm::vec3(0.0f), step);
        return;
    }

    // It does not go into a save room (ADR-0152), nor further from its home than its leash (ADR-0165); it goes the way
    // the navigation mesh finds (ADR-0069), and round the others (ADR-0210). Its pace: a dog gallops after the player;
    // the dead walk at their behaviour's pace.
    scene::KeepWithin(move, hunter, traits, body(), refuge);
    const bool running = breed.runSpeed > 0.0f && hunter.state == scene::HunterState::Chasing;
    // One with a gait for each shuffles about while it knows of nobody, and hurries to what it sees or hears
    // (ADR-0228).
    const bool twoGaits = HasClip(world, zombie.model, "hurry") && breed.strollSpeed > 0.0f;
    const bool strolls = twoGaits && scene::Idle(hunter.state);
    const float walks = strolls ? StrollsAt(world, zombie.model, breed) : breed.walkSpeed;
    const float pace = (running ? breed.runSpeed : walks * speed) * Limping(zombie);
    const scene::HunterStride stride =
        scene::WalkAmongOthers(hunter, body(), move.target, pace, scene.Walkers(), scene.Navigation(), step);
    if (stride.crosses.has_value() && hunter.state != scene::HunterState::Attacking &&
        TakeLink(scene, playerEntity, entity, zombie, hunter, *stride.crosses)) {
        return;
    }
    const std::optional<glm::vec3>& target = stride.target;
    // Waiting behind others, it looks at who it sees.
    move.facePrey = move.facePrey || (stride.held && hunter.sees);

    // It turns while it walks (ADR-0212).
    zombie.yaw = stride.yaw;
    if (!target.has_value() && move.facePrey) {
        const glm::vec3 toward = Flat(player.feet - zombie.feet);
        if (glm::length(toward) > 0.01f) {
            const float turn = std::remainder(YawOf(toward) - zombie.yaw, glm::two_pi<float>());
            zombie.yaw += std::clamp(turn, -breed.turnSpeed * step, breed.turnSpeed * step);
        }
    }
    zombie.flinch = std::max(zombie.flinch - step, 0.0f);
    if (zombie.flinch > 0.0f || hunter.state == scene::HunterState::Attacking) {
        hunter.stride = 0.0f; // A hit stops it, and so does a blow of its own.
    }
    const bool walking = hunter.stride > 0.0f;
    const glm::vec3 facing(-std::sin(zombie.yaw), 0.0f, -std::cos(zombie.yaw));
    glm::vec3 velocity{0.0f};
    if (walking) {
        velocity = facing * stride.speed;
    } else if (hunter.state == scene::HunterState::Attacking && zombie.leaping) {
        velocity = facing * breed.leapSpeed * LeapPush(breed, zombie.swing / breed.leapTime);
    }
    MoveZombie(physics, zombie, velocity, step);
    HushWhatItPushes(scene, zombie);

    const float moved = glm::length(Flat(zombie.walked)) / step;
    // Behind others, one that chases waits its turn; the rest go elsewhere in the end.
    const bool waits = stride.held && hunter.state != scene::HunterState::Chasing;
    scene::GiveUpWhenStuck(hunter, body(), walking || waits, moved, walking ? stride.speed : pace, step);
    // Held by a door that stands open across its way, it pushes it shut (ADR-0225).
    if (hunter.stuck > kLeafHolds && zombie.breed->bangs && game::PushLeafShut(world, zombie.feet, kLeafReach)) {
        hunter.stuck = 0.0f;
        DAI_LOG_INFO("sandbox", "One of the dead pushes a door shut at {:.1f} {:.1f} {:.1f}", zombie.feet.x,
                     zombie.feet.y, zombie.feet.z);
    }

    if (hunter.state != scene::HunterState::Attacking) {
        if (walking && running && stride.speed > breed.walkSpeed) {
            Play(world, zombie.model, "run", {.speed = stride.speed / breed.runClipSpeed, .fade = kZombieFade});
        } else if (walking) {
            const std::string_view gait = twoGaits && !strolls ? "hurry" : breed.walks;
            Play(world, zombie.model, gait, {.speed = stride.speed / breed.walkClipSpeed, .fade = kZombieFade});
        } else {
            Play(world, zombie.model, breed.waits, {.fade = kZombieFade});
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

ecs::Entity AddBareArms(scene::Scene& scene, ecs::Entity playerEntity, WeaponKind weapon, const std::string& path) {
    ecs::World& world = scene.World();
    const ecs::Entity model = HeldModel(scene, playerEntity, path);
    if (model.IsNull()) {
        return {};
    }
    // The weapon's parts are rigid, the arms skinned.
    std::vector<ecs::Entity> parts;
    world.Each<scene::MeshRenderer>([&](ecs::Entity entity, const scene::MeshRenderer& /*renderer*/) {
        if (world.IsDescendantOf(entity, model)) {
            parts.push_back(entity);
        }
    });
    for (const ecs::Entity part : parts) {
        world.Remove<scene::MeshRenderer>(part);
    }
    const WeaponSpec& spec = kWeapons[static_cast<std::size_t>(weapon)];
    auto& transform = world.Get<ecs::LocalTransform>(model);
    transform.translation = spec.offset;
    transform.rotation = HeldRotation(spec);
    transform.scale = glm::vec3(0.0f);
    return model;
}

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

void SetUpCombat(scene::Scene& scene, ecs::Entity playerEntity, std::string_view voice) {
    ecs::World& world = scene.World();
    Arsenal arsenal;
    arsenal.random.seed(scene.NextSeed());
    for (std::size_t kind = 0; kind < kWeaponKinds; ++kind) {
        arsenal.fire[kind] = LoadSound(scene, kWeapons[kind].fireSound);
        arsenal.reload[kind] = LoadSound(scene, kWeapons[kind].reloadSound);
        if (kWeapons[kind].boltSound != nullptr) {
            arsenal.bolt[kind] = LoadSound(scene, kWeapons[kind].boltSound);
        }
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
        if (arsenal.hurts.empty() || arsenal.die.IsNull()) {
            DAI_LOG_WARNING("sandbox", "The voice in '{}' has no hurt_1.wav or no die.wav", voice);
        }
    }
    arsenal.moan = LoadSound(scene, "zombie_moan.wav");
    arsenal.land = LoadSound(scene, "footstep_fall.wav");
    for (std::size_t n = 0; n < arsenal.bursts.size(); ++n) {
        arsenal.bursts[n] = LoadSound(scene, std::format("Physics/hit_flesh_heavy_{}.wav", n + 1));
    }
    arsenal.groans = {LoadSound(scene, "zombie_groan1.wav"), LoadSound(scene, "zombie_groan2.wav"),
                      LoadSound(scene, "zombie_groan3.wav")};

    for (std::size_t kind = 0; kind < kWeaponKinds; ++kind) {
        arsenal.models[kind] = HeldModel(scene, playerEntity, kWeapons[kind].model);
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

animation::FootworkOptions FeetOfPeople() {
    return {.legs = {{{"thigh_l", "calf_l", "foot_l", "ball_l"}, {"thigh_r", "calf_r", "foot_r", "ball_r"}}},
            .pelvis = "pelvis",
            .walk = "walk",
            .hurry = "hurry",
            .stands = {"wait", "hit", "hit_head"}};
}

animation::LivelinessOptions LifeOfPeople(const glm::vec3& forward, std::uint32_t seed) {
    return {.chest = {"spine_01", "spine_02", "spine_03"},
            .neck = "neck_01",
            .head = "head",
            .arms = {{{"clavicle_l", "upperarm_l", "lowerarm_l", "hand_l"},
                      {"clavicle_r", "upperarm_r", "lowerarm_r", "hand_r"}}},
            .forward = forward,
            .uneven = {"wait", "walk", "hurry"},
            .seed = seed};
}

void HideCutEnds(ecs::World& world, ecs::Entity model) {
    static_cast<void>(TakeCutEnds(world, model));
}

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
        // Those on her rig walk on their feet (ADR-0214); a dog and the factory's dead have their clips' own.
        if (animator->SetRootMotion("Root") && animator->SetFootwork(FeetOfPeople())) {
            const std::array<std::pair<std::string, float>, 2> neck{{{"neck_01", 0.4f}, {"head", 1.0f}}};
            const glm::vec3 forward = animator->Feet()->TheWalk().forward;
            static_cast<void>(animator->SetLookChainFacing(neck, forward, kLookMost));
            // No two alike, and each the same whenever the level is played.
            static_cast<void>(animator->SetLiveliness(
                LifeOfPeople(forward, (static_cast<std::uint32_t>(node.Index()) * 2654435761U) + 11U)));
        }
    }

    Zombie zombie;
    zombie.model = model;
    zombie.cuts = TakeCutEnds(world, model);
    zombie.ragdoll = std::move(setup.ragdoll);
    zombie.breed = &BreedOf(setup.creature);
    zombie.pack = std::move(setup.pack);
    zombie.wakes = std::move(setup.wakes);
    zombie.wakesAt = setup.wakesAt;
    // One that lies is seen where it lies: its wakes name only gets it up (ADR-0166).
    zombie.lies = setup.lies;
    zombie.lying = setup.lies;
    zombie.risesWithin = setup.risesWithin;
    zombie.restsFor = setup.rests;
    if (zombie.lying) {
        Play(world, model, LyingOf(world, model).clip, {.loop = false, .speed = 0.0f, .fade = 0.0f, .restart = true});
    }
    zombie.asleep = !zombie.wakes.empty() && !zombie.lying;
    if (zombie.asleep && !world.Has<scene::RayVisibility>(node)) {
        world.Add<scene::RayVisibility>(node, scene::RayVisibility{false, false, false, false});
    }
    zombie.health = zombie.breed->health;
    scene::Hunter hunter;
    hunter.home = setup.home.value_or(transform.translation);
    zombie.drops = std::move(setup.drops);
    zombie.dropsLift = setup.dropsLift;
    zombie.dies = std::move(setup.dies);
    zombie.ways = WaysFor(world, zombie);
    if (zombie.breed->weakDamage > 0.0f) {
        FindWeakPoints(world, zombie);
    }
    // Each zombie its own: its choices, where it searches.
    hunter.seed = static_cast<std::uint32_t>(node.Index()) * 2654435761u + 7u;
    physics::CharacterConfig config;
    config.radius = zombie.breed->radius;
    config.height = zombie.breed->height;
    config.strength = zombie.breed->strength;
    zombie.character = physics.AddCharacter(config, transform.translation);
    zombie.body = physics.CharacterBody(zombie.character);
    zombie.feet = transform.translation;
    zombie.previousFeet = zombie.feet;
    zombie.yaw = YawOf(transform.rotation * math::kForward);
    zombie.previousYaw = zombie.yaw;
    hunter.patrol = ParsePatrol(patrol, zombie.feet);
    // Each one starts its patrol at its own time.
    std::minstd_rand random{static_cast<std::uint32_t>(node.Index()) + 1U};
    hunter.timer = Random(random, 0.0f, scene::kPatrolWait);
    zombie.groanTime = Random(random, 1.0f, 6.0f);
    world.Add<Zombie>(node, std::move(zombie));
    world.Add<scene::Hunter>(node, std::move(hunter));
    // Scenes may have it, by its name in the level, and it goes on from where they leave it (ADR-0246).
    const auto moves = [&scene, node](const math::Transform& feet) {
        Zombie& own = scene.World().Get<Zombie>(node);
        own.feet = feet.translation;
        own.previousFeet = own.feet;
        own.walked = glm::vec3(0.0f);
        own.previousCarried = own.carried;
        own.verticalSpeed = 0.0f;
        own.yaw = YawOf(feet.rotation * math::kForward);
        own.previousYaw = own.yaw;
        scene.Physics().SetCharacterPosition(own.character, own.feet);
    };
    world.Add<scene::Role>(node, scene::Role{.taken = [&scene, node] { scene.World().Get<Zombie>(node).acting = true; },
                                             .moved = moves,
                                             .given =
                                                 [&scene, node, moves](const math::Transform& feet) {
                                                     moves(feet);
                                                     scene.World().Get<Zombie>(node).acting = false;
                                                 }});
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
        Say(player, "message.weapon_held", kHeldMessageTime);
        return;
    }
    player.drawWanted = true;
}

void FreeWeapon(Player& player) {
    player.weaponHeld = false;
    DrawWeapon(player);
}

void ShakeFree(scene::Scene& scene, ecs::Entity playerEntity, const input::InputState& input,
               const input::ActionMap& actions, bool byHolding, float delta) {
    Player& player = scene.World().Get<Player>(playerEntity);
    if (!player.grab.has_value()) {
        player.grabRest = std::max(player.grabRest - delta, 0.0f);
        return;
    }
    Grab& grab = *player.grab;
    grab.forced = std::max(grab.forced - (delta / kForcedFor), 0.0f);
    grab.strainRest = std::max(grab.strainRest - delta, 0.0f);
    if (byHolding) {
        static_cast<void>(ShakeByHolding(grab.struggle, actions.IsDown(input, Interact), delta));
        // The option asks for one button, which only words can name.
        if (TellsHow(grab.struggle, player.knowsGrab)) {
            Say(player, "message.break_free.hold", 1.0f);
        }
        return;
    }
    const float aside = actions.Value(input, MoveRight);
    // Whatever the hands go for in a fright counts, not only the sides.
    const bool pressed = std::ranges::any_of(std::array{Interact, Jump, Fire, Reload, Crouch},
                                             [&](Action action) { return actions.WasPressed(input, action); });
    const Shaken shaken = Shake(grab.struggle, aside > 0.5f ? 1 : (aside < -0.5f ? -1 : 0), pressed, delta);
    if (shaken == Shaken::Nothing) {
        return;
    }
    const float strength = shaken == Shaken::Push ? 1.0f : 0.6f;
    grab.forced = std::max(grab.forced, strength);
    // Felt on the side she is thrown to: the heavy motor is in the left hand, the light one in the right.
    const bool left = grab.struggle.thrown < 0;
    Kick(player, left ? 0.7f * strength : 0.1f, left ? 0.1f : 0.9f * strength, 0.12f);
    if (grab.strainRest <= 0.0f) {
        grab.strainRest = kStrainEvery;
        StrainHerBody(scene, playerEntity, strength);
    }
}

void UpdateWeapons(scene::Scene& scene, ecs::Entity playerEntity, const input::InputState& input,
                   const input::ActionMap& actions, float delta) {
    ecs::World& world = scene.World();
    Player& player = world.Get<Player>(playerEntity);
    Arsenal* arsenal = world.TryGet<Arsenal>(playerEntity);
    player.weaponBusy = std::max(player.weaponBusy - delta, 0.0f);
    player.switching = std::min(player.switching + delta, kSwitchTime);
    player.hurtTime = std::max(player.hurtTime - delta, 0.0f);
    player.hurtMarker = std::max(player.hurtMarker - delta, 0.0f);
    if (arsenal != nullptr && arsenal->caseIn >= 0.0f) {
        arsenal->caseIn -= delta;
        if (player.dead || player.weapon != WeaponKind::Rifle) {
            arsenal->caseIn = -1.0f;
        } else if (arsenal->caseIn < 0.0f) {
            ThrowCase(scene, playerEntity, player, arsenal);
        }
    }
    Wind(player, delta);
    player.barrelHeat = std::max(player.barrelHeat - delta, 0.0f);
    player.sinceShot = std::min(player.sinceShot + delta, 10.0f);
    const bool trigger = actions.IsDown(input, Fire) || actions.Value(input, FireTrigger) > 0.5f;
    if (!trigger) {
        player.drawnByTrigger = false;
    }
    bool fire = trigger && player.mayFire && !player.climbing;
    // Held (ADR-0222), her hands are on what holds her.
    if (player.grab.has_value()) {
        player.weaponBusy = std::max(player.weaponBusy, 0.15f);
        fire = false;
    }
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
    if (player.holstered && !player.dead && !player.climbing) {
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
    scene::Hunter* sent = nullptr;
    float nearest = within;
    world.Each<Zombie, scene::Hunter>([&](ecs::Entity /*entity*/, const Zombie& zombie, scene::Hunter& hunter) {
        const float distance = glm::distance(zombie.feet, feet);
        if (!scene::Idle(hunter.state) || zombie.asleep || zombie.lying || hunter.heard.has_value() ||
            distance < kSentFrom || distance >= nearest || !unseen(zombie.feet + (math::kUp * 1.2f))) {
            return;
        }
        sent = &hunter;
        nearest = distance;
    });
    if (sent == nullptr) {
        return false;
    }
    sent->heard = feet;
    return true;
}

void FellZombies(scene::Scene& scene, const glm::vec3& place, float within) {
    constexpr float kSameFloor = 2.5f;
    ecs::World& world = scene.World();
    std::vector<ecs::Entity> near;
    world.Each<Zombie, scene::Hunter>([&](ecs::Entity entity, const Zombie& zombie, const scene::Hunter& hunter) {
        if (!zombie.asleep && !zombie.lying && hunter.state != scene::HunterState::Dying &&
            glm::distance(zombie.feet, place) < within && std::abs(zombie.feet.y - place.y) < kSameFloor) {
            near.push_back(entity);
        }
    });
    // Not inside Each: a death's sequence and its ragdoll touch other components.
    for (const ecs::Entity entity : near) {
        Kill(scene, world.Get<Zombie>(entity), world.Get<scene::Hunter>(entity), nullptr, true);
    }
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
        scene::Hunter& hunter = world.Get<scene::Hunter>(entity);
        // One that lay as dead gets up (ADR-0166).
        if (zombie.lying) {
            Rise(scene, zombie, hunter, playerFeet);
            continue;
        }
        Rouse(scene, entity, zombie);
        zombie.yaw = YawOf(playerFeet - zombie.feet);
        zombie.previousYaw = zombie.yaw;
        scene::Alert(hunter, playerFeet);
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

namespace {

// How near its place anyone keeps one that lies from getting up, and how near the player must be for it to know of
// them.
constexpr float kRisesClear = 0.9f;
constexpr float kRisesKnowing = 12.0f;
constexpr float kRisesTold = 9.0f;
constexpr float kTriesAgain = 0.5f;

/// One that fell gets up from where and how it lies (ADR-0221). False when it cannot yet.
bool RiseAgain(scene::Scene& scene, ecs::Entity playerEntity, ecs::Entity entity) {
    ecs::World& world = scene.World();
    physics::PhysicsWorld& physics = scene.Physics();
    Zombie& zombie = world.Get<Zombie>(entity);
    Player& player = world.Get<Player>(playerEntity);
    const auto* ragdoll = world.TryGet<scene::Ragdoll>(zombie.model);
    if (ragdoll == nullptr || !ragdoll->IsFrozen()) {
        return false;
    }
    std::optional<scene::WayUp> way = scene::FindWayUp(world, zombie.model, kWaysUp);
    if (!way.has_value()) {
        return false;
    }
    // On the floor it lies on, where there is room to walk.
    glm::vec3 feet = way->place.translation;
    if (const std::optional<physics::RayHit> floor =
            physics.CastRayAtLevel(feet + (math::kUp * kFloorSearch), -math::kUp, kFloorSearch + 1.5f)) {
        feet = floor->position;
    }
    if (const navigation::NavMesh* mesh = scene.Navigation()) {
        const std::optional<glm::vec3> walked = mesh->NearestPoint(feet, glm::vec3(1.0f, 1.0f, 1.0f));
        if (!walked.has_value()) {
            return false;
        }
        feet.x = walked->x;
        feet.z = walked->z;
    }
    const auto near = [&feet](const glm::vec3& other) {
        return std::abs(other.y - feet.y) < 1.5f && glm::length(Flat(other - feet)) < kRisesClear;
    };
    if (near(player.feet) || std::ranges::any_of(ZombiePlaces(scene), near)) {
        return false;
    }
    way->place.translation = feet;
    const auto* model = world.TryGet<ecs::LocalTransform>(zombie.model);
    const glm::quat turned = model != nullptr ? model->rotation : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    if (const core::Result<void> raised = scene::RaiseRagdoll(world, physics, zombie.model, way->place, kGathers);
        !raised) {
        DAI_LOG_WARNING("sandbox", "One that fell cannot get up: {}", core::Format(raised.error()));
        zombie.rests = -1.0f;
        return true;
    }
    zombie.rests = -1.0f;
    zombie.feet = feet;
    zombie.previousFeet = feet;
    zombie.yaw = YawOf(way->place.rotation * glm::inverse(turned) * math::kForward);
    zombie.previousYaw = zombie.yaw;
    zombie.verticalSpeed = 0.0f;
    zombie.crossing = false;
    zombie.health =
        std::max(static_cast<int>(std::lround(static_cast<float>(zombie.breed->health) * zombie.breed->risesWith)), 1);
    zombie.bleed = 0.0f;
    zombie.pool = -1.0f;
    zombie.flinch = 0.0f;
    zombie.leaping = false;
    zombie.look = 0.0f;
    physics::CharacterConfig config;
    config.radius = zombie.breed->radius;
    config.height = zombie.breed->height;
    config.strength = zombie.breed->strength;
    zombie.character = physics.AddCharacter(config, feet);
    zombie.body = physics.CharacterBody(zombie.character);
    // It gathers itself before it moves, and thinks of nothing until it stands.
    const float length = ClipLength(world, zombie.model, way->clip) / kRisesAt;
    zombie.stagger = length;
    zombie.groanTime = length;
    Play(world, zombie.model, way->clip, {.loop = false, .speed = kRisesAt, .fade = 0.0f, .restart = true});
    scene::Hunter& hunter = world.Get<scene::Hunter>(entity);
    hunter.state = scene::HunterState::Waiting;
    hunter.path.clear();
    hunter.memory = 0.0f;
    hunter.heard.reset();
    hunter.sees = false;
    hunter.stuck = 0.0f;
    const float away = glm::distance(player.feet, feet);
    if (away < kRisesKnowing && !player.dead) {
        scene::Alert(hunter, player.feet);
    }
    if (const Arsenal* arsenal = world.TryGet<Arsenal>(playerEntity)) {
        scene.Sounds().Play(arsenal->groans.front(), {.position = feet,
                                                      .volume = kZombieVoiceVolume,
                                                      .minDistance = 2.0f,
                                                      .maxDistance = 25.0f,
                                                      .pitch = zombie.breed->voicePitch * 0.85f});
        scene.ShowCaption({.text = "caption.zombie_rises", .seconds = 2.5f, .position = feet, .reach = 15.0f});
    }
    // Once, she says what she sees: what lies here does not stay down unless its head is gone.
    if (!player.toldTheyRise && away < kRisesTold && !player.dead) {
        player.toldTheyRise = true;
        Say(player, "message.they_rise", kRisesMessage);
    }
    DAI_LOG_INFO("sandbox", "One that fell gets up again at {:.1f} {:.1f} {:.1f}, by '{}', {:.2f} m off", feet.x,
                 feet.y, feet.z, way->clip, way->error);
    return true;
}

} // namespace

void UpdateZombies(scene::Scene& scene, ecs::Entity playerEntity, float step) {
    // How lit the player is (ADR-0070): the lamps around, and their own flashlight, which shows them.
    const Player& player = scene.World().Get<Player>(playerEntity);
    const glm::vec3 chest = player.feet + math::kUp * (player.eyeHeight * 0.7f);
    // The rays leave the player's own body out: from inside it, they would all stop there (ADR-0149).
    float exposure = scene::Exposure(scene::Illuminance(scene.World(), &scene.Physics(), chest, player.flashlight,
                                                        scene.Physics().CharacterBody(player.character)),
                                     player.litLux);
    if (player.flashlightOn) {
        exposure = std::max(exposure, 0.8f);
    }
    std::vector<ecs::Entity> zombies;
    std::vector<ecs::Entity> rising;
    std::vector<ecs::Entity> restless;
    // Those still asleep (ADR-0162) are not there yet. Those that lie as dead (ADR-0166) do nothing until the
    // player comes near enough, on their floor.
    scene.World().Each<Zombie, scene::Hunter>(
        [&](ecs::Entity entity, const Zombie& zombie, const scene::Hunter& hunter) {
            if (zombie.acting) {
                return;
            }
            if (zombie.lying) {
                if (hunter.state != scene::HunterState::Dying && !player.dead && zombie.risesWithin > 0.0f &&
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
        Rise(scene, scene.World().Get<Zombie>(entity), scene.World().Get<scene::Hunter>(entity), player.feet);
    }
    scene.World().Each<Zombie>([&](ecs::Entity entity, Zombie& zombie) {
        if (zombie.rests >= 0.0f) {
            zombie.rests -= step;
            if (zombie.rests < 0.0f) {
                restless.push_back(entity);
            }
        }
    });
    for (const ecs::Entity entity : restless) {
        if (!RiseAgain(scene, playerEntity, entity)) {
            scene.World().Get<Zombie>(entity).rests = kTriesAgain;
        }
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
        Think(scene, playerEntity, entity, scene.World().Get<Zombie>(entity), scene.World().Get<scene::Hunter>(entity),
              step, exposure);
    }
    // What held her may be gone: stopped by a sequence, or on fire.
    if (Player& held = scene.World().Get<Player>(playerEntity); held.grab.has_value()) {
        const Zombie* holder =
            scene.World().IsAlive(held.grab->by) ? scene.World().TryGet<Zombie>(held.grab->by) : nullptr;
        if (holder == nullptr || !holder->holds) {
            held.grab.reset();
        }
    }
    if (navigation::Crowd* walkers = scene.Walkers()) {
        walkers->Step(step);
    }
    // A dog that saw the player brings its pack (ADR-0149): those in earshot come to where it saw them.
    for (const ecs::Entity entity : zombies) {
        Zombie& caller = scene.World().Get<Zombie>(entity);
        if (!caller.calling) {
            continue;
        }
        caller.calling = false;
        const glm::vec3 seen = scene.World().Get<scene::Hunter>(entity).lastSeen;
        for (const ecs::Entity other : zombies) {
            const Zombie& member = scene.World().Get<Zombie>(other);
            scene::Hunter& mind = scene.World().Get<scene::Hunter>(other);
            if (other != entity && member.pack == caller.pack && mind.state != scene::HunterState::Dying &&
                glm::distance(member.feet, caller.feet) < kPackCall) {
                mind.lastSeen = seen;
                mind.heard = seen;
                mind.memory = scene::kHunterMemory;
            }
        }
    }
}

void SaveZombies(scene::Scene& scene, scene::SaveData& data) {
    scene.World().Each<Zombie, scene::Hunter, scene::SaveKey>(
        [&](ecs::Entity entity, const Zombie& zombie, const scene::Hunter& hunter, const scene::SaveKey& key) {
            const std::string prefix = "zombie." + key.value;
            // One on its way over a link is where that starts; on a ladder, at the rung it is at (ADR-0224).
            const auto* climber = scene.World().TryGet<scene::Climber>(entity);
            const bool crosses = zombie.crossing && hunter.state != scene::HunterState::Dying;
            data.Put(prefix + ".feet", crosses ? zombie.crossesFrom : zombie.feet);
            if (crosses && climber != nullptr) {
                data.Put(prefix + ".rung", static_cast<double>(climber->climb.Rung()));
                data.Put(prefix + ".climbs", zombie.goesUp);
            }
            data.Put(prefix + ".yaw", static_cast<double>(zombie.yaw));
            data.Put(prefix + ".health", static_cast<double>(zombie.health));
            data.Put(prefix + ".dead", hunter.state == scene::HunterState::Dying);
            // The parts it lost (ADR-0222), a bit each: one without a leg still crawls.
            std::uint32_t lost = 0;
            for (std::size_t part = 0; part < kBodyParts; ++part) {
                lost |= zombie.severed[part] ? 1U << part : 0U;
            }
            if (lost != 0) {
                data.Put(prefix + ".lost", static_cast<double>(lost));
            }
            // When one that fell gets up (ADR-0221).
            if (zombie.fell) {
                data.Put(prefix + ".fell", true);
                data.Put(prefix + ".rests", static_cast<double>(zombie.rests));
            }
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

namespace {

/// The parts a saved game says a body had lost: they are shown no more.
void LoseParts(ecs::World& world, Zombie& zombie, std::uint32_t lost) {
    for (std::size_t part = 0; part < kBodyParts; ++part) {
        if ((lost >> part & 1U) == 0U) {
            continue;
        }
        zombie.severed[part] = true;
        for (const ecs::Entity entity : PartEntities(world, zombie.model, PartName(static_cast<BodyPart>(part)))) {
            world.Remove<scene::SkinnedMeshRenderer>(entity);
        }
    }
    ShowCutEnds(world, zombie.cuts, true, PartsLeft(zombie));
}

} // namespace

namespace {

/// Puts one back on the ladder it was on when the game was saved, at whose end it stands: it climbs to its rung again,
/// at once.
void BackOnLadder(scene::Scene& scene, ecs::Entity entity, Zombie& zombie, scene::Hunter& hunter, std::uint32_t rung,
                  bool goesUp) {
    constexpr float kNear = 0.3f;
    constexpr float kStep = 1.0f / 60.0f;
    constexpr float kLongest = 60.0f;
    using navigation::NavWay;
    ecs::World& world = scene.World();
    const std::vector<scene::WayOff>& ways = scene.Ways();
    for (std::uint32_t index = 0; index < ways.size(); ++index) {
        const navigation::NavLink& link = ways[index].link;
        const bool top = glm::distance(link.to, zombie.feet) < kNear;
        if (link.way != NavWay::Ladder || (!top && glm::distance(link.from, zombie.feet) >= kNear) ||
            !TakeLink(scene, entity, entity, zombie, hunter, {.link = index, .backwards = top})) {
            continue;
        }
        auto& climber = world.Get<scene::Climber>(entity);
        animation::Climb& climb = climber.climb;
        for (float time = 0.0f;
             time < kLongest && (climb.Where() == animation::Climb::Phase::GettingOn ||
                                 (climb.Where() == animation::Climb::Phase::Climbing && climb.Rung() != rung));
             time += kStep) {
            climb.Advance(kStep, top ? -1.0f : 1.0f);
        }
        static_cast<void>(climb.TakeContacts());
        zombie.goesUp = goesUp;
        zombie.feet = climb.Place().feet;
        zombie.previousFeet = zombie.feet;
        zombie.yaw = YawOf(climb.Place().facing);
        zombie.previousYaw = zombie.yaw;
        return;
    }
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
        scene::Hunter& hunter = world.Get<scene::Hunter>(entity);
        const std::string prefix = "zombie." + key->value;
        if (zombie.crossing) {
            LeaveLink(scene, entity, zombie);
        }
        // One that had woken when the game was saved is awake (ADR-0162): where the save has it, below.
        if (const bool asleep = data.Flag(prefix + ".asleep").value_or(true); zombie.asleep && !asleep) {
            Rouse(scene, entity, zombie);
        }
        // One that had got up (ADR-0166) stands.
        if (const bool lying = data.Flag(prefix + ".lying").value_or(true); zombie.lying && !lying) {
            zombie.lying = false;
            Play(world, zombie.model, "wait", {.fade = 0.0f, .restart = true});
        }
        const bool dead = data.Flag(prefix + ".dead").value_or(false);
        // One from before they got up again stays where it lies.
        zombie.fell = data.Flag(prefix + ".fell").value_or(dead);
        const int health = static_cast<int>(data.Number(prefix + ".health").value_or(zombie.health));
        LoseParts(world, zombie, static_cast<std::uint32_t>(data.Number(prefix + ".lost").value_or(0.0)));
        if (dead) {
            // Dead where it fell, lying as it lay (ADR-0131); a save from before ragdolls plays the die clip.
            StopZombie(scene, zombie, hunter);
            if (!LayCorpse(scene, zombie, data, prefix)) {
                Play(world, zombie.model, "die", {.loop = false, .fade = 0.0f, .restart = true});
            } else {
                zombie.rests = static_cast<float>(data.Number(prefix + ".rests").value_or(-1.0));
            }
        } else {
            zombie.health = health;
        }
        // The breed its health makes it (ADR-0165), with a weak point burst for each change; a corpse has none.
        const Breed& now = BreedAt(*zombie.breed, zombie.health);
        const std::size_t burst =
            dead ? zombie.weak.size() : static_cast<std::size_t>(ChangesBetween(*zombie.breed, now));
        for (std::size_t index = 0; index < std::min(burst, zombie.weak.size()); ++index) {
            Burst(scene, zombie, index, nullptr);
        }
        zombie.breed = &now;
        const auto legs = {BodyPart::ThighLeft, BodyPart::ThighRight, BodyPart::ShinLeft, BodyPart::ShinRight};
        if (!dead && Crawls(world, zombie) && std::ranges::any_of(legs, [&zombie](BodyPart part) {
                return zombie.severed[static_cast<std::size_t>(part)];
            })) {
            GoDown(scene, zombie, hunter);
        }
        zombie.yaw = static_cast<float>(data.Number(prefix + ".yaw").value_or(zombie.yaw));
        zombie.previousYaw = zombie.yaw;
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
        if (!dead) {
            hunter.state = scene::HunterState::Waiting;
            if (const std::optional<double> rung = data.Number(prefix + ".rung")) {
                BackOnLadder(scene, entity, zombie, hunter, static_cast<std::uint32_t>(*rung),
                             data.Flag(prefix + ".climbs").value_or(true));
            }
        }
        hunter.timer = scene::kPatrolWait;
        hunter.memory = 0.0f;
        hunter.path.clear();
    }
}

Threat ZombieThreat(scene::Scene& scene, const glm::vec3& feet) {
    Threat threat;
    scene.World().Each<Zombie, scene::Hunter>(
        [&](ecs::Entity /*entity*/, const Zombie& zombie, const scene::Hunter& hunter) {
            if (zombie.asleep || zombie.lying) {
                return;
            }
            const float distance = glm::distance(zombie.feet, feet);
            float tension = 0.0f;
            if (scene::Hunting(hunter.state)) {
                ++threat.hunting;
                tension = 0.55f + 0.45f * (1.0f - std::clamp(distance / 20.0f, 0.0f, 1.0f));
            } else if (hunter.state != scene::HunterState::Dying) {
                tension = 0.3f * (1.0f - std::clamp(distance / 15.0f, 0.0f, 1.0f));
                threat.unaware = std::min(threat.unaware.value_or(distance), distance);
            }
            threat.tension = std::max(threat.tension, tension);
        });
    return threat;
}

std::vector<glm::vec3> ZombiePlaces(scene::Scene& scene) {
    std::vector<glm::vec3> places;
    scene.World().Each<Zombie, scene::Hunter>(
        [&places](ecs::Entity /*entity*/, const Zombie& zombie, const scene::Hunter& hunter) {
            if (hunter.state != scene::HunterState::Dying) {
                places.push_back(zombie.feet);
            }
        });
    return places;
}

std::vector<AimTarget> AimTargets(scene::Scene& scene, const glm::vec3& eye, physics::BodyId ignore) {
    std::vector<AimTarget> targets;
    const physics::PhysicsWorld& physics = scene.Physics();
    scene.World().Each<Zombie, scene::Hunter>([&](ecs::Entity, const Zombie& zombie, const scene::Hunter& hunter) {
        if (zombie.asleep || hunter.state == scene::HunterState::Dying) {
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
        [alpha, &scene](ecs::Entity entity, const Zombie& zombie, ecs::LocalTransform& transform) {
            // Who climbs is where its climb is, which goes by the frame (UpdateClimbers).
            if (scene.World().Has<scene::Climber>(entity)) {
                return;
            }
            if (auto* animator = scene.World().TryGet<animation::Animator>(zombie.model)) {
                animator->SetCarried(glm::mix(zombie.previousCarried, zombie.carried, alpha));
            }
            transform.translation = glm::mix(zombie.previousFeet, zombie.feet, alpha);
            const float turned = std::remainder(zombie.yaw - zombie.previousYaw, glm::two_pi<float>());
            transform.rotation = glm::angleAxis(zombie.previousYaw + (turned * alpha), math::kUp);
        });
}

} // namespace sandbox
