// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/LightAnimation.hpp>

#include <cstddef>
#include <string>
#include <vector>

#include "Carrier.hpp"

// A house's power (ADR-0216): a fuse box feeds its wings, each a few of the circuits that the switches cut (ADR-0183).
namespace game {

/// A fuse box, from an entity tagged "fuse_box": "wings" names its wings in the order in which they are lit, and each
/// wing's own tag its circuits. A fuse goes into the next empty way, whichever fuse it is: there is no choice.
struct FuseBox {
    struct Wing {
        std::string id;
        std::vector<std::string> circuits;
    };
    /// The item it takes, as in an inventory.
    std::string item;
    std::vector<Wing> wings;
    /// The fuses in it: the wings before this one are fed.
    std::size_t fuses = 0;

    [[nodiscard]] bool Full() const { return fuses >= wings.size(); }
};

/// A fuse seen in the box once it is there, the first from 0: an entity tagged "fuse_in_box".
struct FuseInBox {
    std::size_t way = 0;
};

[[nodiscard]] FuseBox MakeFuseBox(const daidalos::scene::Tags& tags);

/// Whether someone has a fuse for a box, and the box a way for it.
[[nodiscard]] bool CanPutFuse(const FuseBox& box, const Carrier& carrier);

/// Takes a fuse from who carries it and puts it into the box. Returns the wing that is fed from then on, or null when
/// there is no fuse or no way left.
const FuseBox::Wing* PutFuse(FuseBox& box, Carrier& carrier);

/// Feeds the circuits of the wings whose fuses are in the box, and those only, from a time on.
void Feed(const FuseBox& box, daidalos::scene::PowerCircuits& power, double seconds);

} // namespace game
