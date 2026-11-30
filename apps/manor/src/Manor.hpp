// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <game/Shell.hpp>

#include <memory>

namespace manor {

/// The manor's name and places in the shared game shell (ADR-0140): its settings start with "manor.", its text is
/// under assets/Manor/Text, its saves in saves/manor.
[[nodiscard]] game::GameIdentity Identity();

/// The manor's rules (ADR-0144): the factory's doors, keys, pickups and stand-in monsters, with the player seen from
/// behind, under the manor's identity.
[[nodiscard]] std::unique_ptr<game::Rules> MakeRules();

} // namespace manor
