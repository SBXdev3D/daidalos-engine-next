// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/app/InputScript.hpp>
#include <daidalos/core/Error.hpp>
#include <daidalos/input/InputState.hpp>

#include <gtest/gtest.h>

#include <string_view>
#include <variant>
#include <vector>

using namespace daidalos;

namespace {

constexpr platform::WindowId kWindow{7};

app::InputScript Script(std::string_view text) {
    core::Result<app::InputScript> script = app::InputScript::Parse(text);
    EXPECT_TRUE(script.has_value()) << (script.has_value() ? "" : core::Format(script.error()));
    return script.has_value() ? std::move(*script) : app::InputScript{};
}

/// A frame of the script, as the application plays it into the input's state.
void Frame(app::InputScript& script, input::InputState& input, double delta) {
    std::vector<platform::Event> events;
    script.Advance(delta, kWindow, events);
    input.BeginFrame();
    for (const platform::Event& event : events) {
        input.Process(event);
    }
}

} // namespace

TEST(InputScriptTest, AControlIsHeldFromItsDownToItsUp) {
    app::InputScript script = Script("0.5 down W\n1.0 up W\n");
    input::InputState input;
    Frame(script, input, 0.25);
    EXPECT_FALSE(input.IsDown(platform::Key::W));
    Frame(script, input, 0.25);
    EXPECT_TRUE(input.IsDown(platform::Key::W));
    EXPECT_TRUE(input.WasPressed(platform::Key::W));
    Frame(script, input, 0.25);
    EXPECT_TRUE(input.IsDown(platform::Key::W));
    EXPECT_FALSE(input.WasPressed(platform::Key::W));
    EXPECT_FALSE(script.Done());
    Frame(script, input, 0.25);
    EXPECT_FALSE(input.IsDown(platform::Key::W));
    EXPECT_TRUE(script.Done());
    EXPECT_DOUBLE_EQ(script.Length(), 1.0);
}

TEST(InputScriptTest, ATapIsLetGoATenthOfASecondLater) {
    app::InputScript script = Script("0 tap Space");
    input::InputState input;
    Frame(script, input, 0.0);
    EXPECT_TRUE(input.WasPressed(platform::Key::Space));
    Frame(script, input, 0.05);
    EXPECT_TRUE(input.IsDown(platform::Key::Space));
    Frame(script, input, 0.06);
    EXPECT_FALSE(input.IsDown(platform::Key::Space));
}

TEST(InputScriptTest, MouseButtonsAreControlsToo) {
    app::InputScript script = Script("0 down MouseRight\n0.2 up MouseRight");
    input::InputState input;
    Frame(script, input, 0.1);
    EXPECT_TRUE(input.IsDown(platform::MouseButton::Right));
    Frame(script, input, 0.1);
    EXPECT_FALSE(input.IsDown(platform::MouseButton::Right));
}

TEST(InputScriptTest, ALookGivesAllItsCountsOverItsTime) {
    app::InputScript script = Script("1.0 look 600 -80 0.5");
    input::InputState input;
    glm::vec2 moved{0.0f};
    for (int frame = 0; frame < 40; ++frame) {
        Frame(script, input, 0.05);
        const double time = 0.05 * (frame + 1);
        if (time < 0.99 || time > 1.56) {
            EXPECT_EQ(input.MouseDelta(), glm::vec2(0.0f)) << time;
        }
        moved += input.MouseDelta();
    }
    EXPECT_NEAR(moved.x, 600.0f, 1e-2f);
    EXPECT_NEAR(moved.y, -80.0f, 1e-2f);
    EXPECT_TRUE(script.Done());
}

TEST(InputScriptTest, ALookWithoutATimeTurnsAtOnce) {
    app::InputScript script = Script("0 look 100 50");
    input::InputState input;
    Frame(script, input, 0.0);
    EXPECT_EQ(input.MouseDelta(), glm::vec2(100.0f, 50.0f));
    Frame(script, input, 0.1);
    EXPECT_EQ(input.MouseDelta(), glm::vec2(0.0f));
}

TEST(InputScriptTest, EventsAreTheWindowsAndInOrderOfTime) {
    app::InputScript script = Script("# out of order\n0.3 up A   # let go\n\n0.1 down A\n0.2 down B\n");
    std::vector<platform::Event> events;
    script.Advance(1.0, kWindow, events);
    ASSERT_EQ(events.size(), 3U);
    EXPECT_EQ(std::get<platform::KeyPressed>(events[0]),
              (platform::KeyPressed{.window = kWindow, .key = platform::Key::A}));
    EXPECT_EQ(std::get<platform::KeyPressed>(events[1]),
              (platform::KeyPressed{.window = kWindow, .key = platform::Key::B}));
    EXPECT_EQ(std::get<platform::KeyReleased>(events[2]),
              (platform::KeyReleased{.window = kWindow, .key = platform::Key::A}));
}

TEST(InputScriptTest, WhatItCannotReadIsAnErrorWithItsLine) {
    for (const std::string_view text : {"soon down W", "1 press W", "1 down NoSuchKey", "1 down PadSouth", "1 look 5",
                                        "1 look 5 5 -1", "1 down W W", "-1 down W"}) {
        const core::Result<app::InputScript> script = app::InputScript::Parse(text);
        ASSERT_FALSE(script.has_value()) << text;
        EXPECT_EQ(script.error().code, core::ErrorCode::ParseError) << text;
        EXPECT_NE(script.error().message.find("line 1"), std::string::npos) << script.error().message;
    }
}

TEST(InputScriptTest, AnEmptyScriptIsDone) {
    app::InputScript script = Script("\n# nothing\n");
    EXPECT_TRUE(script.Done());
    std::vector<platform::Event> events;
    script.Advance(1.0, kWindow, events);
    EXPECT_TRUE(events.empty());
}
