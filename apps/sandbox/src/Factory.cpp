// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Factory.hpp"

#include <daidalos/animation/Animation.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Level.hpp>
#include <daidalos/scene/MeshPicker.hpp>
#include <daidalos/scene/Perception.hpp>

#include <glm/common.hpp>
#include <glm/ext/quaternion_trigonometric.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <format>
#include <limits>
#include <map>
#include <optional>
#include <random>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "AimAssist.hpp"
#include "Balance.hpp"
#include "Combat.hpp"
#include "Files.hpp"
#include "HouseEvents.hpp"
#include "Puzzles.hpp"

using namespace daidalos;

namespace sandbox {

namespace {

// The numbers of the original demo, whose units were 0.35 m.
constexpr float kCrouchFactor = 0.6f;
constexpr float kClimbSpeed = 2.1f;
constexpr float kLadderReach = 0.5f;       // Meters around a ladder that the player can hold it from.
constexpr float kLadderTopMargin = 0.2f;   // Meters above a ladder that the player can climb to.
constexpr float kLookDownOnLadder = -0.4f; // Radians of pitch: below that, forward climbs down.
constexpr float kStandHeight = 1.7f;
constexpr float kCrouchHeight = 0.9f;
constexpr float kEyeHeight = 1.5f; // Above the floor.
constexpr float kCrouchEyeHeight = 0.75f;
constexpr float kEyeSpeed = 4.0f; // Meters per second, when crouching and standing up.
constexpr float kPickupRadius = 1.75f;
// Items rest where they are, as they would (daidalos-engine-next-scripts/place_items.py): what shows them in the dark
// is a glint where the flashlight's beam catches them, now and then, the nearer the more often.
constexpr float kGlintRate = 1.2f;     // Glints per second, close up.
constexpr float kGlintRange = 18.0f;   // Meters: farther, none.
constexpr float kGlintScatter = 0.06f; // Meters around the item's glint point.
constexpr float kDoorRadius = 3.5f;    // Opens by itself this close.
// A wish to move shorter than this is standing still: a toggled run ends (ADR-0192).
constexpr float kStillWish = 0.2f;
// A run is this much faster than a walk at least, or it is not one: against a wall, sideways where running goes
// forward.
constexpr float kRunOverWalk = 1.2f;
// The player's breath (ADR-0192): seconds of running before it comes, seconds it takes to come on, and to come back.
constexpr float kBreathAfter = 4.0f;
constexpr float kWindUp = 1.5f;
constexpr float kWindDown = 6.0f;
// Opens this close to a cinematic camera (ADR-0120), which moves faster than the player: up by the time it passes.
constexpr float kCameraDoorRadius = 6.0f;
// A leaf on hinges opens for the camera only if its way goes through the doorway within these seconds (ADR-0192),
// looked at every step of them, and as much wider than the doorway on each side.
constexpr float kCameraDoorAhead = 2.0f;
constexpr float kCameraDoorStep = 0.05f;
constexpr float kCameraDoorMargin = 0.4f;
constexpr float kDoorOpenTime = 6.0f; // Seconds before it closes again.
constexpr float kDoorRise = 2.3f;     // Meters.
constexpr float kDoorSpeed = 2.3f;    // Meters per second.
constexpr int kHealthBonus = 25;
constexpr int kArmorBonus = 50;
constexpr float kDeadEyeHeight = 0.3f; // Above the floor, once the player is down.
constexpr float kMaxPitch = glm::radians(89.0f);
constexpr float kStickLookSpeed = 2.5f; // Radians per second.
constexpr float kMessageTime = 3.0f;    // Seconds.

// The factory's exposure, fog and sky are its level file's (ADR-0054). Without its darkness, Settings::darkness 0,
// it is exposed this many stops brighter, without its haze.
constexpr float kBrightStops = 4.0f;
constexpr glm::vec3 kFlashlightColor{1.06f, 1.0f, 0.86f};
constexpr float kFlashlightCandela = 1090.0f; // As bright as before 4 m away; a game may give its own.
constexpr float kFlashlightRange = 32.0f;     // Meters.
// The beam's shape is its profile's (ADR-0058): the cone only bounds it.
constexpr float kFlashlightInnerAngle = glm::radians(26.0f); // From the axis.
constexpr float kFlashlightOuterAngle = glm::radians(30.0f);
// The flashlight is held low and a little to the left, by the weapon: from the eye, its shadows would all fall
// straight behind what casts them, out of sight. It aims at what the player looks at, a few meters ahead. It was
// 30 cm to the left, which the owner found too far (ADR-0187).
constexpr glm::vec3 kFlashlightHand{-0.12f, -0.15f, 0.0f};
constexpr float kFlashlightAimDistance = 8.0f;
// The lens of the flashlight lying in a level (ADR-0189), the vintage one both games have: it lies along its +Z, its
// glass 15 cm out and 11 cm up.
constexpr glm::vec3 kLyingFlashlightLens{0.0f, 0.106f, 0.165f};
// The light of a shot, after the legacy handgun's: 0.7 grey, 45 degrees, 0.7 m in front of the eye.
constexpr glm::vec3 kMuzzleFlashColor{1.11f, 1.0f, 0.72f};
constexpr float kMuzzleFlashCandela = 150.0f; // As bright as before 2 m away.
constexpr float kMuzzleFlashRange = 7.0f;
// Each alarm turns, with the two red spots its level file hangs under it.
constexpr float kAlarmSpeed = 70.0f; // Degrees per second, when the level does not say.

// Sounds. Distances are the steps of the original, and a fall is heard from about 0.7 m high.
constexpr float kLadderDistance = 1.05f; // Meters climbed between two sounds.
constexpr float kMusicVolume = 0.35f;
// The score's layers (ADR-0068): all four at full tension are as loud as a loop at -16 LUFS at 1.0, the calm one alone
// at -35. At 0.2 (ADR-0190; 0.56 before the mix's gain) a fight's score is heard at about -19 LUFS, under the shots and
// the zombies' voices it plays with.
constexpr float kTensionVolume = 0.2f;
// The old demo's track under the score, low, all through play: the music of the place, which the score's
// layers then add their danger to.
constexpr float kClassicUnderScore = 0.1f;
// The house's mind (ADR-0194): seconds between two measures of the dark where she stands, and how much a blow startles
// her.
constexpr float kHouseMeasure = 0.25f;
constexpr float kBlowStartle = 0.15f;
// Below this tension (ADR-0068), with the house awake, the score is a murmur at this share of its volume (ADR-0195).
constexpr float kQuietThreat = 0.05f;
constexpr float kQuietScore = 0.3f;

enum class PickupKind { Health, Armor, HandgunAmmo, RifleAmmo, Flashlight, RedCard, Rifle, Key, Pouch, Item, Map };
constexpr std::size_t kPickupKinds = 11;

struct Pickup {
    PickupKind kind;
    /// Meters above its origin where the flashlight's glint shows: the level's "glint" tag.
    float glint = 0.1f;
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
    ecs::Entity beam;
};

/// Where the item boxes are (ADR-0150): an entity tagged "item_box", opened with the interact key.
struct ItemBox {};

/// A piece of furniture that is searched with the action button (ADR-0182): an entity tagged "search". The things
/// that lie inside its box when the level is built are in it: not seen and not taken until it is searched.
struct Searchable {
    /// Where the action button is used on it, and how big it is there.
    glm::vec3 place{0.0f};
    float radius = 0.4f;
    std::vector<ecs::Entity> holds;
    bool searched = false;
};

/// A switch on a wall (ADR-0183): an entity tagged "switch" that names a power circuit, which the lights of a room
/// name too (scene::LightAnimation::circuit). The action button cuts the circuit and restores it.
struct LightSwitch {
    std::string circuit;
    /// How the level turned it, which is how it stands when off. On, it is turned half round about the way it
    /// looks out of its wall, its own z: its dolly is up.
    glm::quat off{1.0f, 0.0f, 0.0f, 0.0f};
};

/// A thing in a piece of furniture (ADR-0182): it is not drawn, not laid and does not glint, and is taken by
/// searching the furniture.
struct Inside {};
/// Where the typewriters are (ADR-0152): an entity tagged "typewriter", which saves on the interact key.
struct Typewriter {};

/// A sound that plays for as long as the level does, from where its entity is.
struct LoopedSound {
    audio::ClipHandle clip;
    float volume = 1.0f;
    float minDistance = 1.5f;
    float maxDistance = 35.0f;
    /// As loud as the entity's light shines (ADR-0068).
    bool followsLight = false;
};

/// The surfaces steps were recorded on (ADR-0189), and how many steps of each.
constexpr std::array<std::pair<std::string_view, int>, 7> kStepSounds{
    {{"wood", 6}, {"stone", 6}, {"concrete", 6}, {"gravel", 4}, {"cloth", 6}, {"metal", 6}, {"water", 6}}};
/// A walking step's volume (ADR-0189, ADR-0190). The files are all as loud (make_recorded_sounds.py). The old steps
/// stood 10 to 13 dB over a room's own sound and were too loud; at 0.5, about as high as the room's own peaks (the
/// hall's fire, the rain), they were lost in it. At 0.7 they stand 3 dB higher.
constexpr float kStepVolume = 0.7f;
/// A wooden door opening or closing (ADR-0189): its creak and its thud, spread over a second or two, as loud as the
/// old motor's sounds were.
constexpr float kHingedDoorVolume = 2.0f;
/// Its handle tried while locked, and its key: short and sharp, they stand out at far less.
constexpr float kDoorHandleVolume = 0.7f;
/// How loud the other kinds are heard (ADR-0190), over the reference their sounds are made at: loudness.py's for a
/// sound played once, -30 LUFS at its loudest, to which the mix adds 6 dB. A factory door's motor as a wooden door
/// (+6 dB); a jump, a landing, a switch's or the flashlight's click as a step (-6 dB); a ladder's rung a little more
/// (-3 dB). A pickup is heard at the reference, -24 LUFS with the mix's gain.
constexpr float kMotorDoorVolume = 2.0f;
constexpr float kBodyVolume = 0.5f;
constexpr float kClickVolume = 0.5f;
constexpr float kLadderVolume = 0.7f;
/// Bullet impacts and thunder are made at their own levels: the mix's 6 dB would lift them as much as the rooms they
/// are heard in, and they take 3 back. Thunder at its nearest is then heard at about -20 LUFS, under a shot.
constexpr float kImpactVolume = 0.57f;
constexpr float kThunderVolume = 0.7f;
/// The factory's stingers (its scripted scares), heard at about -18 LUFS with the mix's gain.
constexpr float kStingerVolume = 0.3f;
/// Seconds a key takes to turn in a wooden door's lock before the door opens (ADR-0189): the recordings' length.
constexpr float kKeyTurnSeconds = 1.0f;

/// The sounds of the game, with the player's entity.
struct SoundBank {
    /// Footsteps by what the surface is made of (ADR-0067), recorded (ADR-0189: make_recorded_sounds.py in
    /// daidalos-engine-next-scripts), and impacts, made by make_surface_sounds.py there.
    std::map<std::string, std::vector<audio::ClipHandle>, std::less<>> surfaceSteps;
    std::map<std::string, std::vector<audio::ClipHandle>, std::less<>> surfaceImpacts;
    /// A wooden door on hinges (ADR-0189), recorded: opening, closing (it meets the frame 1 s in, as a leaf
    /// does), tried while locked, unlocked by its key, and slammed by a scene.
    std::vector<audio::ClipHandle> hingedOpen;
    std::vector<audio::ClipHandle> hingedClose;
    std::vector<audio::ClipHandle> hingedLocked;
    std::vector<audio::ClipHandle> hingedUnlock;
    /// A door the house slams (ADR-0195).
    audio::ClipHandle slam;
    /// The mix the player's state asks for (ADR-0067): 0 normal, 1 hurt, 2 dead, 3 the house's quiet (ADR-0195).
    int mixState = 0;
    std::array<audio::ClipHandle, kPickupKinds> pickups;
    audio::ClipHandle jump;
    audio::ClipHandle land;
    audio::ClipHandle ladder;
    audio::ClipHandle flashlight;
    audio::ClipHandle doorStart;
    audio::ClipHandle doorStop;
    audio::ClipHandle alarm;
    audio::ClipHandle fan;
    audio::ClipHandle music;
    /// The old demo's track, at full volume while the tour flies (ADR-0120), and how far it has come down
    /// towards kClassicUnderScore since the tour handed over, from 1 to 0.
    audio::VoiceHandle tourMusic;
    float tourMusicLevel = 1.0f;
    /// A save room's music (ADR-0152), the file it plays, and how far it has faded in.
    audio::VoiceHandle calm;
    std::string calmFile;
    float calmLevel = 0.0f;
    /// The score in layers and its stingers (ADR-0068): daidalos-engine-next-scripts/make_music.py.
    std::vector<audio::ClipHandle> tension;
    std::vector<audio::ClipHandle> stingers;
    audio::ClipHandle hum;
    /// The thunder that follows a storm's strikes (ADR-0158): make_ambience_sounds.py.
    std::vector<audio::ClipHandle> thunder;
    float ladderDistance = 0.0f;
    std::size_t lastStep = 0;
    std::minstd_rand random{std::random_device{}()};
};

/// The box around a ladder, in which the player climbs.
struct Ladder {
    glm::vec3 min{0.0f};
    glm::vec3 max{0.0f};
};

/// A light fixture that turns around the vertical axis.
struct Alarm {
    float degreesPerSecond = kAlarmSpeed;
};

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
    /// The key that opens it (ADR-0141), or none: the red card opens a locked door then.
    std::string key;
    /// Its box in the navigation mesh (ADR-0069), and whether the mesh has it shut.
    std::optional<navigation::NavBox> navBox;
    bool navShut = true;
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
};

/// What a door is heard doing (ADR-0189).
enum class DoorSound { Open, Close, Locked, Unlock };

/// The second leaf of a pair (ADR-0170): it swings as the door of its id does, on its own hinge.
struct DoorLeaf {
    int door = 0;
    float swing = 0.0f;
    float swingSign = 1.0f;
    glm::quat closedRotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 hinge{0.0f};
    /// How far it stands open, from 0 to 1.
    float shown = 0.0f;
    std::optional<navigation::NavBox> navBox;
    bool navShut = true;
};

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

template <class T>
T Number(const scene::Tags& tags, std::string_view key, T fallback) {
    const std::string_view text = tags.Value(key);
    T value = fallback;
    if (!text.empty()) {
        std::from_chars(text.data(), text.data() + text.size(), value);
    }
    return value;
}

/// A value "x,y,z".
glm::vec3 Vector(const scene::Tags& tags, std::string_view key) {
    glm::vec3 value{0.0f};
    const std::string_view text = tags.Value(key);
    const char* cursor = text.data();
    const char* const end = cursor + text.size();
    for (int axis = 0; axis < 3 && cursor < end; ++axis) {
        cursor = std::from_chars(cursor, end, value[axis]).ptr + 1; // Past the comma.
    }
    return value;
}

/// A child entity that holds a light, placed and turned relative to its parent.
ecs::Entity AddLight(ecs::World& world, ecs::Entity parent, const glm::vec3& offset, const glm::quat& rotation,
                     const scene::Light& light) {
    const ecs::Entity entity = world.Create();
    ecs::LocalTransform transform;
    transform.translation = offset;
    transform.rotation = rotation;
    world.Add<ecs::LocalTransform>(entity, transform);
    world.Add<scene::Light>(entity, light);
    [[maybe_unused]] const core::Result<void> attached = world.SetParent(entity, parent);
    return entity;
}

/// Where the level's effect files are: the effects of the legacy game's particle templates, in meters and
/// seconds, in files since ADR-0053.
std::string EffectPath(const std::string& directory, std::string_view name) {
    return std::format("{}Effects/{}.effect.json", directory.empty() ? "" : directory + "/", name);
}

/// Where the level's ribbon files are (ADR-0053).
std::string RibbonPath(const std::string& directory, std::string_view name) {
    return std::format("{}Effects/{}.ribbon.json", directory.empty() ? "" : directory + "/", name);
}

/// A decal's image of the level's Decals folder (ADR-0060), or none when it is missing.
rhi::TextureHandle Decal(scene::Scene& scene, const std::string& directory, std::string_view name,
                         resources::TextureUse use) {
    const std::string path = std::format("{}Decals/{}", directory.empty() ? "" : directory + "/", name);
    core::Result<rhi::TextureHandle> texture = scene.Assets().LoadTexture(path, use);
    if (!texture) {
        DAI_LOG_WARNING("sandbox", "A decal is missing: {}", core::Format(texture.error()));
        return {};
    }
    return *texture;
}

ParticleEffects LoadParticleEffects(scene::Scene& scene, const std::string& directory) {
    const auto load = [&](std::string_view name) {
        core::Result<scene::ParticleEffectAsset> effect =
            scene.Assets().LoadParticleEffect(EffectPath(directory, name));
        if (!effect) {
            DAI_LOG_WARNING("sandbox", "A particle effect is missing: {}", core::Format(effect.error()));
            return renderer::ParticleEffectHandle{};
        }
        return effect->effect;
    };
    return {.blood = load("blood"),
            .bloodDrops = load("blood_drops"),
            .bloodDrip = load("blood_drip"),
            .sparks = load("sparks"),
            .gunSmoke = load("gun_smoke"),
            .muzzleFlash = load("muzzle_flash"),
            .casings = load("shell_casings"),
            .impactDust = load("impact_dust"),
            .impactChips = load("impact_chips"),
            .impactSplinters = load("impact_splinters"),
            .impactGlass = load("impact_glass"),
            .barrelSmoke = load("barrel_smoke"),
            .glint = load("glint"),
            .hole = Decal(scene, directory, "bullet_hole.png", resources::TextureUse::Color),
            .holeNormal = Decal(scene, directory, "bullet_hole_normal.png", resources::TextureUse::Normal),
            .holeMetal = Decal(scene, directory, "bullet_hole_metal.png", resources::TextureUse::Color),
            .bloodSplatter = Decal(scene, directory, "blood_splatter.png", resources::TextureUse::Color),
            .bloodSpray = Decal(scene, directory, "blood_spray.png", resources::TextureUse::Color),
            .bloodPool = Decal(scene, directory, "blood_pool.png", resources::TextureUse::Color)};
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

// A power circuit is switched (ADR-0183), and every switch on it turned to say so. Seen, the lights stutter out
// or blink on (scene::PowerCircuits); unseen, as a level starts or a game is loaded, they are as if long switched.
void SetCircuit(scene::Scene& scene, std::string_view circuit, bool on, bool seen) {
    constexpr double kLongAgo = 60.0;
    if (seen || scene.Power().IsOn(circuit) != on) {
        scene.Power().Set(circuit, on, seen ? scene.LightClock() : scene.LightClock() - kLongAgo);
    }
    scene.World().Each<LightSwitch, ecs::LocalTransform>([&](ecs::Entity, const LightSwitch& lightSwitch,
                                                             ecs::LocalTransform& transform) {
        if (lightSwitch.circuit == circuit) {
            transform.rotation =
                on ? lightSwitch.off * glm::angleAxis(glm::pi<float>(), glm::vec3(0.0f, 0.0f, 1.0f)) : lightSwitch.off;
        }
    });
}

void Say(Player& player, std::string message) {
    player.message = std::move(message);
    player.messageTime = kMessageTime;
}

SoundBank LoadSounds(scene::Scene& scene) {
    const auto start = std::chrono::steady_clock::now();
    SoundBank bank;
    bank.pickups[static_cast<std::size_t>(PickupKind::Health)] = LoadSound(scene, "health_bonus.wav");
    bank.pickups[static_cast<std::size_t>(PickupKind::Armor)] = LoadSound(scene, "armor_bonus.wav");
    bank.pickups[static_cast<std::size_t>(PickupKind::HandgunAmmo)] = LoadSound(scene, "handgun_ammo.wav");
    bank.pickups[static_cast<std::size_t>(PickupKind::RifleAmmo)] = LoadSound(scene, "shotgun_ammo.wav");
    bank.pickups[static_cast<std::size_t>(PickupKind::Flashlight)] = LoadSound(scene, "flashlight_bonus.wav");
    bank.pickups[static_cast<std::size_t>(PickupKind::RedCard)] = LoadSound(scene, "misc_bonus.wav");
    bank.pickups[static_cast<std::size_t>(PickupKind::Rifle)] = LoadSound(scene, "weapon_bonus.wav");
    bank.pickups[static_cast<std::size_t>(PickupKind::Key)] = LoadSound(scene, "misc_bonus.wav");
    bank.pickups[static_cast<std::size_t>(PickupKind::Pouch)] = LoadSound(scene, "armor_bonus.wav");
    bank.pickups[static_cast<std::size_t>(PickupKind::Item)] = LoadSound(scene, "misc_bonus.wav");
    bank.pickups[static_cast<std::size_t>(PickupKind::Map)] = LoadSound(scene, "misc_bonus.wav");
    for (const auto& [surface, count] : kStepSounds) {
        for (int n = 1; n <= count; ++n) {
            bank.surfaceSteps[std::string(surface)].push_back(
                LoadSound(scene, std::format("Surfaces/step_{}_{}.wav", surface, n)));
        }
    }
    const auto doorSounds = [&scene](std::string_view kind, int count) {
        std::vector<audio::ClipHandle> clips;
        for (int n = 1; n <= count; ++n) {
            clips.push_back(LoadSound(scene, std::format("Doors/{}_{}.wav", kind, n)));
        }
        return clips;
    };
    bank.hingedOpen = doorSounds("open", 3);
    bank.hingedClose = doorSounds("close", 4);
    bank.slam = LoadSound(scene, "Doors/slam.wav");
    bank.hingedLocked = doorSounds("locked", 4);
    bank.hingedUnlock = doorSounds("unlock", 2);
    for (const char* surface : {"concrete", "metal", "wood", "tile", "glass", "flesh"}) {
        for (int n = 1; n <= 3; ++n) {
            bank.surfaceImpacts[surface].push_back(
                LoadSound(scene, std::format("Surfaces/impact_{}_{}.wav", surface, n)));
        }
    }
    bank.jump = LoadSound(scene, "jump.wav");
    bank.land = LoadSound(scene, "footstep_fall.wav");
    bank.ladder = LoadSound(scene, "ladder.wav");
    bank.flashlight = LoadSound(scene, "flashlight.wav");
    bank.doorStart = LoadSound(scene, "door_start.wav");
    bank.doorStop = LoadSound(scene, "door_stop.wav");
    bank.alarm = LoadSound(scene, "alarm.wav");
    bank.fan = LoadSound(scene, "fan.wav");
    bank.music = LoadSound(scene, "enter_the_maze.ogg", {.stream = true});
    for (int layer = 0; layer < 4; ++layer) {
        bank.tension.push_back(LoadSound(scene, std::format("Music/tension_{}.wav", layer)));
    }
    bank.stingers = {LoadSound(scene, "Music/stinger_1.wav"), LoadSound(scene, "Music/stinger_2.wav")};
    bank.hum = LoadSound(scene, "Ambience/lamp.wav");
    for (int variant = 0; variant < 3; ++variant) {
        bank.thunder.push_back(LoadSound(scene, std::format("Ambience/thunder_{}.wav", variant)));
    }
    const std::chrono::duration<double, std::milli> elapsed = std::chrono::steady_clock::now() - start;
    DAI_LOG_INFO("sandbox", "{} sounds loaded in {:.0f} ms", scene.Sounds().ClipCount(), elapsed.count());
    return bank;
}

/// Starts what plays for the whole level. Waiting for the scene to run keeps a restart, which builds
/// the new scene while the old one plays, from doubling every sound.
void StartLoopedSounds(scene::Scene& scene, ecs::Entity playerEntity, bool classicMusic, bool tour, bool demoTrack) {
    ecs::World& world = scene.World();
    audio::SoundWorld& sounds = scene.Sounds();
    if (SoundBank* bank = world.TryGet<SoundBank>(playerEntity)) {
        // The score rises with the danger (ADR-0068), over the old demo's track played low; with the setting,
        // the old track alone at full volume. The tour flies to the old track at full volume, as the legacy flight
        // did, and the score comes in under it as it comes down (ADR-0120).
        // Another game's levels have the score alone (ADR-0193).
        if (!demoTrack) {
            sounds.PlayLayers(bank->tension, kTensionVolume);
            return;
        }
        const bool loud = classicMusic || tour;
        const audio::VoiceHandle voice = sounds.Play(
            bank->music, {.volume = loud ? kMusicVolume : kClassicUnderScore, .loop = true, .bus = audio::Bus::Music});
        if (tour && !classicMusic && !voice.IsNull()) {
            bank->tourMusic = voice;
        } else if (!classicMusic) {
            sounds.PlayLayers(bank->tension, kTensionVolume);
        }
    }
    std::vector<std::pair<ecs::Entity, audio::VoiceHandle>> started;
    // Where each is in the world: a tube's light hangs under its fixture, its own translation from there.
    world.Each<LoopedSound, ecs::WorldTransform>(
        [&](ecs::Entity entity, const LoopedSound& sound, const ecs::WorldTransform& transform) {
            started.emplace_back(entity, sounds.Play(sound.clip, {.position = glm::vec3(transform.matrix[3]),
                                                                  .volume = sound.volume,
                                                                  .loop = true,
                                                                  // Hums and drones: ambience (ADR-0067).
                                                                  .bus = audio::Bus::Ambience,
                                                                  .minDistance = sound.minDistance,
                                                                  .maxDistance = sound.maxDistance}));
        });
    for (const auto& [entity, voice] : started) {
        const LoopedSound& sound = world.Get<LoopedSound>(entity);
        world.Add<scene::SoundEmitter>(entity, voice, sound.volume, sound.followsLight);
    }
}

/// The item a pickup is in an inventory, and how many (ADR-0150); none for what is used at once.
std::optional<ItemStack> ItemOf(const Pickup& pickup) {
    switch (pickup.kind) {
    case PickupKind::Health:
        return ItemStack{.id = "first_aid", .count = 1};
    case PickupKind::HandgunAmmo:
        return ItemStack{.id = "handgun_ammo", .count = kHandgunAmmoBonus};
    case PickupKind::RifleAmmo:
        return ItemStack{.id = "rifle_ammo", .count = kRifleAmmoBonus};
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

/// Takes a pickup into the inventory (ADR-0150). False, and it stays where it is, when there is no room.
bool Carry(Player& player, const Pickup& pickup) {
    Inventory& bag = *player.inventory;
    if (pickup.kind == PickupKind::Pouch) {
        if (bag.Capacity() >= kMostSlots) {
            Say(player, "message.no_more_pouches");
            return false;
        }
        bag.Grow(kPouchSlots);
        Say(player, "message.pouch");
        return true;
    }
    const std::optional<ItemStack> item = ItemOf(pickup);
    if (!item.has_value()) {
        return false;
    }
    if (bag.Room(item->id) < item->count) {
        Say(player, "message.no_room");
        return false;
    }
    static_cast<void>(bag.Add(item->id, item->count));
    // The rounds are the weapon's reserve as soon as they are carried.
    ReadInventory(player);
    Say(player, pickup.kind == PickupKind::Key ? "message.key." + pickup.key : "message.took." + item->id);
    return true;
}

/// Takes what a pickup gives; false when it is left where it is.
bool Collect(Player& player, const Pickup& pickup) {
    // A floor's map is known, not carried (ADR-0151).
    if (pickup.kind == PickupKind::Map) {
        if (std::ranges::find(player.maps, pickup.floor) == player.maps.end()) {
            player.maps.push_back(pickup.floor);
        }
        Say(player, "message.took.map");
        return true;
    }
    // The flashlight and armour are used as they are taken; the rest is carried, with an inventory.
    if (player.inventory.has_value() && pickup.kind != PickupKind::Flashlight && pickup.kind != PickupKind::Armor &&
        pickup.kind != PickupKind::RedCard) {
        return Carry(player, pickup);
    }
    switch (pickup.kind) {
    case PickupKind::Health:
        player.health = std::min(player.health + kHealthBonus, kMaxHealth);
        Say(player, "message.health");
        break;
    case PickupKind::Armor:
        player.armor += kArmorBonus;
        Say(player, "message.armor");
        break;
    case PickupKind::HandgunAmmo:
        AddAmmo(player, WeaponKind::Handgun, kHandgunAmmoBonus);
        Say(player, "message.handgun_ammo");
        break;
    case PickupKind::RifleAmmo:
        AddAmmo(player, WeaponKind::Rifle, kRifleAmmoBonus);
        Say(player, "message.rifle_ammo");
        break;
    case PickupKind::Rifle:
        GiveRifle(player);
        Say(player, "message.rifle");
        break;
    case PickupKind::Flashlight:
        // A second flashlight is a fresh battery.
        if (player.hasFlashlight) {
            player.torch.battery = 1.0f;
            Say(player, "message.batteries");
        } else {
            Say(player, "message.flashlight");
        }
        player.hasFlashlight = true;
        player.flashlightOn = true;
        break;
    case PickupKind::RedCard:
        player.hasRedCard = true;
        Say(player, "message.red_card");
        break;
    case PickupKind::Key:
        // Named in the level's text: message.key.<name> (ADR-0141).
        if (!HasKey(player, pickup.key)) {
            player.keys.push_back(pickup.key);
        }
        Say(player, "message.key." + pickup.key);
        break;
    case PickupKind::Pouch:
    case PickupKind::Item:
    case PickupKind::Map:
        // Nothing to carry them in.
        break;
    }
    return true;
}

} // namespace

namespace {

/// The inventory's ids of a weapon and of its rounds (ADR-0150).
struct WeaponItems {
    std::string_view weapon;
    std::string_view rounds;
};
constexpr std::array<WeaponItems, kWeaponKinds> kWeaponItems{{{"handgun", "handgun_ammo"}, {"rifle", "rifle_ammo"}}};

} // namespace

void SyncInventory(Player& player) {
    if (!player.inventory.has_value()) {
        return;
    }
    Inventory& bag = *player.inventory;
    for (std::size_t kind = 0; kind < kWeaponKinds; ++kind) {
        WeaponState& weapon = player.weapons[kind];
        const int carried = bag.Count(kWeaponItems[kind].rounds);
        if (weapon.reserve < carried) {
            // A reload took them.
            static_cast<void>(bag.Take(kWeaponItems[kind].rounds, carried - weapon.reserve));
        } else if (weapon.reserve > carried) {
            // Given another way, as by the developer tools: carried, as far as there is room.
            weapon.reserve -= bag.Add(kWeaponItems[kind].rounds, weapon.reserve - carried);
        }
        weapon.owned = bag.Has(kWeaponItems[kind].weapon);
    }
    player.keys = bag.Keys();
    // A weapon put away is not in hand.
    if (!player.weapons[static_cast<std::size_t>(player.weapon)].owned) {
        for (std::size_t kind = 0; kind < kWeaponKinds; ++kind) {
            if (player.weapons[kind].owned) {
                player.weapon = static_cast<WeaponKind>(kind);
                break;
            }
        }
    }
}

void ReadInventory(Player& player) {
    if (!player.inventory.has_value()) {
        return;
    }
    for (std::size_t kind = 0; kind < kWeaponKinds; ++kind) {
        player.weapons[kind].reserve = player.inventory->Count(kWeaponItems[kind].rounds);
    }
    SyncInventory(player);
}

bool UseItem(Player& player, std::size_t slot) {
    if (!player.inventory.has_value() || slot >= player.inventory->Capacity()) {
        return false;
    }
    const ItemStack stack = player.inventory->Slots()[slot];
    const ItemDef* item = stack.Empty() ? nullptr : FindItem(stack.id);
    if (item == nullptr) {
        return false;
    }
    switch (item->use) {
    case ItemUse::Heal:
        if (player.health >= kMaxHealth) {
            Say(player, "message.healthy");
            return false;
        }
        player.health = std::min(player.health + item->amount, kMaxHealth);
        static_cast<void>(player.inventory->Take(stack.id, 1));
        Say(player, "message.health");
        return true;
    case ItemUse::Weapon:
        for (std::size_t kind = 0; kind < kWeaponKinds; ++kind) {
            if (kWeaponItems[kind].weapon == stack.id) {
                player.weapon = static_cast<WeaponKind>(kind);
                // Taken in hand: a weapon put away is drawn (ADR-0188), unless it is held (ADR-0191).
                DrawWeapon(player);
                return !player.weaponHeld;
            }
        }
        return false;
    default:
        return false;
    }
}

std::string GiveItems(Player& player, std::string_view list) {
    if (!player.inventory.has_value()) {
        return std::string(list);
    }
    std::string left;
    std::string text(list);
    std::ranges::replace(text, ',', ' ');
    std::istringstream words{text};
    std::string word;
    while (words >> word) {
        const std::size_t colon = word.find(':');
        const std::string id = word.substr(0, colon);
        // A floor's map, and a room been in, for the map's captures (ADR-0151).
        if (id.starts_with("map.")) {
            player.maps.push_back(std::atoi(id.c_str() + 4));
            continue;
        }
        if (id.starts_with("room.")) {
            player.visitedRooms.push_back(id.substr(5));
            continue;
        }
        // A file read (ADR-0166).
        if (id.starts_with("file.")) {
            AddFile(player.files, id.substr(5));
            continue;
        }
        // A hip pouch: its slots, while the inventory may grow.
        if (id == "pouch") {
            if (player.inventory->Capacity() < kMostSlots) {
                player.inventory->Grow(kPouchSlots);
            }
            continue;
        }
        const int count = colon == std::string::npos ? 1 : std::max(std::atoi(word.c_str() + colon + 1), 1);
        if (player.inventory->Add(id, count) > 0) {
            left += (left.empty() ? "" : " ") + id;
        }
    }
    ReadInventory(player);
    return left;
}

namespace {

/// What the player does every frame: looking around, and what must not miss a press.
void LookAround(ecs::Entity entity, scene::Scene& scene, const input::InputState& input,
                const input::ActionMap& actions, const Settings& settings, float delta) {
    ecs::World& world = scene.World();
    Player& player = world.Get<Player>(entity);
    ecs::LocalTransform& transform = world.Get<ecs::LocalTransform>(entity);

    player.yaw -= input.MouseDelta().x * settings.mouseSensitivity * player.lookScale;
    player.pitch -= input.MouseDelta().y * settings.mouseSensitivity * player.lookScale;
    float stickYaw = 0.0f;
    float stickPitch = 0.0f;
    // How hard the sticks are pushed, the one that walks or the one that looks, from 0 to 1.
    float activity = 0.0f;
    for (const platform::GamepadId gamepad : input.Gamepads()) {
        using platform::GamepadAxis;
        const auto stick = [&](GamepadAxis axis) {
            const float value = input.Axis(gamepad, axis);
            return std::abs(value) < input::ActionMap::kDefaultDeadZone ? 0.0f : value;
        };
        stickYaw -= stick(GamepadAxis::RightX) * kStickLookSpeed * player.lookScale * delta;
        stickPitch += stick(GamepadAxis::RightY) * kStickLookSpeed * player.lookScale * delta;
        activity = std::max({activity, std::hypot(stick(GamepadAxis::RightX), stick(GamepadAxis::RightY)),
                             std::hypot(stick(GamepadAxis::LeftX), stick(GamepadAxis::LeftY))});
    }
    // A gamepad's aim is helped a little onto the dead that are seen (ADR-0192), with a weapon in hand; the mouse's
    // never is, and a view nobody moves stays put.
    AimHelp help;
    if (settings.aimAssist > 0.0f && activity > 0.0f && !player.dead && !player.holstered) {
        const glm::vec3 eye = transform.translation;
        const std::vector<AimTarget> targets = AimTargets(scene, eye, scene.Physics().CharacterBody(player.character));
        help = HelpAim(eye, player.yaw, player.pitch, targets, std::min(activity, 1.0f), settings.aimAssist, delta);
    }
    player.yaw += (stickYaw * help.kept) + help.yaw;
    player.pitch += (stickPitch * help.kept) + help.pitch;
    player.pitch = std::clamp(player.pitch, -kMaxPitch, kMaxPitch);
    // A shot kicks the view up, and it springs back over a quarter of a second (ADR-0085).
    player.recoil *= std::exp(-delta * 9.0f);
    // With what a first-person view adds to the eyes (ADR-0177): the head's own motion.
    transform.rotation = math::FromYawPitchRoll(
        player.yaw + player.view.yaw,
        std::clamp(player.pitch + player.recoil + player.view.pitch, -kMaxPitch, kMaxPitch), player.view.roll);

    const float targetEye = player.dead ? kDeadEyeHeight : (player.crouching ? kCrouchEyeHeight : kEyeHeight);
    if (player.eyeSpring > 0.0f) {
        SettleEyes(player.eyeHeight, player.eyeVelocity, targetEye, player.eyeSpring, delta);
    } else {
        const float eyeStep = kEyeSpeed * delta;
        player.eyeHeight = std::clamp(targetEye, player.eyeHeight - eyeStep, player.eyeHeight + eyeStep);
    }
    transform.translation =
        glm::mix(player.previousFeet, player.feet, scene.FixedAlpha()) +
        math::kUp * (player.eyeHeight + glm::mix(player.previousEyeLag, player.eyeLag, scene.FixedAlpha())) +
        math::FromYawPitchRoll(player.yaw, 0.0f, 0.0f) * player.view.offset;

    player.jumpPressed = player.jumpPressed || actions.WasPressed(input, Jump);
    player.interactPressed = player.interactPressed || actions.WasPressed(input, Interact);
    // The run button switches a run on and off, when it does (ADR-0192).
    if (settings.runMode == RunMode::Toggle && actions.WasPressed(input, Run) && !player.dead) {
        player.runToggled = !player.runToggled;
    }
    if (player.hasFlashlight && actions.WasPressed(input, ToggleFlashlight)) {
        player.flashlightOn = !player.flashlightOn;
        if (const SoundBank* bank = scene.World().TryGet<SoundBank>(entity)) {
            scene.Sounds().Play(bank->flashlight, {.volume = kClickVolume});
        }
    }
    player.messageTime = std::max(player.messageTime - delta, 0.0f);
}

/// The top of the ladder the feet are at, if any.
std::optional<float> LadderTop(ecs::World& world, const glm::vec3& feet) {
    std::optional<float> top;
    world.Each<Ladder>([&](ecs::Entity /*entity*/, const Ladder& ladder) {
        if (feet.x > ladder.min.x - kLadderReach && feet.x < ladder.max.x + kLadderReach &&
            feet.z > ladder.min.z - kLadderReach && feet.z < ladder.max.z + kLadderReach &&
            feet.y > ladder.min.y - 0.1f && feet.y < ladder.max.y + kLadderTopMargin + 0.1f) {
            top = std::max(top.value_or(ladder.max.y), ladder.max.y);
        }
    });
    return top;
}

/// The recorded steps a surface sounds like (ADR-0189): tiles, ceramic, plaster, brick and glass as stone; the
/// rest without steps of their own (plastic, rubber) as concrete.
std::string_view StepSurface(std::string_view surface) {
    return surface == "tile" || surface == "ceramic" || surface == "plaster" || surface == "brick" || surface == "glass"
               ? std::string_view("stone")
               : surface;
}

/// What the player stands on, for the sound of a step (ADR-0067): water where it pools, else the surface of
/// the body under the feet; what has no surface or no sound of its own sounds like concrete.
std::string_view GroundSurface(scene::Scene& scene, ecs::Entity entity, const Player& player, const SoundBank& bank) {
    ecs::World& world = scene.World();
    bool inWater = false;
    world.Each<scene::WetVolume, ecs::WorldTransform>([&](ecs::Entity, const scene::WetVolume& wet,
                                                          const ecs::WorldTransform& transform) {
        const glm::vec3 local = glm::vec3(glm::inverse(transform.matrix) * glm::vec4(player.feet, 1.0f));
        const glm::vec3 size{glm::length(glm::vec3(transform.matrix[0])), glm::length(glm::vec3(transform.matrix[1])),
                             glm::length(glm::vec3(transform.matrix[2]))};
        inWater = inWater ||
                  (wet.enabled && wet.puddles > 0.2f && glm::all(glm::lessThan(glm::abs(local), glm::vec3(0.5f))) &&
                   (local.y + 0.5f) * size.y < wet.puddleHeight);
    });
    if (inWater) {
        return "water";
    }
    const physics::PhysicsWorld& physics = scene.Physics();
    const auto hit =
        physics.CastRay(player.feet + math::kUp * 0.3f, -math::kUp, 1.0f, physics.CharacterBody(player.character));
    const BodySurfaces* surfaces = world.TryGet<BodySurfaces>(entity);
    const std::string_view surface =
        StepSurface(hit.has_value() && surfaces != nullptr ? surfaces->Of(hit->body) : std::string_view{});
    return bank.surfaceSteps.contains(surface) ? surface : std::string_view("concrete");
}

} // namespace

bool InSafeRoom(const Player& player, const glm::vec3& point) {
    const MapRoom* room = RoomAt(player.mapRooms, point);
    return room != nullptr && room->safe;
}

std::optional<SaveSummary> ReadSaveSummary(const std::filesystem::path& file) {
    std::error_code missing;
    if (!std::filesystem::exists(file, missing)) {
        return std::nullopt;
    }
    core::Result<scene::SaveData> data = scene::ReadSave(file);
    if (!data) {
        return std::nullopt;
    }
    return SaveSummary{.room = data->Text("save.room").value_or(""),
                       .when = data->Text("save.when").value_or(""),
                       .hard = data->Text("save.difficulty").value_or("") == kHard};
}

std::vector<MapDoor> MapDoors(scene::Scene& scene) {
    std::vector<MapDoor> doors;
    scene.World().Each<Door>([&doors](ecs::Entity /*entity*/, const Door& door) {
        doors.push_back({.position = door.middle, .locked = door.locked, .key = door.key});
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

core::Result<void> SaveGame(scene::Scene& scene, const std::filesystem::path& file) {
    ecs::World& world = scene.World();
    ecs::Entity playerEntity;
    world.Each<Player>([&playerEntity](ecs::Entity entity, const Player&) { playerEntity = entity; });
    if (playerEntity.IsNull()) {
        return core::MakeError(core::ErrorCode::InvalidState, "sandbox", "No player to save");
    }
    scene::SaveData data;
    scene::SaveScene(scene, data);
    const Player& player = world.Get<Player>(playerEntity);
    // What the save says of itself, for the typewriter's list (ADR-0152): where, and when.
    if (const MapRoom* room = RoomAt(player.mapRooms, player.feet + (math::kUp * 0.5f))) {
        data.Put("save.room", room->id);
    }
    {
        const std::time_t now = std::time(nullptr);
        std::tm local{};
#if defined(_WIN32)
        localtime_s(&local, &now);
#else
        localtime_r(&now, &local);
#endif
        std::array<char, 32> text{};
        if (std::strftime(text.data(), text.size(), "%Y-%m-%d %H:%M", &local) > 0) {
            data.Put("save.when", std::string(text.data()));
        }
    }
    // The difficulty it is played on (ADR-0167): the level is built for it before this save is put back.
    data.Put("save.difficulty", player.hard ? kHard : kNormal);
    data.Put("player.feet", player.feet);
    data.Put("player.yaw", static_cast<double>(player.yaw));
    data.Put("player.pitch", static_cast<double>(player.pitch));
    data.Put("player.health", static_cast<double>(player.health));
    data.Put("player.armor", static_cast<double>(player.armor));
    data.Put("player.weapon", static_cast<double>(static_cast<int>(player.weapon)));
    data.Put("player.holstered", player.holstered && !player.drawWanted);
    data.Put("player.weapon_held", player.weaponHeld);
    for (std::size_t kind = 0; kind < player.weapons.size(); ++kind) {
        const std::string prefix = std::format("player.weapons.{}", kind);
        data.Put(prefix + ".owned", player.weapons[kind].owned);
        data.Put(prefix + ".magazine", static_cast<double>(player.weapons[kind].magazine));
        data.Put(prefix + ".reserve", static_cast<double>(player.weapons[kind].reserve));
    }
    data.Put("player.flashlight", player.hasFlashlight);
    data.Put("player.flashlight_on", player.flashlightOn);
    data.Put("player.battery", static_cast<double>(player.torch.battery));
    data.Put("player.kills", static_cast<double>(player.kills));
    data.Put("player.items", static_cast<double>(player.items));
    for (std::size_t index = 0; index < player.keys.size(); ++index) {
        data.Put(std::format("player.key.{}", index), player.keys[index]);
    }
    // The rooms been in, and the floors' maps found (ADR-0151).
    for (std::size_t index = 0; index < player.visitedRooms.size(); ++index) {
        data.Put(std::format("player.room.{}", index), player.visitedRooms[index]);
    }
    for (std::size_t index = 0; index < player.maps.size(); ++index) {
        data.Put(std::format("player.map.{}", index), static_cast<double>(player.maps[index]));
    }
    // The files read (ADR-0166).
    for (std::size_t index = 0; index < player.files.size(); ++index) {
        data.Put(std::format("player.file.{}", index), player.files[index]);
    }
    // Whether the house has woken, and how much it wants her (ADR-0194). Her fear and its rests start anew.
    if (const House* house = world.TryGet<House>(playerEntity)) {
        data.Put("house.woken", house->woken);
        data.Put("house.menace", static_cast<double>(house->mind.Menace()));
        SaveHouseEvents(scene, data);
    }
    // The inventory and the item box (ADR-0150), slot by slot: "id*count".
    if (player.inventory.has_value()) {
        const auto put = [&data](std::string_view prefix, const Inventory& inventory) {
            data.Put(std::format("{}.slots", prefix), static_cast<double>(inventory.Capacity()));
            for (std::size_t slot = 0; slot < inventory.Capacity(); ++slot) {
                const ItemStack& stack = inventory.Slots()[slot];
                if (!stack.Empty()) {
                    data.Put(std::format("{}.slot.{}", prefix, slot), std::format("{}*{}", stack.id, stack.count));
                }
            }
        };
        put("player.inventory", *player.inventory);
        put("player.box", player.box);
    }
    // The pickups still there, and the doors as they are.
    data.Put("pickups.saved", true);
    world.Each<Pickup, scene::SaveKey>(
        [&data](ecs::Entity, const Pickup&, const scene::SaveKey& key) { data.Put("pickup." + key.value, true); });
    world.Each<Door, scene::SaveKey>([&data](ecs::Entity, const Door& door, const scene::SaveKey& key) {
        const std::string prefix = "door." + key.value;
        data.Put(prefix + ".locked", door.locked);
        data.Put(prefix + ".sealed", door.sealed);
        data.Put(prefix + ".open", door.open);
        data.Put(prefix + ".rise", static_cast<double>(door.rise));
    });
    // The circuits someone switched (ADR-0183).
    for (const auto& [circuit, on] : scene.Power().Switched()) {
        data.Put("power." + circuit, on);
    }
    // The furniture already searched (ADR-0182).
    world.Each<Searchable, scene::SaveKey>(
        [&data](ecs::Entity, const Searchable& furniture, const scene::SaveKey& key) {
            data.Put("search." + key.value, furniture.searched);
        });
    // The puzzles (ADR-0153): each dial's position, and which are solved.
    world.Each<PuzzleDial, scene::SaveKey>([&data](ecs::Entity, const PuzzleDial& dial, const scene::SaveKey& key) {
        data.Put("dial." + key.value, static_cast<double>(dial.position));
    });
    world.Each<Puzzle, scene::SaveKey>([&data](ecs::Entity, const Puzzle& puzzle, const scene::SaveKey& key) {
        data.Put("puzzle." + key.value, puzzle.solved);
    });
    SaveZombies(scene, data);
    return scene::WriteSave(file, data);
}

core::Result<void> LoadGame(scene::Scene& scene, const std::filesystem::path& file) {
    DAI_TRY_ASSIGN(const scene::SaveData data, scene::ReadSave(file));
    ecs::World& world = scene.World();
    ecs::Entity playerEntity;
    world.Each<Player>([&playerEntity](ecs::Entity entity, const Player&) { playerEntity = entity; });
    if (playerEntity.IsNull()) {
        return core::MakeError(core::ErrorCode::InvalidState, "sandbox", "No player to load into");
    }
    scene::LoadScene(scene, data);
    // The pickups taken are gone.
    if (data.Flag("pickups.saved").value_or(false)) {
        std::vector<ecs::Entity> taken;
        world.Each<Pickup, scene::SaveKey>([&](ecs::Entity entity, const Pickup&, const scene::SaveKey& key) {
            if (!data.Has("pickup." + key.value)) {
                taken.push_back(entity);
            }
        });
        for (const ecs::Entity entity : taken) {
            world.Destroy(entity);
        }
    }
    world.Each<Door, scene::SaveKey>([&data](ecs::Entity, Door& door, const scene::SaveKey& key) {
        const std::string prefix = "door." + key.value;
        door.locked = data.Flag(prefix + ".locked").value_or(door.locked);
        door.sealed = data.Flag(prefix + ".sealed").value_or(false);
        door.open = data.Flag(prefix + ".open").value_or(door.open);
        door.rise = static_cast<float>(data.Number(prefix + ".rise").value_or(door.rise));
    });
    world.Each<PuzzleDial, scene::SaveKey>([&](ecs::Entity entity, PuzzleDial& dial, const scene::SaveKey& key) {
        if (const std::optional<double> position = data.Number("dial." + key.value)) {
            SetDial(world, entity, dial, static_cast<int>(*position));
        }
    });
    world.Each<Puzzle, scene::SaveKey>([&data](ecs::Entity, Puzzle& puzzle, const scene::SaveKey& key) {
        puzzle.solved = data.Flag("puzzle." + key.value).value_or(puzzle.solved);
    });
    world.Each<Searchable, scene::SaveKey>([&data](ecs::Entity, Searchable& furniture, const scene::SaveKey& key) {
        furniture.searched = data.Flag("search." + key.value).value_or(furniture.searched);
    });
    std::vector<std::string> circuits;
    world.Each<LightSwitch>(
        [&circuits](ecs::Entity, const LightSwitch& lightSwitch) { circuits.push_back(lightSwitch.circuit); });
    for (const std::string& circuit : circuits) {
        if (const std::optional<bool> on = data.Flag("power." + circuit)) {
            SetCircuit(scene, circuit, *on, false);
        }
    }
    LoadZombies(scene, data);
    if (House* house = world.TryGet<House>(playerEntity)) {
        house->woken = data.Flag("house.woken").value_or(false);
        house->mind = game::HouseMind(house->mind.Tuning());
        house->mind.SetMenace(static_cast<float>(data.Number("house.menace").value_or(0.0)));
        LoadHouseEvents(scene, data);
    }
    Player& player = world.Get<Player>(playerEntity);
    player.yaw = static_cast<float>(data.Number("player.yaw").value_or(player.yaw));
    player.pitch = static_cast<float>(data.Number("player.pitch").value_or(player.pitch));
    player.health = static_cast<int>(data.Number("player.health").value_or(player.health));
    player.armor = static_cast<int>(data.Number("player.armor").value_or(player.armor));
    player.weapon = static_cast<WeaponKind>(data.Number("player.weapon").value_or(0.0));
    // A save made before the weapon was put away (ADR-0188) had it in hand.
    player.holstered = data.Flag("player.holstered").value_or(false);
    // A save made before the weapon was held (ADR-0191) holds it if it was put away.
    player.weaponHeld = player.holstered && data.Flag("player.weapon_held").value_or(true);
    player.drawWanted = false;
    for (std::size_t kind = 0; kind < player.weapons.size(); ++kind) {
        const std::string prefix = std::format("player.weapons.{}", kind);
        WeaponState& weapon = player.weapons[kind];
        weapon.owned = data.Flag(prefix + ".owned").value_or(weapon.owned);
        weapon.magazine = static_cast<int>(data.Number(prefix + ".magazine").value_or(weapon.magazine));
        weapon.reserve = static_cast<int>(data.Number(prefix + ".reserve").value_or(weapon.reserve));
    }
    player.hasFlashlight = data.Flag("player.flashlight").value_or(player.hasFlashlight);
    player.flashlightOn = data.Flag("player.flashlight_on").value_or(player.flashlightOn);
    player.torch.battery = static_cast<float>(data.Number("player.battery").value_or(player.torch.battery));
    player.kills = static_cast<int>(data.Number("player.kills").value_or(player.kills));
    player.items = static_cast<int>(data.Number("player.items").value_or(player.items));
    player.keys.clear();
    for (std::size_t index = 0;; ++index) {
        const std::optional<std::string> key = data.Text(std::format("player.key.{}", index));
        if (!key.has_value()) {
            break;
        }
        player.keys.push_back(*key);
    }
    player.visitedRooms.clear();
    for (std::size_t index = 0;; ++index) {
        const std::optional<std::string> room = data.Text(std::format("player.room.{}", index));
        if (!room.has_value()) {
            break;
        }
        player.visitedRooms.push_back(*room);
    }
    player.maps.clear();
    for (std::size_t index = 0;; ++index) {
        const std::optional<double> floor = data.Number(std::format("player.map.{}", index));
        if (!floor.has_value()) {
            break;
        }
        player.maps.push_back(static_cast<int>(*floor));
    }
    player.files.clear();
    for (std::size_t index = 0;; ++index) {
        const std::optional<std::string> read = data.Text(std::format("player.file.{}", index));
        if (!read.has_value()) {
            break;
        }
        player.files.push_back(*read);
    }
    if (player.inventory.has_value() && data.Has("player.inventory.slots")) {
        const auto read = [&data](std::string_view prefix, std::size_t least) {
            Inventory inventory(
                std::max(static_cast<std::size_t>(data.Number(std::format("{}.slots", prefix)).value_or(0.0)), least));
            for (std::size_t slot = 0; slot < inventory.Capacity(); ++slot) {
                const std::optional<std::string> text = data.Text(std::format("{}.slot.{}", prefix, slot));
                const std::size_t star = text.has_value() ? text->rfind('*') : std::string::npos;
                if (star != std::string::npos) {
                    inventory.Set(
                        slot, {.id = text->substr(0, star), .count = std::max(std::atoi(text->c_str() + star + 1), 1)});
                }
            }
            return inventory;
        };
        player.inventory = read("player.inventory", kStartSlots);
        player.inventory->Grow(SavedSlots(player.inventory->Capacity()) - player.inventory->Capacity());
        player.box = read("player.box", kBoxSlots);
        ReadInventory(player);
    }
    if (const std::optional<glm::vec3> feet = data.Vector("player.feet")) {
        Teleport(scene, playerEntity, *feet + math::kUp * player.eyeHeight);
    }
    return {};
}

void PlayImpact(scene::Scene& scene, ecs::Entity player, std::string_view surface, const glm::vec3& position) {
    SoundBank* bank = scene.World().TryGet<SoundBank>(player);
    if (bank == nullptr) {
        return;
    }
    auto impacts = bank->surfaceImpacts.find(surface);
    if (impacts == bank->surfaceImpacts.end()) {
        impacts = bank->surfaceImpacts.find("concrete");
    }
    if (impacts != bank->surfaceImpacts.end() && !impacts->second.empty()) {
        scene.Sounds().Play(impacts->second[bank->random() % impacts->second.size()],
                            {.position = position, .volume = kImpactVolume, .minDistance = 1.0f, .maxDistance = 40.0f});
    }
}

namespace {

// Picking things up (ADR-0073): how far, how heavy, where they are carried, how hard they are thrown.
constexpr float kReach = 2.2f;
constexpr float kMaxCarried = 40.0f;
constexpr float kCarryDistance = 1.3f;
constexpr float kThrowSpeed = 9.0f;

/// The player's hands: interact picks up the loose object in front, or drops the one held; firing throws it. A
/// held object follows a point in front of the eyes, pulled there by its velocity, so that walls stop it.
void UpdateHands(scene::Scene& scene, ecs::Entity entity, float step) {
    ecs::World& world = scene.World();
    physics::PhysicsWorld& physics = scene.Physics();
    Player& player = world.Get<Player>(entity);
    const ecs::LocalTransform& eye = world.Get<ecs::LocalTransform>(entity);
    const glm::vec3 look = eye.rotation * math::kForward;
    if (player.dead && player.held.IsValid()) {
        player.held = {};
    }
    // The action button puts down what is held; what it lifts, it finds with the rest it is used on (UpdateUse).
    if (player.interactPressed && player.held.IsValid()) {
        player.held = {};
        player.interactPressed = false;
    }
    if (!player.held.IsValid()) {
        return;
    }
    if (player.throwPressed) {
        physics.SetBodyVelocity(player.held, look * kThrowSpeed + glm::vec3(0.0f, 1.0f, 0.0f));
        player.held = {};
        scene.MakeNoise({.position = eye.translation, .reach = 8.0f, .maker = entity});
        return;
    }
    const glm::vec3 target = eye.translation + look * kCarryDistance;
    const glm::vec3 offset = target - physics.BodyPosition(player.held);
    // Too far from the hands, as behind a wall it caught on: it drops.
    if (glm::length(offset) > kReach) {
        player.held = {};
        return;
    }
    glm::vec3 velocity = offset / std::max(step, 1e-3f) * 0.4f;
    const float speed = glm::length(velocity);
    if (speed > 8.0f) {
        velocity *= 8.0f / speed;
    }
    physics.SetBodyVelocity(player.held, velocity, glm::vec3(0.0f));
}

/// Footsteps go by the distance walked, so that they follow the speed of the player: one each stride, where the
/// player's gait passes a whole step. The gait goes on without sounds, for a view that moves with it (ADR-0177).
void PlayMovementSounds(scene::Scene& scene, ecs::Entity entity, bool climbing, bool grounded) {
    ecs::World& world = scene.World();
    Player& player = world.Get<Player>(entity);
    SoundBank* bank = world.TryGet<SoundBank>(entity);
    const glm::vec3 moved = player.feet - player.previousFeet;
    player.previousGait = player.gait;
    if (climbing) {
        if (bank == nullptr) {
            return;
        }
        bank->ladderDistance += std::abs(moved.y);
        if (bank->ladderDistance >= kLadderDistance) {
            bank->ladderDistance = 0.0f;
            scene.Sounds().Play(bank->ladder, {.volume = kLadderVolume});
        }
        return;
    }
    // In the air, the step waits where it was.
    if (!grounded) {
        return;
    }
    player.gait += static_cast<double>(glm::length(glm::vec2(moved.x, moved.z)) / std::max(player.stride, 0.1f));
    if (std::floor(player.gait) <= std::floor(player.previousGait)) {
        return;
    }
    if (bank != nullptr) {
        // The step of the surface underfoot (ADR-0189), never the same one twice in a row.
        const auto steps = bank->surfaceSteps.find(GroundSurface(scene, entity, player, *bank));
        if (steps != bank->surfaceSteps.end() && steps->second.size() > 1) {
            const std::size_t count = steps->second.size();
            bank->lastStep = (bank->lastStep + 1 + (bank->random() % (count - 1))) % count;
            scene.Sounds().Play(steps->second[bank->lastStep], {.volume = kStepVolume * player.stepVolume});
        }
    }
    // A step carries a few meters, less crouching (ADR-0070).
    scene.MakeNoise({.position = player.feet, .reach = player.crouching ? 1.5f : 6.0f, .maker = entity});
    // In a puddle, the step rings the water (ADR-0061); elsewhere the ring shows on nothing.
    scene.AddRipple(player.feet, 1.5f);
}

} // namespace

glm::vec3 WalkVelocity(const glm::vec3& current, const glm::vec3& wanted, const Movement& movement, bool grounded,
                       float step) {
    if (movement.acceleration <= 0.0f) {
        return wanted;
    }
    const glm::vec3 change = wanted - current;
    const float asked = glm::length(change);
    // Speeding up, or turning, by the acceleration; slowing down by the braking, which is the acceleration without one.
    const bool slowing = glm::dot(wanted, wanted) < glm::dot(current, current);
    const float rate = slowing && movement.braking > 0.0f ? movement.braking : movement.acceleration;
    const float most = rate * (grounded ? 1.0f : movement.airControl) * step;
    return asked <= most ? wanted : current + (change * (most / asked));
}

void SettleEyes(float& height, float& velocity, float target, float frequency, float delta) {
    constexpr float kDamping = 0.8f;
    // In steps short enough for the spring, whatever the frame lasts.
    const int steps = std::clamp(static_cast<int>(std::ceil(delta * 240.0f)), 1, 48);
    const float step = delta / static_cast<float>(steps);
    const float pull = glm::two_pi<float>() * frequency;
    for (int index = 0; index < steps; ++index) {
        velocity += ((pull * pull * (target - height)) - (2.0f * kDamping * pull * velocity)) * step;
        height += velocity * step;
    }
}

float RunShare(const glm::vec3& wish, const glm::vec3& facing, const Movement& movement) {
    if (!movement.runsForward) {
        return 1.0f;
    }
    const float length = glm::length(wish);
    if (length < 1e-4f) {
        return 0.0f;
    }
    // All of it within 45 degrees of straight ahead, none of it sideways.
    return std::clamp(glm::dot(wish / length, facing) / 0.7f, 0.0f, 1.0f);
}

RunMode RunModeOf(std::string_view value) {
    if (value == "toggle") {
        return RunMode::Toggle;
    }
    return value == "always" ? RunMode::Always : RunMode::Hold;
}

bool Runs(RunMode mode, bool held, bool toggled) {
    switch (mode) {
    case RunMode::Toggle:
        return toggled;
    case RunMode::Always:
        return !held;
    case RunMode::Hold:
        break;
    }
    return held;
}

void Wind(Player& player, float delta) {
    if (player.running && !player.dead) {
        player.runTime = std::min(player.runTime + delta, kBreathAfter);
        if (player.runTime >= kBreathAfter) {
            player.winded = std::min(player.winded + (delta / kWindUp), 1.0f);
        }
        return;
    }
    // Rest gives the run back as it gives the breath back, both over kWindDown.
    player.runTime = std::max(player.runTime - (delta * kBreathAfter / kWindDown), 0.0f);
    player.winded = std::max(player.winded - (delta / kWindDown), 0.0f);
}

namespace {

/// What the player does on every fixed step: walking, jumping, crouching and climbing.
void MovePlayer(ecs::Entity entity, scene::Scene& scene, const input::InputState& input,
                const input::ActionMap& actions, float step, const Settings& settings) {
    ecs::World& world = scene.World();
    physics::PhysicsWorld& physics = scene.Physics();
    Player& player = world.Get<Player>(entity);
    // The body moves as its own view says (ADR-0177), or as the game does.
    const Movement& movement = player.movement.has_value() ? *player.movement : settings.movement;

    const bool wantsCrouch = actions.IsDown(input, Crouch) && !player.dead;
    if (wantsCrouch != player.crouching &&
        physics.SetCharacterHeight(player.character, wantsCrouch ? kCrouchHeight : kStandHeight)) {
        player.crouching = wantsCrouch;
    }

    // Only the direction the player faces counts: looking up does not slow them down.
    const glm::quat heading = math::FromYawPitchRoll(player.yaw, 0.0f, 0.0f);
    const float forward = actions.Value(input, MoveForward);
    glm::vec3 wish = heading * glm::vec3(actions.Value(input, MoveRight), 0.0f, -forward);
    if (player.dead) {
        wish = glm::vec3(0.0f);
        player.jumpPressed = false;
    }
    if (const float length = glm::length(wish); length > 1.0f) {
        wish /= length;
    }
    float speed = movement.walkSpeed * player.speedScale;
    // A run the button switched on ends where the player stops or crouches (ADR-0192).
    const bool moving = glm::length(wish) > kStillWish;
    if (!moving || player.crouching) {
        player.runToggled = false;
    }
    player.running = !player.crouching && player.mayRun && moving &&
                     Runs(settings.runMode, actions.IsDown(input, Run), player.runToggled);
    if (player.crouching) {
        speed *= kCrouchFactor;
    } else if (player.running) {
        speed *= 1.0f + ((movement.runFactor - 1.0f) * RunShare(wish, heading * math::kForward, movement));
    }

    const bool jump = player.jumpPressed && player.mayJump;
    player.jumpPressed = false;
    // Moving up, the ground just left does not count as ground yet.
    const bool onGround = physics.IsOnGround(player.character) && player.verticalSpeed <= 0.0f;
    const SoundBank* bank = world.TryGet<SoundBank>(entity);
    const std::optional<float> top = LadderTop(world, player.feet);
    const bool climbing = top.has_value() && !jump;
    player.walkVelocity = WalkVelocity(player.walkVelocity, wish * speed, movement, onGround || climbing, step);
    glm::vec3 velocity = player.walkVelocity;
    if (climbing) {
        player.verticalSpeed = forward * kClimbSpeed * (player.pitch < kLookDownOnLadder ? -1.0f : 1.0f);
        // The player waits just above the top, from where they can step off to any side.
        if (player.feet.y >= *top + kLadderTopMargin) {
            player.verticalSpeed = std::min(player.verticalSpeed, 0.0f);
        }
    } else if (onGround) {
        if (bank != nullptr && player.verticalSpeed <= -movement.landingSpeed) {
            scene.Sounds().Play(bank->land, {.volume = kBodyVolume});
        }
        const bool jumps = jump && !player.crouching;
        if (bank != nullptr && jumps) {
            scene.Sounds().Play(bank->jump, {.volume = kBodyVolume});
        }
        player.verticalSpeed = jumps ? movement.jumpSpeed : 0.0f;
    } else {
        // A ceiling takes the speed away.
        player.verticalSpeed =
            std::min(player.verticalSpeed, physics.CharacterVelocity(player.character).y) - movement.gravity * step;
    }
    velocity.y = player.verticalSpeed;

    physics.MoveCharacter(player.character, velocity, step);
    player.previousFeet = player.feet;
    player.feet = physics.CharacterPosition(player.character);
    // A run a wall stops is no run (ADR-0192): the breath and the view go by the way the feet went, faster than a walk.
    const glm::vec3 moved = player.feet - player.previousFeet;
    player.running =
        player.running && glm::length(glm::vec2(moved.x, moved.z)) > movement.walkSpeed * kRunOverWalk * step;
    PlayMovementSounds(scene, entity, climbing, onGround);
}

/// Takes a pickup, which leaves the level. False, and it stays where it is, when the player cannot take it.
bool TakePickup(scene::Scene& scene, ecs::Entity playerEntity, ecs::Entity entity) {
    ecs::World& world = scene.World();
    Player& player = world.Get<Player>(playerEntity);
    const Pickup* pickup = world.TryGet<Pickup>(entity);
    if (pickup == nullptr || !Collect(player, *pickup)) {
        return false;
    }
    ++player.items;
    if (const SoundBank* bank = world.TryGet<SoundBank>(playerEntity)) {
        scene.Sounds().Play(bank->pickups[static_cast<std::size_t>(pickup->kind)]);
    }
    world.Destroy(entity);
    return true;
}

void UpdatePickups(scene::Scene& scene, ecs::Entity playerEntity, float delta) {
    ecs::World& world = scene.World();
    Player& player = world.Get<Player>(playerEntity);
    // What a reload took leaves the inventory (ADR-0150).
    SyncInventory(player);
    // The room the player is in is on the map from now on (ADR-0151).
    if (const MapRoom* room = RoomAt(player.mapRooms, player.feet + (math::kUp * 0.5f));
        room != nullptr && std::ranges::find(player.visitedRooms, room->id) == player.visitedRooms.end()) {
        player.visitedRooms.push_back(room->id);
    }
    const glm::vec3 eye = world.Get<ecs::LocalTransform>(playerEntity).translation;

    // The flashlight's beam, while it shines: where it starts and where it points.
    const ParticleEffects* effects = world.TryGet<ParticleEffects>(playerEntity);
    const scene::Light* torch = world.TryGet<scene::Light>(player.flashlight);
    const ecs::WorldTransform* torchTransform = world.TryGet<ecs::WorldTransform>(player.flashlight);
    const bool beam = effects != nullptr && !effects->glint.IsNull() && torch != nullptr && torch->enabled &&
                      torch->intensity > 0.0f && torchTransform != nullptr;
    const glm::vec3 beamOrigin = beam ? glm::vec3(torchTransform->matrix[3]) : glm::vec3(0.0f);
    const glm::vec3 beamAxis =
        beam ? glm::normalize(glm::vec3(torchTransform->matrix * glm::vec4(math::kForward, 0.0f))) : math::kForward;
    const physics::BodyId playerBody = scene.Physics().CharacterBody(player.character);
    // Glints are flickers, not part of the game's state: their dice need not be saved or repeated.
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
        if (distance > 0.01f && glm::dot(toPoint / distance, beamAxis) > std::cos(kFlashlightOuterAngle) &&
            unit(random) < chance) {
            const std::optional<physics::RayHit> hit =
                scene.Physics().CastRay(beamOrigin, toPoint / distance, distance, playerBody);
            if (!hit.has_value() || hit->distance > distance - 0.3f) {
                const glm::vec3 scatter{unit(random) - 0.5f, unit(random) - 0.5f, unit(random) - 0.5f};
                scene.SpawnParticles(effects->glint, point + scatter * (2.0f * kGlintScatter), -toPoint / distance, 1);
            }
        }
    };
    // A file not yet read (ADR-0166) glints as an item does: a sheet among a table's things is found by it.
    world.Each<Examine, ecs::WorldTransform>(
        [&](ecs::Entity /*entity*/, const Examine& examine, const ecs::WorldTransform& placed) {
            if (!examine.file.empty() && std::ranges::find(player.files, examine.file) == player.files.end()) {
                glint(glm::vec3(placed.matrix[3]) + math::kUp * 0.05f);
            }
        });

    // Taken in passing, unless the hand takes them (ADR-0180).
    std::vector<ecs::Entity> near;
    world.Each<Pickup, ecs::LocalTransform>(
        [&](ecs::Entity entity, const Pickup& pickup, const ecs::LocalTransform& transform) {
            if (world.Has<Inside>(entity)) {
                return;
            }
            glint(transform.translation + math::kUp * pickup.glint);
            if (!player.takesByHand && glm::distance(transform.translation, eye) < kPickupRadius + kEyeHeight * 0.5f) {
                near.push_back(entity);
            }
        });
    for (const ecs::Entity entity : near) {
        static_cast<void>(TakePickup(scene, playerEntity, entity));
    }
}

namespace {

constexpr float kDialReach = 1.6f;

/// The action button at a puzzle's dial or at something to examine (ADR-0153).
void UsePuzzle(scene::Scene& scene, Player& player, ecs::Entity nearest, const SoundBank* bank) {
    ecs::World& world = scene.World();
    if (const Examine* examine = world.TryGet<Examine>(nearest)) {
        if (examine->file.empty()) {
            Say(player, examine->text);
            return;
        }
        // A note or a letter (ADR-0166): read on the files' screen, and kept.
        if (AddFile(player.files, examine->file) && bank != nullptr) {
            scene.Sounds().Play(bank->pickups[static_cast<std::size_t>(PickupKind::Key)], {.volume = 0.5f});
        }
        player.openFile = examine->file;
        player.wantsFiles = true;
        return;
    }
    if (!world.Has<PuzzleDial>(nearest)) {
        return;
    }
    const DialTurn turn = TurnDial(world, player, nearest);
    if (!turn.said.empty()) {
        Say(player, turn.said);
    }
    if (turn.turned && bank != nullptr) {
        scene.Sounds().Play(bank->doorStop, {.position = glm::vec3(world.Get<ecs::WorldTransform>(nearest).matrix[3]),
                                             .volume = kMotorDoorVolume * 0.6f});
    }
    // What a solved puzzle does in the level: the doors its key names open, and its sequence plays.
    if (!turn.unlocks.empty()) {
        world.Each<Door>([&turn](ecs::Entity /*entity*/, Door& door) {
            if (door.key == turn.unlocks) {
                door.locked = false;
            }
        });
    }
    if (!turn.sequence.empty()) {
        if (const core::Result<void> played = scene.PlaySequenceFile(turn.sequence); !played) {
            DAI_LOG_WARNING("sandbox", "Puzzle sequence: {}", core::Format(played.error()));
        }
    }
}

// How near the eyes a thing must be for the action button (ADR-0180), and how big it counts as.
constexpr float kTakeReach = 2.1f;
constexpr float kTakeRadius = 0.2f;
constexpr float kTableReach = 2.2f;
constexpr float kTableRadius = 0.6f;
constexpr float kHandDoorReach = 2.6f;
constexpr float kHandDoorRadius = 0.6f;
constexpr float kHandleHeight = 1.1f;
// How wide someone standing in a leaf's way is.
constexpr float kBodyRadius = 0.3f;

/// A door's leaf on hinges as it stands now, seen from above.
OpenLeaf LeafOf(const glm::vec3& hinge, const glm::vec3& middle, float length, float turned) {
    glm::vec3 shut = middle - hinge;
    shut.y = 0.0f;
    const float width = glm::length(shut);
    return {.hinge = hinge, .shut = width > 0.0f ? shut / width : math::kRight, .length = length, .turned = turned};
}

/// Radians a leaf is turned at a fraction of its way open.
float TurnedBy(float swing, float fraction) {
    return swing * fraction * fraction * (3.0f - 2.0f * fraction);
}

/// The text key of what a pickup is, for the prompt that offers it; empty for one that has none.
std::string NameOf(const Pickup& pickup) {
    if (const std::optional<ItemStack> item = ItemOf(pickup)) {
        return "item." + item->id;
    }
    return {};
}

/// What the action button would be used on (ADR-0180): of the things in reach, the one nearest the middle of the
/// view that nothing stands before.
Use FindUse(scene::Scene& scene, ecs::Entity playerEntity) {
    ecs::World& world = scene.World();
    physics::PhysicsWorld& physics = scene.Physics();
    const Player& player = world.Get<Player>(playerEntity);
    if (player.dead || scene.InCinematic()) {
        return {};
    }
    if (player.held.IsValid()) {
        return {.kind = UseKind::Drop, .entity = {}, .name = {}};
    }
    const ecs::LocalTransform& view = world.Get<ecs::LocalTransform>(playerEntity);
    const glm::vec3 eye = view.translation;
    const glm::vec3 look = view.rotation * math::kForward;
    const physics::BodyId self = physics.CharacterBody(player.character);
    const auto placeOf = [](const ecs::WorldTransform& placed) { return glm::vec3(placed.matrix[3]); };

    std::vector<Usable> things;
    if (player.takesByHand) {
        world.Each<Pickup, ecs::WorldTransform>(
            [&](ecs::Entity entity, const Pickup& pickup, const ecs::WorldTransform& placed) {
                if (world.Has<Inside>(entity)) {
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
    if (player.inventory.has_value()) {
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
            things.push_back({.kind = scene.Power().IsOn(lightSwitch.circuit) ? UseKind::SwitchOff : UseKind::SwitchOn,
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
    // The doors used by hand: at their doorway, and, a leaf that stands open, at the leaf. One that rises or slides
    // closes by itself.
    world.Each<Door>([&](ecs::Entity entity, const Door& door) {
        if (door.radius >= 0.0f || (door.open && door.swing <= 0.0f)) {
            return;
        }
        const UseKind kind = door.open ? UseKind::Close : UseKind::Open;
        things.push_back({.kind = kind,
                          .place = door.middle + math::kUp * kHandleHeight,
                          .reach = kHandDoorReach,
                          .radius = kHandDoorRadius,
                          .entity = entity});
        if (door.open) {
            const OpenLeaf leaf = LeafOf(door.closedPosition, door.middle, door.leafLength,
                                         door.swingSign * TurnedBy(door.swing, door.rise / kDoorRise));
            const glm::vec3 along = glm::angleAxis(leaf.turned, math::kUp) * leaf.shut;
            things.push_back({.kind = kind,
                              .place = leaf.hinge + along * (leaf.length * 0.6f) + math::kUp * kHandleHeight,
                              .reach = kHandDoorReach,
                              .radius = kHandDoorRadius * 0.6f,
                              .entity = entity});
        }
    });
    // A loose object in front of the eyes, light enough to lift (ADR-0073).
    if (const std::optional<physics::RayHit> hit = physics.CastRay(eye, look, kReach, self);
        hit.has_value() && physics.IsDynamic(hit->body) && physics.BodyMass(hit->body) <= kMaxCarried) {
        things.push_back(
            {.kind = UseKind::Lift, .place = hit->position, .reach = kReach, .radius = 0.1f, .entity = {}});
    }

    for (const std::size_t index : InReach(things, eye, look)) {
        const Usable& thing = things[index];
        // A door is its own wall, and the loose object was found by a ray: the rest must be in sight.
        if (thing.kind != UseKind::Open && thing.kind != UseKind::Close && thing.kind != UseKind::Lift) {
            const glm::vec3 to = thing.place - eye;
            const float distance = glm::length(to);
            if (const std::optional<physics::RayHit> hit =
                    distance > 0.01f ? physics.CastRay(eye, to / distance, distance, self) : std::nullopt;
                hit.has_value() && hit->distance < distance - (thing.radius + 0.3f)) {
                continue;
            }
        }
        Use use{.kind = thing.kind, .entity = thing.entity, .name = {}, .place = thing.place};
        if (const Pickup* pickup = thing.kind == UseKind::Take ? world.TryGet<Pickup>(thing.entity) : nullptr) {
            use.name = NameOf(*pickup);
        }
        return use;
    }
    return {};
}

// A piece of furniture is searched (ADR-0182): what is in it is taken as a thing lying there is, and says so as it
// does. What there is no room for stays in it, and it can be searched again.
void Search(scene::Scene& scene, ecs::Entity playerEntity, ecs::Entity entity) {
    ecs::World& world = scene.World();
    const Searchable* furniture = world.TryGet<Searchable>(entity);
    if (furniture == nullptr) {
        return;
    }
    PlayImpact(scene, playerEntity, "wood", furniture->place);
    std::vector<ecs::Entity> holds = furniture->holds;
    std::erase_if(holds, [&world](ecs::Entity held) { return !world.IsAlive(held); });
    const bool empty = holds.empty();
    bool all = true;
    while (all && !holds.empty()) {
        all = TakePickup(scene, playerEntity, holds.back());
        if (all) {
            holds.pop_back();
        }
    }
    Searchable& searched = world.Get<Searchable>(entity);
    searched.holds = std::move(holds);
    searched.searched = all;
    if (empty) {
        Say(world.Get<Player>(playerEntity), "message.search.nothing");
    }
}

} // namespace

/// The action button (ADR-0180): finds what it would be used on, for the prompt, and on a press does it.
void UpdateUse(scene::Scene& scene, ecs::Entity playerEntity) {
    ecs::World& world = scene.World();
    Player& player = world.Get<Player>(playerEntity);
    player.use = FindUse(scene, playerEntity);
    if (!std::exchange(player.interactPressed, false)) {
        return;
    }
    const Use use = std::exchange(player.use, {});
    switch (use.kind) {
    case UseKind::Take:
        static_cast<void>(TakePickup(scene, playerEntity, use.entity));
        break;
    case UseKind::Search:
        Search(scene, playerEntity, use.entity);
        break;
    case UseKind::SwitchOn:
    case UseKind::SwitchOff:
        if (const LightSwitch* lightSwitch = world.TryGet<LightSwitch>(use.entity)) {
            const std::string circuit = lightSwitch->circuit;
            SetCircuit(scene, circuit, use.kind == UseKind::SwitchOn, true);
            if (const SoundBank* bank = world.TryGet<SoundBank>(playerEntity)) {
                scene.Sounds().Play(bank->flashlight, {.volume = kClickVolume});
            }
        }
        break;
    case UseKind::ItemBox:
        player.atBox = true;
        break;
    case UseKind::Typewriter:
        player.atTypewriter = true;
        break;
    case UseKind::Turn:
    case UseKind::Examine:
    case UseKind::Read:
        UsePuzzle(scene, player, use.entity, world.TryGet<SoundBank>(playerEntity));
        break;
    case UseKind::Open:
    case UseKind::Close:
        // The doors' step opens it or closes it.
        player.usedDoor = use.entity;
        break;
    case UseKind::Lift: {
        const ecs::LocalTransform& view = world.Get<ecs::LocalTransform>(playerEntity);
        physics::PhysicsWorld& physics = scene.Physics();
        if (const std::optional<physics::RayHit> hit = physics.CastRay(view.translation, view.rotation * math::kForward,
                                                                       kReach, physics.CharacterBody(player.character));
            hit.has_value() && physics.IsDynamic(hit->body) && physics.BodyMass(hit->body) <= kMaxCarried) {
            player.held = hit->body;
        }
        break;
    }
    case UseKind::None:
    case UseKind::Drop:
        break;
    }
}

void UpdateDoors(scene::Scene& scene, ecs::Entity playerEntity, float delta) {
    ecs::World& world = scene.World();
    SoundBank* bank = world.TryGet<SoundBank>(playerEntity);
    // A wooden leaf on hinges is heard as one (ADR-0189), recorded: its latch and hinges as it opens, the frame it
    // meets as it closes (the recording a second long to it, as the leaf), its handle tried while locked, its key.
    // A door that rises or slides is heard by its motor as it starts and as it stops.
    const auto play = [&](const Door& door, DoorSound sound, float delay = 0.0f) {
        if (bank == nullptr) {
            return;
        }
        const auto any = [bank](const std::vector<audio::ClipHandle>& clips) {
            return clips.empty() ? audio::ClipHandle{} : clips[bank->random() % clips.size()];
        };
        const bool wooden = door.swing > 0.0f;
        audio::ClipHandle clip;
        switch (sound) {
        case DoorSound::Open:
            clip = wooden ? any(bank->hingedOpen) : bank->doorStart;
            break;
        case DoorSound::Close:
            clip = wooden ? any(bank->hingedClose) : bank->doorStart;
            break;
        case DoorSound::Locked:
            clip = wooden ? any(bank->hingedLocked) : audio::ClipHandle{};
            break;
        case DoorSound::Unlock:
            clip = wooden ? any(bank->hingedUnlock) : audio::ClipHandle{};
            break;
        }
        if (clip) {
            const bool handle = sound == DoorSound::Locked || sound == DoorSound::Unlock;
            const float volume = !wooden ? kMotorDoorVolume : handle ? kDoorHandleVolume : kHingedDoorVolume;
            scene.Sounds().Play(clip, {.position = door.middle, .volume = volume, .delay = delay});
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
    Player& player = world.Get<Player>(playerEntity);
    const glm::vec3 eye = world.Get<ecs::LocalTransform>(playerEntity).translation;
    // The door the action button was used on (ADR-0180), if any.
    const ecs::Entity usedDoor = std::exchange(player.usedDoor, {});
    const std::optional<glm::vec3> camera = scene.CinematicPosition();
    // Where the camera goes next: a door it only passes stays shut (ADR-0192).
    std::vector<glm::vec3> cameraWay;
    if (camera.has_value()) {
        const auto steps = static_cast<int>(std::lround(kCameraDoorAhead / kCameraDoorStep));
        for (int step = 0; step <= steps; ++step) {
            cameraWay.push_back(scene.CinematicPosition(static_cast<float>(step) * kCameraDoorStep).value_or(*camera));
        }
    }
    // Who stands in a leaf's way keeps it open: the player, and the zombies that are not dead.
    std::vector<glm::vec3> standing = ZombiePlaces(scene);
    standing.push_back(player.feet);
    struct SecondLeaf {
        int door = 0;
        OpenLeaf leaf;
    };
    std::vector<SecondLeaf> secondLeaves;
    world.Each<DoorLeaf>([&secondLeaves](ecs::Entity /*entity*/, const DoorLeaf& leaf) {
        secondLeaves.push_back({leaf.door,
                                {.hinge = leaf.hinge,
                                 .shut = math::kRight,
                                 .length = 0.0f,
                                 .turned = leaf.swingSign * TurnedBy(leaf.swing, leaf.shown)}});
    });
    const auto inTheWay = [&](const Door& door) {
        std::vector<OpenLeaf> leaves{LeafOf(door.closedPosition, door.middle, door.leafLength,
                                            door.swingSign * TurnedBy(door.swing, door.rise / kDoorRise))};
        for (const SecondLeaf& second : secondLeaves) {
            if (second.door == door.id) {
                leaves.push_back(LeafOf(second.leaf.hinge, door.middle, door.leafLength, second.leaf.turned));
            }
        }
        return std::ranges::any_of(standing, [&leaves](const glm::vec3& place) {
            return std::ranges::any_of(leaves,
                                       [&place](const OpenLeaf& leaf) { return InLeafsWay(leaf, place, kBodyRadius); });
        });
    };
    // Keys the doors still locked name: a key none names is thrown away once it opened its last (ADR-0150).
    std::vector<std::string> stillLocked;
    world.Each<Door>([&stillLocked](ecs::Entity /*entity*/, const Door& door) {
        if (door.locked && !door.key.empty()) {
            stillLocked.push_back(door.key);
        }
    });

    world.Each<Door, ecs::LocalTransform>([&](ecs::Entity entity, Door& door, ecs::LocalTransform& transform) {
        const float distance = glm::distance(door.middle, eye);
        const bool byHand = door.radius < 0.0f;
        const bool used = byHand && entity == usedDoor;
        // A leaf on hinges that a hand opened stays open until a hand closes it (ADR-0180).
        const bool hinged = byHand && door.swing > 0.0f;
        // The house moves it (ADR-0195), as a hand would, but none: never onto someone, never a lock.
        if (const std::optional<bool> wants = std::exchange(door.houseWants, std::nullopt); wants.has_value()) {
            const bool slam = std::exchange(door.houseSlam, false);
            if (!*wants && door.open && !inTheWay(door)) {
                door.open = false;
                door.openedForCamera = false;
                if (slam && bank != nullptr && bank->slam) {
                    // The recording's blow when the leaf meets the frame.
                    scene.Sounds().Play(bank->slam, {.position = door.middle,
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
        if (door.open && used && hinged) {
            if (inTheWay(door)) {
                Say(player, "message.door_blocked");
            } else {
                door.open = false;
                door.openedForCamera = false;
                play(door, DoorSound::Close);
            }
        } else if (!door.open && (byHand ? used : distance < door.radius)) {
            const bool shut =
                door.sealed || (door.locked && !(door.key.empty() ? player.hasRedCard : HasKey(player, door.key)));
            if (shut && used) {
                // Its handle, tried (ADR-0189).
                play(door, DoorSound::Locked);
            }
            if (door.sealed) {
                Say(player, "message.sealed");
            } else if (shut) {
                // A door with a key says which: message.locked.<key> (ADR-0141).
                Say(player, door.key.empty() ? std::string("message.locked") : "message.locked." + door.key);
            } else {
                if (door.locked && !door.key.empty() && player.inventory.has_value() &&
                    std::ranges::count(stillLocked, door.key) <= 1) {
                    static_cast<void>(player.inventory->Take("key." + door.key, 1));
                    player.keys = player.inventory->Keys();
                    Say(player, "message.key_discarded." + door.key);
                }
                // A wooden door's key turns before it opens (ADR-0189).
                const bool keyTurns = door.locked && door.swing > 0.0f;
                if (keyTurns) {
                    play(door, DoorSound::Unlock);
                    door.wait = kKeyTurnSeconds;
                }
                door.locked = false;
                door.open = true;
                door.openedForCamera = false;
                door.timeLeft = kDoorOpenTime;
                if (door.rise == 0.0f) {
                    door.openedFrom = eye;
                }
                play(door, DoorSound::Open, keyTurns ? kKeyTurnSeconds : 0.0f);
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
            // Never down on the player.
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
        const float step = kDoorSpeed * delta;
        const float rise = std::clamp(door.rise + (door.open ? step : -step), 0.0f, kDoorRise);
        // A motor stops; a wooden leaf's recordings end where it does.
        if (rise != door.rise && (rise == 0.0f || rise == kDoorRise) && door.swing <= 0.0f && bank != nullptr) {
            scene.Sounds().Play(bank->doorStop, {.position = door.middle, .volume = kMotorDoorVolume});
        }
        if (door.swing > 0.0f) {
            // A leaf on hinges (ADR-0170): it swings away from who opened it.
            if (door.rise == 0.0f && rise > 0.0f) {
                door.swingSign = SwingAwayFrom(door.openedFrom, door.closedPosition, door.closedRotation);
            }
            door.rise = rise;
            transform.rotation = SwungRotation(door.closedRotation, door.swingSign * door.swing, door.rise / kDoorRise);
            return;
        }
        door.rise = rise;
        transform.translation = door.closedPosition + door.travel * (door.rise / kDoorRise);
    });
    // A pair's second leaf follows its door.
    struct Swing {
        int door = 0;
        float fraction = 0.0f;
        glm::vec3 from{0.0f};
    };
    std::vector<Swing> swings;
    world.Each<Door>([&swings](ecs::Entity /*entity*/, const Door& door) {
        if (door.swing > 0.0f) {
            swings.push_back({door.id, door.rise / kDoorRise, door.openedFrom});
        }
    });
    world.Each<DoorLeaf, ecs::LocalTransform>(
        [&swings](ecs::Entity /*entity*/, DoorLeaf& leaf, ecs::LocalTransform& transform) {
            const auto found = std::ranges::find(swings, leaf.door, &Swing::door);
            if (found == swings.end()) {
                return;
            }
            if (leaf.shown == 0.0f && found->fraction > 0.0f) {
                leaf.swingSign = SwingAwayFrom(found->from, transform.translation, leaf.closedRotation);
            }
            leaf.shown = found->fraction;
            transform.rotation = SwungRotation(leaf.closedRotation, leaf.swingSign * leaf.swing, leaf.shown);
        });
}

/// The level's exposure and haze (ADR-0054), which follow the darkness setting. The sky stays as the level set it.
struct LevelLook {
    scene::LevelEnvironment environment;
};

void ApplyAtmosphere(scene::Scene& scene, const Settings& settings) {
    scene::LevelEnvironment environment;
    scene.World().Each<LevelLook>(
        [&environment](ecs::Entity /*entity*/, const LevelLook& look) { environment = look.environment; });
    const float darkness = std::clamp(settings.darkness, 0.0f, 1.0f);
    // Brightness is seen in stops: halfway is half the stops.
    const float ev100 = environment.ev100 - ((1.0f - darkness) * kBrightStops);
    renderer::Atmosphere atmosphere = scene.Atmosphere();
    atmosphere.fog = {.density = environment.fogDensity * darkness,
                      .albedo = environment.fogAlbedo,
                      .anisotropy = environment.fogAnisotropy};
    atmosphere.ev100 = ev100;
    atmosphere.autoExposure = environment.autoExposure;
    atmosphere.ev100Min = ev100 - environment.exposureMin;
    atmosphere.ev100Max = ev100 + environment.exposureMax;
    scene.SetAtmosphere(atmosphere);
}

} // namespace

void Kick(Player& player, float low, float high, float seconds) {
    if (low + high > player.kick.low + player.kick.high) {
        player.kick = {.low = low, .high = high, .seconds = seconds};
    }
}

namespace {

/// The heavy motor's level of a heartbeat (ADR-0076): a strong beat, then a weaker one, then rest, at a phase
/// from 0 to 1 of the beat.
float HeartbeatLevel(float phase) {
    if (phase < 0.08f) {
        return 1.0f;
    }
    if (phase >= 0.2f && phase < 0.26f) {
        return 0.6f;
    }
    return 0.0f;
}

} // namespace

audio::ClipHandle LoadSound(scene::Scene& scene, std::string_view name, const audio::ClipOptions& options) {
    core::Result<audio::ClipHandle> clip =
        scene.Sounds().Load(std::string("Factory/Sounds/") + std::string(name), options);
    if (!clip) {
        DAI_LOG_WARNING("sandbox", "{}", core::Format(clip.error()));
        return {};
    }
    return *clip;
}

namespace {

// A door's geometry in the acoustic scene (ADR-0065), moved where the door is.
struct DoorAcoustics {
    std::size_t mesh = 0;
    glm::mat4 placed{1.0f};
};

} // namespace

namespace {

/// Plays the first clip of a model forever, from a random time, so that no two turn in step.
void PlayForever(ecs::World& world, ecs::Entity model, std::minstd_rand& random) {
    if (animation::Animator* animator = world.TryGet<animation::Animator>(model)) {
        const animation::ClipSet& clips = animator->Clips();
        if (!clips.clips.empty()) {
            std::uniform_real_distribution<float> start(0.0f, clips.clips.front().duration);
            animator->Play(clips.clips.front().name, {.fade = 0.0f, .startTime = start(random)});
        }
    }
}

} // namespace

void Teleport(scene::Scene& scene, ecs::Entity entity, const glm::vec3& eye) {
    Player& player = scene.World().Get<Player>(entity);
    player.feet = eye - math::kUp * player.eyeHeight;
    player.previousFeet = player.feet;
    player.verticalSpeed = 0.0f;
    scene.Physics().SetCharacterPosition(player.character, player.feet);
    // Its entity too, which moves with it only while it walks: in a cinematic, what follows the entity (the body
    // seen from behind, the level's triggers) would stay where it was.
    if (auto* transform = scene.World().TryGet<ecs::LocalTransform>(entity)) {
        transform->translation = eye;
    }
    scene.CutView();
}

namespace {

/// Where the game's things are: the weapons, the effects it spawns and the flashlight's beam. Beside the level, unless
/// a game gives its own directory (ADR-0140).
std::string ContentDirectory(std::string_view levelPath, std::string_view content) {
    return content.empty() ? std::filesystem::path(levelPath).parent_path().generic_string() : std::string(content);
}

/// Where a level's sound paths are kept (ADR-0141): <name>.paths beside it, the same file for the copy the editor
/// plays (<name>.play.level.json).
std::filesystem::path PathsCache(const scene::Scene& scene, std::string_view levelPath) {
    std::string name(levelPath);
    for (const std::string_view suffix : {std::string_view(".play.level.json"), std::string_view(".level.json")}) {
        if (name.ends_with(suffix)) {
            name.resize(name.size() - suffix.size());
            break;
        }
    }
    return scene.AssetRoot() / std::filesystem::path(name + ".paths");
}

// Things lie on what is drawn under them (ADR-0181), whatever height their level gave them: a ray down the middle
// of each, from 15 cm over its lowest point, so that one a little sunk into a table comes back up, and for a meter
// and a half. One with nothing under it stays where it is, and the log says so.
constexpr float kRestFrom = 0.15f;
constexpr float kRestWithin = 1.5f;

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
            for (const auto& [thing, at] : things) {
                // What lies on its top is not in it.
                if (world.Has<Inside>(thing) || !InFurniture(at, box.min, box.max)) {
                    continue;
                }
                furniture.holds.push_back(thing);
                world.Add<Inside>(thing);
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
    const auto start = std::chrono::steady_clock::now();
    scene::MeshPicker picker;
    picker.Rebuild(world);
    FillFurniture(world, picker);
    std::vector<ecs::Entity> things;
    world.Each<Pickup>([&](ecs::Entity entity, const Pickup& pickup) {
        if (pickup.rests && !world.Has<Inside>(entity)) {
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
                DAI_LOG_INFO("sandbox", "Nothing under the thing at {:.2f} {:.2f} {:.2f}: it stays where it is", at.x,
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
    DAI_LOG_INFO("sandbox", "{} of {} things laid on what is under them in {:.0f} ms, the furthest by {:.3f} m", moved,
                 things.size(), elapsed.count(), furthest);
}

} // namespace

core::Result<ecs::Entity> BuildLevel(scene::Scene& scene, const scene::Level& level, std::string_view levelPath,
                                     const BuildOptions& options) {
    ecs::World& world = scene.World();
    scene::LevelInstance instance(scene, levelPath);
    instance.Build(level);
    ecs::PropagateTransforms(world);
    // A hidden block is walls and floors, not drawn (ADR-0170): a model is drawn in its place.
    for (const scene::LevelEntity& entity : level.entities) {
        if (!entity.block.has_value() || !entity.block->hidden) {
            continue;
        }
        if (const scene::ModelInstance* placed = world.TryGet<scene::ModelInstance>(instance.Find(entity.id))) {
            std::vector<ecs::Entity> drawn{placed->root};
            for (std::size_t next = 0; next < drawn.size(); ++next) {
                world.Remove<scene::MeshRenderer>(drawn[next]);
                for (ecs::Entity child = world.FirstChild(drawn[next]); !child.IsNull();
                     child = world.NextSibling(child)) {
                    drawn.push_back(child);
                }
            }
        }
    }
    physics::PhysicsWorld& physics = scene.Physics();

    // What the game needs from the models' geometry: the level to walk on, what each of its parts is made of,
    // and the size of the doors, from the nodes tagged "level" and "door".
    BodySurfaces surfaces;
    // The level's triangles in world space, for the navigation mesh (ADR-0069), and the doors' boxes.
    std::vector<glm::vec3> walkPositions;
    std::vector<std::uint32_t> walkIndices;
    std::vector<navigation::NavBox> doorBoxes;
    // The circuits whose switch the level leaves at off (ADR-0183).
    std::vector<std::string> darkCircuits;
    struct DoorShape {
        const scene::Model* model = nullptr;
        const scene::Model::Node* node = nullptr;
    };
    std::map<std::uint64_t, DoorShape> doorShapes;
    std::vector<std::pair<ecs::Entity, const scene::ModelInstance*>> instances;
    world.Each<scene::ModelInstance>([&instances](ecs::Entity entity, const scene::ModelInstance& placed) {
        instances.emplace_back(entity, &placed);
    });
    for (const auto& [owner, placed] : instances) {
        // A level entity tagged as a door, such as a block (ADR-0141), is a door made of its model's geometry.
        const scene::Tags* ownerTags = world.TryGet<scene::Tags>(owner);
        if (ownerTags != nullptr && (ownerTags->kind == "door" || ownerTags->kind == "door_leaf")) {
            for (const scene::Model::Node& node : placed->model->nodes) {
                if (!node.parts.empty()) {
                    doorShapes[owner.Index()] = {placed->model, &node};
                    break;
                }
            }
            continue;
        }
        for (const scene::Model::Node& node : placed->model->nodes) {
            const std::string kind = scene::ParseTags(node.name).kind;
            // A model whose import settings say so is walls and floors throughout (ADR-0117).
            const bool walls =
                kind == "level" || (kind != "door" && placed->model->levelCollision && !node.parts.empty());
            if (!walls && kind != "door") {
                continue;
            }
            const ecs::Entity nodeEntity = scene::FindNodeEntity(world, placed->root, node.name);
            if (nodeEntity.IsNull()) {
                continue;
            }
            if (kind == "door") {
                doorShapes[nodeEntity.Index()] = {placed->model, &node};
                continue;
            }
            // In world space: the model may be placed anywhere.
            const glm::mat4& placement = world.Get<ecs::WorldTransform>(nodeEntity).matrix;
            for (const std::uint32_t index : node.parts) {
                const scene::Model::Part& part = placed->model->parts[index];
                std::vector<glm::vec3> positions;
                positions.reserve(part.positions.size());
                for (const glm::vec3& position : part.positions) {
                    positions.push_back(math::TransformPoint(placement, position));
                }
                DAI_TRY_ASSIGN(physics::BodyId body, physics.AddStaticMesh(positions, part.indices, math::Transform{}));
                // Sound meets the same walls and floors (ADR-0065), made of the part's surface.
                scene.Sounds().AddAcousticMesh(positions, part.indices, audio::AcousticMaterialOf(part.surface));
                const auto first = static_cast<std::uint32_t>(walkPositions.size());
                walkPositions.insert(walkPositions.end(), positions.begin(), positions.end());
                for (const std::uint32_t vertex : part.indices) {
                    walkIndices.push_back(first + vertex);
                }
                if (!part.surface.empty()) {
                    surfaces.surfaces.emplace(body.value, part.surface);
                }
            }
        }
    }

    // The level's props stand in static boxes (ADR-0083): zombies walk around them, sound meets them, and shots
    // throw up what their model is made of.
    world.Each<scene::StaticBox>([&](ecs::Entity entity, const scene::StaticBox& box) {
        std::string surface;
        if (const scene::ModelInstance* placed = world.TryGet<scene::ModelInstance>(entity);
            placed != nullptr && placed->model != nullptr && !placed->model->parts.empty()) {
            surface = placed->model->parts.front().surface;
        }
        scene.Sounds().AddAcousticMesh(box.corners, scene::kBoxIndices, audio::AcousticMaterialOf(surface));
        const auto first = static_cast<std::uint32_t>(walkPositions.size());
        walkPositions.insert(walkPositions.end(), box.corners.begin(), box.corners.end());
        for (const std::uint32_t vertex : scene::kBoxIndices) {
            walkIndices.push_back(first + vertex);
        }
        if (!surface.empty()) {
            surfaces.surfaces.emplace(box.body.value, surface);
        }
    });
    // Loose objects (ADR-0125), of what the level says they are made of: a shot at a lamp throws sparks.
    world.Each<scene::RigidBody>([&surfaces](ecs::Entity, const scene::RigidBody& body) {
        if (!body.surface.empty()) {
            surfaces.surfaces.emplace(body.body.value, body.surface);
        }
    });

    // Sound finds its way around the walls (ADR-0066): the paths bake on a worker thread while the game starts, or
    // are read from beside the level when it was baked before (ADR-0141).
    scene.Sounds().StartPathing(3.0f, options.cachePaths ? PathsCache(scene, levelPath) : std::filesystem::path{});

    ecs::Entity playerEntity = world.Create();
    glm::vec3 eye{0.0f, kEyeHeight, 3.0f};
    Player& newPlayer = world.Add<Player>(playerEntity);
    newPlayer.hard = options.hard;
    newPlayer.takesByHand = options.takeByHand;
    newPlayer.flashlightCandela = options.flashlightCandela > 0.0f ? options.flashlightCandela : kFlashlightCandela;
    newPlayer.holstered = options.startHolstered;
    newPlayer.weaponHeld = options.startHolstered;
    newPlayer.mayJump = options.jumps;
    // The house's mind (ADR-0194), asleep until a sequence wakes it.
    if (options.house) {
        House& house = world.Add<House>(playerEntity);
        if (options.restlessHouse) {
            house.mind = game::HouseMind(
                {.growth = 0.05f, .awakeProgress = 0.0f, .hostileProgress = 0.0f, .rest = 4.0f, .peakRest = 8.0f});
            house.woken = true;
            house.restless = true;
        }
    }
    // The manor's player carries what they find (ADR-0150): the handgun, to begin with.
    if (options.inventory) {
        newPlayer.inventory.emplace(kStartSlots);
        static_cast<void>(newPlayer.inventory->Add("handgun", 1));
    }
    world.Add<scene::Camera>(playerEntity);
    // The player sets off the level's triggers (ADR-0071).
    world.Add<scene::TriggerActivator>(playerEntity);
    world.Add<LevelLook>(playerEntity, level.environment);
    // The lights that the player carries follow the camera.
    const glm::vec3 flashlightAim = glm::normalize(math::kForward * kFlashlightAimDistance - kFlashlightHand);
    newPlayer.flashlight = AddLight(world, playerEntity, kFlashlightHand, glm::quatLookAtRH(flashlightAim, math::kUp),
                                    {.type = renderer::LightType::Spot,
                                     .color = kFlashlightColor,
                                     .intensity = newPlayer.flashlightCandela,
                                     .range = kFlashlightRange,
                                     .innerAngle = kFlashlightInnerAngle,
                                     .outerAngle = kFlashlightOuterAngle,
                                     .enabled = false,
                                     .moves = true});
    // The beam of a real torch: a hot spot, its ring and spill, through a lens (ADR-0058).
    {
        const std::string levelDirectory = ContentDirectory(levelPath, options.content);
        const std::string lights = levelDirectory.empty() ? "Lights/" : levelDirectory + "/Lights/";
        scene::LightTextures textures;
        if (core::Result<rhi::TextureHandle> profile = scene.Assets().LoadLightProfile(lights + "flashlight.ies")) {
            textures.profile = *profile;
        }
        if (core::Result<rhi::TextureHandle> lens =
                scene.Assets().LoadTexture(lights + "flashlight_cookie.png", resources::TextureUse::Data)) {
            textures.cookie = *lens;
        }
        world.Add<scene::LightTextures>(newPlayer.flashlight, textures);
    }
    world.Get<Player>(playerEntity).muzzleFlash =
        AddLight(world, playerEntity, math::kForward * 0.7f, glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                 {.type = renderer::LightType::Point,
                  .color = kMuzzleFlashColor,
                  .intensity = kMuzzleFlashCandela,
                  .range = kMuzzleFlashRange,
                  .enabled = false});
    physics::CharacterConfig body;
    body.height = kStandHeight;
    world.Get<Player>(playerEntity).character = physics.AddCharacter(body, eye - math::kUp * kEyeHeight);
    const SoundBank& bank = world.Add<SoundBank>(playerEntity, LoadSounds(scene));
    // The weapons and the effects the game spawns are found next to the level.
    const std::string directory = ContentDirectory(levelPath, options.content);
    const physics::BodyId playerBody = physics.CharacterBody(world.Get<Player>(playerEntity).character);

    std::vector<int> lockedDoors;
    std::vector<std::pair<ecs::Entity, scene::Tags>> tagged;
    // A model placed by a game object (a zombie, a fan, a pickup) is that object: the tags of its own nodes are
    // not the level's.
    std::vector<ecs::Entity> objectModels;
    world.Each<scene::Tags, scene::ModelInstance>(
        [&objectModels](ecs::Entity /*entity*/, const scene::Tags& /*tags*/, const scene::ModelInstance& placed) {
            objectModels.push_back(placed.root);
        });
    world.Each<scene::Tags>([&](ecs::Entity entity, const scene::Tags& tags) {
        const bool inObject = std::ranges::any_of(
            objectModels, [&](ecs::Entity root) { return entity == root || world.IsDescendantOf(entity, root); });
        if (!inObject) {
            tagged.emplace_back(entity, tags);
        }
    });
    for (const auto& [entity, tags] : tagged) {
        if (tags.kind == "card_reader") {
            lockedDoors.push_back(Number(tags, "id", 0));
        }
    }
    world.Add<ParticleEffects>(playerEntity, LoadParticleEffects(scene, directory));
    // Loose objects are heard when they hit, roll and scrape, and heavy ones raise dust (ADR-0125).
    scene.LoadPhysicsSounds("Factory/Sounds/Physics", EffectPath(directory, "dust_puff"));
    // After the level's tags are listed: the weapons have tagged nodes too, which are not the level's.
    SetUpCombat(scene, playerEntity, directory, options.voice);
    std::minstd_rand random{std::random_device{}()};
    // What a saved game knows them by (ADR-0072): their node's name and how many came before with it, fixed now,
    // before anything is taken or destroyed.
    std::map<std::string, int> keyCounts;
    const auto keyOf = [&world, &keyCounts](ecs::Entity entity) {
        const scene::NodeName* name = world.TryGet<scene::NodeName>(entity);
        const std::string base = name != nullptr ? name->value : "entity";
        return std::format("{}#{}", base, keyCounts[base]++);
    };
    for (const auto& [entity, tags] : tagged) {
        const glm::vec3 position = world.Get<ecs::WorldTransform>(entity).matrix[3];
        const scene::ModelInstance* placed = world.TryGet<scene::ModelInstance>(entity);
        if (tags.kind == "zombie" && placed != nullptr) {
            // Its ragdoll is beside its model, if it has one (ADR-0131).
            std::string ragdoll;
            if (placed->model != nullptr && placed->model->path.ends_with(".gltf")) {
                ragdoll = placed->model->path.substr(0, placed->model->path.size() - 5) + ".ragdoll.json";
                if (!std::filesystem::exists(scene.AssetRoot() / ragdoll)) {
                    ragdoll.clear();
                }
            }
            AddZombie(scene, entity, placed->root, tags.Value("patrol"),
                      ZombieSetup{.ragdoll = std::move(ragdoll),
                                  .creature = std::string(tags.Value("creature")),
                                  .pack = std::string(tags.Value("pack")),
                                  .wakes = std::string(tags.Value("wakes")),
                                  .wakesAt = tags.Value("wakes_at").empty()
                                                 ? std::nullopt
                                                 : std::optional<glm::vec3>(Vector(tags, "wakes_at")),
                                  .home = tags.Value("home").empty() ? std::nullopt
                                                                     : std::optional<glm::vec3>(Vector(tags, "home")),
                                  .drops = std::string(tags.Value("drops")),
                                  .dropsLift = Number(tags, "drops_lift", 0.05f),
                                  .dies = std::string(tags.Value("dies")),
                                  .lies = tags.Value("lies") == "true",
                                  .risesWithin = Number(tags, "rises_within", 0.0f)});
            world.Add<scene::SaveKey>(entity, keyOf(entity));
            ++world.Get<Player>(playerEntity).zombieCount;
        } else if (tags.kind == "search") {
            world.Add<Searchable>(entity);
            world.Add<scene::SaveKey>(entity, keyOf(entity));
        } else if (tags.kind == "switch") {
            world.Add<LightSwitch>(entity, LightSwitch{.circuit = std::string(tags.Value("circuit")),
                                                       .off = world.Get<ecs::LocalTransform>(entity).rotation});
            if (tags.Value("on") == "false") {
                darkCircuits.emplace_back(tags.Value("circuit"));
            }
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
            world.Add<scene::SaveKey>(entity, keyOf(entity));
        } else if (tags.kind == "puzzle_dial") {
            const std::string_view axis = tags.Value("axis");
            PuzzleDial dial{.puzzle = std::string(tags.Value("puzzle")),
                            .index = static_cast<std::size_t>(std::max(Number(tags, "index", 0), 0)),
                            .positions = std::max(Number(tags, "positions", 4), 1),
                            .axis = axis == "x"   ? glm::vec3(1.0f, 0.0f, 0.0f)
                                    : axis == "z" ? glm::vec3(0.0f, 0.0f, 1.0f)
                                                  : glm::vec3(0.0f, 1.0f, 0.0f),
                            .rest = world.Get<ecs::LocalTransform>(entity).rotation,
                            .needs = std::string(tags.Value("needs"))};
            std::istringstream names{std::string(tags.Value("names"))};
            for (std::string name; names >> name;) {
                dial.names.push_back(name);
            }
            SetDial(world, entity, dial, Number(tags, "position", 0));
            world.Add<PuzzleDial>(entity, std::move(dial));
            world.Add<scene::SaveKey>(entity, keyOf(entity));
        } else if (tags.kind == "house") {
            // Something the house can do (ADR-0195).
            const scene::NodeName* name = world.TryGet<scene::NodeName>(entity);
            if (std::optional<HouseEvent> event =
                    ReadHouseEvent(name != nullptr ? std::string_view(name->value) : std::string_view("house event"),
                                   [&tags](std::string_view key) { return tags.Value(key); })) {
                world.Add<HouseEvent>(entity, std::move(*event));
            } else {
                DAI_LOG_WARNING("house", "{}: no event the house knows", keyOf(entity));
            }
        } else if (tags.kind == "house_grade") {
            // A colour grade the house's mood fades in (ADR-0197).
            if (world.Has<scene::ColorGradeVolume>(entity)) {
                world.Get<scene::ColorGradeVolume>(entity).weight = 0.0f;
                world.Add<HouseGrade>(
                    entity, HouseGrade{.needs = HouseMoodOf(tags.Value("needs")).value_or(game::HouseMood::Awake)});
            } else {
                DAI_LOG_WARNING("house", "{}: a house grade without a colour grade", keyOf(entity));
            }
        } else if (tags.kind == "examine") {
            world.Add<Examine>(entity, Examine{std::string(tags.Value("text")), std::string(tags.Value("file"))});
        } else if (tags.kind == "map_room") {
            // A box of the level: its entity's place and size, as a unit cube scaled (ADR-0151).
            const glm::mat4& matrix = world.Get<ecs::WorldTransform>(entity).matrix;
            const glm::vec3 half = glm::vec3(glm::length(glm::vec3(matrix[0])), glm::length(glm::vec3(matrix[1])),
                                             glm::length(glm::vec3(matrix[2]))) *
                                   0.5f;
            MapRoom room{.id = std::string(tags.Value("room")),
                         .low = position - half,
                         .high = position + half,
                         .safe = tags.Value("safe") == "1",
                         .music = std::string(tags.Value("music"))};
            std::istringstream floors{std::string(tags.Value("floors"))};
            for (int floor = 0; floors >> floor;) {
                room.floors.push_back(floor);
            }
            if (room.floors.empty()) {
                room.floors.push_back(0);
            }
            world.Get<Player>(playerEntity).mapRooms.push_back(std::move(room));
        } else if (tags.kind == "mannequin" && placed != nullptr) {
            // A character that loops one clip where it stands (ADR-0143): its root's travel is kept in place.
            if (auto* animator = world.TryGet<animation::Animator>(placed->root)) {
                if (const std::string_view root = tags.Value("root_motion"); !root.empty()) {
                    animator->SetRootMotion(root);
                }
                if (!animator->Play(tags.Value("clip"), {.speed = Number(tags, "speed", 1.0f)})) {
                    DAI_LOG_WARNING("sandbox", "No clip '{}' for the mannequin '{}'", tags.Value("clip"),
                                    world.Has<scene::NodeName>(entity) ? world.Get<scene::NodeName>(entity).value
                                                                       : std::string());
                }
            }
        } else if (tags.kind == "fan" && placed != nullptr) {
            PlayForever(world, placed->root, random);
            world.Add<LoopedSound>(entity, bank.fan, 0.7f, 1.0f, 20.0f);
        } else if (tags.kind == "player") {
            // What she carries as she comes (ADR-0166): the files named, already read.
            std::istringstream carried{std::string(tags.Value("files"))};
            for (std::string file; carried >> file;) {
                AddFile(newPlayer.files, file);
            }
            eye = position;
            if (const std::optional<physics::RayHit> floor = physics.CastRay(position, -math::kUp, 20.0f, playerBody)) {
                eye = floor->position + math::kUp * kEyeHeight;
            }
        } else if (tags.kind == "alarm") {
            world.Add<LoopedSound>(entity, bank.alarm, 0.5f, 1.4f, 35.0f);
            world.Add<Alarm>(entity, Number(tags, "rotation_speed", kAlarmSpeed));
        } else if (tags.kind == "ladder") {
            world.Add<Ladder>(entity, Vector(tags, "min"), Vector(tags, "max"));
        } else if (const std::optional<PickupKind> pickup = PickupOf(tags.kind);
                   pickup.has_value() && !OnDifficulty(tags.Value("difficulty"), options.hard)) {
            // Only on the other difficulty (ADR-0167): the ink ribbons on the hard one, more rounds and first aid
            // on the normal one.
            world.Destroy(entity);
        } else if (pickup.has_value()) {
            world.Add<Pickup>(entity,
                              Pickup{*pickup, Number(tags, "glint", 0.1f), std::string(tags.Value("key")),
                                     std::string(tags.Value("item")), static_cast<int>(Number(tags, "floor", 0.0f)),
                                     tags.Value("rests") != "false"});
            ++world.Get<Player>(playerEntity).itemCount;
            // A flashlight left anywhere is on (ADR-0189): it is found by its own beam, in the dark, until taken. It
            // is the player's own light, from its lens; it goes out in an instant, so the radiance cache, which lags,
            // leaves it out as it does the one carried (ADR-0137).
            if (*pickup == PickupKind::Flashlight) {
                const Player& state = world.Get<Player>(playerEntity);
                const ecs::Entity beam =
                    AddLight(world, entity, kLyingFlashlightLens, glm::angleAxis(glm::pi<float>(), math::kUp),
                             {.type = renderer::LightType::Spot,
                              .color = kFlashlightColor,
                              .intensity = state.flashlightCandela,
                              .range = kFlashlightRange,
                              .innerAngle = kFlashlightInnerAngle,
                              .outerAngle = kFlashlightOuterAngle,
                              .radius = 0.02f,
                              .moves = true});
                if (const scene::LightTextures* textures = world.TryGet<scene::LightTextures>(state.flashlight)) {
                    world.Add<scene::LightTextures>(beam, *textures);
                }
                world.Get<Pickup>(entity).beam = beam;
            }
            world.Add<scene::SaveKey>(entity, keyOf(entity));
        } else if (tags.kind == "door" || tags.kind == "door_leaf") {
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
            door.locked = std::ranges::find(lockedDoors, door.id) != lockedDoors.end();
            door.cardReader = door.locked;
            // A door with a key is locked until the player has it, and one that slides goes into the wall on its
            // left, along its own -X (ADR-0141).
            door.key = std::string(tags.Value("key"));
            door.locked = door.locked || !door.key.empty();
            if (const float slide = Number(tags, "slide", 0.0f); slide > 0.0f) {
                door.travel = hung.rotation * (-math::kRight * slide);
            }
            if (secondLeaf) {
                world.Add<DoorLeaf>(entity, DoorLeaf{.door = Number(tags, "door", 0),
                                                     .swing = swing,
                                                     .closedRotation = hung.rotation,
                                                     .hinge = hung.translation});
            } else {
                world.Add<Door>(entity, door);
                world.Add<scene::SaveKey>(entity, keyOf(entity));
            }

            if (const auto found = doorShapes.find(entity.Index()); found != doorShapes.end()) {
                const scene::Model& model = *found->second.model;
                glm::vec3 low(std::numeric_limits<float>::max());
                glm::vec3 high(std::numeric_limits<float>::lowest());
                for (const std::uint32_t index : found->second.node->parts) {
                    for (const glm::vec3& vertex : model.parts[index].positions) {
                        low = glm::min(low, vertex);
                        high = glm::max(high, vertex);
                    }
                }
                if (low.x <= high.x) {
                    math::Transform transform;
                    transform.translation = door.closedPosition;
                    transform.rotation = world.Get<ecs::LocalTransform>(entity).rotation;
                    const glm::vec3 halfExtents = glm::max((high - low) * 0.5f, glm::vec3(0.05f));
                    // The door's box where it stands closed, grown across its thickness to cover the doorway.
                    const glm::mat4& doorWorld = world.Get<ecs::WorldTransform>(entity).matrix;
                    glm::vec3 boxLow(std::numeric_limits<float>::max());
                    glm::vec3 boxHigh(std::numeric_limits<float>::lowest());
                    for (int corner = 0; corner < 8; ++corner) {
                        const glm::vec3 local((corner & 1) != 0 ? high.x : low.x, (corner & 2) != 0 ? high.y : low.y,
                                              (corner & 4) != 0 ? high.z : low.z);
                        const glm::vec3 at = math::TransformPoint(doorWorld, local);
                        boxLow = glm::min(boxLow, at);
                        boxHigh = glm::max(boxHigh, at);
                    }
                    doorBoxes.push_back({boxLow - glm::vec3(0.6f, 0.5f, 0.6f), boxHigh + glm::vec3(0.6f, 0.0f, 0.6f)});
                    if (secondLeaf) {
                        world.Get<DoorLeaf>(entity).navBox = doorBoxes.back();
                    } else {
                        Door& made = world.Get<Door>(entity);
                        made.navBox = doorBoxes.back();
                        if (swing > 0.0f) {
                            // A leaf's position is its hinge: its doorway's middle is its box's.
                            made.middle = glm::vec3((boxLow.x + boxHigh.x) * 0.5f, door.closedPosition.y,
                                                    (boxLow.z + boxHigh.z) * 0.5f);
                        }
                    }
                    DAI_TRY_ASSIGN(physics::BodyId box,
                                   physics.AddKinematicBox(halfExtents, (low + high) * 0.5f, transform));
                    world.Add<scene::KinematicBody>(entity, box);
                    // A door is made of what its first part with a surface is made of.
                    std::string_view surface;
                    for (const std::uint32_t index : found->second.node->parts) {
                        if (!model.parts[index].surface.empty()) {
                            surfaces.surfaces.emplace(box.value, model.parts[index].surface);
                            surface = model.parts[index].surface;
                            break;
                        }
                    }
                    // In the acoustic scene, the door moves with its entity: closed, it muffles what is behind.
                    std::vector<glm::vec3> positions;
                    std::vector<std::uint32_t> indices;
                    for (const std::uint32_t index : found->second.node->parts) {
                        const auto first = static_cast<std::uint32_t>(positions.size());
                        positions.insert(positions.end(), model.parts[index].positions.begin(),
                                         model.parts[index].positions.end());
                        for (const std::uint32_t vertex : model.parts[index].indices) {
                            indices.push_back(first + vertex);
                        }
                    }
                    const glm::mat4& doorPlacement = world.Get<ecs::WorldTransform>(entity).matrix;
                    world.Add<DoorAcoustics>(
                        entity, DoorAcoustics{scene.Sounds().AddMovableAcousticMesh(
                                                  positions, indices,
                                                  audio::AcousticMaterialOf(surface.empty() ? "metal" : surface),
                                                  doorPlacement),
                                              doorPlacement});
                }
            }
        }
    }
    world.Add<BodySurfaces>(playerEntity, std::move(surfaces));
    RestPickups(world);
    PrepareHouseEvents(scene);
    if (options.allStages) {
        MakeAllStages(scene);
    }
    // The rooms whose light is off as the game starts (ADR-0183); the others' switches stand at on.
    std::vector<std::string> allCircuits;
    world.Each<LightSwitch>(
        [&allCircuits](ecs::Entity, const LightSwitch& lightSwitch) { allCircuits.push_back(lightSwitch.circuit); });
    for (const std::string& circuit : allCircuits) {
        SetCircuit(scene, circuit, std::ranges::find(darkCircuits, circuit) == darkCircuits.end(), false);
    }
    // A pair's doorway is between its two hinges (ADR-0170).
    std::vector<std::pair<int, glm::vec3>> secondHinges;
    world.Each<DoorLeaf, ecs::LocalTransform>(
        [&secondHinges](ecs::Entity /*entity*/, const DoorLeaf& leaf, const ecs::LocalTransform& transform) {
            secondHinges.emplace_back(leaf.door, transform.translation);
        });
    world.Each<Door>([&secondHinges](ecs::Entity /*entity*/, Door& door) {
        // A leaf alone spans its doorway, from its hinge through the middle; each leaf of a pair, half of it.
        bool pair = false;
        for (const auto& [id, hinge] : secondHinges) {
            if (id == door.id && door.swing > 0.0f) {
                door.middle = (door.closedPosition + hinge) * 0.5f;
                pair = true;
            }
        }
        const glm::vec3 toMiddle = door.middle - door.closedPosition;
        door.leafLength = glm::length(glm::vec2(toMiddle.x, toMiddle.z)) * (pair ? 1.0f : 2.0f);
    });
    // Where zombies can walk (ADR-0069): doors cut the mesh, and shut it while they are closed.
    if (core::Result<navigation::NavMesh> mesh = navigation::NavMesh::Build(walkPositions, walkIndices, doorBoxes)) {
        DAI_LOG_INFO("sandbox", "Navigation mesh: {} polygons in {:.0f} ms", mesh->PolygonCount(),
                     mesh->BuildSeconds() * 1000.0);
        for (const navigation::NavBox& box : doorBoxes) {
            mesh->SetBlocked(box.low, box.high, true);
        }
        scene.SetNavigation(std::move(*mesh));
    } else {
        DAI_LOG_WARNING("sandbox", "No navigation mesh: {}", core::Format(mesh.error()));
    }
    // Tired tubes hum, and their hum dies when they do (ADR-0068): a recorded fluorescent tube (ADR-0191).
    std::vector<ecs::Entity> humming;
    world.Each<scene::Light>([&humming](ecs::Entity entity, const scene::Light& light) {
        if (light.animation.pattern == scene::LightPattern::Buzz ||
            light.animation.pattern == scene::LightPattern::Failing) {
            humming.push_back(entity);
        }
    });
    for (const ecs::Entity entity : humming) {
        if (!world.Has<LoopedSound>(entity)) {
            world.Add<LoopedSound>(entity, bank.hum, 0.18f, 0.8f, 10.0f, true);
        }
    }
    ecs::LocalTransform start;
    start.translation = eye;
    world.Add<ecs::LocalTransform>(playerEntity, start);
    Teleport(scene, playerEntity, eye);
    scene.SetActiveCamera(playerEntity);
    return playerEntity;
}

/// A wisp of the showcase, which circles its center.
struct Circling {
    glm::vec3 center{0.0f};
    float radius = 1.0f;
    /// Radians per second.
    float speed = 1.0f;
    float angle = 0.0f;
};

void AddEffectShowcase(scene::Scene& scene, std::string_view levelPath, const glm::vec3& eye, float yaw) {
    ecs::World& world = scene.World();
    const std::string directory = std::filesystem::path(levelPath).parent_path().generic_string();
    // Yaw 0 looks along -Z, and turns left as it grows.
    const glm::vec3 forward(-std::sin(yaw), 0.0f, -std::cos(yaw));
    const glm::vec3 right(std::cos(yaw), 0.0f, -std::sin(yaw));
    const glm::vec3 floor = eye - math::kUp * kEyeHeight;
    const auto place = [&](const glm::vec3& position, const glm::quat& rotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f)) {
        const ecs::Entity entity = world.Create();
        ecs::LocalTransform transform;
        transform.translation = position;
        transform.rotation = rotation;
        world.Add<ecs::LocalTransform>(entity, transform);
        return entity;
    };
    const auto ribbon = [&](std::string_view name, ecs::Entity entity, ecs::Entity target = {}) {
        core::Result<std::shared_ptr<const scene::RibbonEffect>> effect =
            scene.Assets().LoadRibbonEffect(RibbonPath(directory, name));
        if (!effect) {
            DAI_LOG_WARNING("sandbox", "Showcase: {}", core::Format(effect.error()));
            return;
        }
        world.Add<scene::RibbonEmitter>(entity, scene::RibbonEmitter{.effect = *effect, .target = target});
    };
    const auto particles = [&](std::string_view name, ecs::Entity entity) {
        core::Result<scene::ParticleEffectAsset> effect =
            scene.Assets().LoadParticleEffect(EffectPath(directory, name));
        if (!effect) {
            DAI_LOG_WARNING("sandbox", "Showcase: {}", core::Format(effect.error()));
            return;
        }
        world.Add<scene::ParticleEmitter>(entity, effect->effect, effect->emission);
    };
    // An arc between two points at hand's height, on the left.
    const glm::vec3 arcStart = floor + forward * 3.0f - right * 1.2f + math::kUp * 1.2f;
    ribbon("arc", place(arcStart), place(arcStart + right * 0.8f + math::kUp * 0.1f));
    // A laser across the view, low.
    ribbon("laser", place(floor + forward * 2.5f - right * 3.0f + math::kUp * 0.6f,
                          glm::quat(math::kUp, glm::normalize(right + forward * 0.15f))));
    // Lightning, from high up to the floor, ahead on the right.
    const glm::vec3 boltEnd = floor + forward * 6.0f + right * 2.0f;
    ribbon("lightning", place(boltEnd + math::kUp * 4.0f), place(boltEnd));
    // Glass that breaks again and again, papers in the air, ahead.
    particles("glass_shards", place(floor + forward * 4.0f + right * 1.0f + math::kUp * 1.5f,
                                    glm::quat(math::kUp, glm::normalize(-forward + math::kUp))));
    particles("papers", place(floor + forward * 4.0f + math::kUp * 2.5f));
    // A wisp that circles in front.
    const ecs::Entity wisp = place(floor + forward * 4.0f + math::kUp * 1.6f);
    ribbon("wisp", wisp);
    world.Add<Circling>(wisp,
                        Circling{.center = floor + forward * 4.0f + math::kUp * 1.6f, .radius = 1.0f, .speed = 1.6f});
    scene.FrameSystems().Add("Showcase", [](ecs::World& systemWorld, core::Seconds delta) {
        systemWorld.Each<Circling, ecs::LocalTransform>(
            [&](ecs::Entity /*entity*/, Circling& circling, ecs::LocalTransform& transform) {
                circling.angle += circling.speed * static_cast<float>(delta.count());
                transform.translation = circling.center + glm::vec3(std::cos(circling.angle) * circling.radius,
                                                                    0.3f * std::sin(circling.angle * 2.3f),
                                                                    std::sin(circling.angle) * circling.radius);
            });
    });
}

void AddSystems(scene::Scene& scene, const input::InputState& input, const input::ActionMap& actions,
                const Settings& settings) {
    const auto player = [&scene] {
        ecs::Entity found;
        scene.World().Each<Player>([&found](ecs::Entity entity, const Player& /*player*/) { found = entity; });
        return found;
    };
    // Also before the first frame, for a scene that starts paused behind the main menu.
    ApplyAtmosphere(scene, settings);
    ecs::Schedule& fixed = scene.FixedSystems();
    fixed.Add("Movement", [&, player](ecs::World& world, core::Seconds step) {
        if (const ecs::Entity entity = player(); world.IsAlive(entity) && !scene.InCinematic()) {
            MovePlayer(entity, scene, input, actions, static_cast<float>(step.count()), settings);
        }
    });
    fixed.Add("Hands", [&scene, player](ecs::World& world, core::Seconds step) {
        if (const ecs::Entity entity = player(); world.IsAlive(entity)) {
            UpdateHands(scene, entity, static_cast<float>(step.count()));
            UpdateUse(scene, entity);
        }
    });
    fixed.Add("Doors", [&scene, player](ecs::World& world, core::Seconds step) {
        if (const ecs::Entity entity = player(); world.IsAlive(entity)) {
            UpdateDoors(scene, entity, static_cast<float>(step.count()));
        }
        // An open door lets zombies through (ADR-0069).
        if (navigation::NavMesh* mesh = scene.Navigation()) {
            world.Each<Door, ecs::LocalTransform>([mesh](ecs::Entity, Door& door,
                                                         const ecs::LocalTransform& transform) {
                const bool shut = door.swing > 0.0f ? door.rise < kDoorRise * 0.5f
                                                    : glm::distance(transform.translation, door.closedPosition) < 0.3f;
                if (door.navBox.has_value() && shut != door.navShut) {
                    door.navShut = shut;
                    mesh->SetBlocked(door.navBox->low, door.navBox->high, shut);
                }
            });
            world.Each<DoorLeaf>([mesh](ecs::Entity, DoorLeaf& leaf) {
                const bool shut = leaf.shown < 0.5f;
                if (leaf.navBox.has_value() && shut != leaf.navShut) {
                    leaf.navShut = shut;
                    mesh->SetBlocked(leaf.navBox->low, leaf.navBox->high, shut);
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
    });

    ecs::Schedule& systems = scene.FrameSystems();
    // A saved game puts the factory back as it was (ADR-0072), on the first frame, once the level is made.
    systems.Add("Load", [&scene, &settings, done = false](ecs::World& /*world*/, core::Seconds) mutable {
        if (done || settings.loadSave.empty()) {
            return;
        }
        done = true;
        if (const core::Result<void> loaded = LoadGame(scene, settings.loadSave); !loaded) {
            DAI_LOG_WARNING("sandbox", "Load: {}", core::Format(loaded.error()));
        }
    });
    // The mix follows the player (ADR-0067): a wound muffles the world for a moment, death for good.
    systems.Add("Mix", [&scene, player](ecs::World& world, core::Seconds /*delta*/) {
        const ecs::Entity entity = player();
        SoundBank* bank = world.IsAlive(entity) ? world.TryGet<SoundBank>(entity) : nullptr;
        if (bank == nullptr) {
            return;
        }
        const Player& state = world.Get<Player>(entity);
        const House* house = world.TryGet<House>(entity);
        const bool quiet = house != nullptr && house->quiet;
        const int wanted = state.dead ? 2 : (state.hurtTime > 0.0f ? 1 : (quiet ? 3 : 0));
        if (wanted == bank->mixState) {
            return;
        }
        bank->mixState = wanted;
        switch (wanted) {
        case 2:
            scene.Sounds().SetSnapshot({.buses = {0.7f, 0.5f, 0.7f, 1.0f}, .lowpass = 500.0f}, 1.5f);
            break;
        case 1:
            scene.Sounds().SetSnapshot({.buses = {1.0f, 0.8f, 1.0f, 1.0f}, .lowpass = 1800.0f}, 0.05f);
            break;
        case 3:
            // The quiet (ADR-0195): the score falls away slowly, and only the house is heard.
            scene.Sounds().SetSnapshot({.buses = {1.0f, kQuietScore, 1.0f, 1.0f}}, 6.0f);
            break;
        default:
            scene.Sounds().SetSnapshot({}, 0.6f);
            break;
        }
    });
    // A storm's thunder, once its sound has come from the strike (ADR-0158): fainter from farther, never gone.
    systems.Add("Thunder", [&scene, player](ecs::World& world, core::Seconds /*delta*/) {
        const std::vector<scene::Thunder> thunder = scene.TakeThunder();
        const ecs::Entity entity = player();
        const SoundBank* bank = world.IsAlive(entity) ? world.TryGet<SoundBank>(entity) : nullptr;
        if (bank == nullptr || bank->thunder.empty()) {
            return;
        }
        for (const scene::Thunder& rumble : thunder) {
            const auto variant =
                static_cast<std::size_t>(std::abs(rumble.position.x * 7.0f + rumble.position.z * 13.0f)) %
                bank->thunder.size();
            const float volume = std::clamp(1.0f - (rumble.distance / 3000.0f), 0.3f, 1.0f);
            scene.Sounds().Play(bank->thunder[variant],
                                {.volume = kThunderVolume * volume, .bus = audio::Bus::Ambience});
        }
    });
    // While a camera cue has the camera, the player waits (ADR-0086).
    systems.Add("Look", [&, player](ecs::World& world, core::Seconds delta) {
        if (const ecs::Entity entity = player(); world.IsAlive(entity) && !scene.InCinematic()) {
            if (scene::Camera* camera = world.TryGet<scene::Camera>(entity)) {
                camera->aperture = settings.aperture;
                camera->focusDistance = settings.focusDistance;
            }
            LookAround(entity, scene, input, actions, settings, static_cast<float>(delta.count()));
        }
    });
    fixed.Add("Zombies", [&scene, player](ecs::World& world, core::Seconds step) {
        if (const ecs::Entity entity = player(); world.IsAlive(entity)) {
            UpdateZombies(scene, entity, static_cast<float>(step.count()));
        }
    });
    systems.Add("Weapons", [&, player](ecs::World& world, core::Seconds delta) {
        if (const ecs::Entity entity = player(); world.IsAlive(entity) && !scene.InCinematic()) {
            UpdateWeapons(scene, entity, input, actions, static_cast<float>(delta.count()));
        }
    });
    systems.Add("Cue shots", [&scene, player](ecs::World& world, core::Seconds /*delta*/) {
        if (const ecs::Entity entity = player(); world.IsAlive(entity)) {
            FireCueShots(scene, entity);
        }
    });
    systems.Add("Zombie positions", [&scene](ecs::World& /*world*/, core::Seconds /*delta*/) { PlaceZombies(scene); });
    systems.Add("Pickups", [&scene, player](ecs::World& world, core::Seconds delta) {
        if (const ecs::Entity entity = player(); world.IsAlive(entity)) {
            UpdatePickups(scene, entity, static_cast<float>(delta.count()));
        }
    });
    systems.Add("Looped sounds",
                [&scene, &settings, player, started = false](ecs::World& /*world*/, core::Seconds) mutable {
                    if (!started) {
                        started = true;
                        StartLoopedSounds(scene, player(), settings.classicMusic, settings.tour, settings.demoTrack);
                    }
                });
    // The score follows the danger (ADR-0068); a stinger only where a sequence asks for one (ADR-0189).
    systems.Add("Tension", [&scene, &settings, player](ecs::World& world, core::Seconds delta) {
        const ecs::Entity entity = player();
        SoundBank* bank = world.IsAlive(entity) ? world.TryGet<SoundBank>(entity) : nullptr;
        if (bank == nullptr) {
            return;
        }
        const Player& state = world.Get<Player>(entity);
        // What the level's sequences ask of the game (ADR-0071).
        for (const std::string& event : scene.TakeEvents()) {
            if (event == "checkpoint" && !settings.checkpointSave.empty()) {
                if (const core::Result<void> saved = SaveGame(scene, settings.checkpointSave); !saved) {
                    DAI_LOG_WARNING("sandbox", "Checkpoint: {}", core::Format(saved.error()));
                }
            }
            // The way out (ADR-0084): the level ends, as when the last zombie dies.
            if (event == "exit") {
                world.Get<Player>(entity).escaped = true;
            }
            // What waited for this wakes (ADR-0162): "wake" and its name.
            if (event.starts_with("wake ")) {
                WakeZombies(scene, entity, std::string_view(event).substr(5));
            }
            // The doors a key names shut and stay shut, or are let go (ADR-0165): "seal" or "unseal", and the
            // key's name, or the door's own in the level, for a door no key opens (ADR-0188).
            if (event.starts_with("seal ") || event.starts_with("unseal ")) {
                const bool seal = event.starts_with("seal ");
                const std::string_view key = std::string_view(event).substr(seal ? 5 : 7);
                DAI_LOG_INFO("sandbox", "The doors of '{}' are {}", key, seal ? "held shut" : "let go");
                world.Each<Door>([&](ecs::Entity entity, Door& door) {
                    const scene::NodeName* name = world.TryGet<scene::NodeName>(entity);
                    if (door.key == key || (name != nullptr && name->value == key)) {
                        door.sealed = seal;
                        if (seal) {
                            door.open = false;
                            door.openedForCamera = false;
                        }
                    }
                });
            }
            // The weapon put away comes up (ADR-0188), as the cinematic hands the camera back, and is free from then
            // on (ADR-0191).
            if (event == "draw") {
                FreeWeapon(world.Get<Player>(entity));
            }
            // The house wakes (ADR-0194): from here its mind counts.
            if (event == "house") {
                if (House* house = world.TryGet<House>(entity); house != nullptr && !house->woken) {
                    house->woken = true;
                    DAI_LOG_INFO("house", "The house has woken");
                }
            }
            // An ambush: a noise where the player is, loud enough for the zombies around to come.
            if (event == "ambush") {
                scene.MakeNoise({.position = state.feet, .reach = 30.0f, .maker = entity});
            }
            if (event == "stinger" && !bank->stingers.empty()) {
                scene.Sounds().Play(bank->stingers[bank->random() % bank->stingers.size()],
                                    {.volume = kStingerVolume, .bus = audio::Bus::Interface, .ducking = 0.6f});
                scene.ShowCaption({.text = "caption.stinger", .seconds = 3.0f});
            }
        }
        if (!bank->tourMusic.IsNull() && !scene.InCinematic()) {
            // The tour has handed over: its track comes down to where it plays under the score, over three seconds,
            // as the score comes in.
            if (bank->tourMusicLevel == 1.0f) {
                scene.Sounds().PlayLayers(bank->tension, kTensionVolume);
            }
            bank->tourMusicLevel = std::max(bank->tourMusicLevel - (static_cast<float>(delta.count()) / 3.0f), 0.0f);
            scene.Sounds().SetVolume(bank->tourMusic,
                                     kClassicUnderScore + ((kMusicVolume - kClassicUnderScore) * bank->tourMusicLevel));
            if (bank->tourMusicLevel <= 0.0f) {
                bank->tourMusic = {};
            }
        }
        const Threat threat = ZombieThreat(scene, state.feet);
        // The first zombie that hunts the player has them draw the weapon they had put away (ADR-0188): the first of
        // the dead lets it go (ADR-0191).
        if (threat.hunting > 0) {
            FreeWeapon(world.Get<Player>(entity));
        }
        // In a save room (ADR-0152), the score falls silent and the room's music comes in, over two seconds.
        const MapRoom* here = RoomAt(state.mapRooms, state.feet + (math::kUp * 0.5f));
        const bool sheltered = here != nullptr && here->safe && !state.dead;
        if (sheltered && !here->music.empty() && here->music != bank->calmFile) {
            scene.Sounds().Stop(bank->calm);
            bank->calm = {};
            bank->calmFile = here->music;
            if (core::Result<audio::ClipHandle> clip = scene.Sounds().Load(here->music)) {
                bank->calm = scene.Sounds().Play(*clip, {.volume = 0.0f, .loop = true, .bus = audio::Bus::Music});
            } else {
                DAI_LOG_WARNING("sandbox", "{}", core::Format(clip.error()));
            }
        }
        const float fade = static_cast<float>(delta.count()) / 2.0f;
        bank->calmLevel = std::clamp(bank->calmLevel + (sheltered ? fade : -fade), 0.0f, 1.0f);
        if (!bank->calm.IsNull()) {
            scene.Sounds().SetVolume(bank->calm, kMusicVolume * bank->calmLevel);
        }
        scene.Sounds().SetTension(state.dead || sheltered ? 0.0f : threat.tension);
        // The gamepad (ADR-0076): the shots and wounds asked for, over a heartbeat that comes with the danger
        // or a low health, faster and harder as it grows.
        if (Player& felt = world.Get<Player>(entity); settings.rumble != nullptr) {
            if (felt.kick.seconds > 0.0f) {
                settings.rumble->Pulse(felt.kick.low, felt.kick.high, felt.kick.seconds);
            }
            const float wounded = std::clamp((40.0f - static_cast<float>(felt.health)) / 30.0f, 0.0f, 1.0f);
            const float fear =
                felt.dead ? 0.0f : std::max(std::clamp((threat.tension - 0.45f) / 0.55f, 0.0f, 1.0f), wounded);
            const float beatsPerSecond = (60.0f + (70.0f * fear)) / 60.0f;
            felt.heartbeat = std::fmod(felt.heartbeat + (static_cast<float>(delta.count()) * beatsPerSecond), 1.0f);
            settings.rumble->Hold(
                {.low = fear > 0.0f ? (0.12f + (0.33f * fear)) * HeartbeatLevel(felt.heartbeat) : 0.0f});
        }
        world.Get<Player>(entity).kick = {};
        // A zombie that starts hunting plays no stinger (ADR-0189): it is heard by its own sounds, and the score's
        // layers rise with the tension. A sequence still plays one where a scene wants it.
    });
    // The house's mind (ADR-0194): her fear, measured, and the house's mood from it, her way through the house and her
    // noise. What the house then does is its events' (ADR-0195).
    systems.Add("House", [&scene, player](ecs::World& world, core::Seconds delta) {
        const ecs::Entity entity = player();
        House* house = world.IsAlive(entity) ? world.TryGet<House>(entity) : nullptr;
        if (house == nullptr || scene.InCinematic()) {
            return;
        }
        Player& state = world.Get<Player>(entity);
        const float seconds = static_cast<float>(delta.count());
        // How dark it is where she stands, by the lamps alone: a few times a second is enough, as it is the dark she
        // has walked into, not a flicker.
        house->measureIn -= seconds;
        if (house->measureIn <= 0.0f) {
            house->measureIn = kHouseMeasure;
            const glm::vec3 chest = state.feet + math::kUp * (state.eyeHeight * 0.7f);
            house->darkness =
                1.0f - scene::Exposure(scene::Illuminance(world, &scene.Physics(), chest, state.flashlight,
                                                          scene.Physics().CharacterBody(state.character)));
        }
        const MapRoom* here = RoomAt(state.mapRooms, state.feet + (math::kUp * 0.5f));
        const bool sheltered = here != nullptr && here->safe;
        // A blow startles her, as much again as the score's fear of it.
        // And what the house did, as it did it (ADR-0195).
        const float startle = (house->health >= 0 && state.health < house->health ? kBlowStartle : 0.0f) +
                              std::exchange(house->startle, 0.0f);
        house->health = state.health;
        const float wounds = std::clamp(
            static_cast<float>(kCautionHealth - state.health) / static_cast<float>(kCautionHealth), 0.0f, 1.0f);
        const float threat = ZombieThreat(scene, state.feet).tension;
        house->quiet = house->woken && !state.dead && !sheltered && threat < kQuietThreat;
        state.fear = game::NextFear(state.fear,
                                    {.threat = threat,
                                     .darkness = house->darkness,
                                     .flashlightOn = state.flashlightOn,
                                     .wounds = wounds,
                                     .startle = startle,
                                     .sheltered = sheltered,
                                     .dead = state.dead},
                                    seconds);
        // Her noise: a shot, a run, a walk, less crouched.
        const glm::vec3 moved = state.feet - state.previousFeet;
        const bool walking = glm::dot(glm::vec2(moved.x, moved.z), glm::vec2(moved.x, moved.z)) > 1e-6f;
        house->noise = state.sinceShot < 0.5f ? 1.0f
                       : state.running        ? 0.6f
                       : walking              ? (state.crouching ? 0.05f : 0.2f)
                                              : 0.0f;
        house->progress = house->restless          ? 1.0f
                          : state.mapRooms.empty() ? 0.0f
                                                   : static_cast<float>(state.visitedRooms.size()) /
                                                         static_cast<float>(state.mapRooms.size());
        house->mind.Update({.seconds = seconds,
                            .progress = house->progress,
                            .fear = state.fear,
                            .noise = house->noise,
                            .sheltered = sheltered,
                            .woken = house->woken && !state.dead});
        if (const game::HouseMood mood = house->mind.Mood(); mood != house->logged) {
            house->logged = mood;
            DAI_LOG_INFO("house", "The house is {} (menace {:.2f}, her fear {:.2f}, {:.0f}% of the house)",
                         game::NameOf(mood), house->mind.Menace(), state.fear, house->progress * 100.0f);
        }
        // How the house looks (ADR-0197), then what it does (ADR-0195).
        UpdateHouseGrades(world, house->mind.Mood(), house->woken && !state.dead, seconds);
        if (house->woken && !state.dead) {
            UpdateHouseEvents(scene, entity, *house, seconds);
        }
    });
    systems.Add("Lights", [&, player, handedOver = false](ecs::World& world, core::Seconds delta) mutable {
        const float seconds = static_cast<float>(delta.count());
        ApplyAtmosphere(scene, settings);
        world.Each<Alarm, ecs::LocalTransform>([seconds](ecs::Entity, const Alarm& alarm, ecs::LocalTransform& turned) {
            const float angle = glm::radians(alarm.degreesPerSecond) * seconds;
            turned.rotation = glm::normalize(glm::angleAxis(angle, math::kUp) * turned.rotation);
        });
        if (Player* state = world.TryGet<Player>(player())) {
            if (settings.startWithFlashlight && !std::exchange(handedOver, true)) {
                state->hasFlashlight = true;
                state->flashlightOn = true;
            }
            state->muzzleFlashTime = std::max(state->muzzleFlashTime - seconds, 0.0f);
            // The torch in the hand (ADR-0058): it trails the camera's turns and sways with each step, its
            // battery runs down while it is on, and it dims, buzzes and fails as the game says.
            const glm::vec2 look{state->yaw, state->pitch};
            const glm::vec2 turned = look - state->lastLook;
            state->lastLook = look;
            const glm::vec3 walk = (state->feet - state->previousFeet) / std::max(seconds, 1e-4f);
            SwayFlashlight(state->torch, turned.x, turned.y, glm::length(glm::vec2(walk.x, walk.z)), seconds);
            if (state->flashlightOn) {
                DrainFlashlight(state->torch, seconds, settings.flashlightBattery);
            }
            if (scene::Light* flashlight = world.TryGet<scene::Light>(state->flashlight)) {
                const float brightness = FlashlightBrightness(state->torch, scene.LightClock());
                flashlight->enabled = state->flashlightOn && brightness > 0.0f;
                flashlight->intensity = state->flashlightCandela * brightness;
            }
            if (ecs::LocalTransform* hand = world.TryGet<ecs::LocalTransform>(state->flashlight)) {
                const glm::vec2 aim = FlashlightAim(state->torch) * scene.ShakeScale();
                const glm::vec3 straight = glm::normalize(math::kForward * kFlashlightAimDistance - kFlashlightHand);
                hand->rotation = glm::normalize(glm::angleAxis(aim.x, math::kUp) * glm::angleAxis(aim.y, math::kRight) *
                                                glm::quatLookAtRH(straight, math::kUp));
            }
            if (scene::Light* flash = world.TryGet<scene::Light>(state->muzzleFlash)) {
                flash->enabled = state->muzzleFlashTime > 0.0f;
            }
        }
    });
}

void FailFlashlight(Player& player, float seconds) {
    player.torch.fault = std::max(player.torch.fault, seconds);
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
    if (Door* door = scene.World().TryGet<Door>(entity)) {
        door->houseWants = open;
        door->houseSlam = slam && !open;
    }
}

} // namespace sandbox
