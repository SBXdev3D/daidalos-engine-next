// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/Controls.hpp>
#include <gtest/gtest.h>

#include <array>

using namespace daidalos;
using game::Control;
using game::ControlRole;
using input::ActionMap;
using input::Device;
using platform::GamepadButton;
using platform::Key;

namespace {

constexpr auto kWindow = static_cast<platform::WindowId>(1);

// A game of its own, not the factory: its actions, and a table with an axis of its own (ADR-0140).
enum Action : input::Action { Walk, Turn, Aim, Fire };

constexpr std::array kControls{
    Control{"walk_forward", Walk, ControlRole::Positive, "W", ""},
    Control{"walk_back", Walk, ControlRole::Negative, "S", ""},
    Control{"turn_left", Turn, ControlRole::Negative, "Q", ""},
    Control{"turn_right", Turn, ControlRole::Positive, "E", ""},
    Control{"aim", Aim, ControlRole::Button, "MouseRight", "PadLeftShoulder"},
    Control{"fire", Fire, ControlRole::Button, "MouseLeft", "PadRightShoulder"},
};

} // namespace

TEST(GameControlsTest, AGameBindsItsOwnTableWithItsOwnAxes) {
    core::CVarRegistry cvars;
    game::RegisterControls(cvars, kControls);
    ASSERT_NE(cvars.Find("bind.key.turn_left"), nullptr);
    ASSERT_NE(cvars.Find("bind.pad.aim"), nullptr);
    ActionMap actions;
    game::BindControls(actions, cvars, kControls);
    input::InputState state;
    state.Process(platform::KeyPressed{kWindow, Key::S, false});
    state.Process(platform::KeyPressed{kWindow, Key::E, false});
    EXPECT_FLOAT_EQ(actions.Value(state, Walk), -1.0f);
    EXPECT_FLOAT_EQ(actions.Value(state, Turn), 1.0f);
    state.Process(platform::MouseButtonPressed{kWindow, platform::MouseButton::Right});
    EXPECT_TRUE(actions.WasPressed(state, Aim));
    EXPECT_FALSE(actions.WasPressed(state, Fire));
}

TEST(GameControlsTest, ARebindSwapsOnlyWithinTheGamesTable) {
    core::CVarRegistry cvars;
    game::RegisterControls(cvars, kControls);
    // Aim on the left button, which fire had: fire takes the right one.
    const auto changes = game::Rebind(cvars, kControls, kControls[4], platform::MouseButton::Left);
    ASSERT_EQ(changes.size(), 2U);
    for (const auto& [name, value] : changes) {
        ASSERT_TRUE(cvars.Set(name, value).has_value()) << name;
    }
    EXPECT_EQ(game::BoundButton(cvars, kControls[4], Device::KeyboardMouse),
              ActionMap::Button(platform::MouseButton::Left));
    EXPECT_EQ(game::BoundButton(cvars, kControls[5], Device::KeyboardMouse),
              ActionMap::Button(platform::MouseButton::Right));
    EXPECT_EQ(game::BoundButton(cvars, kControls[5], Device::Gamepad), ActionMap::Button(GamepadButton::RightShoulder));
}
