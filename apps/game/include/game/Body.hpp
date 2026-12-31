// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <glm/vec2.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

// What the player's body does with what happens to it (ADR-0236): how she breathes, when she holds her breath or
// gasps, how her heart beats and how her hand trembles. Nothing here plays a sound: the game measures, this decides,
// and it is all tested as it is.
namespace game {

/// The breaths she has, each a loop.
enum class BreathKind : std::uint8_t { Uneasy, Afraid, Hurt, Winded };
inline constexpr std::size_t kBreathKinds = 4;

/// What happens to her this moment.
struct BodyCauses {
    /// How afraid she is (NextFear), and how out of breath from running, from 0 to 1.
    float fear = 0.0f;
    float winded = 0.0f;
    /// Whether she is in danger of dying (the inventory's Danger), and how near it, from 0 to 1.
    float hurt = 0.0f;
    /// Something sudden just now, as the fear's: once, not held.
    float startle = 0.0f;
    /// Meters to the nearest of the dead that has not found her; none about.
    std::optional<float> nearest;
    bool hunted = false;
    bool crouching = false;
    bool sheltered = false;
    bool dead = false;
};

/// What is heard and seen of it.
struct BodySigns {
    /// How loud each breath is, from 0 to 1, by BreathKind.
    std::array<float, kBreathKinds> breaths{};
    /// She gasps, or lets go the breath she held, now.
    bool gasps = false;
    bool breathesOut = false;
    /// How strong her heart is felt, from 0 to 1, and whether it beats now: the stronger beat, or the one after it.
    float heart = 0.0f;
    bool beats = false;
    bool beatsAfter = false;
    /// How far her hand turns the light from where it aims: around up, then around right, in radians.
    glm::vec2 tremble{0.0f};
};

class Body {
public:
    BodySigns Update(const BodyCauses& causes, float seconds);

    [[nodiscard]] bool HoldsBreath() const { return m_holding; }

private:
    std::array<float, kBreathKinds> m_breaths{};
    bool m_holding = false;
    float m_held = 0.0f;
    /// Seconds before she can hold it again, and gasp again.
    float m_rest = 0.0f;
    float m_gaspIn = 0.0f;
    float m_heart = 0.0f;
    float m_beat = 0.0f;
    bool m_after = false;
    float m_time = 0.0f;
    float m_trembles = 0.0f;
};

} // namespace game
