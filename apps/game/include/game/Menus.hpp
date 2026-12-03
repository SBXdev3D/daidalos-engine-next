// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/app/Application.hpp>
#include <daidalos/ui/Canvas.hpp>
#include <daidalos/ui/Context.hpp>

#include <game/Controls.hpp>
#include <game/Interface.hpp>
#include <glm/vec4.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace game {

/// The screens drawn over the game. None is playing. Dead and Complete are the game's own (Rules::DrawEnd).
enum class Screen : std::uint8_t {
    None,
    Main,
    Pause,
    Options,
    Calibration,
    Dead,
    Complete,
    Photo,
    Game,
    Credits,
    Difficulty
};

/// The pages of the options screen, as tabs.
enum class OptionsPage : std::uint8_t { Video, Sound, Controls, Accessibility };

/// The options screen, from frame to frame.
struct OptionsState {
    OptionsPage page = OptionsPage::Video;
    /// The control waiting for the button to bind (ADR-0076), by its place in the game's controls, and its
    /// device.
    std::optional<std::size_t> capturing;
    daidalos::input::Device device = daidalos::input::Device::KeyboardMouse;
    /// A binding changed this frame: the game makes its actions again.
    bool rebound = false;
};

/// What the player picked on a screen this frame. Play starts a new game; Continue goes on from the last save
/// (ADR-0167); Restart builds the level again as it was last started, and StartOver from its beginning.
enum class MenuChoice : std::uint8_t {
    None,
    Play,
    Resume,
    Restart,
    Options,
    Calibrate,
    Back,
    Quit,
    Credits,
    Continue,
    StartOver
};

/// The red of the loading gear, brighter for text: the main menu's title.
inline constexpr glm::vec4 kTitleRed{0.85f, 0.12f, 0.1f, 1.0f};

/// The pieces of the menus, for the games' own screens: the scene darkened, a title and a line of text across
/// the screen at a height, and a column of buttons from a top, which returns the one used.
void DarkenScreen(daidalos::ui::Canvas& canvas, float alpha);
void DrawTitle(daidalos::ui::Canvas& canvas, const InterfaceAssets& hud, std::string_view text, float y, float size,
               const glm::vec4& color);
void DrawLine(daidalos::ui::Canvas& canvas, const InterfaceAssets& hud, std::string_view text, float y);
[[nodiscard]] std::optional<std::size_t> MenuButtons(daidalos::ui::Context& ui, const daidalos::ui::Canvas& canvas,
                                                     float top, std::span<const std::string_view> labels);

/// The look of the game's buttons, sliders and choices.
[[nodiscard]] daidalos::ui::WidgetStyle MenuStyle(const InterfaceAssets& hud);

/// The title is the text key menu.title, under it menu.tagline. notice, if not empty, is a line under the
/// buttons: that the last run crashed, and where its report is. With a save to go on from, the first button
/// continues it (ADR-0167).
[[nodiscard]] MenuChoice DrawMainMenu(daidalos::ui::Context& ui, daidalos::ui::Canvas& canvas,
                                      const InterfaceAssets& hud, std::string_view notice = {},
                                      bool canContinue = false);

/// The difficulties of a new game (ADR-0167): a button each, named by the text key difficulty.<name>, and under
/// them a line each on what it changes, difficulty.<name>.about. Returns the one picked, by its place; Back by
/// the size of the list; nothing otherwise.
[[nodiscard]] std::optional<std::size_t> DrawDifficultyMenu(daidalos::ui::Context& ui, daidalos::ui::Canvas& canvas,
                                                            const InterfaceAssets& hud,
                                                            std::span<const std::string_view> difficulties);

[[nodiscard]] MenuChoice DrawPauseMenu(daidalos::ui::Context& ui, daidalos::ui::Canvas& canvas,
                                       const InterfaceAssets& hud);

/// The engine's settings that a player changes, applied at once with Application::ChangeSetting, and the game's
/// controls. Returns Back when done; the caller saves them then.
[[nodiscard]] MenuChoice DrawOptions(daidalos::ui::Context& ui, daidalos::ui::Canvas& canvas,
                                     const InterfaceAssets& hud, daidalos::app::Application& app,
                                     std::span<const Control> controls, OptionsState& state, bool& changed);

/// The brightness calibration (ADR-0048): a symbol a little brighter than black, as the display transform
/// shows a dark surface at the chosen brightness, and the Brightness slider. Shown at the first start.
/// Returns Back when done.
[[nodiscard]] MenuChoice DrawCalibration(daidalos::ui::Context& ui, daidalos::ui::Canvas& canvas,
                                         const InterfaceAssets& hud, daidalos::app::Application& app, bool& changed);

} // namespace game
