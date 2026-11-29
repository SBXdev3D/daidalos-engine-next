// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Manor.hpp"

#include "Game.hpp"

namespace manor {

game::GameIdentity Identity() {
    return {.prefix = "manor",
            .title = "The Manor",
            .level = "Manor/TestRoom.level.json",
            .opening = "",
            .gear = "Factory/gear.png",
            .textDirectory = "Manor",
            .saves = "saves/manor"};
}

std::unique_ptr<game::Rules> MakeRules() {
    // The factory's weapons and effects, until the manor has its own (Phase 25).
    return sandbox::MakeFactoryRules(Identity(), "Factory");
}

} // namespace manor
