// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/scene/AssetLibrary.hpp>
#include <daidalos/ui/Canvas.hpp>
#include <daidalos/ui/Context.hpp>

#include <game/Interface.hpp>
#include <game/Menus.hpp>

#include <string_view>

#include "Factory.hpp"

namespace sandbox {

using game::CaptionSettings;
using game::DrawCaptions;
using game::DrawLoading;
using game::T;
using game::Tf;

/// What the factory's heads-up display draws with: the shared interface (ADR-0140), and its own icons.
struct HudAssets : game::InterfaceAssets {
    /// hud.png: health, armor, ammo and flashlight icons.
    daidalos::rhi::TextureHandle icons;
    daidalos::rhi::TextureHandle crosshair;
};

[[nodiscard]] daidalos::core::Result<HudAssets> LoadHud(daidalos::scene::AssetLibrary& assets);

/// The legacy demo's layout: health and armor at the bottom left, ammo at the bottom right, the
/// flashlight icon at the top right and the crosshair in the middle, with the last message above it. Under the
/// crosshair, what the action button would do now (ADR-0180), after the button's name.
void DrawHud(daidalos::ui::Canvas& canvas, const HudAssets& hud, const Player& player,
             std::string_view actionButton = {});

/// Kills out of the level's zombies. With a last save (ADR-0167), where and when it was made, and the choice to go
/// on from it or to start over; without one, to try again.
[[nodiscard]] game::MenuChoice DrawDeathScreen(daidalos::ui::Context& ui, daidalos::ui::Canvas& canvas,
                                               const HudAssets& hud, const Player& player,
                                               const SaveSummary* lastSave = nullptr);

/// Every zombie is dead, or the player escaped: how long it took, in seconds of play, and on which difficulty, if
/// the game has them.
[[nodiscard]] game::MenuChoice DrawCompleteScreen(daidalos::ui::Context& ui, daidalos::ui::Canvas& canvas,
                                                  const HudAssets& hud, const Player& player, float seconds,
                                                  std::string_view difficulty = {});

} // namespace sandbox
