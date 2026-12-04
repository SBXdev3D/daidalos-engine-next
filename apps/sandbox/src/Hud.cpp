// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Hud.hpp"

#include <daidalos/math/Axes.hpp>

#include <game/Menus.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>
#include <string_view>

using namespace daidalos;

namespace sandbox {

namespace {

// Canvas units, from the legacy CHudView, which was laid out for 1080 pixels.
constexpr float kIconSize = 48.0f;
constexpr float kMargin = 40.0f;
constexpr float kLabelSize = 40.0f;
constexpr float kMessageSize = 34.0f;
constexpr float kPromptSize = 28.0f;
constexpr float kCrosshairSize = 32.0f;
constexpr glm::vec4 kShadow{0.0f, 0.0f, 0.0f, 0.6f};

// Places of the icons in hud.png, in its pixels: square cells, each with its icon and drop shadow.
constexpr glm::vec2 kIconsSize{384.0f, 432.0f};
constexpr ui::Rect IconCell(float x, float y, float side) {
    return {glm::vec2(x, y) / kIconsSize, glm::vec2(side) / kIconsSize};
}
constexpr ui::Rect kAmmoIcon = IconCell(0.0f, 4.0f, 128.0f);
constexpr ui::Rect kArmorIcon = IconCell(0.0f, 143.0f, 128.0f);
constexpr ui::Rect kHealthIcon = IconCell(0.0f, 288.0f, 128.0f);
constexpr ui::Rect kFlashlightIcon = IconCell(177.0f, 31.0f, 192.0f);

/// The legacy colors of a percentage: red when low, yellow, green, and blue past 100.
glm::vec4 StateColor(int value) {
    if (value <= 20) {
        return {1.0f, 0.0f, 0.0f, 1.0f};
    }
    if (value <= 80) {
        return {1.0f, 1.0f, 0.5f, 1.0f};
    }
    if (value <= 100) {
        return {0.0f, 1.0f, 0.0f, 1.0f};
    }
    return {0.3f, 0.5f, 1.0f, 1.0f};
}

/// The text of what the action button would do (ADR-0180).
std::string_view PromptOf(UseKind kind) {
    switch (kind) {
    case UseKind::Open:
        return "prompt.open";
    case UseKind::Close:
        return "prompt.close";
    case UseKind::Take:
        return "prompt.take";
    case UseKind::Search:
        return "prompt.search";
    case UseKind::SwitchOn:
        return "prompt.switch_on";
    case UseKind::SwitchOff:
        return "prompt.switch_off";
    case UseKind::ItemBox:
        return "prompt.item_box";
    case UseKind::Typewriter:
        return "prompt.typewriter";
    case UseKind::Turn:
        return "prompt.turn";
    case UseKind::Examine:
        return "prompt.examine";
    case UseKind::Read:
        return "prompt.read";
    case UseKind::Lift:
        return "prompt.lift";
    case UseKind::Drop:
        return "prompt.drop";
    case UseKind::None:
        break;
    }
    return {};
}

ui::TextStyle Label(glm::vec4 color, ui::Align horizontal) {
    return {.size = kLabelSize,
            .color = color,
            .horizontal = horizontal,
            .vertical = ui::Align::Center,
            .shadowColor = kShadow};
}

} // namespace

core::Result<HudAssets> LoadHud(scene::AssetLibrary& assets) {
    HudAssets hud;
    DAI_TRY(game::LoadInterface(assets, "Factory/gear.png", hud));
    DAI_TRY_ASSIGN(hud.icons, assets.LoadTexture("Factory/hud.png"));
    DAI_TRY_ASSIGN(hud.crosshair, assets.LoadTexture("Factory/crosshair.png"));
    return hud;
}

void DrawHud(ui::Canvas& canvas, const HudAssets& hud, const Player& player, std::string_view actionButton) {
    const glm::vec2 size = canvas.Size();
    if (size.x <= 0.0f) {
        return;
    }

    // Red over everything for a moment after a wound, and for as long as the player is dead.
    if (player.hurtTime > 0.0f || player.dead) {
        const float strength = player.dead ? 0.35f : 0.45f * player.hurtTime / 0.35f;
        canvas.FillRect({{0.0f, 0.0f}, size}, {0.7f, 0.0f, 0.0f, strength});
    }

    const glm::vec2 center = size * 0.5f;
    // Where the last wound came from: an arc of red marks around the crosshair, toward it (ADR-0085).
    if (player.hurtMarker > 0.0f && player.hurtFromKnown && !player.dead) {
        const glm::vec3 toward = player.hurtFrom - player.feet;
        // Yaw 0 looks along -Z and grows to the left, as the player's does.
        const float angle = std::atan2(-toward.x, -toward.z) - player.yaw;
        const float alpha = std::min(player.hurtMarker, 1.0f) * 0.85f;
        const float radius = std::min(size.x, size.y) * 0.22f;
        for (int mark = -6; mark <= 6; ++mark) {
            const float at = angle + (static_cast<float>(mark) * 0.045f);
            const glm::vec2 point = center + (glm::vec2(-std::sin(at), -std::cos(at)) * radius);
            const float side = 16.0f - (std::abs(static_cast<float>(mark)) * 1.6f);
            canvas.FillRect({point - (side * 0.5f), glm::vec2(side)}, {0.9f, 0.05f, 0.0f, alpha});
        }
    }
    // A hit: four marks around the crosshair, red when it killed (ADR-0085).
    if (player.hitTime > 0.0f && !player.dead) {
        const glm::vec4 color =
            player.hitKilled ? glm::vec4(1.0f, 0.15f, 0.1f, 1.0f) : glm::vec4(1.0f, 1.0f, 1.0f, 0.9f);
        for (const glm::vec2 corner :
             {glm::vec2(-1.0f, -1.0f), glm::vec2(1.0f, -1.0f), glm::vec2(-1.0f, 1.0f), glm::vec2(1.0f, 1.0f)}) {
            for (int step = 0; step < 3; ++step) {
                const glm::vec2 point = center + (corner * (14.0f + (static_cast<float>(step) * 4.0f)));
                canvas.FillRect({point - 2.0f, glm::vec2(4.0f)}, color);
            }
        }
    }
    if (!player.dead && player.showCrosshair) {
        canvas.DrawImage(hud.crosshair, {center - (kCrosshairSize * 0.5f), glm::vec2(kCrosshairSize)},
                         {.color = {1.0f, 1.0f, 1.0f, 0.9f}});
    }

    // Each icon is followed by its value, in a row centered on the icon.
    const float bottomRow = size.y - kMargin - (kIconSize * 0.5f);
    const float upperRow = bottomRow - 62.0f;
    const auto icon = [&](const ui::Rect& source, float left, float row) {
        canvas.DrawImage(hud.icons, {{left, row - (kIconSize * 0.5f)}, glm::vec2(kIconSize)}, {.source = source});
    };
    icon(kHealthIcon, kMargin, upperRow);
    canvas.DrawText(*hud.boldFont, std::format("{}%", std::max(player.health, 0)), {kMargin + 140.0f, upperRow},
                    Label(StateColor(player.health), ui::Align::End));
    icon(kArmorIcon, kMargin, bottomRow);
    canvas.DrawText(*hud.boldFont, std::format("{}%", player.armor), {kMargin + 140.0f, bottomRow},
                    Label(StateColor(player.armor), ui::Align::End));

    const WeaponState& weapon = player.weapons[static_cast<std::size_t>(player.weapon)];
    const float ammoIcon = size.x - kMargin - kIconSize;
    icon(kAmmoIcon, ammoIcon, bottomRow);
    canvas.DrawText(*hud.boldFont, std::format("{} / {}", weapon.magazine, weapon.reserve),
                    {ammoIcon - 12.0f, bottomRow}, Label(glm::vec4(1.0f), ui::Align::End));
    if (player.reloading) {
        canvas.DrawText(*hud.font, T(hud, "hud.reloading"), {ammoIcon - 12.0f, upperRow},
                        Label({1.0f, 1.0f, 1.0f, 0.7f}, ui::Align::End));
    }

    if (player.hasFlashlight) {
        const float alpha = player.flashlightOn ? 1.0f : 0.4f;
        canvas.DrawImage(hud.icons, {{size.x - kMargin - kIconSize, 20.0f}, glm::vec2(kIconSize)},
                         {.source = kFlashlightIcon, .color = {1.0f, 1.0f, 1.0f, alpha}});
        // Its battery, red when low (ADR-0058).
        const float battery = std::clamp(player.torch.battery, 0.0f, 1.0f);
        const glm::vec2 bar{size.x - kMargin - kIconSize, 24.0f + kIconSize};
        canvas.FillRect({bar, {kIconSize, 4.0f}}, {0.0f, 0.0f, 0.0f, 0.5f * alpha});
        canvas.FillRect({bar, {kIconSize * battery, 4.0f}}, battery < kLowBattery
                                                                ? glm::vec4(1.0f, 0.2f, 0.1f, alpha)
                                                                : glm::vec4(1.0f, 1.0f, 1.0f, 0.8f * alpha));
    }
    if (player.hasRedCard) {
        canvas.DrawText(*hud.boldFont, T(hud, "hud.red_card"),
                        {size.x - kMargin - kIconSize - 16.0f, 20.0f + (kIconSize * 0.5f)},
                        {.size = 28.0f,
                         .color = {1.0f, 0.15f, 0.1f, 1.0f},
                         .horizontal = ui::Align::End,
                         .vertical = ui::Align::Center,
                         .shadowColor = kShadow});
    }

    // What the action button would do (ADR-0180), and on what, when it has a name.
    if (const std::string_view prompt = PromptOf(player.use.kind); !prompt.empty() && !player.dead) {
        std::string text(T(hud, prompt));
        if (!player.use.name.empty()) {
            text = Tf(hud, "prompt.named", text, T(hud, player.use.name));
        }
        if (!actionButton.empty()) {
            text = std::format("[{}]  {}", actionButton, text);
        }
        canvas.DrawText(*hud.font, text, {center.x, center.y + 96.0f},
                        {.size = kPromptSize,
                         .color = {1.0f, 1.0f, 1.0f, 0.9f},
                         .horizontal = ui::Align::Center,
                         .vertical = ui::Align::Center,
                         .shadowColor = kShadow});
    }

    // The last message fades out over its final second.
    if (player.messageTime > 0.0f && !player.message.empty()) {
        const float alpha = std::min(player.messageTime, 1.0f);
        canvas.DrawText(*hud.font, T(hud, player.message), {center.x, center.y - 120.0f},
                        {.size = kMessageSize,
                         .color = {1.0f, 0.85f, 0.4f, alpha},
                         .horizontal = ui::Align::Center,
                         .vertical = ui::Align::Center,
                         .shadowColor = {0.0f, 0.0f, 0.0f, 0.6f * alpha}});
    }
}

game::MenuChoice DrawDeathScreen(daidalos::ui::Context& ui, daidalos::ui::Canvas& canvas, const HudAssets& hud,
                                 const Player& player, const SaveSummary* lastSave) {
    game::DarkenScreen(canvas, 0.5f);
    game::DrawTitle(canvas, hud, T(hud, "menu.dead"), 330.0f, 130.0f, game::kTitleRed);
    game::DrawLine(canvas, hud, Tf(hud, "menu.killed", player.kills, player.zombieCount), 450.0f);
    if (lastSave != nullptr) {
        // A save to go on from (ADR-0167): where and when it was made, so that the player knows what comes back.
        const std::string room = "room." + lastSave->room;
        game::DrawLine(canvas, hud,
                       lastSave->room.empty() ? Tf(hud, "menu.last_save_when", lastSave->when)
                                              : Tf(hud, "menu.last_save", T(hud, room), lastSave->when),
                       500.0f);
        switch (game::MenuButtons(ui, canvas, 580.0f,
                                  std::array{T(hud, "menu.continue"), T(hud, "menu.start_over"), T(hud, "menu.quit")})
                    .value_or(3)) {
        case 0:
            return game::MenuChoice::Continue;
        case 1:
            return game::MenuChoice::StartOver;
        case 2:
            return game::MenuChoice::Quit;
        default:
            return game::MenuChoice::None;
        }
    }
    switch (
        game::MenuButtons(ui, canvas, 560.0f, std::array{T(hud, "menu.try_again"), T(hud, "menu.quit")}).value_or(2)) {
    case 0:
        return game::MenuChoice::Restart;
    case 1:
        return game::MenuChoice::Quit;
    default:
        return game::MenuChoice::None;
    }
}

game::MenuChoice DrawCompleteScreen(daidalos::ui::Context& ui, daidalos::ui::Canvas& canvas, const HudAssets& hud,
                                    const Player& player, float seconds, std::string_view difficulty) {
    game::DarkenScreen(canvas, 0.6f);
    // Out by the exit, or every zombie dead; then what it took (ADR-0084).
    const bool escaped = player.escaped && player.kills < player.zombieCount;
    game::DrawTitle(canvas, hud, T(hud, escaped ? "menu.escaped" : "menu.cleared"), 300.0f, 120.0f, glm::vec4(1.0f));
    const auto whole = static_cast<int>(std::max(seconds, 0.0f));
    game::DrawLine(canvas, hud, Tf(hud, "menu.summary_time", whole / 60, whole % 60), 420.0f);
    game::DrawLine(canvas, hud, Tf(hud, "menu.killed", player.kills, player.zombieCount), 470.0f);
    game::DrawLine(canvas, hud, Tf(hud, "menu.items", player.items, player.itemCount), 520.0f);
    if (!difficulty.empty()) {
        // What it was played on (ADR-0167).
        const std::string name = std::format("difficulty.{}", difficulty);
        game::DrawLine(canvas, hud, Tf(hud, "menu.summary_difficulty", T(hud, name)), 570.0f);
    }
    // Out, the credits are due (ADR-0166).
    switch (game::MenuButtons(ui, canvas, difficulty.empty() ? 620.0f : 660.0f,
                              std::array{T(hud, "menu.play_again"), T(hud, "menu.credits"), T(hud, "menu.quit")})
                .value_or(3)) {
    case 0:
        return game::MenuChoice::Restart;
    case 1:
        return game::MenuChoice::Credits;
    case 2:
        return game::MenuChoice::Quit;
    default:
        return game::MenuChoice::None;
    }
}

} // namespace sandbox
