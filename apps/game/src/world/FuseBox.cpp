// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/world/FuseBox.hpp>
#include <game/world/TagValues.hpp>

#include <utility>

namespace game {

using namespace daidalos;

FuseBox MakeFuseBox(const scene::Tags& tags) {
    FuseBox box{.item = std::string(tags.Value("item"))};
    for (std::string& wing : Words(tags.Value("wings"))) {
        std::vector<std::string> circuits = Words(tags.Value(wing));
        box.wings.push_back({.id = std::move(wing), .circuits = std::move(circuits)});
    }
    return box;
}

bool CanPutFuse(const FuseBox& box, const Carrier& carrier) {
    return !box.Full() && carrier.inventory.has_value() && carrier.inventory->Has(box.item);
}

const FuseBox::Wing* PutFuse(FuseBox& box, Carrier& carrier) {
    if (!CanPutFuse(box, carrier) || carrier.inventory->Take(box.item, 1) != 1) {
        return nullptr;
    }
    return &box.wings[box.fuses++];
}

void Feed(const FuseBox& box, scene::PowerCircuits& power, double seconds) {
    for (std::size_t wing = 0; wing < box.wings.size(); ++wing) {
        for (const std::string& circuit : box.wings[wing].circuits) {
            power.Supply(circuit, wing < box.fuses, seconds);
        }
    }
}

} // namespace game
