// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Controls.hpp"

#include <array>

namespace sandbox {

namespace {

using namespace daidalos;
using input::ActionMap;
using platform::GamepadAxis;
using platform::GamepadButton;
using platform::Key;

// clang-format off
constexpr std::array kControls{
    Control{"move_forward", MoveForward,      ControlRole::Positive, "W",         ""},
    Control{"move_back",    MoveForward,      ControlRole::Negative, "S",         ""},
    Control{"move_left",    MoveRight,        ControlRole::Negative, "A",         ""},
    Control{"move_right",   MoveRight,        ControlRole::Positive, "D",         ""},
    Control{"jump",         Jump,             ControlRole::Button,   "Space",     "PadSouth"},
    Control{"crouch",       Crouch,           ControlRole::Button,   "C",         "PadEast"},
    Control{"run",          Run,              ControlRole::Button,   "LeftShift", "PadLeftShoulder"},
    Control{"interact",     Interact,         ControlRole::Button,   "E",         "PadWest"},
    Control{"flashlight",   ToggleFlashlight, ControlRole::Button,   "F",         "PadNorth"},
    Control{"fire",         Fire,             ControlRole::Button,   "MouseLeft", ""},
    Control{"reload",       Reload,           ControlRole::Button,   "R",         "PadRightShoulder"},
    Control{"next_weapon",  NextWeapon,       ControlRole::Button,   "Q",         "PadDpadUp"},
    Control{"handgun",      SelectHandgun,    ControlRole::Button,   "Digit1",    "PadDpadLeft"},
    Control{"rifle",        SelectRifle,      ControlRole::Button,   "Digit2",    "PadDpadRight"},
    Control{"quick_save",   QuickSave,        ControlRole::Button,   "F6",        ""},
    Control{"quick_load",   QuickLoad,        ControlRole::Button,   "F9",        ""},
    Control{"photo_mode",   Photograph,       ControlRole::Button,   "P",         "PadRightStick"},
};
// clang-format on

} // namespace

std::span<const Control> Controls() {
    return kControls;
}

void RegisterControls(core::CVarRegistry& cvars) {
    game::RegisterControls(cvars, kControls);
}

std::vector<std::pair<std::string, std::string>> Rebind(const core::CVarRegistry& cvars, const Control& control,
                                                        const ActionMap::Button& button) {
    return game::Rebind(cvars, kControls, control, button);
}

ActionMap MakeActions(const core::CVarRegistry& cvars, bool backOpensMenu) {
    ActionMap actions;
    game::BindControls(actions, cvars, kControls);
    // Fixed: the sticks and the trigger, the menu, the mouse's capture and the restart.
    actions.BindAxis(MoveForward, GamepadAxis::LeftY);
    actions.BindAxis(MoveRight, GamepadAxis::LeftX);
    actions.BindAxis(FireTrigger, GamepadAxis::RightTrigger);
    actions.Bind(Menu, Key::Escape);
    actions.Bind(Menu, GamepadButton::Start);
    if (backOpensMenu) {
        actions.Bind(Menu, GamepadButton::Back);
    }
    actions.Bind(MenuBack, GamepadButton::East);
    actions.Bind(ToggleMouse, Key::Tab);
    actions.Bind(Restart, Key::F5);
    return actions;
}

} // namespace sandbox
