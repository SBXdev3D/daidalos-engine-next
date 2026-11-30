// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/scene/AssetLibrary.hpp>
#include <daidalos/scene/Text.hpp>
#include <daidalos/ui/Canvas.hpp>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <filesystem>
#include <format>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace game {

/// What every game's interface draws with (ADR-0140), which outlives the scenes: the fonts, the gear of the
/// loading screen and the brightness calibration, and the text in the player's language. A game's own HUD adds
/// its icons to it.
struct InterfaceAssets {
    const daidalos::ui::Font* font = nullptr;
    const daidalos::ui::Font* boldFont = nullptr;
    /// Turns while a level loads, and is the calibration's symbol.
    daidalos::rhi::TextureHandle gear;
    /// What the interface says, in the player's language (ADR-0075); owned by the shell.
    const daidalos::scene::TextTable* text = nullptr;
    /// The languages there is text for: their codes and their names in themselves.
    std::vector<std::pair<std::string, std::string>> languages;
};

/// Loads the fonts and the gear, a texture under the asset root.
[[nodiscard]] daidalos::core::Result<void> LoadInterface(daidalos::scene::AssetLibrary& assets, std::string_view gear,
                                                         InterfaceAssets& loaded);

/// The text of a language: the engine's Text/<language>.json under the asset root (English beneath it), then,
/// when gameDirectory is not empty, the game's own <gameDirectory>/Text/<language>.json over it. The manor
/// names its own title there, and the factory has none.
[[nodiscard]] daidalos::scene::TextTable LoadText(const std::filesystem::path& assetRoot, std::string_view language,
                                                  std::string_view gameDirectory);

/// The text of a key in the player's language.
[[nodiscard]] inline std::string_view T(const InterfaceAssets& hud, std::string_view key) {
    return hud.text != nullptr ? hud.text->Get(key) : key;
}

/// A text with values put in its {} places; a translation whose places do not fit shows its key.
template <typename... Args>
[[nodiscard]] std::string Tf(const InterfaceAssets& hud, std::string_view key, const Args&... args) {
    try {
        return std::vformat(T(hud, key), std::make_format_args(args...));
    } catch (const std::format_error&) {
        return std::string(key);
    }
}

/// How the player wants subtitles and captions (ADR-0075).
struct CaptionSettings {
    bool subtitles = true;
    bool sounds = false;
    /// Of the text, 1 by default.
    float size = 1.0f;
};

/// Subtitles and sound captions at the bottom of the screen, on a dark band. A sound's caption shows only
/// within its reach of the eye, with the side it comes from.
void DrawCaptions(daidalos::ui::Canvas& canvas, const InterfaceAssets& hud,
                  std::span<const daidalos::scene::Caption> captions, const glm::vec3& eye, const glm::quat& rotation,
                  const CaptionSettings& settings);

/// The legacy loading screen: "LOADING..." in the middle of a black screen, and a gear turning in the
/// bottom-right corner; over the current level, darkened, when there is one. seconds is how long it has
/// been loading, which turns the gear. There is no progress bar: a level is one file, loaded at once.
void DrawLoading(daidalos::ui::Canvas& canvas, const InterfaceAssets& hud, bool coverScreen, float seconds);

} // namespace game
