// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Hud.hpp"

#include <daidalos/math/Axes.hpp>

#include <game/Menus.hpp>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/matrix.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <string>
#include <string_view>

#include "Balance.hpp"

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
// Without the screen, the words are a film's (ADR-0238): off-white, low in the middle, under the subtitles.
constexpr float kFilmSize = 32.0f;
constexpr float kFilmFromBottom = 104.0f;
constexpr float kFilmSides = 160.0f;
constexpr glm::vec3 kFilmColor{0.93f, 0.92f, 0.88f};
constexpr float kComesIn = 0.35f;
// The arrows of who is held: apart from the middle, their size, how far the one to push to leans, and how often.
constexpr float kArrowsApart = 78.0f;
constexpr float kArrowSize = 92.0f;
constexpr float kArrowLeans = 24.0f;
constexpr float kArrowsBeat = 2.2f;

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
    case UseKind::PutFuse:
        return "prompt.put_fuse";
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
    case UseKind::CallLift:
        return "prompt.call_lift";
    case UseKind::RideLift:
        return "prompt.ride_lift";
    case UseKind::Lift:
        return "prompt.lift";
    case UseKind::Drop:
        return "prompt.drop";
    case UseKind::Push:
        return "prompt.push";
    case UseKind::Climb:
        return "prompt.climb";
    case UseKind::None:
        break;
    }
    return {};
}

// A wound (ADR-0187): the blood at the edges a blow brings, and what stays of it while the side it came from shows.
constexpr float kBlowEdges = 0.8f;
constexpr float kLingerEdges = 0.4f;
// Below this health the edges stay red, up to this much of them at the last point.
constexpr int kLowHealth = kDangerHealth;
constexpr float kLowHealthEdges = 0.6f;
// How dark the view is in death, besides the blood.
constexpr float kDeathShade = 0.3f;
// The blot is this many heights of the view across, its heart this share of it past the edge.
constexpr float kBlotSize = 1.3f;
constexpr float kBlotOut = 0.22f;

// Without the screen (ADR-0193): a wound darkens the edges, in this color, rather than bloodying them. The mark is
// this many canvas units across, at this much of its color.
constexpr glm::vec4 kWoundShade{0.04f, 0.0f, 0.0f, 0.9f};
constexpr float kMarkSize = 46.0f;
constexpr float kMarkAlpha = 0.8f;

float Smooth(float x) {
    x = std::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - (2.0f * x));
}

ui::TextStyle Label(glm::vec4 color, ui::Align horizontal) {
    return {.size = kLabelSize,
            .color = color,
            .horizontal = horizontal,
            .vertical = ui::Align::Center,
            .shadowColor = kShadow};
}

/// The last message, above the middle of the view. It fades out over its final second.
void DrawMessage(ui::Canvas& canvas, const HudAssets& hud, const Player& player) {
    if (player.messageTime <= 0.0f || player.message.empty()) {
        return;
    }
    const float alpha = std::min(player.messageTime, 1.0f);
    const glm::vec2 center = canvas.Size() * 0.5f;
    canvas.DrawText(*hud.font, T(hud, player.message), {center.x, center.y - 120.0f},
                    {.size = kMessageSize,
                     .color = {1.0f, 0.85f, 0.4f, alpha},
                     .horizontal = ui::Align::Center,
                     .vertical = ui::Align::Center,
                     .shadowColor = {0.0f, 0.0f, 0.0f, 0.6f * alpha}});
}

/// Text over a shadow with no edge: dark copies of it around it, faint, which add up behind it.
void DrawSoftText(ui::Canvas& canvas, const ui::Font& font, std::string_view text, glm::vec2 at, float size,
                  float alpha) {
    ui::TextStyle style{.size = size, .horizontal = ui::Align::Center, .vertical = ui::Align::Center};
    style.color = {0.0f, 0.0f, 0.0f, 0.16f * alpha};
    constexpr int kAround = 8;
    for (const float out : {0.05f, 0.11f}) {
        for (int copy = 0; copy < kAround; ++copy) {
            const float angle = glm::two_pi<float>() * static_cast<float>(copy) / static_cast<float>(kAround);
            canvas.DrawText(font, text, at + (glm::vec2(std::cos(angle), std::sin(angle)) * size * out), style);
        }
    }
    style.color = glm::vec4(kFilmColor, alpha);
    canvas.DrawText(font, text, at, style);
}

/// The last message as a film says it (ADR-0238), and how to shake off what holds her when she does nothing.
void DrawFilmWords(ui::Canvas& canvas, const HudAssets& hud, const Player& player, float textSize) {
    const glm::vec2 size = canvas.Size();
    const glm::vec2 at{size.x * 0.5f, size.y - kFilmFromBottom};
    if (const float alpha = MessageAlpha(player); alpha > 0.0f) {
        const std::string_view text = T(hud, player.message);
        const float wanted = kFilmSize * std::clamp(textSize, 0.5f, 2.5f);
        const float width = ui::MeasureText(*hud.font, text, wanted).x;
        DrawSoftText(canvas, *hud.font, text, at,
                     wanted * std::min(1.0f, (size.x - (2.0f * kFilmSides)) / std::max(width, 1.0f)), 0.95f * alpha);
        return;
    }
    if (!player.grab.has_value() || player.dead || !TellsHow(player.grab->struggle, player.knowsGrab)) {
        return;
    }
    const float shown = std::min((player.grab->struggle.idle - kTellsAfter) / kComesIn, 1.0f);
    const float lean = 0.5f + (0.5f * std::sin(player.grab->held * glm::two_pi<float>() * kArrowsBeat));
    for (const int side : {-1, 1}) {
        const bool here = side != player.grab->struggle.thrown;
        const float x = static_cast<float>(side) * (kArrowsApart + (here ? kArrowLeans * lean : 0.0f));
        DrawSoftText(canvas, *hud.boldFont, side < 0 ? "<" : ">", at + glm::vec2(x, 0.0f), kArrowSize,
                     shown * (here ? 0.95f : 0.35f));
    }
}

} // namespace

float MessageAlpha(const Player& player) {
    if (player.messageTime <= 0.0f || player.message.empty()) {
        return 0.0f;
    }
    return std::clamp(std::min(player.messageAge / kComesIn, player.messageTime), 0.0f, 1.0f);
}

core::Result<HudAssets> LoadHud(scene::AssetLibrary& assets) {
    HudAssets hud;
    DAI_TRY(game::LoadInterface(assets, "Shared/gear.png", hud));
    DAI_TRY_ASSIGN(hud.icons, assets.LoadTexture("Shared/hud.png"));
    DAI_TRY_ASSIGN(hud.crosshair, assets.LoadTexture("Shared/crosshair.png"));
    DAI_TRY_ASSIGN(hud.hurtEdges, assets.LoadTexture("Shared/hurt_edges.png"));
    DAI_TRY_ASSIGN(hud.hurtBlot, assets.LoadTexture("Shared/hurt_blot.png"));
    return hud;
}

WoundView WoundViewOf(const Player& player) {
    WoundView view;
    if (player.dead) {
        view.edges = 1.0f;
        return view;
    }
    // A blow brings the blood to the edges at once; it ebbs as the flash ends, and some stays while the blow's side
    // shows. Low on health, it does not leave.
    const float side = player.hurtFromKnown ? player.hurtMarker / kHurtMarker : 0.0f;
    const float low = static_cast<float>(kLowHealth - player.health) / static_cast<float>(kLowHealth - 5);
    view.edges = std::max({kBlowEdges * Smooth(player.hurtTime / kHurtFlash), kLingerEdges * side * side,
                           player.health < kLowHealth ? kLowHealthEdges * Smooth(low) : 0.0f});
    if (side > 0.0f) {
        const glm::vec3 from = player.hurtFrom - player.feet;
        if (glm::dot(glm::vec2(from.x, from.z), glm::vec2(from.x, from.z)) > 1e-6f) {
            // Yaw 0 looks along -Z and grows to the left, as the player's does; on the canvas, up is ahead.
            const float angle = std::atan2(-from.x, -from.z) - player.yaw;
            view.toward = {-std::sin(angle), -std::cos(angle)};
            view.blot = Smooth(side * 1.5f);
        }
    }
    return view;
}

PromptMark MarkOf(UseKind kind) {
    switch (kind) {
    case UseKind::Examine:
    case UseKind::Read:
        return PromptMark::Eye;
    case UseKind::None:
    case UseKind::Drop:
        return PromptMark::None;
    default:
        return PromptMark::Hand;
    }
}

std::optional<glm::vec2> ToCanvas(const glm::mat4& camera, float verticalFov, glm::vec2 canvas,
                                  const glm::vec3& point) {
    // In the camera's own space it looks down -Z, with +Y up.
    const glm::vec3 seen = glm::vec3(glm::inverse(camera) * glm::vec4(point, 1.0f));
    if (seen.z >= -1e-3f || canvas.y <= 0.0f) {
        return std::nullopt;
    }
    const float scale = (canvas.y * 0.5f) / std::tan(verticalFov * 0.5f);
    return glm::vec2((canvas.x * 0.5f) + (scale * seen.x / -seen.z), (canvas.y * 0.5f) - (scale * seen.y / -seen.z));
}

void DrawHud(ui::Canvas& canvas, const HudAssets& hud, const Player& player, std::string_view actionButton,
             const HudStyle& style) {
    const glm::vec2 size = canvas.Size();
    if (size.x <= 0.0f) {
        return;
    }
    const glm::vec2 center = size * 0.5f;

    // Wounds (ADR-0187): blood at the edges of the view, and a blot of it on the side the last blow came from, its
    // heart past the edge of the view so that its uneven rim shows there.
    const WoundView wounds = WoundViewOf(player);
    if (player.dead) {
        canvas.FillRect({{0.0f, 0.0f}, size}, {0.05f, 0.0f, 0.0f, kDeathShade});
    }
    // Blood, or without the screen a darkening of the same shape (ADR-0193).
    const glm::vec4 tint = style.screen ? glm::vec4(1.0f) : kWoundShade;
    if (wounds.edges > 0.0f) {
        canvas.DrawImage(hud.hurtEdges, {{0.0f, 0.0f}, size},
                         {.color = {tint.r, tint.g, tint.b, tint.a * wounds.edges}});
    }
    if (wounds.blot > 0.0f) {
        // Where the way from the middle leaves the view.
        const glm::vec2 way = glm::abs(wounds.toward);
        const float out = std::min(way.x > 1e-4f ? center.x / way.x : 1e9f, way.y > 1e-4f ? center.y / way.y : 1e9f);
        const float across = size.y * kBlotSize;
        const glm::vec2 heart = center + (wounds.toward * (out + (across * kBlotOut)));
        canvas.DrawImage(hud.hurtBlot, {heart - (across * 0.5f), glm::vec2(across)},
                         {.color = {tint.r, tint.g, tint.b, tint.a * wounds.blot},
                          .rotation = std::atan2(wounds.toward.y, wounds.toward.x)});
    }
    if (!style.screen) {
        // Nothing but a mark at what the action button would be used on, and what was last said.
        const PromptMark mark = MarkOf(player.use.kind);
        if (mark != PromptMark::None && !player.dead && style.markAt.has_value() && !hud.marks.IsNull()) {
            const glm::vec2 at = glm::clamp(*style.markAt, glm::vec2(kMarkSize), size - kMarkSize);
            const float cell = mark == PromptMark::Hand ? 0.0f : 0.5f;
            canvas.DrawImage(hud.marks, {at - (kMarkSize * 0.5f), glm::vec2(kMarkSize)},
                             {.source = {{cell, 0.0f}, {0.5f, 1.0f}}, .color = {1.0f, 1.0f, 1.0f, kMarkAlpha}});
        }
        DrawFilmWords(canvas, hud, player, style.textSize);
        return;
    }
    if (!player.dead && !player.holstered && player.showCrosshair) {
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

    // The rounds of the weapon in hand: none while it is put away (ADR-0188).
    if (!player.holstered) {
        const WeaponState& weapon = player.weapons[static_cast<std::size_t>(player.weapon)];
        const float ammoIcon = size.x - kMargin - kIconSize;
        icon(kAmmoIcon, ammoIcon, bottomRow);
        canvas.DrawText(*hud.boldFont, std::format("{} / {}", weapon.magazine, weapon.reserve),
                        {ammoIcon - 12.0f, bottomRow}, Label(glm::vec4(1.0f), ui::Align::End));
        if (player.reloading) {
            canvas.DrawText(*hud.font, T(hud, "hud.reloading"), {ammoIcon - 12.0f, upperRow},
                            Label({1.0f, 1.0f, 1.0f, 0.7f}, ui::Align::End));
        }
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

    DrawMessage(canvas, hud, player);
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
