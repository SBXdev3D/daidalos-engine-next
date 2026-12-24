// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>

#include <glm/vec3.hpp>

#include <filesystem>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "world/Map.hpp"

namespace game {

/// What a playtest leaves (ADR-0209): a file on this machine for each run, of lines of JSON written as they happen, so
/// that a crash loses none. The first says what was played and the rooms of its map; the others where the player is,
/// once a second, and what happened to them, where. scripts/view_playtests.py draws it over the map. Nothing sends it
/// anywhere.
class PlaytestLog {
public:
    struct Start {
        std::string game;
        std::string version;
        std::string level;
        std::string difficulty;
        /// Played by the bot, and gone on from a save.
        bool bot = false;
        bool continued = false;
    };
    /// How the player is at a moment.
    struct Moment {
        glm::vec3 feet{0.0f};
        std::string_view room;
        int health = 0;
        bool dead = false;
        /// Shots fired since the start, and the rounds they have, in their weapons and carried.
        int shots = 0;
        int rounds = 0;
        /// The house's menace and the player's fear, from 0 to 1, in a game whose house has a mind.
        std::optional<float> menace;
        std::optional<float> fear;
    };

    PlaytestLog(PlaytestLog&&) noexcept = default;
    PlaytestLog& operator=(PlaytestLog&&) noexcept = default;
    PlaytestLog(const PlaytestLog&) = delete;
    PlaytestLog& operator=(const PlaytestLog&) = delete;
    ~PlaytestLog() = default;

    /// Opens a new file in a directory, which it makes, named after the time.
    [[nodiscard]] static daidalos::core::Result<PlaytestLog> Begin(const std::filesystem::path& directory,
                                                                   const Start& start, std::span<const MapRoom> rooms);

    /// A frame of play, not of a pause.
    void Update(const Moment& moment, float delta);
    /// How it ended: "escaped", "bot". A death is written as it happens. Nothing after the first.
    void End(std::string_view how);

    [[nodiscard]] const std::filesystem::path& File() const { return m_file; }

private:
    PlaytestLog() = default;

    void Event(std::string_view what, const Moment& moment, std::string_view more = {});

    std::filesystem::path m_file;
    std::ofstream m_stream;
    double m_seconds = 0.0;
    double m_nextLook = 0.0;
    std::optional<int> m_health;
    int m_shots = 0;
    bool m_dead = false;
    bool m_ended = false;
};

} // namespace game
