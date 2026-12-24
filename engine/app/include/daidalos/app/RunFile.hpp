// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/platform/Event.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace daidalos::app {

/// What a run started from (ADR-0205): what its game needs to start the same one again.
struct RunStart {
    /// The game's name and its build's version. Another build may play a run otherwise.
    std::string game;
    std::string version;
    /// What the level's chance came from: scene::Scene::Seed was given it before the level was built.
    std::uint32_t seed = 0;
    /// The window's size in pixels: the pointer's places in the menus are in it.
    platform::Extent window;
    /// What the game itself says of its start, by name: its level, its difficulty.
    std::map<std::string, std::string, std::less<>> facts;
    /// The settings that were set, by name. Filled by the application.
    std::map<std::string, std::string, std::less<>> settings;
    /// The text of the save it goes on from; empty for a new game.
    std::string save;

    bool operator==(const RunStart&) const = default;
};

/// What a game is like at one moment, by name: values, or hashes of them. Two runs are the same when these are.
using RunState = std::map<std::string, std::string, std::less<>>;

struct RunFrame {
    /// The input of the frame, in order. The window's id is not kept.
    std::vector<platform::Event> events;
    /// Seconds since the frame before, exactly.
    double delta = 0.0;
    /// Where the state was looked at, at the end of this frame: what changed since the last time, or came, and what
    /// is no longer there, as an empty value.
    std::optional<RunState> state;
};

struct RecordedRun {
    RunStart start;
    std::vector<RunFrame> frames;
    /// Whether the file has its end. Without it, the game stopped at the last frame, as in a crash.
    bool complete = false;

    /// Reads a file's text. A last line cut short is left out, as the game that wrote it stopped there.
    [[nodiscard]] static core::Result<RecordedRun> Parse(std::string_view text);
};

[[nodiscard]] core::Result<RecordedRun> ReadRun(const std::filesystem::path& file);

/// Writes a run as it is played. Each frame is in the file before it is played, so that a crash keeps the frame that
/// made it.
class RunWriter {
public:
    RunWriter(const RunWriter&) = delete;
    RunWriter& operator=(const RunWriter&) = delete;
    RunWriter(RunWriter&&) noexcept = default;
    RunWriter& operator=(RunWriter&&) noexcept = default;
    ~RunWriter() = default;

    [[nodiscard]] static core::Result<RunWriter> Create(const std::filesystem::path& file, const RunStart& start);

    void Frame(const std::vector<platform::Event>& events, double delta);
    /// What the state is after the last frame. Only what changed since the last time is written.
    void State(const RunState& state);
    void End();
    /// False once a write failed, as on a full disk.
    [[nodiscard]] bool Good() const { return m_stream.good(); }

private:
    RunWriter() = default;

    std::ofstream m_stream;
    RunState m_last;
};

/// What changed from one state to the next: what is new or not the same, and what is gone, as an empty value.
[[nodiscard]] RunState Changes(const RunState& from, const RunState& to);

/// Whether a run keeps the event: what the game's input is made of. The rest is the window's own.
[[nodiscard]] bool RunKeeps(const platform::Event& event);

} // namespace daidalos::app
