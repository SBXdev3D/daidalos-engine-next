// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

// What the player says by herself of what happens (ADR-0236): one thing at a time, seldom, and never in danger.
namespace game {

enum class Remark : std::uint8_t { Slam, Hears, LastMagazine, Hurt, Locked, House, Silence };
inline constexpr std::size_t kRemarks = 7;

/// Its name, which its files and its texts have: slam, hears, last_magazine, hurt_low, locked, house, silence.
[[nodiscard]] std::string_view NameOf(Remark remark);

class Remarks {
public:
    /// Something to say of, in so many seconds. It is not kept long: said late, it would be of nothing. What was
    /// asked before it and not said yet is not.
    void Ask(Remark remark, float inSeconds = 0.0f);

    /// What she says now, if anything. While she cannot speak (hunted, dead, holding her breath), what was asked
    /// goes unsaid.
    [[nodiscard]] std::optional<Remark> Update(float seconds, bool canSpeak);

private:
    std::optional<Remark> m_asked;
    float m_in = 0.0f;
    float m_rest = 0.0f;
    std::array<float, kRemarks> m_rests{};
};

} // namespace game
