// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/scene/SaveMigration.hpp>

#include <algorithm>
#include <array>
#include <format>
#include <fstream>
#include <optional>
#include <sstream>
#include <utility>
#include <variant>

#include "JsonTree.hpp"

namespace daidalos::scene {

namespace {

using detail::Json;
using detail::JsonArray;
using detail::JsonObject;

constexpr std::string_view kModule = "scene";
constexpr std::string_view kLevelSuffix = ".level.json";
// What a save keeps of where a thing is: the engine's, then a creature's.
constexpr std::array<std::string_view, 4> kPlace{"position", "rotation", "feet", "yaw"};
// What is not about a thing of the level.
constexpr std::array<std::string_view, 2> kOthers{"player", "save"};

tl::unexpected<core::Error> Invalid(std::size_t change, std::string_view what) {
    return core::MakeError(core::ErrorCode::ParseError, kModule,
                           std::format("Level changes: change {}: {}", change + 1, what));
}

/// A key as its kind, the name of what it is about, and the rest: "door", "Cellar door#0", "open". None for a key that
/// is not about a thing of the level.
struct ThingKey {
    std::string_view kind;
    std::string_view rest; // After the kind: the name, then a dot and what is kept of it, if there is more.
};

std::optional<ThingKey> SplitKey(std::string_view key) {
    const std::size_t dot = key.find('.');
    if (dot == std::string_view::npos || std::ranges::find(kOthers, key.substr(0, dot)) != kOthers.end()) {
        return std::nullopt;
    }
    return ThingKey{key.substr(0, dot), key.substr(dot + 1)};
}

bool IsId(std::string_view name) {
    return !name.empty() && std::ranges::all_of(name, [](char c) { return c >= '0' && c <= '9'; });
}

/// What follows a name in a key about it, with its dot; none when the key is about something else. An id is a level
/// entity's, whose keys are of the kind "entity"; a name is of any other kind.
std::optional<std::string_view> AfterName(const ThingKey& key, std::string_view name) {
    if (IsId(name) != (key.kind == "entity") || !key.rest.starts_with(name)) {
        return std::nullopt;
    }
    const std::string_view after = key.rest.substr(name.size());
    return after.empty() || after.front() == '.' ? std::optional(after) : std::nullopt;
}

} // namespace

core::Result<std::vector<LevelChange>> ParseLevelChanges(std::string_view json) {
    DAI_TRY_ASSIGN(const Json tree, detail::ParseJson(json, "level changes"));
    const auto* top = std::get_if<JsonObject>(&tree.value);
    const auto list = top != nullptr ? top->find("changes") : JsonObject::const_iterator{};
    const JsonArray* entries =
        top != nullptr && list != top->end() ? std::get_if<JsonArray>(&list->second.value) : nullptr;
    if (entries == nullptr || top->size() != 1) {
        return core::MakeError(core::ErrorCode::ParseError, kModule,
                               "Level changes: an object with \"changes\", an array, and nothing else");
    }
    std::vector<LevelChange> changes;
    for (const Json& entry : *entries) {
        const auto* object = std::get_if<JsonObject>(&entry.value);
        if (object == nullptr) {
            return Invalid(changes.size(), "not an object");
        }
        LevelChange change;
        for (const auto& [key, value] : *object) {
            if (key == "comment") {
                continue;
            }
            if (key == "renamed") {
                const auto* names = std::get_if<JsonObject>(&value.value);
                if (names == nullptr) {
                    return Invalid(changes.size(), "renamed must be an object, old names to new");
                }
                for (const auto& [from, to] : *names) {
                    const auto* name = std::get_if<std::string>(&to.value);
                    if (name == nullptr || name->empty() || IsId(from) != IsId(*name)) {
                        return Invalid(changes.size(),
                                       std::format("'{}' is renamed to a name, or an id to an id", from));
                    }
                    change.renamed.emplace(from, *name);
                }
                continue;
            }
            std::vector<std::string>* into = key == "moved"     ? &change.moved
                                             : key == "removed" ? &change.removed
                                             : key == "added"   ? &change.added
                                                                : nullptr;
            const auto* names = std::get_if<JsonArray>(&value.value);
            if (into == nullptr || names == nullptr) {
                return Invalid(changes.size(), into == nullptr ? std::format("unknown key '{}'", key)
                                                               : std::format("{} must be an array of names", key));
            }
            for (const Json& name : *names) {
                const auto* text = std::get_if<std::string>(&name.value);
                if (text == nullptr) {
                    return Invalid(changes.size(), std::format("{} must be an array of names", key));
                }
                into->push_back(*text);
            }
        }
        changes.push_back(std::move(change));
    }
    return changes;
}

core::Result<LevelSaves> LoadLevelSaves(const std::filesystem::path& assetRoot, std::string_view level) {
    LevelSaves saves{.level = std::string(level), .changes = {}};
    if (!level.ends_with(kLevelSuffix)) {
        return saves;
    }
    const std::string name = std::string(level.substr(0, level.size() - kLevelSuffix.size())) + ".saves.json";
    std::ifstream stream(assetRoot / std::filesystem::path(name), std::ios::binary);
    if (!stream) {
        return saves;
    }
    std::stringstream buffer;
    buffer << stream.rdbuf();
    DAI_TRY_ASSIGN(saves.changes, ParseLevelChanges(buffer.str()));
    return saves;
}

void PutLevel(SaveData& data, const LevelSaves& level) {
    data.Put("save.level", level.level);
    data.Put("save.level_revision", static_cast<double>(level.Revision()));
}

core::Result<void> MigrateToLevel(SaveData& data, const LevelSaves& level) {
    if (const std::optional<std::string> saved = data.Text("save.level"); saved.has_value() && *saved != level.level) {
        return core::MakeError(core::ErrorCode::InvalidState, kModule,
                               std::format("The save is of the level '{}', not '{}'", *saved, level.level));
    }
    const double revision = data.Number("save.level_revision").value_or(0.0);
    if (revision > static_cast<double>(level.Revision())) {
        return core::MakeError(core::ErrorCode::NotSupported, kModule,
                               std::format("The save is of revision {} of '{}', newer than this one, {}", revision,
                                           level.level, level.Revision()));
    }
    for (std::size_t index = static_cast<std::size_t>(std::max(revision, 0.0)); index < level.changes.size(); ++index) {
        const LevelChange& change = level.changes[index];
        data.Rename([&change](std::string_view key) -> std::optional<std::string> {
            const std::optional<ThingKey> thing = SplitKey(key);
            if (!thing.has_value()) {
                return std::string(key);
            }
            for (const std::string& name : change.removed) {
                if (AfterName(*thing, name).has_value()) {
                    return std::nullopt;
                }
            }
            for (const std::string& name : change.moved) {
                const std::optional<std::string_view> after = AfterName(*thing, name);
                if (after.has_value() && !after->empty() &&
                    std::ranges::find(kPlace, after->substr(1)) != kPlace.end()) {
                    return std::nullopt;
                }
            }
            for (const auto& [from, to] : change.renamed) {
                if (const std::optional<std::string_view> after = AfterName(*thing, from)) {
                    return std::format("{}.{}{}", thing->kind, to, *after);
                }
            }
            return std::string(key);
        });
        data.RenameNew(change.renamed);
        for (const std::string& name : change.added) {
            data.MarkNew(name);
        }
    }
    data.Put("save.level", level.level);
    data.Put("save.level_revision", static_cast<double>(level.Revision()));
    return {};
}

} // namespace daidalos::scene
