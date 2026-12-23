// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/scene/Scene.hpp>
#include <daidalos/ui/Canvas.hpp>
#include <daidalos/ui/Context.hpp>

#include <game/Interface.hpp>

#include <cstddef>
#include <string>
#include <string_view>

#include "Carrier.hpp"

namespace game {

/// The files' screen (ADR-0166), drawn while the game stops: the notes and letters the player has read, by their
/// titles in a column, and the one open on a sheet of paper beside it, its text broken to the sheet's width and
/// turned page by page when it is longer than the sheet.
class FilesScreen {
public:
    /// Opens on a file, or on the last one read.
    void Open(std::string_view file = {});
    /// True when the player closed it.
    [[nodiscard]] bool Draw(daidalos::ui::Context& ui, daidalos::ui::Canvas& canvas, const InterfaceAssets& hud,
                            const Carrier& carrier);

private:
    std::string m_file;
    std::size_t m_page = 0;
};

} // namespace game
