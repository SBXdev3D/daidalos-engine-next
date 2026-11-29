// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/app/Application.hpp>
#include <daidalos/core/Error.hpp>

#include <game/Shell.hpp>

#include <memory>
#include <optional>
#include <string>

namespace sandbox {

/// How the game runs: on its own, or inside the level editor (ADR-0110).
using GameOptions = game::ShellOptions;

/// The demo game (docs/DEMO.md) as an application handler: the sandbox runs it, and the editor plays levels in its
/// own window with it.
class Game : public daidalos::app::IApplicationHandler {
public:
    [[nodiscard]] static std::unique_ptr<Game> Create(GameOptions options = {});
    /// Why the game stopped, if it failed.
    [[nodiscard]] virtual const std::optional<daidalos::core::Error>& Failure() const = 0;
};

/// The factory's own name and places in the shared game shell (ADR-0140).
[[nodiscard]] game::GameIdentity FactoryIdentity();

/// The factory's rules of the shared game shell (ADR-0140), under a game's identity. The manor plays its grey rooms
/// with them, in first person, under its own name, text, settings and saves, until its own player comes (Phase 24).
/// content is the directory of the weapons and the effects, when they are not beside the level.
[[nodiscard]] std::unique_ptr<game::Rules> MakeFactoryRules(game::GameIdentity identity = FactoryIdentity(),
                                                            std::string content = {});

} // namespace sandbox
