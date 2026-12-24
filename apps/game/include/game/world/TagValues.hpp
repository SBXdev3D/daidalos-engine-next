// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/scene/Components.hpp>

#include <glm/vec3.hpp>

#include <charconv>
#include <string>
#include <string_view>
#include <vector>

namespace game {

/// A tag's value as a number, or the fallback without it.
template <class T>
[[nodiscard]] T Number(const daidalos::scene::Tags& tags, std::string_view key, T fallback) {
    const std::string_view text = tags.Value(key);
    T value = fallback;
    if (!text.empty()) {
        std::from_chars(text.data(), text.data() + text.size(), value);
    }
    return value;
}

/// A text's words, between its spaces.
[[nodiscard]] inline std::vector<std::string> Words(std::string_view text) {
    std::vector<std::string> words;
    while (!text.empty()) {
        const std::size_t end = text.find(' ');
        if (end != 0) {
            words.emplace_back(text.substr(0, end));
        }
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    }
    return words;
}

/// A tag's value "x,y,z".
[[nodiscard]] inline glm::vec3 Vector(const daidalos::scene::Tags& tags, std::string_view key) {
    glm::vec3 value{0.0f};
    const std::string_view text = tags.Value(key);
    const char* cursor = text.data();
    const char* const end = cursor + text.size();
    for (int axis = 0; axis < 3 && cursor < end; ++axis) {
        cursor = std::from_chars(cursor, end, value[axis]).ptr + 1; // Past the comma.
    }
    return value;
}

} // namespace game
