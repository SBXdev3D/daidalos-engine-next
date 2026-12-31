// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/Remarks.hpp>

#include <algorithm>

namespace game {

namespace {

// Seconds between two things she says, whatever they are.
constexpr float kBetween = 25.0f;

struct Kind {
    std::string_view name;
    // Seconds before she says one of this kind again.
    float again;
};

constexpr std::array<Kind, kRemarks> kKinds{{{"slam", 180.0f},
                                             {"hears", 150.0f},
                                             {"last_magazine", 90.0f},
                                             {"hurt_low", 120.0f},
                                             {"locked", 120.0f},
                                             {"house", 150.0f},
                                             {"silence", 400.0f}}};

} // namespace

std::string_view NameOf(Remark remark) {
    return kKinds[static_cast<std::size_t>(remark)].name;
}

void Remarks::Ask(Remark remark, float inSeconds) {
    if (m_rest > inSeconds || m_rests[static_cast<std::size_t>(remark)] > 0.0f) {
        return;
    }
    m_asked = remark;
    m_in = inSeconds;
}

std::optional<Remark> Remarks::Update(float seconds, bool canSpeak) {
    m_rest = std::max(m_rest - seconds, 0.0f);
    for (float& rest : m_rests) {
        rest = std::max(rest - seconds, 0.0f);
    }
    if (!canSpeak) {
        m_asked.reset();
    }
    if (!m_asked) {
        return std::nullopt;
    }
    m_in -= seconds;
    if (m_in > 0.0f) {
        return std::nullopt;
    }
    const Remark said = *m_asked;
    m_asked.reset();
    m_rest = kBetween;
    m_rests[static_cast<std::size_t>(said)] = kKinds[static_cast<std::size_t>(said)].again;
    return said;
}

} // namespace game
