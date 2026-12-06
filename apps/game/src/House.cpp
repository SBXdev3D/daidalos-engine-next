// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "game/House.hpp"

#include <glm/matrix.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

namespace game {

namespace {

// Fear rises this much a second towards what its causes say, and falls this much, or this much in a safe room.
constexpr float kFearRise = 0.6f;
constexpr float kFearFall = 0.03f;
constexpr float kShelteredFall = 0.25f;
// How much each cause can frighten alone: the dead at their nearest, the dark without a light, the last wounds.
constexpr float kDarkFear = 0.45f;
constexpr float kWoundFear = 0.6f;
// The flashlight takes this share of the dark's fear away.
constexpr float kFlashlightComfort = 0.5f;
// Below this share of tooAfraid, a peak is over and the next one rests the house again.
constexpr float kPeakOver = 0.6f;

float Toward(float value, float target, float up, float down) {
    return value < target ? std::min(value + up, target) : std::max(value - down, target);
}

} // namespace

std::string_view NameOf(HouseMood mood) {
    switch (mood) {
    case HouseMood::Dormant:
        return "dormant";
    case HouseMood::Watching:
        return "watching";
    case HouseMood::Awake:
        return "awake";
    case HouseMood::Hostile:
        return "hostile";
    }
    return "dormant";
}

float NextFear(float fear, const FearCauses& causes, float seconds) {
    if (causes.dead) {
        return 0.0f;
    }
    // Each cause adds to what the others leave, so that none alone reaches the whole of it but the dead.
    const float dark = std::clamp(causes.darkness, 0.0f, 1.0f) * (causes.flashlightOn ? kFlashlightComfort : 1.0f);
    const float calm = (1.0f - std::clamp(causes.threat, 0.0f, 1.0f)) * (1.0f - (kDarkFear * dark)) *
                       (1.0f - (kWoundFear * std::clamp(causes.wounds, 0.0f, 1.0f)));
    const float target = causes.sheltered ? 0.0f : 1.0f - calm;
    const float next =
        Toward(fear, target, kFearRise * seconds, (causes.sheltered ? kShelteredFall : kFearFall) * seconds);
    return std::clamp(next + std::max(causes.startle, 0.0f), 0.0f, 1.0f);
}

void HouseMind::Update(const HouseInput& input) {
    m_fear = input.fear;
    m_sheltered = input.sheltered;
    if (!input.woken) {
        m_mood = HouseMood::Dormant;
        return;
    }
    const float seconds = std::max(input.seconds, 0.0f);
    m_clock += seconds;
    m_rest = std::max(m_rest - seconds, 0.0f);
    // It waits outside the safe rooms, and wants her more the further she goes, the louder she is and the calmer.
    if (!input.sheltered) {
        const float calm = 1.0f - std::clamp(input.fear / m_tuning.tooAfraid, 0.0f, 1.0f);
        const float growth = m_tuning.growth + (m_tuning.growthByProgress * std::clamp(input.progress, 0.0f, 1.0f)) +
                             (m_tuning.growthByNoise * std::clamp(input.noise, 0.0f, 1.0f)) +
                             (m_tuning.growthByCalm * calm);
        m_menace = std::min(m_menace + (growth * seconds), 1.0f);
    }
    // Her fear at its height is a peak, as an event is: the house rests after it.
    if (input.fear > m_tuning.tooAfraid && !m_peaked) {
        m_peaked = true;
        m_rest = std::max(m_rest, m_tuning.peakRest);
    } else if (input.fear < m_tuning.tooAfraid * kPeakOver) {
        m_peaked = false;
    }
    HouseMood mood = HouseMood::Watching;
    if (m_menace >= m_tuning.hostile && input.progress >= m_tuning.hostileProgress) {
        mood = HouseMood::Hostile;
    } else if (m_menace >= m_tuning.awake && input.progress >= m_tuning.awakeProgress) {
        mood = HouseMood::Awake;
    } else if (m_menace < m_tuning.watching) {
        mood = HouseMood::Dormant;
    }
    m_mood = mood;
}

bool HouseMind::MayAct(HouseMood needs) const {
    return needs != HouseMood::Dormant && m_mood >= needs && m_rest <= 0.0f && !m_sheltered &&
           m_fear <= m_tuning.tooAfraid;
}

void HouseMind::Acted(float cost, bool peak) {
    m_menace = std::max(m_menace - std::max(cost, 0.0f), 0.0f);
    m_rest = std::max(m_rest, peak ? m_tuning.peakRest : m_tuning.rest);
}

void HouseMind::SetMenace(float menace) {
    m_menace = std::clamp(menace, 0.0f, 1.0f);
}

std::optional<std::size_t> ChooseEvent(std::span<const HouseEventChoice> events, HouseMood mood, float clock,
                                       float roll) {
    const auto ready = [&](const HouseEventChoice& event) {
        if (!event.possible || event.needs == HouseMood::Dormant || mood < event.needs || event.weight <= 0.0f) {
            return false;
        }
        if (event.last.has_value()) {
            return !event.once && clock - *event.last >= event.cooldown;
        }
        return true;
    };
    float total = 0.0f;
    for (const HouseEventChoice& event : events) {
        total += ready(event) ? event.weight : 0.0f;
    }
    if (total <= 0.0f) {
        return std::nullopt;
    }
    float left = std::clamp(roll, 0.0f, 1.0f) * total;
    std::optional<std::size_t> chosen;
    for (std::size_t index = 0; index < events.size(); ++index) {
        if (!ready(events[index])) {
            continue;
        }
        chosen = index;
        left -= events[index].weight;
        if (left < 0.0f) {
            break;
        }
    }
    return chosen;
}

bool InView(const glm::mat4& camera, float verticalFov, float aspect, const glm::vec3& point, float radius,
            float margin) {
    // In the camera's space, it looks down -Z: depth is -z.
    const glm::vec3 seen = glm::vec3(glm::inverse(camera) * glm::vec4(point, 1.0f));
    const float depth = -seen.z;
    if (depth < -radius) {
        return false;
    }
    const float up = std::min((verticalFov * 0.5f) + margin, 1.5f);
    const float across = std::min(std::atan(std::tan(verticalFov * 0.5f) * aspect) + margin, 1.5f);
    // Inside every side's plane, by its distance out of it, the sphere's radius allowed.
    const auto inside = [&](float offset, float half) {
        return (std::abs(offset) * std::cos(half)) - (depth * std::sin(half)) <= radius;
    };
    return inside(seen.x, across) && inside(seen.y, up);
}

} // namespace game
