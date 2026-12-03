// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace sandbox {

/// Breaks a text into lines no wider than a width (ADR-0166): at its spaces, and at each line feed, which ends a
/// paragraph: two in a row leave an empty line between two. A word wider than the width stays whole, on a line of
/// its own. measure gives the width of a piece of the text.
[[nodiscard]] std::vector<std::string> WrapText(std::string_view text, float width,
                                                const std::function<float(std::string_view)>& measure);

/// How many pages some lines make, at so many lines a page: at least one.
[[nodiscard]] std::size_t PageCount(std::size_t lines, std::size_t perPage);

/// Adds a file to those the player has read, once, the newest last. True when it was not among them.
bool AddFile(std::vector<std::string>& files, std::string_view id);

/// The text keys of a file: its title, and what it says.
[[nodiscard]] std::string FileTitleKey(std::string_view id);
[[nodiscard]] std::string FileBodyKey(std::string_view id);

} // namespace sandbox
