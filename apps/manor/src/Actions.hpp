// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/input/ActionMap.hpp>

namespace manor {

/// The manor's own actions (ADR-0145), after the factory's: aiming, the quick turn, and for the view from behind
/// the camera's shoulder. AimTrigger is the gamepad's left trigger.
enum ManorAction : daidalos::input::Action {
    Aim = 64,
    SwapShoulder,
    QuickTurn,
    AimTrigger,
    /// The inventory's screen (ADR-0150), and the map's (ADR-0151).
    OpenInventory,
    OpenMap,
};

} // namespace manor
