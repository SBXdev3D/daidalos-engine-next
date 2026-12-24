// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/Playtest.hpp>
#include <gtest/gtest.h>

#include <array>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using game::PlaytestLog;

namespace {

std::vector<std::string> LinesOf(const std::filesystem::path& file) {
    std::ifstream stream(file);
    std::vector<std::string> lines;
    for (std::string line; std::getline(stream, line);) {
        lines.push_back(line);
    }
    return lines;
}

std::size_t With(const std::vector<std::string>& lines, std::string_view text) {
    std::size_t count = 0;
    for (const std::string& line : lines) {
        count += line.find(text) != std::string::npos ? 1U : 0U;
    }
    return count;
}

} // namespace

// What a playtest leaves (ADR-0209), as scripts/view_playtests.py reads it.
TEST(PlaytestTest, ARunIsWrittenAsItHappens) {
    const std::filesystem::path directory = std::filesystem::path(testing::TempDir()) / "daidalos-playtests";
    std::filesystem::remove_all(directory);
    const std::array rooms{
        game::MapRoom{.id = "The \"hall\"", .floors = {0, 1}, .low = {-4.0f, 0.0f, -6.0f}, .high = {4.0f, 6.0f, 0.0f}}};
    auto log = PlaytestLog::Begin(directory, {.game = "manor", .version = "0.9.0", .difficulty = "hard"}, rooms);
    ASSERT_TRUE(log.has_value());
    PlaytestLog::Moment moment{
        .feet = {1.0f, 0.0f, -2.0f}, .room = "Hall", .health = 80, .rounds = 15, .menace = 0.25f};
    for (int frame = 0; frame < 30; ++frame) {
        log->Update(moment, 0.1f);
    }
    moment.shots = 2;
    moment.health = 55;
    log->Update(moment, 0.1f);
    moment.health = 0;
    moment.dead = true;
    log->Update(moment, 0.1f);
    log->Update(moment, 0.1f);
    // Before it is closed: a crash loses nothing.
    const std::vector<std::string> lines = LinesOf(log->File());
    ASSERT_FALSE(lines.empty());
    EXPECT_NE(lines.front().find(R"("id":"The \"hall\"","floors":[0,1],"low":[-4.00,0.00,-6.00])"), std::string::npos);
    // Where she is, once a second; and each thing that happened, once.
    EXPECT_GE(With(lines, R"("menace":0.250)"), 3U);
    EXPECT_LE(With(lines, R"("menace":0.250)"), 4U);
    EXPECT_EQ(With(lines, R"("event":"shot")"), 2U);
    EXPECT_EQ(With(lines, R"("event":"hurt")"), 2U);
    EXPECT_EQ(With(lines, R"("by":25)"), 1U);
    EXPECT_EQ(With(lines, R"("event":"died")"), 1U);
    log->End("escaped");
    log->Update({.shots = 9}, 5.0f);
    EXPECT_EQ(LinesOf(log->File()).size(), lines.size() + 1);

    // A second run in the same second has its own file.
    const auto other = PlaytestLog::Begin(directory, {}, {});
    ASSERT_TRUE(other.has_value());
    EXPECT_NE(other->File(), log->File());
}
