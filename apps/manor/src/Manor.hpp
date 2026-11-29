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

/// The manor's rules. Until its own player and camera come (steps 24.3 to 24.5), its grey rooms are walked with the
/// factory's first-person rules, under the manor's identity.
[[nodiscard]] std::unique_ptr<game::Rules> MakeRules();

} // namespace manor
