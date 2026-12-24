// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/app/FrameLog.hpp>
#include <daidalos/core/Error.hpp>

#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include <cstddef>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

using namespace daidalos;

namespace {

app::FrameSample Frame(double milliseconds, double gpu = 5.0, float scale = 1.0f) {
    return {.frameMilliseconds = milliseconds, .gpuMilliseconds = gpu, .renderScale = scale};
}

} // namespace

TEST(FrameLogTest, NoFramesSumUpToNothing) {
    const app::FrameSummary summary = app::Summarize({}, 16.667);
    EXPECT_EQ(summary.frames, 0U);
    EXPECT_DOUBLE_EQ(summary.meanFps, 0.0);
    EXPECT_DOUBLE_EQ(summary.lowFps, 0.0);
    EXPECT_DOUBLE_EQ(summary.overBudget, 0.0);
}

TEST(FrameLogTest, EvenFramesGiveTheirRateAndNoneIsLate) {
    const std::vector<app::FrameSample> frames(600, Frame(10.0, 8.0, 0.8f));
    const app::FrameSummary summary = app::Summarize(frames, 1000.0 / 60.0);
    EXPECT_EQ(summary.frames, 600U);
    EXPECT_NEAR(summary.seconds, 6.0, 1e-9);
    EXPECT_NEAR(summary.meanFps, 100.0, 1e-9);
    EXPECT_NEAR(summary.lowFps, 100.0, 1e-9);
    EXPECT_DOUBLE_EQ(summary.overBudget, 0.0);
    EXPECT_NEAR(summary.meanGpuMilliseconds, 8.0, 1e-9);
    EXPECT_NEAR(summary.highGpuMilliseconds, 8.0, 1e-9);
    EXPECT_FLOAT_EQ(summary.meanRenderScale, 0.8f);
    EXPECT_FLOAT_EQ(summary.lowestRenderScale, 0.8f);
}

TEST(FrameLogTest, TheSlowestHundredthIsTakenTogetherAndLateFramesAreCounted) {
    // 198 frames at 10 ms and 2 at 50 ms: the slowest hundredth is those two.
    std::vector<app::FrameSample> frames(198, Frame(10.0, 6.0));
    frames.push_back(Frame(50.0, 30.0, 0.5f));
    frames.push_back(Frame(50.0, 30.0, 0.5f));
    const app::FrameSummary summary = app::Summarize(frames, 1000.0 / 60.0);
    EXPECT_NEAR(summary.seconds, 2.08, 1e-9);
    EXPECT_NEAR(summary.meanFps, 200.0 / 2.08, 1e-6);
    EXPECT_NEAR(summary.lowFps, 20.0, 1e-9);
    EXPECT_NEAR(summary.overBudget, 0.01, 1e-9);
    // 99 frames in 100 stay under: the 198th of 200 in order is still a quick one.
    EXPECT_NEAR(summary.highGpuMilliseconds, 6.0, 1e-9);
    EXPECT_FLOAT_EQ(summary.lowestRenderScale, 0.5f);
    EXPECT_NEAR(summary.meanRenderScale, (198.0 + 1.0) / 200.0, 1e-6);
}

TEST(FrameLogTest, AFrameHeldToTheBudgetIsNotLate) {
    // The display holds frames to 16.7 ms, and they land a little on either side of it.
    std::vector<app::FrameSample> frames;
    for (int index = 0; index < 100; ++index) {
        frames.push_back(Frame(index % 2 == 0 ? 16.2 : 17.2));
    }
    EXPECT_DOUBLE_EQ(app::Summarize(frames, 1000.0 / 60.0).overBudget, 0.0);
    frames.push_back(Frame(18.5));
    EXPECT_GT(app::Summarize(frames, 1000.0 / 60.0).overBudget, 0.0);
}

TEST(FrameLogTest, FewFramesStillHaveASlowestOne) {
    const std::vector<app::FrameSample> frames{Frame(10.0), Frame(20.0), Frame(40.0)};
    const app::FrameSummary summary = app::Summarize(frames, 1000.0 / 60.0);
    EXPECT_NEAR(summary.lowFps, 25.0, 1e-9);
    EXPECT_NEAR(summary.highGpuMilliseconds, 5.0, 1e-9);
}

TEST(FrameLogTest, TheSummaryIsOneLine) {
    const std::vector<app::FrameSample> frames(100, Frame(10.0, 8.0, 0.75f));
    const std::string line = app::Describe(app::Summarize(frames, 1000.0 / 60.0), 1000.0 / 60.0);
    EXPECT_EQ(line.find('\n'), std::string::npos);
    EXPECT_NE(line.find("100 frames"), std::string::npos) << line;
    EXPECT_NE(line.find("100.0 fps"), std::string::npos) << line;
    EXPECT_NE(line.find("render scale 0.75"), std::string::npos) << line;
}

TEST(FrameLogTest, TheFileHasAHeaderAndALineForEachFrame) {
    // Beside the test, where it runs: a place of its own, not one every user of the machine can write to.
    const std::filesystem::path directory = std::filesystem::current_path() / "daidalos_frame_log_test";
    const std::filesystem::path file = directory / "nested" / "frames.csv";
    std::filesystem::remove_all(directory);
    std::vector<app::FrameSample> frames{Frame(10.0, 8.0, 0.75f), Frame(12.5, 9.25, 1.0f)};
    frames[1].seconds = 0.0125;
    frames[1].eye = glm::vec3(1.5f, -2.0f, 30.25f);
    frames[1].fixedSteps = 2;
    frames[1].fixedMilliseconds = 1.5;
    frames[1].updateMilliseconds = 3.25;
    frames[1].renderMilliseconds = 7.0;
    ASSERT_TRUE(app::WriteFrameLog(file, frames).has_value());

    std::ifstream in(file);
    std::vector<std::string> lines;
    for (std::string line; std::getline(in, line);) {
        lines.push_back(line);
    }
    ASSERT_EQ(lines.size(), 3U);
    EXPECT_EQ(lines[0], "seconds,frame_ms,gpu_ms,render_scale,x,y,z,fixed_steps,fixed_ms,update_ms,render_ms");
    EXPECT_EQ(lines[1], "0.0000,10.000,8.000,0.750,0.00,0.00,0.00,0,0.000,0.000,0.000");
    EXPECT_EQ(lines[2], "0.0125,12.500,9.250,1.000,1.50,-2.00,30.25,2,1.500,3.250,7.000");
    in.close();
    std::filesystem::remove_all(directory);

    // The parts of each, a column each, whichever frame met them (ADR-0206).
    app::PartNames names;
    frames[0].parts = {{names.Of("cpu", "Update"), 2.0f}, {names.Of("cpu", "Update"), 1.0f}};
    frames[1].parts = {{names.Of("gpu", "Fog, high"), 0.5f}};
    ASSERT_TRUE(app::WriteFrameLog(file, frames, names).has_value());
    std::ifstream parts(file);
    lines.clear();
    for (std::string line; std::getline(parts, line);) {
        lines.push_back(line);
    }
    ASSERT_EQ(lines.size(), 3U);
    EXPECT_TRUE(lines[0].ends_with(",render_ms,cpu Update,gpu Fog  high")) << lines[0];
    EXPECT_TRUE(lines[1].ends_with(",3.000,0.000")) << lines[1];
    EXPECT_TRUE(lines[2].ends_with(",0.000,0.500")) << lines[2];
    parts.close();
    std::filesystem::remove_all(directory);

    // A place that cannot be written says so: a directory is not a file.
    std::filesystem::create_directories(directory);
    const core::Result<void> onDirectory = app::WriteFrameLog(directory, frames);
    EXPECT_FALSE(onDirectory.has_value());
    if (!onDirectory) {
        EXPECT_EQ(onDirectory.error().code, core::ErrorCode::IoError);
    }
    std::filesystem::remove_all(directory);
}

TEST(FrameLogTest, TimesAreToldLongestFirstWithoutTheSmall) {
    const std::string text =
        app::DescribeTimes("Main", {{"Small", 5.0}, {"Decoding", 6000.0}, {"Pipelines", 2500.0}}, 10000.0);
    EXPECT_TRUE(text.starts_with("Main: 8.5 s timed of 10.0\n")) << text;
    EXPECT_LT(text.find("6.00 s  Decoding"), text.find("2.50 s  Pipelines")) << text;
    EXPECT_EQ(text.find("Small"), std::string::npos) << text;
}
