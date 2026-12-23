// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/world/Files.hpp>

#include <algorithm>
#include <utility>

namespace game {

std::vector<std::string> WrapText(std::string_view text, float width,
                                  const std::function<float(std::string_view)>& measure) {
    std::vector<std::string> lines;
    while (true) {
        const std::size_t feed = text.find('\n');
        std::string_view paragraph = text.substr(0, feed);
        std::string line;
        while (!paragraph.empty()) {
            const std::size_t space = paragraph.find(' ');
            const std::string_view word = paragraph.substr(0, space);
            paragraph = space == std::string_view::npos ? std::string_view{} : paragraph.substr(space + 1);
            if (word.empty()) {
                continue;
            }
            if (line.empty()) {
                line = word;
                continue;
            }
            std::string longer = line;
            longer += ' ';
            longer += word;
            if (measure(longer) <= width) {
                line = std::move(longer);
            } else {
                lines.push_back(std::move(line));
                line = word;
            }
        }
        // An empty paragraph is an empty line.
        lines.push_back(std::move(line));
        if (feed == std::string_view::npos) {
            break;
        }
        text.remove_prefix(feed + 1);
    }
    return lines;
}

std::size_t PageCount(std::size_t lines, std::size_t perPage) {
    return perPage == 0 ? 1 : std::max<std::size_t>((lines + perPage - 1) / perPage, 1);
}

bool AddFile(std::vector<std::string>& files, std::string_view id) {
    if (id.empty() || std::ranges::find(files, id) != files.end()) {
        return false;
    }
    files.emplace_back(id);
    return true;
}

std::string FileTitleKey(std::string_view id) {
    std::string key = "file.";
    key += id;
    key += ".title";
    return key;
}

std::string FileBodyKey(std::string_view id) {
    std::string key = "file.";
    key += id;
    key += ".body";
    return key;
}

} // namespace game
