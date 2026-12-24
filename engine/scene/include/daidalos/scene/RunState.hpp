// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <functional>
#include <map>
#include <string>

namespace daidalos::scene {

class Scene;

/// Adds where everything in a scene is, for comparing two runs of it (ADR-0205): a hash per entity at the top of a
/// hierarchy, of its place and of all under it, so that a creature's bones are one value. What the renderer or the
/// sound makes of the scene is not in it: neither is the same twice.
void DescribeState(Scene& scene, std::map<std::string, std::string, std::less<>>& state);

} // namespace daidalos::scene
