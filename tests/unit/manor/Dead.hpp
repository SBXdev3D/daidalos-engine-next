// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Animation.hpp>

#include <memory>
#include <string>

namespace manor_test {

/// The clips of one of the manor's characters, as its model holds them; a failure and nothing if it cannot be read.
std::shared_ptr<const daidalos::animation::ClipSet> ClipsOf(const std::string& name);

} // namespace manor_test
