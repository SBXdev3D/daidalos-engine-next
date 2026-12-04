// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/CVarRegistry.hpp>
#include <daidalos/input/ActionMap.hpp>
#include <daidalos/input/Bindings.hpp>

#include <game/Controls.hpp>

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace sandbox {

/// The game's actions, which the controls and fixed bindings trigger.
enum Action : daidalos::input::Action {
    MoveForward,
    MoveRight,
    Jump,
    Crouch,
    Run,
    Interact,
    ToggleFlashlight,
    Restart,
    ToggleMouse,
    /// Pauses the game, or goes back from a menu.
    Menu,
    Fire,
    /// The gamepad's trigger, which fires past half of its travel.
    FireTrigger,
    Reload,
    NextWeapon,
    SelectHandgun,
    SelectRifle,
    /// Saves the game, and loads the last save (ADR-0072).
    QuickSave,
    QuickLoad,
    /// Goes back from a menu, as Menu does, but only there: the gamepad's East.
    MenuBack,
    /// Stops the game for a photo (ADR-0077).
    Photograph,
};

using game::BindingSetting;
using game::BoundButton;
using game::Control;
using game::ControlRole;
using game::IsReserved;
using game::ShortName;

/// The controls, in the order the options list them.
[[nodiscard]] std::span<const Control> Controls();

/// Registers the controls' settings, with their defaults.
void RegisterControls(daidalos::core::CVarRegistry& cvars);

/// The settings that bind a control to a button, as name and value: its own, and, when another control of
/// the device has that button, that one's, which takes the button the control had. Nothing for a reserved
/// button, or one the control already has.
[[nodiscard]] std::vector<std::pair<std::string, std::string>> Rebind(const daidalos::core::CVarRegistry& cvars,
                                                                      const Control& control,
                                                                      const daidalos::input::ActionMap::Button& button);

/// The game's actions, from the controls' settings and the fixed bindings. The gamepad's Back opens the menu, as
/// Start does, unless a game has a screen of its own to bind it to.
[[nodiscard]] daidalos::input::ActionMap MakeActions(const daidalos::core::CVarRegistry& cvars,
                                                     bool backOpensMenu = true);

} // namespace sandbox
