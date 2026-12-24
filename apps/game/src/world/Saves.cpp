// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/logging/Log.hpp>
#include <daidalos/scene/Components.hpp>

#include <game/world/Saves.hpp>

#include <algorithm>
#include <array>
#include <ctime>
#include <format>
#include <system_error>
#include <utility>
#include <vector>

namespace game {

using namespace daidalos;

bool OnDifficulty(std::string_view tagged, bool hard) {
    if (tagged == kHard) {
        return hard;
    }
    if (tagged == kNormal) {
        return !hard;
    }
    return true;
}

std::optional<SaveSummary> ReadSaveSummary(const std::filesystem::path& file) {
    std::error_code missing;
    if (!std::filesystem::exists(file, missing)) {
        return std::nullopt;
    }
    core::Result<scene::SaveData> data = scene::ReadSave(file);
    if (!data) {
        return std::nullopt;
    }
    return SaveSummary{.room = data->Text("save.room").value_or(""),
                       .when = data->Text("save.when").value_or(""),
                       .hard = data->Text("save.difficulty").value_or("") == kHard};
}

void PutSaveSummary(scene::SaveData& data, std::string_view room, bool hard) {
    if (!room.empty()) {
        data.Put("save.room", room);
    }
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#if defined(_WIN32)
    localtime_s(&local, &now);
#else
    localtime_r(&now, &local);
#endif
    std::array<char, 32> text{};
    if (std::strftime(text.data(), text.size(), "%Y-%m-%d %H:%M", &local) > 0) {
        data.Put("save.when", std::string_view(text.data()));
    }
    data.Put("save.difficulty", hard ? kHard : kNormal);
    data.Put("save.game", static_cast<double>(kGameSaveVersion));
}

core::Result<void> MigrateSave(scene::SaveData& data, const scene::LevelSaves& level) {
    const double version = data.Number("save.game").value_or(0.0);
    if (version > kGameSaveVersion) {
        return core::MakeError(core::ErrorCode::NotSupported, "game",
                               std::format("Saved by a newer build: version {} of the game's own, and this one reads "
                                           "up to {}",
                                           version, kGameSaveVersion));
    }
    DAI_TRY(scene::MigrateToLevel(data, level));
    if (version < 1.0) {
        // Before the weapon was put away (ADR-0188) it was in hand; before it was held (ADR-0191), one put away was.
        const bool holstered = data.Flag("player.holstered").value_or(false);
        data.Put("player.holstered", holstered);
        data.Put("player.weapon_held", holstered && data.Flag("player.weapon_held").value_or(true));
    }
    data.Put("save.game", static_cast<double>(kGameSaveVersion));
    return {};
}

core::Result<scene::SaveData> OpenSave(const std::filesystem::path& file, const scene::LevelSaves& level) {
    DAI_TRY_ASSIGN(scene::SaveData data, scene::ReadSave(file));
    DAI_TRY(MigrateSave(data, level));
    return data;
}

std::string_view RefusalText(const core::Error& error) {
    switch (error.code) {
    case core::ErrorCode::NotSupported:
        return "menu.save_newer";
    case core::ErrorCode::InvalidState:
        return "menu.save_elsewhere";
    default:
        return "menu.save_damaged";
    }
}

void ReportUnread(const scene::SaveData& data) {
    constexpr std::size_t kNamed = 8;
    std::vector<std::string> unread = data.Unread();
    std::erase_if(unread, [](const std::string& key) { return key.starts_with("save."); });
    if (unread.empty()) {
        return;
    }
    std::string named;
    for (std::size_t index = 0; index < std::min(unread.size(), kNamed); ++index) {
        named += (index > 0 ? ", " : "") + unread[index];
    }
    DAI_LOG_WARNING("game", "The save has {} values with no place in this level: {}{}", unread.size(), named,
                    unread.size() > kNamed ? ", and more" : "");
}

std::string SaveNames::Of(const ecs::World& world, ecs::Entity entity) {
    const scene::NodeName* name = world.TryGet<scene::NodeName>(entity);
    const std::string base = name != nullptr ? name->value : "entity";
    return std::format("{}#{}", base, m_counts[base]++);
}

} // namespace game
