// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

// The house's mind (ADR-0194): a director, after Alien: Isolation's, that knows where the player is and how afraid,
// and decides when the house may do something to her. What it does is the game's (ADR-0195). Nothing here knows the
// scene: the game measures, the mind decides, and it is all tested as it is.
namespace game {

/// How awake the house is. Each event of the house needs one of them at least.
enum class HouseMood : std::uint8_t {
    /// It does nothing: the start, before the house has shown itself.
    Dormant,
    /// It watches: small things, heard or moved while unseen.
    Watching,
    /// It acts: doors, lights, steps above, things that were not there.
    Awake,
    /// It wants her: the rarest and worst of what it does.
    Hostile,
};
[[nodiscard]] std::string_view NameOf(HouseMood mood);

/// What makes the player afraid this moment, each from 0 to 1.
struct FearCauses {
    /// The dead about: the score's tension (ADR-0068).
    float threat = 0.0f;
    /// How dark it is where she stands, by the lamps alone: her flashlight halves it.
    float darkness = 0.0f;
    bool flashlightOn = false;
    /// How hurt she is: 0 down to Caution, 1 at the end of Danger (ADR-0193).
    float wounds = 0.0f;
    /// Something sudden just now: a blow, a sound of the house. It is added once, not held.
    float startle = 0.0f;
    /// In a safe room (ADR-0152) the fear goes, faster.
    bool sheltered = false;
    bool dead = false;
};

/// The player's fear (ADR-0194), from 0 to 1, a moment later: it rises fast towards what its causes say, and falls
/// slowly, faster in a safe room. A startle adds at once.
[[nodiscard]] float NextFear(float fear, const FearCauses& causes, float seconds);

/// What the mind is told each step.
struct HouseInput {
    float seconds = 0.0f;
    /// How far through the house the player is, from 0 to 1: the share of its rooms entered.
    float progress = 0.0f;
    /// Her fear, as NextFear keeps it.
    float fear = 0.0f;
    /// How much noise she makes, from 0 to 1: a walk, a run, a shot.
    float noise = 0.0f;
    /// In a safe room: the house never acts there.
    bool sheltered = false;
    /// The house has woken: the game's opening scene in it has played. Until then it sleeps.
    bool woken = false;
};

/// How the mind works its numbers. The defaults are the manor's.
struct HouseTuning {
    /// The house's menace, from 0 to 1, grows this much a second, and more as she goes further and makes more noise,
    /// and as she is calm: a calm player is the house's to frighten.
    float growth = 0.006f;
    float growthByProgress = 0.012f;
    float growthByNoise = 0.01f;
    float growthByCalm = 0.008f;
    /// The menace at which the house watches, wakes and turns hostile. Each mood also waits for her progress.
    float watching = 0.15f;
    float awake = 0.45f;
    float hostile = 0.8f;
    float awakeProgress = 0.15f;
    float hostileProgress = 0.5f;
    /// Above this fear the dead are doing the house's work: it holds back.
    float tooAfraid = 0.7f;
    /// Seconds the house rests after any event, and after a peak: an event marked as one, or her fear past tooAfraid.
    float rest = 20.0f;
    float peakRest = 75.0f;
};

/// The house's mind (ADR-0194): its mood, its menace and its rests.
class HouseMind {
public:
    explicit HouseMind(HouseTuning tuning = {}) : m_tuning(tuning) {}

    void Update(const HouseInput& input);

    [[nodiscard]] HouseMood Mood() const { return m_mood; }
    /// From 0 to 1: how much the house wants to act.
    [[nodiscard]] float Menace() const { return m_menace; }
    /// Seconds it still rests.
    [[nodiscard]] float Rest() const { return m_rest; }
    /// Seconds since it woke, the clock its events are timed by.
    [[nodiscard]] float Clock() const { return m_clock; }
    [[nodiscard]] const HouseTuning& Tuning() const { return m_tuning; }

    /// Whether an event that needs a mood may happen now: the house is that awake, not resting, she is not in a safe
    /// room, and not already too afraid.
    [[nodiscard]] bool MayAct(HouseMood needs) const;
    /// An event happened: it spends cost of the menace, and the house rests, longer after a peak.
    void Acted(float cost, bool peak);
    /// The menace a saved game puts back, from 0 to 1, and, for the developer tools, its rest ended.
    void SetMenace(float menace);
    void EndRest() { m_rest = 0.0f; }

private:
    HouseTuning m_tuning;
    HouseMood m_mood = HouseMood::Dormant;
    float m_menace = 0.0f;
    float m_rest = 0.0f;
    float m_clock = 0.0f;
    float m_fear = 0.0f;
    bool m_sheltered = false;
    bool m_peaked = false;
};

/// One thing the house can do, as the chooser sees it.
struct HouseEventChoice {
    /// The mood it needs, how likely it is beside the others, and the seconds before it may happen again.
    HouseMood needs = HouseMood::Watching;
    float weight = 1.0f;
    float cooldown = 120.0f;
    /// When it last happened, on the mind's clock; none if never. Once only, it never happens again.
    std::optional<float> last;
    bool once = false;
    /// Whether it can happen now where it is: near enough to be noticed, and unseen if it must be.
    bool possible = true;
};

/// Which of the events happens, if one may now: among those possible, whose mood the house is in and whose cooldown
/// is over, one drawn by weight with roll, from 0 to 1. None if none may.
[[nodiscard]] std::optional<std::size_t> ChooseEvent(std::span<const HouseEventChoice> events, HouseMood mood,
                                                     float clock, float roll);

/// Whether a sphere, a point and a radius, is in a camera's view, placed by its world matrix, looking down its -Z,
/// with a vertical field of view in radians and an aspect: with margin radians more on every side, so that what the
/// house changes is not at the view's edge either.
[[nodiscard]] bool InView(const glm::mat4& camera, float verticalFov, float aspect, const glm::vec3& point,
                          float radius, float margin);

} // namespace game
