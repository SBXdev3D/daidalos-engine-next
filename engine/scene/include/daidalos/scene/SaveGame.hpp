// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/ecs/World.hpp>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace daidalos::scene {

class Scene;

/// ECS component: the name a saved game knows an entity by (ADR-0072), given when the level is made, before
/// anything changes, so that it stays the same whatever is taken or destroyed. Level entities are known by
/// their LevelEntityId and need none.
struct SaveKey {
    std::string value;
};

/// The format a save is written in, which its first line says (ADR-0204). 1: the place of every level entity, moved or
/// not. 2: only what is not as the level made it, and which level that is.
inline constexpr int kSaveFormat = 2;

/// A saved game (ADR-0072): values by key, a line each, "key = value", which reads and diffs as text. Keys are
/// dotted paths: "player.health", "entity.42.position".
class SaveData {
public:
    /// The format it was read from; kSaveFormat for one made here.
    [[nodiscard]] int Format() const { return m_format; }

    void Put(std::string_view key, double value);
    void Put(std::string_view key, bool value);
    void Put(std::string_view key, std::string_view value);
    /// Text, not a flag: a pointer would otherwise turn into a bool.
    void Put(std::string_view key, const char* value) { Put(key, std::string_view(value)); }
    void Put(std::string_view key, const glm::vec3& value);
    void Put(std::string_view key, const glm::quat& value);

    [[nodiscard]] std::optional<double> Number(std::string_view key) const;
    [[nodiscard]] std::optional<bool> Flag(std::string_view key) const;
    [[nodiscard]] std::optional<std::string> Text(std::string_view key) const;
    [[nodiscard]] std::optional<glm::vec3> Vector(std::string_view key) const;
    [[nodiscard]] std::optional<glm::quat> Rotation(std::string_view key) const;
    [[nodiscard]] bool Has(std::string_view key) const;
    /// The keys that start with a prefix, in order.
    [[nodiscard]] std::vector<std::string> Keys(std::string_view prefix = {}) const;

    /// Every value as text, by its key.
    [[nodiscard]] const std::map<std::string, std::string, std::less<>>& Values() const { return m_values; }

    /// The keys nothing asked for since it was read: what a load found no place for (ADR-0204).
    [[nodiscard]] std::vector<std::string> Unread() const;

    /// Gives every key the name the function says, or forgets it where it says none.
    void Rename(const std::function<std::optional<std::string>(std::string_view key)>& name);
    /// What the level has that this save could not know, by its save key: it is as the level made it, where a save's
    /// silence means something else, as for a pickup that was taken.
    void MarkNew(std::string_view name) { m_new.emplace(name); }
    void RenameNew(const std::map<std::string, std::string, std::less<>>& names);
    [[nodiscard]] bool IsNew(std::string_view name) const { return m_new.contains(name); }

    [[nodiscard]] std::string Write() const;
    /// Reads any format up to kSaveFormat; a later one, from a newer build, is a NotSupported error.
    [[nodiscard]] static core::Result<SaveData> Parse(std::string_view text);

    /// The same values.
    bool operator==(const SaveData& other) const { return m_values == other.m_values; }

private:
    [[nodiscard]] const std::string* Find(std::string_view key) const;

    int m_format = kSaveFormat;
    std::map<std::string, std::string, std::less<>> m_values;
    std::set<std::string, std::less<>> m_new;
    mutable std::set<std::string, std::less<>> m_read;
};

/// Writes a save whole, through a file beside it, so that a crash never leaves half of one.
[[nodiscard]] core::Result<void> WriteSave(const std::filesystem::path& file, const SaveData& data);
[[nodiscard]] core::Result<SaveData> ReadSave(const std::filesystem::path& file);

/// Remembers how the level made each level entity and keyed entity: called once it is built, before anything plays.
/// SaveScene then keeps only what is no longer so, and the rest follows the level when it changes (ADR-0204).
void RememberAsMade(Scene& scene);
/// What the engine keeps of a world (ADR-0072): where each level entity and keyed entity is, which lights are
/// on, what rays see, which triggers have fired, how wet the wet places are, and the power circuits. The game
/// adds its own under its own keys.
void SaveScene(Scene& scene, SaveData& data);
/// Puts back what SaveScene kept, into a world made from the same level. A save of the first format has the place of
/// everything: only what can move, a keyed entity or a loose object, goes there.
void LoadScene(Scene& scene, const SaveData& data);

} // namespace daidalos::scene
