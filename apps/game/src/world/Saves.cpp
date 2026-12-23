// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/scene/Components.hpp>

#include <game/world/Saves.hpp>

#include <array>
#include <ctime>
#include <format>
#include <system_error>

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
}

std::string SaveNames::Of(const ecs::World& world, ecs::Entity entity) {
    const scene::NodeName* name = world.TryGet<scene::NodeName>(entity);
    const std::string base = name != nullptr ? name->value : "entity";
    return std::format("{}#{}", base, m_counts[base]++);
}

} // namespace game
