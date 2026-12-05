// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/Interface.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <vector>

using namespace daidalos;

namespace game {

namespace {

constexpr glm::vec4 kShadow{0.0f, 0.0f, 0.0f, 0.6f};

} // namespace

core::Result<void> LoadInterface(scene::AssetLibrary& assets, std::string_view gear, InterfaceAssets& loaded) {
    DAI_TRY_ASSIGN(loaded.font, assets.LoadFont("Fonts/Rajdhani-Medium.ttf"));
    DAI_TRY_ASSIGN(loaded.boldFont, assets.LoadFont("Fonts/Rajdhani-Bold.ttf"));
    DAI_TRY_ASSIGN(loaded.gear, assets.LoadTexture(gear));
    return {};
}

scene::TextTable LoadText(const std::filesystem::path& assetRoot, std::string_view language,
                          std::string_view gameDirectory) {
    scene::TextTable table = scene::TextTable::Load(assetRoot, language);
    if (!gameDirectory.empty()) {
        table.Overlay(scene::TextTable::Load(assetRoot / std::filesystem::path(gameDirectory), language));
    }
    return table;
}

void DrawCaptions(ui::Canvas& canvas, const InterfaceAssets& hud, std::span<const scene::Caption> captions,
                  const glm::vec3& eye, const glm::quat& rotation, const CaptionSettings& settings) {
    const glm::vec2 size = canvas.Size();
    const float textSize = 34.0f * std::clamp(settings.size, 0.5f, 2.5f);
    const float lineHeight = textSize * 1.3f;
    std::vector<std::string> lines;
    for (const scene::Caption& caption : captions) {
        if (caption.IsSound()) {
            if (!settings.sounds) {
                continue;
            }
            std::string_view side;
            if (caption.position.has_value()) {
                const glm::vec3 toward = *caption.position - eye;
                const float distance = glm::length(toward);
                if (caption.reach > 0.0f && distance > caption.reach) {
                    continue;
                }
                // Left or right of where the eye looks; behind counts as the nearer side.
                if (distance > 0.5f) {
                    const glm::vec3 local = glm::inverse(rotation) * (toward / distance);
                    side = local.x < -0.35f ? "< " : (local.x > 0.35f ? " >" : "");
                }
            }
            const std::string text = std::format("[{}]", T(hud, caption.text));
            lines.push_back(side == "< " ? std::string(side) + text : text + std::string(side));
        } else if (settings.subtitles) {
            lines.push_back(std::format("{}: {}", T(hud, caption.speaker), T(hud, caption.text)));
        }
    }
    if (lines.empty()) {
        return;
    }
    float y = size.y - 150.0f - (static_cast<float>(lines.size()) * lineHeight);
    const float alpha = 1.0f;
    for (const std::string& line : lines) {
        const float width = std::min(static_cast<float>(line.size()) * textSize * 0.42f + 40.0f, size.x - 80.0f);
        canvas.FillRect({{(size.x - width) * 0.5f, y - (lineHeight * 0.5f)}, {width, lineHeight}},
                        {0.0f, 0.0f, 0.0f, 0.6f * alpha});
        canvas.DrawText(*hud.font, line, {size.x * 0.5f, y},
                        {.size = textSize,
                         .color = {1.0f, 1.0f, 1.0f, alpha},
                         .horizontal = ui::Align::Center,
                         .vertical = ui::Align::Center,
                         .shadowColor = kShadow});
        y += lineHeight;
    }
}

void DrawLoading(ui::Canvas& canvas, const InterfaceAssets& hud, bool coverScreen, float seconds) {
    const glm::vec2 size = canvas.Size();
    canvas.FillRect({{0.0f, 0.0f}, size}, {0.0f, 0.0f, 0.0f, coverScreen ? 1.0f : 0.6f});
    canvas.DrawText(*hud.boldFont, T(hud, "menu.loading"), size * 0.5f,
                    {.size = 80.0f,
                     .color = glm::vec4(1.0f),
                     .horizontal = ui::Align::Center,
                     .vertical = ui::Align::Center,
                     .shadowColor = kShadow});
    // As in the legacy CLoadingView: 256 units in the corner, a quarter turn per second.
    constexpr float kGearSize = 256.0f;
    constexpr float kTurnsPerSecond = 0.25f;
    canvas.DrawImage(hud.gear, {size - kGearSize, glm::vec2(kGearSize)},
                     {.rotation = glm::two_pi<float>() * kTurnsPerSecond * seconds});
}

ui::Rect CoverSource(rhi::Extent size, glm::vec2 screen) {
    if (size.width == 0 || size.height == 0 || screen.x <= 0.0f || screen.y <= 0.0f) {
        return {};
    }
    const float pictureShape = static_cast<float>(size.width) / static_cast<float>(size.height);
    const float screenShape = screen.x / screen.y;
    if (screenShape > pictureShape) {
        // A wider screen: the top and the bottom go.
        const float kept = pictureShape / screenShape;
        return {{0.0f, (1.0f - kept) * 0.5f}, {1.0f, kept}};
    }
    const float kept = screenShape / pictureShape;
    return {{(1.0f - kept) * 0.5f, 0.0f}, {kept, 1.0f}};
}

void DrawPicture(ui::Canvas& canvas, rhi::TextureHandle picture, rhi::Extent size) {
    const glm::vec2 screen = canvas.Size();
    const ui::Rect source = CoverSource(size, screen);
    if (source.size.x <= 0.0f || source.size.y <= 0.0f) {
        return;
    }
    canvas.DrawImage(picture, {{0.0f, 0.0f}, screen}, {.source = source});
}

} // namespace game
