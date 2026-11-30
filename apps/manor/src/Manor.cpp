// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Manor.hpp"

#include "Game.hpp"

namespace manor {

game::GameIdentity Identity() {
    return {.prefix = "manor",
            .title = "The Manor",
            .level = "Manor/Manor.level.json",
            .opening = "",
            .gear = "Factory/gear.png",
            .textDirectory = "Manor",
            .saves = "saves/manor"};
}

std::unique_ptr<game::Rules> MakeRules() {
    // The factory's weapons and effects, until the manor has its own (Phase 25).
    // The house's sound paths are baked once and kept beside its level (ADR-0141).
    return sandbox::MakeFactoryRules(Identity(), {.content = "Factory", .cachePaths = true});
}

} // namespace manor
