// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "TypewriterScreen.hpp"

#include <daidalos/logging/Log.hpp>

#include <format>
#include <system_error>

namespace sandbox {

namespace {

using namespace daidalos;

constexpr float kWidth = 760.0f;
constexpr float kRowHeight = 58.0f;
constexpr float kRowGap = 8.0f;
constexpr float kTop = 250.0f;
constexpr std::string_view kRibbon = "ink_ribbon";

Player* FindPlayer(scene::Scene& scene) {
    Player* found = nullptr;
    scene.World().Each<Player>([&found](ecs::Entity /*entity*/, Player& player) { found = &player; });
    return found;
}

} // namespace

std::filesystem::path TypewriterScreen::SlotFile(const std::filesystem::path& directory, std::size_t slot) {
    return directory / std::format("slot{}.save", slot + 1);
}

void TypewriterScreen::Open(const std::filesystem::path& directory, std::filesystem::path checkpoint,
                            bool takesRibbons) {
    m_directory = directory;
    m_checkpoint = std::move(checkpoint);
    m_takesRibbons = takesRibbons;
    m_note.clear();
    m_slots.clear();
    for (std::size_t slot = 0; slot < kSlots; ++slot) {
        m_slots.push_back(ReadSaveSummary(SlotFile(directory, slot)));
    }
}

bool TypewriterScreen::Draw(ui::Context& ui, ui::Canvas& canvas, const HudAssets& hud, scene::Scene& scene) {
    Player* player = FindPlayer(scene);
    if (player == nullptr) {
        return true;
    }
    const glm::vec2 size = canvas.Size();
    game::DarkenScreen(canvas, 0.75f);
    const int ribbons = player->inventory.has_value() ? player->inventory->Count(kRibbon) : 0;
    game::DrawTitle(canvas, hud, T(hud, "typewriter.title"), 120.0f, 80.0f, glm::vec4(1.0f));
    game::DrawLine(canvas, hud,
                   m_takesRibbons ? Tf(hud, "typewriter.ribbons", ribbons) : std::string(T(hud, "typewriter.free")),
                   190.0f);

    const float left = (size.x - kWidth) * 0.5f;
    for (std::size_t slot = 0; slot < m_slots.size(); ++slot) {
        std::string label;
        if (m_slots[slot].has_value()) {
            const std::string roomKey = "room." + m_slots[slot]->room;
            label = Tf(hud, "typewriter.slot", slot + 1, T(hud, roomKey), m_slots[slot]->when);
        } else {
            label = Tf(hud, "typewriter.empty", slot + 1);
        }
        const float y = kTop + (static_cast<float>(slot) * (kRowHeight + kRowGap));
        if (!ui.Button(label, {{left, y}, {kWidth, kRowHeight}})) {
            continue;
        }
        if (m_takesRibbons && ribbons <= 0) {
            m_note = "typewriter.no_ribbon";
            continue;
        }
        std::error_code ignored;
        std::filesystem::create_directories(m_directory, ignored);
        const std::filesystem::path file = SlotFile(m_directory, slot);
        if (const core::Result<void> saved = SaveGame(scene, file); !saved) {
            DAI_LOG_WARNING("sandbox", "Save: {}", core::Format(saved.error()));
            m_note = "typewriter.failed";
            continue;
        }
        // The newest save is where the game continues from (ADR-0072).
        std::filesystem::copy_file(file, m_checkpoint, std::filesystem::copy_options::overwrite_existing, ignored);
        if (m_takesRibbons) {
            static_cast<void>(player->inventory->Take(kRibbon, 1));
        }
        m_slots[slot] = ReadSaveSummary(file);
        m_note = "typewriter.saved";
    }
    const float bottom = kTop + (static_cast<float>(m_slots.size()) * (kRowHeight + kRowGap));
    if (!m_note.empty()) {
        game::DrawLine(canvas, hud, T(hud, m_note), bottom + 30.0f);
    }
    return ui.Button(T(hud, "typewriter.leave"),
                     {{left + (kWidth * 0.25f), bottom + 70.0f}, {kWidth * 0.5f, kRowHeight}});
}

} // namespace sandbox
