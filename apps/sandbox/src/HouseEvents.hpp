// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/audio/Audio.hpp>
#include <daidalos/ecs/Entity.hpp>
#include <daidalos/scene/SaveGame.hpp>
#include <daidalos/scene/Scene.hpp>

#include <game/House.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

// What the house does (ADR-0195): the events its mind (ADR-0194) chooses among, each a level entity tagged
// "kind": "house", placed where it happens, with its targets named.
namespace sandbox {

struct House;

/// What an event does.
enum class HouseAct : std::uint8_t {
    /// A door on hinges that is not locked: closed if open, opened if closed, slowly, by no one.
    Door,
    /// An open door slams shut.
    Slam,
    /// A flame goes out, with the lamps beside it: a candle, a sconce's.
    Candle,
    /// A circuit's lights die (ADR-0183), with her in their room, until she switches them on again.
    Circuit,
    /// What was there is gone and what was not is there: a chair turned to face her, a portrait to the wall, wet
    /// footprints.
    Swap,
    /// A sound: here, above her, behind her, or somewhere near.
    Sound,
    /// Steps on the floor above, coming to stand over her.
    Steps,
    /// The house exhales: the draughts around gust, the curtains lift, and its breath is heard.
    Exhale,
    /// It sends one of its dead, out of her sight, to where she is (ADR-0196).
    Send,
    /// Blood runs down a wall (ADR-0223): a decal that flows starts, drips where it ends, and stays, dry.
    Bleed,
    /// What hangs from a ceiling swings, with no draught.
    Sway,
    /// A circuit's lights falter for a few seconds, or a flame gutters; then they are steady again, or dead.
    Flicker,
};
[[nodiscard]] std::optional<HouseAct> HouseActOf(std::string_view name);
[[nodiscard]] std::optional<game::HouseMood> HouseMoodOf(std::string_view name);

/// ECS component: a colour grade overlay (scene::ColorGradeVolume) that the house's mood fades in (ADR-0197): from
/// the mood it needs, the house's colder, greyer look comes over the rooms; it goes again as the house rests or she
/// dies.
struct HouseGrade {
    game::HouseMood needs = game::HouseMood::Awake;
    /// Its weight now, from 0 to 1, which follows the mood over kHouseGradeSeconds.
    float weight = 0.0f;
};
/// Seconds an overlay takes to come or go entirely.
inline constexpr float kHouseGradeSeconds = 8.0f;

/// Moves each HouseGrade's weight towards 1 when the house's mood reaches what it needs and it is awake to her, and
/// to 0 otherwise, and gives it to the entity's ColorGradeVolume.
void UpdateHouseGrades(daidalos::ecs::World& world, game::HouseMood mood, bool active, float seconds);

/// Where an event's sound is.
enum class HousePlace : std::uint8_t { Here, Above, Behind, Near };

/// ECS component: one thing the house can do (ADR-0195), read from a level entity's tags.
struct HouseEvent {
    /// The entity's name, which saves it.
    std::string id;
    HouseAct act = HouseAct::Sound;
    /// What the mind needs of it (game::HouseEventChoice): its mood, weight, cooldown in seconds, and once only.
    game::HouseMood needs = game::HouseMood::Watching;
    float weight = 1.0f;
    float cooldown = 180.0f;
    bool once = false;
    /// What it spends of the house's menace, whether it is a peak, after which the house rests longer, and how much
    /// it startles her.
    float cost = 0.3f;
    bool peak = false;
    float startle = 0.1f;
    /// Meters from her within which it is noticed: farther, it waits. For the dead it sends, how far they may come
    /// from.
    float near = 14.0f;
    /// Her progress through the house (ADR-0194), from 0 to 1, before which it does not happen: a room's stages on
    /// her revisits (ADR-0196).
    float after = 0.0f;
    /// It happens only out of her sight (InView, and walls): what moves, goes out or appears. Sounds need not.
    bool unseen = true;
    /// The level's entities it acts on, by name; a name ending in * names all that start so. One of them, possible
    /// now, is chosen each time.
    std::vector<std::string> targets;
    /// A swap's entities shown as its targets are hidden (with their flames, lamps, sounds and decals), and a circuit's
    /// name.
    std::vector<std::string> show;
    std::string circuit;
    /// The map rooms (ADR-0151) she must be in for it, if any: a circuit's own, the rooms under a floor for steps
    /// above.
    std::vector<std::string> rooms;
    /// Its sound, under the assets, how loud, where, and how much it lowers the music and the ambience while it plays.
    std::string clip;
    float volume = 1.0f;
    /// Meters its sound carries (audio::PlayOptions::maxDistance): far, for the kennels' dogs heard from the house.
    float reach = 35.0f;
    HousePlace place = HousePlace::Here;
    float ducking = 0.0f;
    /// How far a sway swings, in degrees; how long a flicker lasts, in seconds, 0 for two to six; and whether it ends
    /// with the lights dead.
    float swing = 2.0f;
    float seconds = 0.0f;
    bool endsDark = false;
    /// What comes later of what it did: seconds until blood that runs reaches the floor and drips, or a flicker's
    /// lights die; then until the drips stop. Below 0: nothing.
    float laterIn = -1.0f;
    float stopsIn = -1.0f;
    /// When it last happened, on the mind's clock, and on which target: a candle that went out stays out, a swap stays
    /// made, after a save too.
    std::optional<float> last;
    std::string lastTarget;
    /// Its clips once loaded (steps have one per step), and its targets once found.
    std::vector<daidalos::audio::ClipHandle> sounds;
    std::vector<daidalos::ecs::Entity> found;
    std::vector<daidalos::ecs::Entity> shown;
};

/// ECS component: what hangs and creaks as it swings (ADR-0223): its sound, played each time it turns back, by how far
/// it swings.
struct HangingSound {
    daidalos::audio::ClipHandle clip;
    float volume = 1.0f;
    float angle = 0.0f;
    bool rising = false;
};

/// How loud what hangs is as it turns back, from 0 to 1, by how many radians it swung.
[[nodiscard]] float SwingVolume(float angle);

/// ECS component: a draught (scene::WindVolume) as the level placed it, which the house's breath swells (ADR-0195).
struct HouseDraught {
    glm::vec3 velocity{0.0f};
};

/// The house's breath, from 0 to 1, at a phase of it from 0 to 1: in, out, then still a while.
[[nodiscard]] float BreathOf(float phase);

/// An event from a level entity's name and tags (tag gives a tag's value, empty when it has none); none when its act
/// is not known.
[[nodiscard]] std::optional<HouseEvent> ReadHouseEvent(std::string_view name,
                                                       const std::function<std::string_view(std::string_view)>& tag);

/// Whether a name is one a target names: the same, or, for a target ending in *, starting with what comes before.
[[nodiscard]] bool NameMatches(std::string_view target, std::string_view name);

/// Where a sound placed above, behind or near her is: above, three meters up and a little aside; behind, two meters
/// back at her ears; near, five meters away towards a side she does not look at. turn, from 0 to 1, picks the side.
[[nodiscard]] glm::vec3 PlaceOfSound(HousePlace place, const glm::vec3& eye, const glm::vec3& look, float turn);

/// Whether what is at a place, radius meters across, is out of her sight from her eyes: outside a wide view, which
/// keeps clear of the edges of any field of view the menu allows, or behind something the rays meet.
[[nodiscard]] bool OutOfSight(daidalos::scene::Scene& scene, daidalos::ecs::Entity player, const glm::vec3& place,
                              float radius);

/// Finds the events' targets and clips, and hides what swaps show, once the level is built.
void PrepareHouseEvents(daidalos::scene::Scene& scene);

/// Every stage (a swap that waits for her progress, ADR-0196) made at once, silently, for a developer's look.
void MakeAllStages(daidalos::scene::Scene& scene);

/// Lets the house act (ADR-0195), on the player's House: a few times a second, when its mind may, one of the events
/// possible now, chosen by game::ChooseEvent, is done.
void UpdateHouseEvents(daidalos::scene::Scene& scene, daidalos::ecs::Entity player, House& house, float seconds);

/// When each event last happened and on what, in a saved game; put back, the candles that went out are out again
/// and the swaps made, silently.
void SaveHouseEvents(daidalos::scene::Scene& scene, daidalos::scene::SaveData& data);
void LoadHouseEvents(daidalos::scene::Scene& scene, const daidalos::scene::SaveData& data);

} // namespace sandbox
