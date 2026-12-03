// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "FilesScreen.hpp"

#include <game/Menus.hpp>

#include <algorithm>
#include <format>
#include <vector>

#include "Factory.hpp"
#include "Files.hpp"

namespace sandbox {

namespace {

using namespace daidalos;

constexpr float kMargin = 110.0f;
constexpr float kTop = 210.0f;
constexpr float kListWidth = 520.0f;
constexpr float kRowHeight = 50.0f;
constexpr float kRowGap = 6.0f;
// The sheet: its edge, the margin its text keeps, and its lines.
constexpr float kSheetLeft = kMargin + kListWidth + 50.0f;
constexpr float kSheetHeight = 720.0f;
constexpr float kSheetPad = 44.0f;
constexpr float kTitleSize = 40.0f;
constexpr float kTextSize = 30.0f;
constexpr float kLineHeight = 39.0f;
constexpr std::size_t kLinesPerPage = 14;
constexpr float kButtonsTop = kTop + kSheetHeight + 22.0f;
// Old paper, and the ink on it.
constexpr glm::vec4 kPaper{0.63f, 0.56f, 0.42f, 0.96f};
constexpr glm::vec4 kInk{0.07f, 0.05f, 0.04f, 1.0f};
constexpr glm::vec4 kFaintInk{0.07f, 0.05f, 0.04f, 0.6f};

Player* FindPlayer(scene::Scene& scene) {
    Player* found = nullptr;
    scene.World().Each<Player>([&found](ecs::Entity /*entity*/, Player& player) { found = &player; });
    return found;
}

} // namespace

void FilesScreen::Open(std::string_view file) {
    m_file = file;
    m_page = 0;
}

bool FilesScreen::Draw(ui::Context& ui, ui::Canvas& canvas, const HudAssets& hud, scene::Scene& scene) {
    Player* player = FindPlayer(scene);
    if (player == nullptr) {
        return true;
    }
    const glm::vec2 size = canvas.Size();
    game::DarkenScreen(canvas, 0.8f);
    game::DrawTitle(canvas, hud, T(hud, "files.title"), 110.0f, 70.0f, glm::vec4(1.0f));
    if (player->files.empty()) {
        game::DrawLine(canvas, hud, T(hud, "files.none"), 400.0f);
        return ui.Button(T(hud, "inventory.close"), {{(size.x - kListWidth) * 0.5f, 520.0f}, {kListWidth, kRowHeight}});
    }
    if (std::ranges::find(player->files, m_file) == player->files.end()) {
        m_file = player->files.back();
        m_page = 0;
    }

    // The sheet first, so that the buttons a file's length decides come before the list's in the focus's order.
    const ui::Rect sheet{{kSheetLeft, kTop}, {size.x - kSheetLeft - kMargin, kSheetHeight}};
    canvas.FillRect(sheet, kPaper);
    const float textLeft = sheet.position.x + kSheetPad;
    const float textWidth = sheet.size.x - (kSheetPad * 2.0f);
    canvas.DrawText(*hud.boldFont, T(hud, FileTitleKey(m_file)), {textLeft, sheet.position.y + kSheetPad},
                    {.size = kTitleSize, .color = kInk});
    const std::vector<std::string> lines =
        WrapText(T(hud, FileBodyKey(m_file)), textWidth,
                 [&hud](std::string_view piece) { return ui::MeasureText(*hud.font, piece, kTextSize).x; });
    const std::size_t pages = PageCount(lines.size(), kLinesPerPage);
    m_page = std::min(m_page, pages - 1);
    float y = sheet.position.y + kSheetPad + kTitleSize + 34.0f;
    const std::size_t first = m_page * kLinesPerPage;
    for (std::size_t index = first; index < std::min(first + kLinesPerPage, lines.size()); ++index) {
        canvas.DrawText(*hud.font, lines[index], {textLeft, y}, {.size = kTextSize, .color = kInk});
        y += kLineHeight;
    }
    if (pages > 1) {
        canvas.DrawText(*hud.font, std::format("{} / {}", m_page + 1, pages),
                        {sheet.position.x + sheet.size.x - kSheetPad, sheet.position.y + sheet.size.y - kSheetPad},
                        {.size = 26.0f, .color = kFaintInk, .horizontal = ui::Align::End, .vertical = ui::Align::End});
    }

    // The files read, the first found first.
    float row = kTop;
    for (const std::string& id : player->files) {
        std::string label(T(hud, FileTitleKey(id)));
        if (id == m_file) {
            label.insert(0, "> ");
        }
        if (ui.Button(label, {{kMargin, row}, {kListWidth, kRowHeight}}) && id != m_file) {
            m_file = id;
            m_page = 0;
        }
        row += kRowHeight + kRowGap;
    }

    // Under the sheet: its pages, when it has more than one.
    const float half = (sheet.size.x - 20.0f) * 0.5f;
    if (pages > 1) {
        if (m_page > 0 && ui.Button(T(hud, "files.previous"), {{sheet.position.x, kButtonsTop}, {half, kRowHeight}})) {
            --m_page;
        }
        if (m_page + 1 < pages &&
            ui.Button(T(hud, "files.next"), {{sheet.position.x + half + 20.0f, kButtonsTop}, {half, kRowHeight}})) {
            ++m_page;
        }
    }
    return ui.Button(T(hud, "inventory.close"), {{kMargin, kButtonsTop}, {kListWidth, kRowHeight}});
}

} // namespace sandbox
