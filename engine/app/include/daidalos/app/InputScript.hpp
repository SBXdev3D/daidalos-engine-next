// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/input/ActionMap.hpp>
#include <daidalos/platform/Event.hpp>

#include <glm/vec2.hpp>

#include <cstddef>
#include <optional>
#include <string_view>
#include <vector>

namespace daidalos::app {

/// The event of a control going down or up in a window, or nothing for a gamepad's button: what plays instead of a
/// person plays no gamepad.
[[nodiscard]] std::optional<platform::Event> EventOf(const input::ActionMap::Button& button, bool down,
                                                     platform::WindowId window = {});

/// Input played from a text instead of a player's hands (input.script, ADR-0177): what a recording or a test of a
/// game's controls needs, where nobody is at the keyboard. Its events are made inside the program, and go the way
/// the window's own do: nothing is sent to the system, and no other program sees them.
///
/// A line is a time in seconds on the script's clock, and what happens then. The clock runs while a scene plays:
/// not while it is paused, in a cutscene, or held by the game behind its loading screen.
///
///     1.0 down W                the control is held from then on
///     3.0 up W                  and let go
///     3.5 tap Space             pressed, and let go a tenth of a second later
///     4.0 look 600 -80 0.5      the mouse moves 600 counts to the right and 80 up, spread over half a second
///     # a comment
///
/// Controls are keys and mouse buttons, by their names in config files (input::ParseButton). The lines need not
/// be in order.
class InputScript {
public:
    [[nodiscard]] static core::Result<InputScript> Parse(std::string_view text);

    /// Moves the script's clock on by delta seconds, and adds what happens in that time to events, in order. The
    /// events are the window's.
    void Advance(double delta, platform::WindowId window, std::vector<platform::Event>& events);

    /// Nothing is left to play.
    [[nodiscard]] bool Done() const;
    /// Seconds from its start to its last event.
    [[nodiscard]] double Length() const { return m_length; }

private:
    struct Press {
        double time = 0.0;
        platform::Event event;
    };
    struct Look {
        double start = 0.0;
        double end = 0.0;
        glm::vec2 counts{0.0f};
    };

    std::vector<Press> m_presses;
    std::vector<Look> m_looks;
    std::size_t m_nextPress = 0;
    bool m_started = false;
    double m_time = 0.0;
    double m_length = 0.0;
};

} // namespace daidalos::app
