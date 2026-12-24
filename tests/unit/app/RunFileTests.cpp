// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/app/InputScript.hpp>
#include <daidalos/app/RunFile.hpp>
#include <daidalos/core/Error.hpp>

#include <gtest/gtest.h>

#include <filesystem>
#include <string>
#include <vector>

#include "../support/Mutations.hpp"

using namespace daidalos;

namespace {

app::RunStart Start() {
    return {.game = "manor",
            .version = "1.2.3",
            .seed = 4000000000U,
            .window = {1280, 720},
            .facts = {{"level", "A house/Its level.json"}, {"empty", ""}},
            .settings = {{"input.mouse_sensitivity", "0.0025"}, {"a.path", "C:\\new\\rooms"}},
            .save = "daidalos-save 2\nplayer.name = Two  spaces \\ and a slash\n"};
}

std::vector<platform::Event> EveryEvent() {
    const platform::GamepadId pad{3};
    return {platform::KeyPressed{.key = platform::Key::W},
            platform::KeyReleased{.key = platform::Key::RightSuper},
            platform::MouseMoved{.position = {0.1f, 719.9999f}, .delta = {-1.0f / 3.0f, 1e-7f}},
            platform::MouseButtonPressed{.button = platform::MouseButton::X2, .position = {5.0f, 6.5f}},
            platform::MouseButtonReleased{.button = platform::MouseButton::Left, .position = {5.0f, 6.5f}},
            platform::MouseWheelScrolled{.delta = {0.0f, -1.25f}},
            platform::GamepadConnected{pad},
            platform::GamepadAxisMoved{.gamepad = pad, .axis = platform::GamepadAxis::RightTrigger, .value = 0.7f},
            platform::GamepadButtonPressed{.gamepad = pad, .button = platform::GamepadButton::DpadRight},
            platform::GamepadButtonReleased{.gamepad = pad, .button = platform::GamepadButton::South},
            platform::GamepadDisconnected{pad},
            platform::WindowFocusLost{}};
}

class RunFileTest : public testing::Test {
protected:
    /// The file of a run of three frames, looked at after the first and the last.
    std::string Written(bool ends) {
        core::Result<app::RunWriter> writer = app::RunWriter::Create(m_file, Start());
        EXPECT_TRUE(writer.has_value());
        writer->Frame(EveryEvent(), 1.0 / 3.0);
        writer->State({{"player.health", "80"}, {"zombie.Old cook#0.feet", "1 2 3"}, {"crate", "a"}});
        writer->Frame({}, 0.0);
        writer->Frame({platform::KeyPressed{.key = platform::Key::A, .repeat = true}, platform::WindowRestored{}},
                      0.016);
        writer->State({{"player.health", "75"}, {"zombie.Old cook#0.feet", "1 2 3"}, {"door", "open"}});
        if (ends) {
            writer->End();
        }
        EXPECT_TRUE(writer->Good());
        return testing_support::TextOf(m_file);
    }

    std::filesystem::path m_file = std::filesystem::path(DAI_TEST_OUTPUT_DIR) / "runs" / "written.run";
};

} // namespace

TEST_F(RunFileTest, ReadsBackExactlyWhatWasWritten) {
    const core::Result<app::RecordedRun> run = app::RecordedRun::Parse(Written(true));
    ASSERT_TRUE(run.has_value()) << core::Format(run.error());
    EXPECT_EQ(run->start, Start());
    EXPECT_TRUE(run->complete);
    ASSERT_EQ(run->frames.size(), 3U);
    EXPECT_EQ(run->frames[0].events, EveryEvent());
    // To the last bit: a run played again adds these times as the first one did.
    EXPECT_EQ(run->frames[0].delta, 1.0 / 3.0);
    EXPECT_EQ(run->frames[1].delta, 0.0);
    EXPECT_EQ(run->frames[2].delta, 0.016);
    // A key's repeats and the window's own events change nothing of the input.
    EXPECT_TRUE(run->frames[2].events.empty());
    ASSERT_TRUE(run->frames[0].state.has_value());
    EXPECT_EQ(*run->frames[0].state,
              (app::RunState{{"player.health", "80"}, {"zombie.Old cook#0.feet", "1 2 3"}, {"crate", "a"}}));
    EXPECT_FALSE(run->frames[1].state.has_value());
    // Only what changed: a value, one that came, and one that went.
    ASSERT_TRUE(run->frames[2].state.has_value());
    EXPECT_EQ(*run->frames[2].state, (app::RunState{{"player.health", "75"}, {"door", "open"}, {"crate", ""}}));
}

TEST_F(RunFileTest, ARunThatACrashCutShortKeepsItsFrames) {
    std::string text = Written(false);
    core::Result<app::RecordedRun> run = app::RecordedRun::Parse(text);
    ASSERT_TRUE(run.has_value());
    EXPECT_FALSE(run->complete);
    EXPECT_EQ(run->frames.size(), 3U);
    // In the middle of a line.
    text.resize(text.find("frame 0.016") + 8);
    run = app::RecordedRun::Parse(text);
    ASSERT_TRUE(run.has_value()) << core::Format(run.error());
    EXPECT_EQ(run->frames.size(), 2U);
}

TEST_F(RunFileTest, RefusesWhatIsNotARunOrIsFromANewerBuild) {
    EXPECT_EQ(app::RecordedRun::Parse("").error().code, core::ErrorCode::ParseError);
    EXPECT_EQ(app::RecordedRun::Parse("daidalos-save 2\n").error().code, core::ErrorCode::ParseError);
    EXPECT_EQ(app::RecordedRun::Parse("daidalos-run 2\nbegin\n").error().code, core::ErrorCode::NotSupported);
    const core::Result<app::RecordedRun> wrong = app::RecordedRun::Parse("daidalos-run 1\nbegin\nkey+ 9999\n");
    ASSERT_FALSE(wrong.has_value());
    EXPECT_NE(wrong.error().message.find("Line 3"), std::string::npos) << wrong.error().message;
    EXPECT_FALSE(app::RecordedRun::Parse("daidalos-run 1\nbegin\nframe nan\n").has_value());
    EXPECT_FALSE(app::RecordedRun::Parse("daidalos-run 1\nbegin\nframe -1\n").has_value());
    EXPECT_EQ(app::ReadRun("no/such.run").error().code, core::ErrorCode::IoError);
}

TEST_F(RunFileTest, DamagedRunsAndInputScriptsAreRefusedOrReadButNeverCrash) {
    testing_support::GiveDamaged(Written(true), [](std::string_view text) { (void)app::RecordedRun::Parse(text); });
    testing_support::GiveDamaged("# A walk\n0.5 down W\n1.0 look 40 -3 0.5\n2.5 up W\n3 tap MouseLeft\n",
                                 [](std::string_view text) {
                                     if (core::Result<app::InputScript> script = app::InputScript::Parse(text)) {
                                         std::vector<platform::Event> events;
                                         script->Advance(1.0, platform::WindowId{1}, events);
                                     }
                                 });
}
