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
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <optional>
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
    /// The marks a game without the HUD shows at what the action button would be used on (ADR-0193), side by side
    /// in square cells in the order of PromptMark: none when the game shows the button's text.
    daidalos::rhi::TextureHandle marks;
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

/// The mark of what the action button would do (ADR-0193): a hand for what is done with one, an eye for what is
/// looked at or read; none for putting down what is held, which the hands already show.
enum class PromptMark : std::uint8_t { None, Hand, Eye };
[[nodiscard]] PromptMark MarkOf(UseKind kind);

/// Where a point of the world shows on a canvas of a size, in its units (y down), seen by a camera placed by a world
/// matrix that looks down its -Z with a vertical field of view in radians; none for a point behind it.
[[nodiscard]] std::optional<glm::vec2> ToCanvas(const glm::mat4& camera, float verticalFov, glm::vec2 canvas,
                                                const glm::vec3& point);

/// What the HUD shows besides the wounds and the messages.
struct HudStyle {
    /// The factory's screen: health, armor, ammo, the flashlight and its battery, and the action button's text. A
    /// game without it (ADR-0193) shows its state in the world and the player's voice, a wound as a darkening at the
    /// edges rather than blood, and a mark at what the action button would be used on.
    bool screen = true;
    /// Where that thing shows on the canvas, without the screen, when it is in front of the eyes.
    std::optional<glm::vec2> markAt;
    /// The size the player chose for subtitles, which the words of a game without the screen follow (ADR-0238).
    float textSize = 1.0f;
};

/// How much of a message shows, from 0 to 1: it comes in over a moment, and goes over its last second.
[[nodiscard]] float MessageAlpha(const Player& player);

/// The legacy demo's layout: health and armor at the bottom left, ammo at the bottom right, the
/// flashlight icon at the top right and the crosshair in the middle, with the last message above it. Under the
/// crosshair, what the action button would do now (ADR-0180), after the button's name. Wounds show as blood at the
/// edges of the view (ADR-0187). Without the screen (ADR-0193), only the wounds, the mark, and the message, low in the
/// view as a film's subtitles are (ADR-0238); and two arrows for who is held and does nothing.
void DrawHud(daidalos::ui::Canvas& canvas, const HudAssets& hud, const Player& player,
             std::string_view actionButton = {}, const HudStyle& style = {});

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
