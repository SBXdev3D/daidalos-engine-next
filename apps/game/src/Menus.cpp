// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/renderer/DisplayTransform.hpp>

#include <game/Menus.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

using namespace daidalos;

namespace game {

namespace {

constexpr float kButtonWidth = 520.0f;
constexpr float kButtonHeight = 68.0f;
constexpr float kRowWidth = 920.0f;
constexpr float kRowHeight = 54.0f;
constexpr float kGap = 12.0f;
constexpr glm::vec4 kShadow{0.0f, 0.0f, 0.0f, 0.7f};

const core::CVarValue* Setting(app::Application& app, std::string_view name) {
    const core::CVarEntry* entry = app.CVars().Find(name);
    return entry != nullptr ? &entry->value : nullptr;
}

template <typename T>
T SettingOr(app::Application& app, std::string_view name, T fallback) {
    const core::CVarValue* value = Setting(app, name);
    const T* typed = value != nullptr ? std::get_if<T>(value) : nullptr;
    return typed != nullptr ? *typed : fallback;
}

/// Linear to sRGB, which canvas colors are in.
float LinearToSrgb(float value) {
    value = std::clamp(value, 0.0f, 1.0f);
    return value <= 0.0031308f ? value * 12.92f : (1.055f * std::pow(value, 1.0f / 2.4f)) - 0.055f;
}

void Change(app::Application& app, std::string_view name, std::string_view value, bool& changed) {
    if (core::Result<void> result = app.ChangeSetting(name, value); result) {
        changed = true;
    } else {
        DAI_LOG_WARNING("game", "Cannot change {}: {}", name, core::Format(result.error()));
    }
}

} // namespace

void DarkenScreen(ui::Canvas& canvas, float alpha) {
    canvas.FillRect({{0.0f, 0.0f}, canvas.Size()}, {0.0f, 0.0f, 0.0f, alpha});
}

void DrawTitle(ui::Canvas& canvas, const InterfaceAssets& hud, std::string_view text, float y, float size,
               const glm::vec4& color) {
    canvas.DrawText(*hud.boldFont, text, {canvas.Size().x * 0.5f, y},
                    {.size = size,
                     .color = color,
                     .horizontal = ui::Align::Center,
                     .vertical = ui::Align::Center,
                     .shadowColor = kShadow,
                     .shadowOffset = {4.0f, 4.0f}});
}

void DrawLine(ui::Canvas& canvas, const InterfaceAssets& hud, std::string_view text, float y) {
    canvas.DrawText(*hud.font, text, {canvas.Size().x * 0.5f, y},
                    {.size = 38.0f,
                     .color = {0.9f, 0.9f, 0.9f, 1.0f},
                     .horizontal = ui::Align::Center,
                     .vertical = ui::Align::Center,
                     .shadowColor = kShadow});
}

std::optional<std::size_t> MenuButtons(ui::Context& ui, const ui::Canvas& canvas, float top,
                                       std::span<const std::string_view> labels) {
    std::optional<std::size_t> used;
    const float left = (canvas.Size().x - kButtonWidth) * 0.5f;
    for (std::size_t index = 0; index < labels.size(); ++index) {
        const float y = top + (static_cast<float>(index) * (kButtonHeight + kGap));
        if (ui.Button(labels[index], {{left, y}, {kButtonWidth, kButtonHeight}})) {
            used = index;
        }
    }
    return used;
}

ui::WidgetStyle MenuStyle(const InterfaceAssets& hud) {
    ui::WidgetStyle style;
    style.font = hud.font;
    return style;
}

MenuChoice DrawMainMenu(ui::Context& ui, ui::Canvas& canvas, const InterfaceAssets& hud, std::string_view notice,
                        bool canContinue) {
    DarkenScreen(canvas, 0.45f);
    DrawTitle(canvas, hud, T(hud, "menu.title"), 300.0f, 150.0f, kTitleRed);
    DrawLine(canvas, hud, T(hud, "menu.tagline"), 410.0f);
    if (!notice.empty()) {
        DrawLine(canvas, hud, notice, 960.0f);
    }
    // With a save to go on from, that comes first (ADR-0167).
    std::vector<std::string_view> labels;
    std::vector<MenuChoice> choices;
    if (canContinue) {
        labels.push_back(T(hud, "menu.continue"));
        choices.push_back(MenuChoice::Continue);
    }
    for (const auto& [key, choice] :
         {std::pair{"menu.new_game", MenuChoice::Play}, std::pair{"menu.options", MenuChoice::Options},
          std::pair{"menu.credits", MenuChoice::Credits}, std::pair{"menu.quit", MenuChoice::Quit}}) {
        labels.push_back(T(hud, key));
        choices.push_back(choice);
    }
    const std::optional<std::size_t> used = MenuButtons(ui, canvas, canContinue ? 500.0f : 540.0f, labels);
    return used ? choices[*used] : MenuChoice::None;
}

std::optional<std::size_t> DrawDifficultyMenu(ui::Context& ui, ui::Canvas& canvas, const InterfaceAssets& hud,
                                              std::span<const std::string_view> difficulties) {
    DarkenScreen(canvas, 0.6f);
    DrawTitle(canvas, hud, T(hud, "difficulty.title"), 300.0f, 110.0f, glm::vec4(1.0f));
    std::vector<std::string> keys;
    keys.reserve(difficulties.size());
    for (const std::string_view difficulty : difficulties) {
        keys.push_back(std::format("difficulty.{}", difficulty));
    }
    std::vector<std::string_view> labels;
    for (const std::string& key : keys) {
        labels.push_back(T(hud, key));
    }
    labels.push_back(T(hud, "options.back"));
    constexpr float kTop = 440.0f;
    const std::optional<std::size_t> used = MenuButtons(ui, canvas, kTop, labels);
    // What each changes, a line each under the buttons.
    float y = kTop + (static_cast<float>(labels.size()) * (kButtonHeight + kGap)) + 50.0f;
    for (const std::string& key : keys) {
        canvas.DrawText(*hud.font, T(hud, key + ".about"), {canvas.Size().x * 0.5f, y},
                        {.size = 30.0f,
                         .color = {0.8f, 0.8f, 0.8f, 1.0f},
                         .horizontal = ui::Align::Center,
                         .vertical = ui::Align::Center,
                         .shadowColor = kShadow});
        y += 44.0f;
    }
    return used;
}

MenuChoice DrawPauseMenu(ui::Context& ui, ui::Canvas& canvas, const InterfaceAssets& hud) {
    DarkenScreen(canvas, 0.6f);
    DrawTitle(canvas, hud, T(hud, "menu.paused"), 320.0f, 110.0f, glm::vec4(1.0f));
    switch (MenuButtons(
                ui, canvas, 450.0f,
                std::array{T(hud, "menu.resume"), T(hud, "menu.restart"), T(hud, "menu.options"), T(hud, "menu.quit")})
                .value_or(4)) {
    case 0:
        return MenuChoice::Resume;
    case 1:
        return MenuChoice::Restart;
    case 2:
        return MenuChoice::Options;
    case 3:
        return MenuChoice::Quit;
    default:
        return MenuChoice::None;
    }
}

namespace {

/// The controls (ADR-0076), in two columns of a name, its key or mouse button and its gamepad button. Using a
/// button waits for the next press of its device, which binds it; Escape or Start leave it as it was. Returns
/// where the rows end.
float DrawBindings(ui::Context& ui, ui::Canvas& canvas, const InterfaceAssets& hud, app::Application& app,
                   std::span<const Control> controls, OptionsState& state, bool& changed, float left, float top) {
    using input::Device;
    const input::InputState& input = app.Input();

    // The press that binds, read before the widgets, which are held meanwhile.
    if (state.capturing.has_value()) {
        const bool cancel = input.WasPressed(platform::Key::Escape) ||
                            std::ranges::any_of(input.Gamepads(), [&](platform::GamepadId gamepad) {
                                return input.WasPressed(gamepad, platform::GamepadButton::Start) ||
                                       input.WasPressed(gamepad, platform::GamepadButton::Back);
                            });
        const std::optional<input::ActionMap::Button> pressed = input::FirstPressed(input, state.device);
        if (cancel) {
            state.capturing.reset();
        } else if (pressed.has_value() && !IsReserved(*pressed)) {
            for (const auto& [name, value] : Rebind(app.CVars(), controls, controls[*state.capturing], *pressed)) {
                Change(app, name, value, changed);
            }
            state.rebound = true;
            state.capturing.reset();
        }
        ui.Hold(state.capturing.has_value());
    }

    constexpr float kColumnGap = 24.0f;
    constexpr float kCell = 112.0f;
    constexpr float kCellGap = 6.0f;
    const float columnWidth = (kRowWidth - kColumnGap) * 0.5f;
    const std::size_t perColumn = (controls.size() + 1) / 2;
    // Rows as tall as fit between the options above and the page's buttons (ADR-0192): the heads, the rows, the
    // default button under them, then the page's buttons and a margin.
    const float room = canvas.Size().y - (top + 30.0f) - 8.0f - 16.0f - kButtonHeight - 12.0f;
    const float rowHeight = std::clamp(
        (room - (static_cast<float>(perColumn) * kCellGap)) / (static_cast<float>(perColumn) + 1.0f), 32.0f, 46.0f);
    const ui::TextStyle labelStyle{.size = 30.0f,
                                   .color = {0.9f, 0.9f, 0.9f, 1.0f},
                                   .horizontal = ui::Align::Start,
                                   .vertical = ui::Align::Center,
                                   .shadowColor = kShadow};
    const ui::TextStyle headStyle{.size = 24.0f,
                                  .color = {0.65f, 0.65f, 0.65f, 1.0f},
                                  .horizontal = ui::Align::Center,
                                  .vertical = ui::Align::Center,
                                  .shadowColor = kShadow};
    const float rows = top + 30.0f;
    for (std::size_t column = 0; column < 2; ++column) {
        const float x = left + (static_cast<float>(column) * (columnWidth + kColumnGap));
        const float keyX = x + columnWidth - (2.0f * kCell) - kCellGap;
        canvas.DrawText(*hud.font, T(hud, "options.keyboard"), {keyX + (kCell * 0.5f), top + 10.0f}, headStyle);
        canvas.DrawText(*hud.font, T(hud, "options.gamepad"), {keyX + kCell + kCellGap + (kCell * 0.5f), top + 10.0f},
                        headStyle);
    }
    for (std::size_t index = 0; index < controls.size(); ++index) {
        const Control& control = controls[index];
        const std::size_t column = index / perColumn;
        const float x = left + (static_cast<float>(column) * (columnWidth + kColumnGap));
        const float y = rows + (static_cast<float>(index % perColumn) * (rowHeight + kCellGap));
        canvas.DrawText(*hud.font, T(hud, std::format("options.control.{}", control.id)), {x, y + (rowHeight * 0.5f)},
                        labelStyle);
        for (const Device device : {Device::KeyboardMouse, Device::Gamepad}) {
            const float cellX =
                x + columnWidth - (2.0f * kCell) - kCellGap + (device == Device::Gamepad ? kCell + kCellGap : 0.0f);
            const bool waiting = state.capturing == index && state.device == device;
            const std::optional<input::ActionMap::Button> bound = BoundButton(app.CVars(), control, device);
            const std::string label = waiting ? std::string("...") : (bound ? ShortName(*bound) : std::string("-"));
            if (ui.Button(label, {{cellX, y}, {kCell, rowHeight}}) && !state.capturing.has_value()) {
                state.capturing = index;
                state.device = device;
                ui.Hold(true);
            }
        }
    }
    const float y = rows + (static_cast<float>(perColumn) * (rowHeight + kCellGap));
    if (state.capturing.has_value()) {
        canvas.DrawText(*hud.font,
                        T(hud, state.device == Device::Gamepad ? "options.press_button" : "options.press_key"),
                        {canvas.Size().x * 0.5f, y + 20.0f},
                        {.size = 30.0f,
                         .color = {1.0f, 0.85f, 0.5f, 1.0f},
                         .horizontal = ui::Align::Center,
                         .vertical = ui::Align::Center,
                         .shadowColor = kShadow});
    } else if (ui.Button(T(hud, "options.default_controls"),
                         {{left + ((kRowWidth - kButtonWidth) * 0.5f), y}, {kButtonWidth, rowHeight}})) {
        for (const Control& control : controls) {
            for (const Device device : {Device::KeyboardMouse, Device::Gamepad}) {
                app.ResetSetting(BindingSetting(control, device));
                changed = true;
            }
        }
        state.rebound = true;
    }
    return y + rowHeight + 8.0f;
}

} // namespace

MenuChoice DrawOptions(ui::Context& ui, ui::Canvas& canvas, const InterfaceAssets& hud, app::Application& app,
                       std::span<const Control> controls, OptionsState& state, bool& changed) {
    OptionsPage& page = state.page;
    DarkenScreen(canvas, 0.75f);
    DrawTitle(canvas, hud, T(hud, "options.title"), 90.0f, 90.0f, glm::vec4(1.0f));

    const float left = (canvas.Size().x - kRowWidth) * 0.5f;
    // The pages, as a row of tabs; the current one is underlined.
    constexpr std::array<std::string_view, 4> kPages{"options.video", "options.sound", "options.controls",
                                                     "options.accessibility"};
    constexpr float kTabGap = 10.0f;
    const float tabWidth = (kRowWidth - (kTabGap * 3.0f)) / 4.0f;
    for (std::size_t index = 0; index < kPages.size(); ++index) {
        const ui::Rect tab{{left + (static_cast<float>(index) * (tabWidth + kTabGap)), 150.0f}, {tabWidth, 56.0f}};
        if (ui.Button(T(hud, kPages[index]), tab)) {
            page = static_cast<OptionsPage>(index);
        }
        if (static_cast<std::size_t>(page) == index) {
            canvas.FillRect({{tab.position.x, tab.position.y + tab.size.y}, {tab.size.x, 4.0f}}, kTitleRed);
        }
    }

    if (page != OptionsPage::Controls && state.capturing.has_value()) {
        state.capturing.reset();
        ui.Hold(false);
    }

    float y = 240.0f;
    constexpr float kOptionHeight = 54.0f;
    const auto row = [&]() {
        const ui::Rect rect{{left, y}, {kRowWidth, kOptionHeight}};
        y += kOptionHeight + (kGap * 0.5f);
        return rect;
    };
    const auto toggle = [&](std::string_view label, std::string_view name, bool fallback = false) {
        bool value = SettingOr(app, name, fallback);
        if (ui.Toggle(T(hud, label), row(), value)) {
            Change(app, name, value ? "true" : "false", changed);
        }
    };
    // Shown as display(value), written to the setting as write(value).
    const auto slider = [&](std::string_view label, std::string_view name, float min, float max, float step,
                            const std::function<std::string(float)>& display,
                            const std::function<std::string(float)>& write, double fallback) {
        auto value = static_cast<float>(SettingOr(app, name, fallback));
        if (ui.Slider(T(hud, label), row(), value, min, max, step, display(value))) {
            Change(app, name, write(value), changed);
        }
    };
    // A choice among named values of a text setting; labels are text keys.
    const auto choice = [&](std::string_view label, std::string_view name, std::span<const std::string_view> values,
                            std::span<const std::string_view> labels, std::string_view fallback) {
        const std::string current = SettingOr<std::string>(app, name, std::string(fallback));
        std::size_t index = static_cast<std::size_t>(std::find(values.begin(), values.end(), current) - values.begin());
        index = index < values.size() ? index : 0;
        std::vector<std::string_view> shown;
        for (const std::string_view key : labels) {
            shown.push_back(T(hud, key));
        }
        if (ui.Choice(T(hud, label), row(), index, shown)) {
            Change(app, name, values[index], changed);
        }
    };
    const auto percent = [](float value) { return std::format("{:.0f}%", value * 100.0f); };
    const auto twoDecimals = [](float value) { return std::format("{:.2f}", value); };

    switch (page) {
    case OptionsPage::Video: {
        toggle("options.fullscreen", "window.fullscreen");
        toggle("options.vsync", "renderer.vsync", true);
        constexpr std::array<std::string_view, 2> kModes{"taa", "off"};
        constexpr std::array<std::string_view, 2> kModeNames{"options.antialiasing.taa", "options.antialiasing.off"};
        choice("options.antialiasing", "renderer.antialiasing", kModes, kModeNames, "taa");
        // The render resolution (ADR-0049): dynamic, up to the window's and down to half of it as the GPU
        // needs, or fixed. Temporal antialiasing upscales it.
        constexpr std::array<double, 5> kScales{1.0, 1.0, 0.67, 0.58, 0.5};
        constexpr std::array<std::string_view, 5> kScaleNames{
            "options.resolution.dynamic", "options.resolution.native", "options.resolution.quality",
            "options.resolution.balanced", "options.resolution.performance"};
        const bool dynamic = SettingOr(app, "renderer.dynamic_resolution", true);
        const double scale = SettingOr(app, "renderer.render_scale", 1.0);
        std::size_t scaleIndex = 0;
        if (!dynamic) {
            scaleIndex = 1;
            for (std::size_t index = 1; index < kScales.size(); ++index) {
                if (std::abs(kScales[index] - scale) < std::abs(kScales[scaleIndex] - scale)) {
                    scaleIndex = index;
                }
            }
        }
        std::vector<std::string_view> scaleNames;
        for (const std::string_view key : kScaleNames) {
            scaleNames.push_back(T(hud, key));
        }
        if (ui.Choice(T(hud, "options.resolution"), row(), scaleIndex, scaleNames)) {
            Change(app, "renderer.dynamic_resolution", scaleIndex == 0 ? "true" : "false", changed);
            if (scaleIndex == 0) {
                // Dynamic resolution moves within what the quality preset allows.
                app.ResetSetting("renderer.render_scale");
            } else {
                Change(app, "renderer.render_scale", std::format("{:.2f}", kScales[scaleIndex]), changed);
            }
        }
        // The frame rate dynamic resolution holds; the nearest listed one is shown for a value set elsewhere.
        constexpr std::array<std::int64_t, 7> kFrameRates{30, 60, 90, 120, 144, 165, 240};
        constexpr std::array<std::string_view, 7> kFrameRateNames{"30 fps",  "60 fps",  "90 fps", "120 fps",
                                                                  "144 fps", "165 fps", "240 fps"};
        const std::int64_t frameRate = SettingOr<std::int64_t>(app, "renderer.target_fps", 60);
        std::size_t frameRateIndex = 0;
        for (std::size_t index = 1; index < kFrameRates.size(); ++index) {
            if (std::abs(kFrameRates[index] - frameRate) < std::abs(kFrameRates[frameRateIndex] - frameRate)) {
                frameRateIndex = index;
            }
        }
        if (ui.Choice(T(hud, "options.frame_rate"), row(), frameRateIndex, kFrameRateNames)) {
            Change(app, "renderer.target_fps", std::to_string(kFrameRates[frameRateIndex]), changed);
        }
        // The quality preset (ADR-0052); Custom when a setting it decides was set apart from it.
        const std::array<std::string_view, 5> qualityNames{
            T(hud, "options.quality.low"), T(hud, "options.quality.medium"), T(hud, "options.quality.high"),
            T(hud, "options.quality.ultra"), T(hud, "options.quality.custom")};
        const bool custom = app.QualityIsCustom();
        std::size_t qualityIndex = custom ? 4 : static_cast<std::size_t>(app.CurrentQuality());
        if (ui.Choice(T(hud, "options.quality"), row(), qualityIndex,
                      std::span<const std::string_view>(qualityNames).first(custom ? 5 : 4)) &&
            qualityIndex < app::kQualities.size()) {
            if (core::Result<void> chosen = app.ChooseQuality(app::kQualities[qualityIndex]); chosen) {
                changed = true;
            } else {
                DAI_LOG_WARNING("game", "Cannot change the quality: {}", core::Format(chosen.error()));
            }
        }
        // Stops of exposure compensation (ADR-0043): one more is twice as bright.
        slider(
            "options.brightness", "renderer.exposure_compensation", -1.0f, 1.0f, 0.1f,
            [](float value) { return std::format("{:+.1f} EV", value); },
            [](float value) { return std::format("{:.1f}", value); }, 0.0);
        slider(
            "options.fov", "view.fov", 60.0f, 120.0f, 5.0f, [](float value) { return std::format("{:.0f}°", value); },
            [](float value) { return std::format("{:.0f}", value); }, 90.0);
        break;
    }
    case OptionsPage::Sound:
        slider("options.volume", "audio.volume", 0.0f, 1.0f, 0.05f, percent, twoDecimals, 1.0);
        slider("options.effects", "audio.effects", 0.0f, 1.0f, 0.05f, percent, twoDecimals, 1.0);
        slider("options.music", "audio.music", 0.0f, 1.0f, 0.05f, percent, twoDecimals, 1.0);
        toggle("options.subtitles", "game.subtitles", true);
        toggle("options.captions", "game.captions", false);
        break;
    case OptionsPage::Controls:
        // Radians per mouse unit are tiny: shown in thousandths.
        slider(
            "options.mouse_sensitivity", "input.mouse_sensitivity", 0.0005f, 0.008f, 0.00025f,
            [](float value) { return std::format("{:.2f}", value * 1000.0f); },
            [](float value) { return std::format("{:.5f}", value); }, 0.0025);
        slider("options.rumble", "input.rumble", 0.0f, 1.0f, 0.1f, percent, twoDecimals, 1.0);
        // How the run button runs, and how much a gamepad's aim is helped (ADR-0192): the games' rules read them.
        {
            constexpr std::array<std::string_view, 3> kRunModes{"hold", "toggle", "always"};
            constexpr std::array<std::string_view, 3> kRunModeNames{"options.run.hold", "options.run.toggle",
                                                                    "options.run.always"};
            choice("options.run", "input.run", kRunModes, kRunModeNames, "hold");
        }
        slider("options.aim_assist", "input.aim_assist", 0.0f, 1.0f, 0.25f, percent, twoDecimals, 0.5);
        y = DrawBindings(ui, canvas, hud, app, controls, state, changed, left, y);
        break;
    case OptionsPage::Accessibility: {
        // The language, among those there is text for, by its name in itself (ADR-0075).
        if (!hud.languages.empty()) {
            const std::string language = SettingOr<std::string>(app, "game.language", "en");
            std::size_t index = 0;
            std::vector<std::string_view> names;
            for (std::size_t at = 0; at < hud.languages.size(); ++at) {
                names.push_back(hud.languages[at].second);
                if (hud.languages[at].first == language) {
                    index = at;
                }
            }
            if (ui.Choice(T(hud, "options.language"), row(), index, names)) {
                Change(app, "game.language", hud.languages[index].first, changed);
            }
        }
        toggle("options.subtitles", "game.subtitles", true);
        toggle("options.captions", "game.captions", false);
        // Out of a grab by holding one button, not by left and right in turn (ADR-0222).
        toggle("options.hold_to_escape", "input.hold_to_escape", false);
        slider("options.text_size", "game.text_size", 0.75f, 2.0f, 0.25f, percent, twoDecimals, 1.0);
        constexpr std::array<std::string_view, 4> kVisions{"normal", "protanopia", "deuteranopia", "tritanopia"};
        constexpr std::array<std::string_view, 4> kVisionNames{
            "options.color_vision.normal", "options.color_vision.protanopia", "options.color_vision.deuteranopia",
            "options.color_vision.tritanopia"};
        choice("options.color_vision", "renderer.color_vision", kVisions, kVisionNames, "normal");
        slider("options.camera_shake", "view.camera_shake", 0.0f, 1.0f, 0.25f, percent, twoDecimals, 1.0);
        slider("options.motion_blur", "renderer.motion_blur", 0.0f, 1.0f, 0.25f, percent, twoDecimals, 0.0);
        slider("options.film_grain", "renderer.film_grain", 0.0f, 1.0f, 0.05f, percent, twoDecimals, 0.2);
        slider("options.chromatic_aberration", "renderer.chromatic_aberration", 0.0f, 1.0f, 0.05f, percent, twoDecimals,
               0.0);
        slider("options.lens_dirt", "renderer.lens_dirt", 0.0f, 1.0f, 0.05f, percent, twoDecimals, 0.5);
        break;
    }
    }

    constexpr float kHalfButton = (kButtonWidth - kGap) * 0.5f;
    const float buttonLeft = (canvas.Size().x - kButtonWidth) * 0.5f;
    const float buttons = std::max(y + 16.0f, 900.0f);
    if (ui.Button(T(hud, "options.calibrate"), {{buttonLeft, buttons}, {kHalfButton, kButtonHeight}})) {
        return MenuChoice::Calibrate;
    }
    return ui.Button(T(hud, "options.back"), {{buttonLeft + kHalfButton + kGap, buttons}, {kHalfButton, kButtonHeight}})
               ? MenuChoice::Back
               : MenuChoice::None;
}

MenuChoice DrawCalibration(ui::Context& ui, ui::Canvas& canvas, const InterfaceAssets& hud, app::Application& app,
                           bool& changed) {
    // A dark surface, as exposed light: about 1.5% of middle grey. At a Brightness of 0 on a display at its
    // usual settings, the display transform shows it at about 0.4% of white, sRGB 12 of 255.
    constexpr float kDarkSurface = 0.008f;
    constexpr float kSymbolSize = 300.0f;
    canvas.FillRect({{0.0f, 0.0f}, canvas.Size()}, {0.0f, 0.0f, 0.0f, 1.0f});
    DrawTitle(canvas, hud, T(hud, "options.brightness"), 170.0f, 90.0f, glm::vec4(1.0f));
    DrawLine(canvas, hud, T(hud, "options.calibration"), 270.0f);

    const auto stops = static_cast<float>(SettingOr(app, "renderer.exposure_compensation", 0.0));
    const renderer::ToneMapper toneMapper = SettingOr<std::string>(app, "renderer.tonemap", "agx") == "neutral"
                                                ? renderer::ToneMapper::Neutral
                                                : renderer::ToneMapper::AgX;
    const glm::vec3 shown = renderer::DisplayColor(glm::vec3(kDarkSurface * std::exp2(stops)), toneMapper);
    const glm::vec4 symbol{LinearToSrgb(shown.r), LinearToSrgb(shown.g), LinearToSrgb(shown.b), 1.0f};
    const glm::vec2 center{canvas.Size().x * 0.5f, 520.0f};
    canvas.DrawImage(hud.gear, {center - (kSymbolSize * 0.5f), {kSymbolSize, kSymbolSize}}, {.color = symbol});

    float value = stops;
    const float left = (canvas.Size().x - kRowWidth) * 0.5f;
    if (ui.Slider(T(hud, "options.brightness"), {{left, 760.0f}, {kRowWidth, kRowHeight}}, value, -1.0f, 1.0f, 0.1f,
                  std::format("{:+.1f} EV", value))) {
        Change(app, "renderer.exposure_compensation", std::format("{:.1f}", value), changed);
    }
    const float buttonLeft = (canvas.Size().x - kButtonWidth) * 0.5f;
    return ui.Button(T(hud, "options.done"), {{buttonLeft, 860.0f}, {kButtonWidth, kButtonHeight}}) ? MenuChoice::Back
                                                                                                    : MenuChoice::None;
}

} // namespace game
