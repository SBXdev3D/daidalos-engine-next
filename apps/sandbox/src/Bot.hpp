// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/app/Application.hpp>

#include <game/Controls.hpp>
#include <game/world/Walker.hpp>

#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "Factory.hpp"

namespace sandbox {

/// Plays a level with no one at the controls (ADR-0209): a game::Walker's moves made into the keys and the mouse's
/// counts a player's would be, given to the application as the window's own. It checks the way through the level, not
/// the fights: the dead near it fall, and nothing hurts it. What it takes and nothing asks for, it throws away.
class Bot {
public:
    Bot(const daidalos::core::CVarRegistry& cvars, std::span<const game::Control> controls)
        : m_cvars(&cvars), m_controls(controls) {}

    /// A frame's input. When the walk is over it says what it found, and quits.
    void Play(daidalos::app::Application& app, double delta, daidalos::platform::WindowId window,
              std::vector<daidalos::platform::Event>& events);

    [[nodiscard]] bool Over() const { return m_over; }

private:
    void Report();
    /// Holds a control, or lets it go.
    void Hold(std::string_view control, bool held, daidalos::platform::WindowId window,
              std::vector<daidalos::platform::Event>& events);
    void HoldNothing(daidalos::platform::WindowId window, std::vector<daidalos::platform::Event>& events);

    const daidalos::core::CVarRegistry* m_cvars;
    std::span<const game::Control> m_controls;
    game::Walker m_walker;
    std::vector<std::string_view> m_held;
    bool m_started = false;
    bool m_over = false;
    float m_paused = 0.0f;
};

} // namespace sandbox
