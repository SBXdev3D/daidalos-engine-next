// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/ui/Canvas.hpp>
#include <daidalos/ui/Context.hpp>

#include <game/Interface.hpp>
#include <game/Menus.hpp>

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace game {

/// A part of the credits (ADR-0166): its heading, a text key, and under it names, works and licences, which read
/// the same in every language.
struct CreditsSection {
    std::string title;
    std::vector<std::string> lines;
};

/// Who made what the games show and play: their author, and everyone whose work they are built from. Authors
/// whose licence asks for credit (CC BY) are named here, with their work.
struct Credits {
    std::vector<CreditsSection> sections;
};

/// Reads the credits' text: "[key]" on a line starts a part under that heading, every other line is a line of
/// the part; empty lines and those that start with '#' are left out. Lines before the first heading make a part
/// without one.
[[nodiscard]] Credits ParseCredits(std::string_view text);

/// The credits of the games: credits.txt under the asset root. Without the file, none, and a warning.
[[nodiscard]] Credits LoadCredits(const std::filesystem::path& assetRoot);

/// How high the credits are once laid out, in the canvas's units.
[[nodiscard]] float CreditsHeight(const Credits& credits);

/// How far up the credits have rolled after some seconds on screen, for a height and the height they are seen
/// through. Credits that fit do not move. Taller ones stand for a moment, roll up until the last line has left,
/// then come up again from under the view (a negative roll), for as long as the screen stays.
[[nodiscard]] float CreditsRoll(float height, float view, float seconds);

/// The credits screen, shown for some seconds. Returns Back when done.
[[nodiscard]] MenuChoice DrawCredits(daidalos::ui::Context& ui, daidalos::ui::Canvas& canvas,
                                     const InterfaceAssets& hud, const Credits& credits, float seconds);

} // namespace game
