// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/Body.hpp>
#include <glm/common.hpp>

#include <algorithm>
#include <cmath>

namespace game {

namespace {

// The fear at which she is heard to breathe, at which she is afraid, and at which it is all of it.
constexpr float kUneasyFrom = 0.2f;
constexpr float kUneasyAll = 0.4f;
constexpr float kAfraidFrom = 0.5f;
constexpr float kAfraidAll = 0.75f;
// A breath gives way to another over so many seconds; a held one stops at once.
constexpr float kChange = 1.2f;
constexpr float kStops = 0.15f;
// How near one of the dead must be for her to hold her breath as she crouches, in meters, for how long she can, in
// seconds, and how long before she can again. Held this long, she is heard to let it go.
constexpr float kHoldsWithin = 5.0f;
constexpr float kHoldsUntil = 7.0f;
constexpr float kHoldsFor = 14.0f;
constexpr float kHoldsAgain = 6.0f;
constexpr float kLetsGoAfter = 2.0f;
constexpr float kTooWinded = 0.35f;
// A startle that makes her gasp, and seconds between two.
constexpr float kGaspsAt = 0.08f;
constexpr float kGaspsAgain = 10.0f;
// Her heart: the fear from which she feels it, its beats a minute at rest and at the worst, how fast it comes and goes,
// and seconds from a beat to the one after it.
constexpr float kHeartFrom = 0.45f;
constexpr float kBeatsLeast = 66.0f;
constexpr float kBeatsMost = 138.0f;
constexpr float kHeartUp = 1.0f;
constexpr float kHeartDown = 5.0f;
constexpr float kAfter = 0.26f;
constexpr float kFelt = 0.02f;
// Her hand: the fear from which it trembles, and by how much at most, in radians.
constexpr float kTremblesFrom = 0.5f;
constexpr float kTrembles = 0.006f;

float Toward(float value, float target, float seconds, float delta) {
    return glm::mix(value, target, 1.0f - std::exp(-delta / seconds));
}

} // namespace

BodySigns Body::Update(const BodyCauses& causes, float seconds) {
    BodySigns signs;
    if (causes.dead) {
        *this = {};
        return signs;
    }
    m_rest = std::max(m_rest - seconds, 0.0f);
    m_gaspIn = std::max(m_gaspIn - seconds, 0.0f);

    // One of the dead is by, and does not know of her: not a breath.
    const float within = m_holding ? kHoldsUntil : kHoldsWithin;
    const bool hides = causes.crouching && !causes.hunted && !causes.sheltered && causes.winded < kTooWinded &&
                       causes.nearest.has_value() && *causes.nearest < within;
    if (m_holding) {
        m_held += seconds;
        if (!hides || m_held > kHoldsFor) {
            m_holding = false;
            // Found, she has no time for it.
            signs.breathesOut = m_held > kLetsGoAfter && !causes.hunted;
            m_rest = kHoldsAgain;
        }
    } else if (hides && m_rest <= 0.0f) {
        m_holding = true;
        m_held = 0.0f;
    }
    if (causes.startle >= kGaspsAt && m_gaspIn <= 0.0f && !causes.sheltered) {
        signs.gasps = !m_holding;
        m_gaspIn = kGaspsAgain;
    }

    // One breath at a time: out of breath over all, then the pain, then the fear.
    const float winded = glm::smoothstep(0.0f, 1.0f, causes.winded);
    const float hurt = std::clamp(causes.hurt, 0.0f, 1.0f);
    const float fear = causes.sheltered ? 0.0f : causes.fear;
    const float afraid = glm::smoothstep(kAfraidFrom, kAfraidAll, fear);
    const float uneasy = glm::smoothstep(kUneasyFrom, kUneasyAll, fear) * (1.0f - afraid);
    const float rest = (1.0f - winded) * (1.0f - hurt);
    const std::array<float, kBreathKinds> wanted{uneasy * rest, afraid * rest, hurt * (1.0f - winded), winded};
    for (std::size_t kind = 0; kind < kBreathKinds; ++kind) {
        m_breaths[kind] =
            Toward(m_breaths[kind], m_holding ? 0.0f : wanted[kind], m_holding ? kStops : kChange, seconds);
    }
    // The run's comes and goes by itself (ADR-0192).
    if (!m_holding) {
        m_breaths[static_cast<std::size_t>(BreathKind::Winded)] = winded;
    }
    signs.breaths = m_breaths;

    const float racing = std::max(glm::smoothstep(kHeartFrom, 1.0f, fear), hurt * 0.8f);
    m_heart = Toward(m_heart, racing, racing > m_heart ? kHeartUp : kHeartDown, seconds);
    const float every = 60.0f / glm::mix(kBeatsLeast, kBeatsMost, m_heart);
    m_beat += seconds;
    if (m_heart > kFelt) {
        signs.heart = m_heart;
        if (!m_after && m_beat >= kAfter) {
            m_after = true;
            signs.beatsAfter = true;
        }
        if (m_beat >= every) {
            m_beat = std::fmod(m_beat, every);
            m_after = false;
            signs.beats = true;
        }
    } else {
        // It is felt again from a whole beat.
        m_beat = every;
        m_after = true;
    }

    m_time = std::fmod(m_time + seconds, 1000.0f);
    m_trembles = Toward(m_trembles, glm::smoothstep(kTremblesFrom, 1.0f, fear), kHeartUp, seconds);
    // Two uneven shivers, around 8 a second, that come and go.
    const float swells = 0.6f + (0.4f * std::sin(m_time * 1.7f));
    signs.tremble = (kTrembles * m_trembles * swells) *
                    glm::vec2((0.6f * std::sin(m_time * 47.0f)) + (0.4f * std::sin(m_time * 31.0f)),
                              (0.6f * std::sin((m_time * 53.0f) + 1.0f)) + (0.4f * std::sin(m_time * 37.0f)));
    return signs;
}

} // namespace game
