// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/Playtest.hpp>

#include <chrono>
#include <format>
#include <system_error>
#include <utility>

namespace game {

using namespace daidalos;

namespace {

[[nodiscard]] std::string Quoted(std::string_view text) {
    std::string quoted = "\"";
    for (const char letter : text) {
        if (letter == '"' || letter == '\\') {
            quoted += '\\';
            quoted += letter;
        } else if (static_cast<unsigned char>(letter) < 0x20U) {
            quoted += std::format("\\u{:04x}", static_cast<unsigned>(letter));
        } else {
            quoted += letter;
        }
    }
    return quoted + "\"";
}

[[nodiscard]] std::string Place(const glm::vec3& place) {
    return std::format("[{:.2f},{:.2f},{:.2f}]", place.x, place.y, place.z);
}

} // namespace

core::Result<PlaytestLog> PlaytestLog::Begin(const std::filesystem::path& directory, const Start& start,
                                             std::span<const MapRoom> rooms) {
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    PlaytestLog log;
    // Two in one second are two files.
    const std::string name = std::format("{:%Y%m%d-%H%M%S}", now);
    log.m_file = directory / (name + ".jsonl");
    for (int again = 2; std::filesystem::exists(log.m_file, error); ++again) {
        log.m_file = directory / std::format("{}-{}.jsonl", name, again);
    }
    log.m_stream.open(log.m_file, std::ios::binary | std::ios::trunc);
    std::string list;
    for (const MapRoom& room : rooms) {
        std::string floors;
        for (const int floor : room.floors) {
            floors += std::format("{}{}", floors.empty() ? "" : ",", floor);
        }
        list += std::format("{}{{\"id\":{},\"floors\":[{}],\"low\":{},\"high\":{}}}", list.empty() ? "" : ",",
                            Quoted(room.id), floors, Place(room.low), Place(room.high));
    }
    log.m_stream << std::format("{{\"playtest\":1,\"game\":{},\"version\":{},\"level\":{},\"difficulty\":{},"
                                "\"started\":\"{:%FT%TZ}\",\"bot\":{},\"continued\":{},\"rooms\":[{}]}}\n",
                                Quoted(start.game), Quoted(start.version), Quoted(start.level),
                                Quoted(start.difficulty), now, start.bot, start.continued, list)
                 << std::flush;
    if (!log.m_stream.good()) {
        return core::MakeError(core::ErrorCode::IoError, "game",
                               std::format("Cannot write a playtest to '{}'", log.m_file.string()));
    }
    return log;
}

void PlaytestLog::Event(std::string_view what, const Moment& moment, std::string_view more) {
    m_stream << std::format("{{\"t\":{:.2f},\"event\":{},\"at\":{},\"room\":{}{}}}\n", m_seconds, Quoted(what),
                            Place(moment.feet), Quoted(moment.room), more)
             << std::flush;
}

void PlaytestLog::Update(const Moment& moment, float delta) {
    if (m_ended) {
        return;
    }
    m_seconds += delta;
    for (; m_shots < moment.shots; ++m_shots) {
        Event("shot", moment);
    }
    if (m_health.has_value() && moment.health < *m_health) {
        Event("hurt", moment, std::format(",\"by\":{}", *m_health - moment.health));
    }
    m_health = moment.health;
    if (moment.dead && !std::exchange(m_dead, moment.dead)) {
        Event("died", moment);
    }
    if (moment.dead || m_seconds < m_nextLook) {
        return;
    }
    m_nextLook = m_seconds + 1.0;
    std::string more;
    if (moment.menace.has_value()) {
        more += std::format(",\"menace\":{:.3f}", *moment.menace);
    }
    if (moment.fear.has_value()) {
        more += std::format(",\"fear\":{:.3f}", *moment.fear);
    }
    m_stream << std::format("{{\"t\":{:.2f},\"at\":{},\"room\":{},\"health\":{},\"rounds\":{}{}}}\n", m_seconds,
                            Place(moment.feet), Quoted(moment.room), moment.health, moment.rounds, more)
             << std::flush;
}

void PlaytestLog::End(std::string_view how) {
    if (!std::exchange(m_ended, true)) {
        m_stream << std::format("{{\"t\":{:.2f},\"end\":{}}}\n", m_seconds, Quoted(how)) << std::flush;
    }
}

} // namespace game
