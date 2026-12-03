// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/logging/Log.hpp>

#include <game/Credits.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <iterator>

namespace game {

using namespace daidalos;

namespace {

constexpr float kHeadingSize = 34.0f;
constexpr float kLineSize = 30.0f;
constexpr float kHeadingHeight = 52.0f;
constexpr float kLineHeight = 40.0f;
/// Between two parts.
constexpr float kPartGap = 44.0f;
/// The credits are seen between these heights, under the title and over the button, and fade at both edges.
constexpr float kViewTop = 250.0f;
constexpr float kViewBottom = 900.0f;
constexpr float kEdge = 50.0f;
/// Seconds they stand before they roll, and how fast they do, in units a second.
constexpr float kHold = 2.5f;
constexpr float kSpeed = 55.0f;

std::string_view Trimmed(std::string_view line) {
    constexpr std::string_view kBlank = " \t\r";
    const std::size_t first = line.find_first_not_of(kBlank);
    if (first == std::string_view::npos) {
        return {};
    }
    return line.substr(first, line.find_last_not_of(kBlank) - first + 1);
}

} // namespace

Credits ParseCredits(std::string_view text) {
    Credits credits;
    // A file saved with a byte order mark still starts with its first line.
    if (text.starts_with("\xEF\xBB\xBF")) {
        text.remove_prefix(3);
    }
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        const std::string_view line = Trimmed(text.substr(0, end));
        text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
        if (line.empty() || line.front() == '#') {
            continue;
        }
        if (line.size() > 2 && line.front() == '[' && line.back() == ']') {
            credits.sections.push_back({std::string(Trimmed(line.substr(1, line.size() - 2))), {}});
            continue;
        }
        if (credits.sections.empty()) {
            credits.sections.emplace_back();
        }
        credits.sections.back().lines.emplace_back(line);
    }
    return credits;
}

Credits LoadCredits(const std::filesystem::path& assetRoot) {
    const std::filesystem::path path = assetRoot / "credits.txt";
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        DAI_LOG_WARNING("game", "No credits at '{}'", path.generic_string());
        return {};
    }
    const std::string text{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
    return ParseCredits(text);
}

float CreditsHeight(const Credits& credits) {
    float height = 0.0f;
    for (const CreditsSection& section : credits.sections) {
        height += (section.title.empty() ? 0.0f : kHeadingHeight) +
                  (static_cast<float>(section.lines.size()) * kLineHeight) + kPartGap;
    }
    return std::max(height - kPartGap, 0.0f);
}

float CreditsRoll(float height, float view, float seconds) {
    if (height <= view) {
        return 0.0f;
    }
    const float rolled = std::max(seconds - kHold, 0.0f) * kSpeed;
    if (rolled <= height) {
        return rolled;
    }
    // Again and again: from under the view until the last line has left.
    return std::fmod(rolled - height, height + view) - view;
}

MenuChoice DrawCredits(ui::Context& ui, ui::Canvas& canvas, const InterfaceAssets& hud, const Credits& credits,
                       float seconds) {
    DarkenScreen(canvas, 0.86f);
    DrawTitle(canvas, hud, T(hud, "credits.title"), 150.0f, 90.0f, glm::vec4(1.0f));
    const float view = kViewBottom - kViewTop;
    const float height = CreditsHeight(credits);
    // Credits that fit stand in the middle of the view.
    float y = height <= view ? kViewTop + ((view - height) * 0.5f)
                             : kViewTop + kEdge - CreditsRoll(height + kEdge, view, seconds);
    const float middle = canvas.Size().x * 0.5f;
    const auto draw = [&](const ui::Font& font, std::string_view text, float size, glm::vec4 color, float lineHeight) {
        const float at = y + (lineHeight * 0.5f);
        // Seen through the view only, fading at its edges.
        const float seen = std::clamp(std::min(at - kViewTop, kViewBottom - at) / kEdge, 0.0f, 1.0f);
        if (seen > 0.0f) {
            color.a *= seen;
            canvas.DrawText(
                font, text, {middle, at},
                {.size = size, .color = color, .horizontal = ui::Align::Center, .vertical = ui::Align::Center});
        }
        y += lineHeight;
    };
    for (const CreditsSection& section : credits.sections) {
        if (!section.title.empty()) {
            draw(*hud.boldFont, T(hud, section.title), kHeadingSize, kTitleRed, kHeadingHeight);
        }
        for (const std::string& line : section.lines) {
            draw(*hud.font, line, kLineSize, {0.9f, 0.9f, 0.9f, 1.0f}, kLineHeight);
        }
        y += kPartGap;
    }
    return MenuButtons(ui, canvas, 950.0f, std::array{T(hud, "credits.back")}).has_value() ? MenuChoice::Back
                                                                                           : MenuChoice::None;
}

} // namespace game
