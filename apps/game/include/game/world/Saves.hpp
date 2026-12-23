// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/ecs/World.hpp>
#include <daidalos/scene/SaveGame.hpp>

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace game {

/// The difficulties a game with an inventory is played on (ADR-0167), as its settings, its saves and its text keys
/// (difficulty.<name>) name them. On the hard one a blow takes half as much again, a level holds less (what it
/// tags "difficulty": "normal" is not there), and a save takes an ink ribbon (ADR-0152).
inline constexpr std::string_view kNormal = "normal";
inline constexpr std::string_view kHard = "hard";

/// Whether what a level tags with a difficulty is there on this one: without a tag, always; "normal" and "hard",
/// each on its own.
[[nodiscard]] bool OnDifficulty(std::string_view tagged, bool hard);

/// What a saved game says of itself, for a list of saves: the room it was made in, and when.
struct SaveSummary {
    std::string room;
    std::string when;
    /// The difficulty it was played on (ADR-0167): the level is built for it before the save is put back.
    bool hard = false;
};
[[nodiscard]] std::optional<SaveSummary> ReadSaveSummary(const std::filesystem::path& file);
/// Puts it into a save made now: the room, none when it is empty, the time and the difficulty.
void PutSaveSummary(daidalos::scene::SaveData& data, std::string_view room, bool hard);

/// What a saved game knows a level's things by (ADR-0072): their node's name and how many came before with it. Asked
/// for as the level is built, in the order of its things, before anything is taken or destroyed.
class SaveNames {
public:
    [[nodiscard]] std::string Of(const daidalos::ecs::World& world, daidalos::ecs::Entity entity);

private:
    std::map<std::string, int> m_counts;
};

} // namespace game
