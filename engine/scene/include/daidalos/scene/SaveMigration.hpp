// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/scene/SaveGame.hpp>

#include <cstddef>
#include <filesystem>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace daidalos::scene {

/// What one change of a level does to the games saved before it (ADR-0204). Things go by the name a save knows them
/// by: a level entity by its id, "42", and what the game keyed by its key, "Cellar door#0" (SaveKey).
struct LevelChange {
    /// What became known by another name, old to new. All at once: two things can swap theirs.
    std::map<std::string, std::string, std::less<>> renamed;
    /// Moved in the level: their saved place is forgotten, the rest is kept.
    std::vector<std::string> moved;
    /// No longer there: all that was saved of them is forgotten.
    std::vector<std::string> removed;
    /// There for the first time: SaveData::IsNew says so, as a save says nothing of what it did not know.
    std::vector<std::string> added;
    [[nodiscard]] bool operator==(const LevelChange&) const = default;
};

/// ECS component, and what a save is checked against: which level this is and how it changed since games are saved in
/// it. Its revision is the number of its changes.
struct LevelSaves {
    /// The level's file, relative to the asset root.
    std::string level;
    std::vector<LevelChange> changes;
    [[nodiscard]] std::size_t Revision() const { return changes.size(); }
};

/// Reads a list of changes, oldest first: {"changes": [{"comment": "...", "renamed": {}, "moved": [], "removed": [],
/// "added": []}]}, each key as needed. Unknown keys and wrong types are errors.
[[nodiscard]] core::Result<std::vector<LevelChange>> ParseLevelChanges(std::string_view json);
/// The list beside the level: "<name>.saves.json" for "<name>.level.json". A level without one never changed.
[[nodiscard]] core::Result<LevelSaves> LoadLevelSaves(const std::filesystem::path& assetRoot, std::string_view level);

/// Says in a save made now which level it is of, and its revision.
void PutLevel(SaveData& data, const LevelSaves& level);
/// Brings a save to the level as it is now: every change since its revision, in order. An error when it is of another
/// level (InvalidState) or of a later revision (NotSupported); the save is then as it was. One that names no level is
/// from before saves did (ADR-0204), and of this level's first revision.
[[nodiscard]] core::Result<void> MigrateToLevel(SaveData& data, const LevelSaves& level);

} // namespace daidalos::scene
