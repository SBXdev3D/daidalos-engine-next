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

/// How another game plays its levels with the factory's rules.
struct FactoryOptions {
    /// Keep the levels' sound paths baked beside them (ADR-0141).
    bool cachePaths = false;
    /// Meters a second at a walk (ADR-0144).
    float walkSpeed = 3.5f;
    float runFactor = 1.7f;
    /// What the player picks up goes in an inventory, opened on its own screen, with item boxes (ADR-0150).
    bool inventory = false;
    /// What lies in the level is taken with the action button (ADR-0180): the factory's pace takes it in passing.
    bool takeByHand = false;
    /// A light loose object is lifted with the action button, and thrown (ADR-0073).
    bool liftObjects = true;
    /// The gamepad's Back opens the menu, as Start does. A game with a screen of its own for it binds it there.
    bool backOpensMenu = true;
    /// The flashlight's candela on a full battery, for a game whose levels are exposed otherwise than the factory's;
    /// 0 for the factory's (ADR-0187).
    float flashlightCandela = 0.0f;
    /// It is worn on the chest (ADR-0239), not held in a hand.
    bool flashlightAtChest = false;
    /// The lux in which the dead see the player as plainly as they ever do, as BuildOptions::litLux (ADR-0216).
    float litLux = 100.0f;
    /// The player starts with the weapon put away, and draws it at the first zombie that hunts them (ADR-0188).
    bool startHolstered = false;
    /// The player's voice (ADR-0192): a directory under the assets with hurt_<n>.wav, die.wav and breath_run.wav. Empty
    /// for the factory's hurt.wav and die.wav, and no breath.
    std::string voice;
    /// Whether the player can jump (ADR-0192). The jump button still skips scenes when not.
    bool jumps = true;
    /// The factory's heads-up display (ADR-0193). Without it, the player's state is heard and seen in the world, and
    /// what the action button would be used on is marked where it is, with the marks below.
    bool hud = true;
    /// The marks' texture under the assets, as HudAssets::marks; empty for the button's text.
    std::string marks;
    /// The old demo's music track low under the score (ADR-0068); a game with its own sound has none (ADR-0193).
    bool demoTrack = true;
    /// The house has a mind (ADR-0194): her fear is kept, and the house's mood, which its events need (ADR-0195).
    bool house = false;
};

/// The factory's rules of the shared game shell (ADR-0140), under a game's identity. The manor plays its grey rooms
/// with them, in first person, under its own name, text, settings and saves, until its own player comes (Phase 24).
[[nodiscard]] std::unique_ptr<game::Rules> MakeFactoryRules(game::GameIdentity identity = FactoryIdentity(),
                                                            FactoryOptions options = {});

} // namespace sandbox
