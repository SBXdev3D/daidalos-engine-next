// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/scene/Scene.hpp>
#include <daidalos/ui/Canvas.hpp>
#include <daidalos/ui/Context.hpp>

#include <optional>

#include "Hud.hpp"

namespace sandbox {

/// The map's screen (ADR-0151), drawn while the game stops: a floor's rooms seen from above, north up. A room the
/// player has been in is red while it still holds items and blue once emptied; one they have not, grey if they found
/// the floor's map, else not shown. Doors show as marks, a locked one with its key's initial, and the player as an
/// arrow on their floor. Buttons go up and down the floors.
class MapScreen {
public:
    /// Opens on the floor the player is on.
    void Open(daidalos::scene::Scene& scene);
    /// True when the player closed it.
    [[nodiscard]] bool Draw(daidalos::ui::Context& ui, daidalos::ui::Canvas& canvas, const HudAssets& hud,
                            daidalos::scene::Scene& scene);

private:
    std::optional<int> m_floor;
};

} // namespace sandbox
