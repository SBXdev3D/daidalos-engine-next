// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/CVarRegistry.hpp>
#include <daidalos/input/ActionMap.hpp>
#include <daidalos/input/Bindings.hpp>
#include <daidalos/input/InputState.hpp>
#include <daidalos/platform/Event.hpp>

#include <game/Controls.hpp>
#include <game/Shell.hpp>
#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <set>
#include <string>

#include "Actions.hpp"
#include "Controls.hpp"
#include "Manor.hpp"

using namespace daidalos;
using input::ActionMap;
using input::Device;
using platform::GamepadButton;

namespace {

constexpr auto kPad = static_cast<platform::GamepadId>(1);

/// The manor's actions as a player who changed nothing has them.
class ManorControlsTest : public testing::Test {
protected:
    ManorControlsTest() : rules(manor::MakeRules()) {
        game::RegisterControls(cvars, rules->Controls());
        actions = rules->MakeActions(cvars);
    }

    /// What a press of one of the gamepad's buttons does.
    [[nodiscard]] input::InputState Pressed(GamepadButton button) const {
        input::InputState state;
        state.Process(platform::GamepadConnected{kPad});
        state.Process(platform::GamepadButtonPressed{kPad, button});
        return state;
    }

    core::CVarRegistry cvars;
    std::unique_ptr<game::Rules> rules;
    ActionMap actions;
};

TEST_F(ManorControlsTest, TheGamepadOpensTheInventoryAndTheMapAndNotTheMenu) {
    // The owner's report (ADR-0180): the map had no button, and the inventory's was the menu's.
    const input::InputState north = Pressed(GamepadButton::North);
    EXPECT_TRUE(actions.WasPressed(north, manor::OpenInventory));
    EXPECT_FALSE(actions.WasPressed(north, sandbox::Menu));
    EXPECT_FALSE(actions.WasPressed(north, sandbox::ToggleFlashlight));

    const input::InputState back = Pressed(GamepadButton::Back);
    EXPECT_TRUE(actions.WasPressed(back, manor::OpenMap));
    EXPECT_FALSE(actions.WasPressed(back, sandbox::Menu));
    EXPECT_FALSE(actions.WasPressed(back, manor::OpenInventory));

    EXPECT_TRUE(actions.WasPressed(Pressed(GamepadButton::Start), sandbox::Menu));
    EXPECT_TRUE(actions.WasPressed(Pressed(GamepadButton::DpadUp), sandbox::ToggleFlashlight));
    EXPECT_TRUE(actions.WasPressed(Pressed(GamepadButton::West), sandbox::Interact));
}

TEST_F(ManorControlsTest, NoTwoControlsShareAButtonOfTheGamepad) {
    std::set<std::string> taken;
    for (const game::Control& control : rules->Controls()) {
        if (const std::optional<ActionMap::Button> button = game::BoundButton(cvars, control, Device::Gamepad)) {
            EXPECT_TRUE(taken.insert(input::ButtonName(*button)).second)
                << control.id << " shares " << input::ButtonName(*button);
        }
    }
    // The menu's own, outside the table.
    EXPECT_FALSE(taken.contains(input::ButtonName(ActionMap::Button(GamepadButton::Start))));
}

TEST_F(ManorControlsTest, TheButtonsThatOpenAScreenCloseIt) {
    const game::ShellActions shell = rules->Actions();
    EXPECT_NE(std::ranges::find(shell.closeScreen, manor::OpenInventory), shell.closeScreen.end());
    EXPECT_NE(std::ranges::find(shell.closeScreen, manor::OpenMap), shell.closeScreen.end());
}

} // namespace
