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
#include <glm/vec2.hpp>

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
    /// What a wound is shown with (ADR-0187): blood at the edges of the view, and a blot of it, laid past the edge
    /// on the side a blow came from.
    daidalos::rhi::TextureHandle hurtEdges;
    daidalos::rhi::TextureHandle hurtBlot;
};

[[nodiscard]] daidalos::core::Result<HudAssets> LoadHud(daidalos::scene::AssetLibrary& assets);

/// How the player's wounds show now (ADR-0187).
struct WoundView {
    /// How much of the blood at the edges of the view, from 0 to 1: a moment after a blow, more as health runs low,
    /// all of it in death.
    float edges = 0.0f;
    /// How much of the blot on the side the last blow came from, from 0 to 1, and that side: the way to it from the
    /// middle of the view, on the canvas (y down), of length 1.
    float blot = 0.0f;
    glm::vec2 toward{0.0f};
};
[[nodiscard]] WoundView WoundViewOf(const Player& player);

/// The legacy demo's layout: health and armor at the bottom left, ammo at the bottom right, the
/// flashlight icon at the top right and the crosshair in the middle, with the last message above it. Under the
/// crosshair, what the action button would do now (ADR-0180), after the button's name. Wounds show as blood at the
/// edges of the view (ADR-0187).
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
