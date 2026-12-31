// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/math/Axes.hpp>

#include <game/world/Carrier.hpp>

#include <algorithm>
#include <cstdlib>
#include <format>
#include <utility>

namespace game {

using namespace daidalos;

namespace {

constexpr float kMessageTime = 3.0f; // Seconds.

/// The texts under "<prefix>.0", "<prefix>.1" and on, up to the first missing.
std::vector<std::string> Listed(const scene::SaveData& data, std::string_view prefix) {
    std::vector<std::string> values;
    while (const std::optional<std::string> value = data.Text(std::format("{}.{}", prefix, values.size()))) {
        values.push_back(*value);
    }
    return values;
}

void PutList(scene::SaveData& data, std::string_view prefix, const std::vector<std::string>& values) {
    for (std::size_t index = 0; index < values.size(); ++index) {
        data.Put(std::format("{}.{}", prefix, index), values[index]);
    }
}

/// An inventory slot by slot: "id*count".
void PutInventory(scene::SaveData& data, std::string_view prefix, const Inventory& inventory) {
    data.Put(std::format("{}.slots", prefix), static_cast<double>(inventory.Capacity()));
    for (std::size_t slot = 0; slot < inventory.Capacity(); ++slot) {
        const ItemStack& stack = inventory.Slots()[slot];
        if (!stack.Empty()) {
            data.Put(std::format("{}.slot.{}", prefix, slot), std::format("{}*{}", stack.id, stack.count));
        }
    }
}

Inventory ReadSlots(const scene::SaveData& data, std::string_view prefix, std::size_t least) {
    Inventory inventory(
        std::max(static_cast<std::size_t>(data.Number(std::format("{}.slots", prefix)).value_or(0.0)), least));
    for (std::size_t slot = 0; slot < inventory.Capacity(); ++slot) {
        const std::optional<std::string> text = data.Text(std::format("{}.slot.{}", prefix, slot));
        const std::size_t star = text.has_value() ? text->rfind('*') : std::string::npos;
        if (star != std::string::npos) {
            inventory.Set(slot,
                          {.id = text->substr(0, star), .count = std::max(std::atoi(text->c_str() + star + 1), 1)});
        }
    }
    return inventory;
}

} // namespace

void Say(Carrier& carrier, std::string message) {
    Say(carrier, std::move(message), kMessageTime);
}

void Say(Carrier& carrier, std::string message, float seconds) {
    if (carrier.messageTime <= 0.0f || carrier.message != message) {
        carrier.messageAge = 0.0f;
    }
    carrier.message = std::move(message);
    carrier.messageTime = seconds;
}

bool Meets(const Carrier& carrier, std::string_view need) {
    constexpr std::string_view kFile = "file:";
    if (need.starts_with(kFile)) {
        return std::ranges::find(carrier.files, need.substr(kFile.size())) != carrier.files.end();
    }
    return carrier.inventory.has_value() ? carrier.inventory->Has(need) : HasKey(carrier, KeyName(need));
}

std::string LockItem(std::string_view lock) {
    return FindItem(lock) != nullptr ? std::string(lock) : "key." + std::string(lock);
}

std::string RevealHidden(Carrier& carrier, std::size_t slot) {
    if (!carrier.inventory.has_value() || slot >= carrier.inventory->Capacity()) {
        return {};
    }
    Inventory& bag = *carrier.inventory;
    const ItemDef* item = FindItem(bag.Slots()[slot].id);
    if (item == nullptr || !item->reveal.has_value()) {
        return {};
    }
    const Reveal& reveal = *item->reveal;
    std::string_view message = reveal.message;
    bag.Set(slot, {.id = std::string(reveal.becomes), .count = 1});
    if (!reveal.also.empty() && bag.Add(reveal.also, 1) > 0) {
        static_cast<void>(carrier.box.Add(reveal.also, 1));
        message = reveal.messageToBox;
    }
    carrier.keys = bag.Keys();
    return std::string(message);
}

bool InSafeRoom(const Carrier& carrier, const glm::vec3& point) {
    const MapRoom* room = RoomAt(carrier.mapRooms, point);
    return room != nullptr && room->safe;
}

const MapRoom* RoomOf(const Carrier& carrier) {
    return RoomAt(carrier.mapRooms, carrier.feet + (math::kUp * 0.5f));
}

void VisitRoom(Carrier& carrier) {
    if (const MapRoom* room = RoomOf(carrier);
        room != nullptr && std::ranges::find(carrier.visitedRooms, room->id) == carrier.visitedRooms.end()) {
        carrier.visitedRooms.push_back(room->id);
    }
}

void SaveCarrier(const Carrier& carrier, scene::SaveData& data) {
    data.Put("player.items", static_cast<double>(carrier.items));
    PutList(data, "player.key", carrier.keys);
    // The rooms been in, and the floors' maps found (ADR-0151).
    PutList(data, "player.room", carrier.visitedRooms);
    for (std::size_t index = 0; index < carrier.maps.size(); ++index) {
        data.Put(std::format("player.map.{}", index), static_cast<double>(carrier.maps[index]));
    }
    // The files read (ADR-0166).
    PutList(data, "player.file", carrier.files);
    // The inventory and the item box (ADR-0150).
    if (carrier.inventory.has_value()) {
        PutInventory(data, "player.inventory", *carrier.inventory);
        PutInventory(data, "player.box", carrier.box);
    }
}

bool LoadCarrier(Carrier& carrier, const scene::SaveData& data) {
    carrier.items = static_cast<int>(data.Number("player.items").value_or(carrier.items));
    carrier.keys = Listed(data, "player.key");
    carrier.visitedRooms = Listed(data, "player.room");
    carrier.maps.clear();
    while (const std::optional<double> floor = data.Number(std::format("player.map.{}", carrier.maps.size()))) {
        carrier.maps.push_back(static_cast<int>(*floor));
    }
    carrier.files = Listed(data, "player.file");
    if (!carrier.inventory.has_value() || !data.Has("player.inventory.slots")) {
        return false;
    }
    carrier.inventory = ReadSlots(data, "player.inventory", kStartSlots);
    carrier.inventory->Grow(SavedSlots(carrier.inventory->Capacity()) - carrier.inventory->Capacity());
    carrier.box = ReadSlots(data, "player.box", kBoxSlots);
    return true;
}

} // namespace game
