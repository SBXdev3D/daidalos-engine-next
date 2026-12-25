// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/world/Inventory.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace game {

namespace {

constexpr std::string_view kKeyPrefix = "key.";

// The manor's items (ADR-0150). What is taken and used up is of its real size (ADR-0181): the models of Items/, which
// the levels lay too.
const std::array<ItemDef, 11> kItems{{
    {.id = "handgun",
     .name = "item.handgun",
     .use = ItemUse::Weapon,
     .model = "Shared/Weapons/pistol_9mm/pistol_9mm.gltf",
     .size = 0.25f,
     .turned = -25.0f,
     .tilt = 12.0f},
    {.id = "rifle",
     .name = "item.rifle",
     .use = ItemUse::Weapon,
     .model = "Shared/Props/bolt_action_rifle_7_62/bolt_action_rifle_7_62.gltf",
     .size = 0.6f,
     .turned = -25.0f,
     .tilt = 12.0f},
    {.id = "handgun_ammo",
     .name = "item.handgun_ammo",
     .stack = 60,
     .use = ItemUse::Ammo,
     .model = "Items/handgun_rounds.gltf",
     .size = 0.2f},
    {.id = "rifle_ammo",
     .name = "item.rifle_ammo",
     .stack = 20,
     .use = ItemUse::Ammo,
     .model = "Items/rifle_rounds.gltf",
     .size = 0.2f},
    {.id = "first_aid",
     .name = "item.first_aid",
     .use = ItemUse::Heal,
     .amount = 50,
     .model = "Items/first_aid.gltf",
     .size = 0.3f},
    // What frees her from a grab (ADR-0222), one use each: a blade left in the neck, and a flash that blinds a room.
    {.id = "knife",
     .name = "item.knife",
     .use = ItemUse::Defend,
     .amount = 30,
     .model = "Items/knife.gltf",
     .size = 0.3f,
     .turned = -35.0f},
    {.id = "flash_grenade",
     .name = "item.flash_grenade",
     .use = ItemUse::Defend,
     .model = "Items/flash_grenade.gltf",
     .size = 0.15f,
     .turned = -25.0f,
     .tilt = 15.0f},
    // A box with something under it (ADR-0150): the chapel's crest, and the wine cellar's key beside it (ADR-0208).
    {.id = "old_box",
     .name = "item.old_box",
     .model = "Shared/Props/metal_toolbox/metal_toolbox.gltf",
     .size = 0.3f,
     .reveal = Reveal{.side = {0.0f, -1.0f, 0.0f},
                      .within = 30.0f,
                      .becomes = "crest",
                      .message = "message.revealed.crest",
                      .also = "key.wine_cellar",
                      .messageToBox = "message.revealed.crest_to_box"},
     .kept = true,
     .turned = -30.0f,
     .tilt = 25.0f},
    {.id = "crest", .name = "item.crest", .model = "Items/crest.gltf", .size = 0.15f, .kept = true},
    // Of the box that feeds the house's wings (ADR-0216): each found lights one more, so none is thrown away.
    {.id = "fuse", .name = "item.fuse", .stack = 3, .model = "Items/fuse.gltf", .size = 0.12f, .kept = true},
    // What a save at a typewriter takes on the hard difficulty (ADR-0152).
    {.id = "ink_ribbon", .name = "item.ink_ribbon", .stack = 10, .model = "Items/ink_ribbon.gltf", .size = 0.12f},
}};

const ItemDef kKey{.id = "key", .name = "item.key", .use = ItemUse::Key, .model = "Items/key.gltf", .size = 0.15f};

// The keys that do not look as the others: the handle of a valve, and those of another shape or metal (ADR-0208).
const std::array<ItemDef, 5> kKeys{{
    {.id = "key.valve",
     .name = "item.key.valve",
     .use = ItemUse::Key,
     .model = "Items/valve_handle.gltf",
     .size = 0.2f},
    {.id = "key.winding",
     .name = "item.key.winding",
     .use = ItemUse::Key,
     .model = "Items/key_winding.gltf",
     .size = 0.13f},
    {.id = "key.nursery",
     .name = "item.key.nursery",
     .use = ItemUse::Key,
     .model = "Items/key_nursery.gltf",
     .size = 0.13f},
    {.id = "key.kennel",
     .name = "item.key.kennel",
     .use = ItemUse::Key,
     .model = "Items/key_kennel.gltf",
     .size = 0.16f},
    {.id = "key.wine_cellar",
     .name = "item.key.wine_cellar",
     .use = ItemUse::Key,
     .model = "Items/key_wine_cellar.gltf",
     .size = 0.13f},
}};

} // namespace

const ItemDef* FindItem(std::string_view id) {
    if (!KeyName(id).empty()) {
        const auto key = std::ranges::find(kKeys, id, &ItemDef::id);
        return key != kKeys.end() ? &*key : &kKey;
    }
    const auto found = std::ranges::find(kItems, id, &ItemDef::id);
    return found != kItems.end() ? &*found : nullptr;
}

std::string ItemName(std::string_view id) {
    if (const std::string_view key = KeyName(id); !key.empty()) {
        return "item.key." + std::string(key);
    }
    const ItemDef* item = FindItem(id);
    return item != nullptr ? std::string(item->name) : std::string(id);
}

std::string_view KeyName(std::string_view id) {
    return id.starts_with(kKeyPrefix) ? id.substr(kKeyPrefix.size()) : std::string_view{};
}

std::string ItemAbout(std::string_view id) {
    return ItemName(id) + ".about";
}

namespace {

int StackOf(std::string_view id) {
    const ItemDef* item = FindItem(id);
    return item != nullptr ? std::max(item->stack, 1) : 1;
}

} // namespace

bool Inventory::Full() const {
    return std::ranges::none_of(m_slots, &ItemStack::Empty);
}

int Inventory::Room(std::string_view id) const {
    const int stack = StackOf(id);
    int room = 0;
    for (const ItemStack& slot : m_slots) {
        if (slot.Empty()) {
            room += stack;
        } else if (slot.id == id) {
            room += std::max(stack - slot.count, 0);
        }
    }
    return room;
}

int Inventory::Add(std::string_view id, int count) {
    const int stack = StackOf(id);
    // The slots that hold it first, then empty ones.
    for (ItemStack& slot : m_slots) {
        if (count > 0 && !slot.Empty() && slot.id == id && slot.count < stack) {
            const int moved = std::min(stack - slot.count, count);
            slot.count += moved;
            count -= moved;
        }
    }
    for (ItemStack& slot : m_slots) {
        if (count > 0 && slot.Empty()) {
            const int moved = std::min(stack, count);
            slot = ItemStack{.id = std::string(id), .count = moved};
            count -= moved;
        }
    }
    return count;
}

int Inventory::Count(std::string_view id) const {
    int count = 0;
    for (const ItemStack& slot : m_slots) {
        if (!slot.Empty() && slot.id == id) {
            count += slot.count;
        }
    }
    return count;
}

int Inventory::Take(std::string_view id, int count) {
    // The least full slots first, so that what is left stays in as few slots as it can.
    std::vector<std::size_t> holding;
    for (std::size_t index = 0; index < m_slots.size(); ++index) {
        if (!m_slots[index].Empty() && m_slots[index].id == id) {
            holding.push_back(index);
        }
    }
    std::ranges::stable_sort(holding, {}, [this](std::size_t index) { return m_slots[index].count; });
    int taken = 0;
    for (const std::size_t index : holding) {
        ItemStack& slot = m_slots[index];
        const int moved = std::min(slot.count, count - taken);
        slot.count -= moved;
        taken += moved;
        if (slot.count <= 0) {
            slot = {};
        }
    }
    return taken;
}

ItemStack Inventory::TakeSlot(std::size_t slot) {
    if (slot >= m_slots.size()) {
        return {};
    }
    return std::exchange(m_slots[slot], ItemStack{});
}

void Inventory::Set(std::size_t slot, ItemStack stack) {
    if (slot < m_slots.size()) {
        m_slots[slot] = std::move(stack);
    }
}

std::vector<std::string> Inventory::Keys() const {
    std::vector<std::string> keys;
    for (const ItemStack& slot : m_slots) {
        if (!slot.Empty() && !KeyName(slot.id).empty()) {
            keys.emplace_back(KeyName(slot.id));
        }
    }
    return keys;
}

bool Revealed(const ItemDef& item, const glm::quat& turn) {
    if (!item.reveal.has_value()) {
        return false;
    }
    // The eye looks along -Z: a side shows when it points along +Z.
    const glm::vec3 side = glm::normalize(turn * glm::normalize(item.reveal->side));
    return side.z >= std::cos(glm::radians(item.reveal->within));
}

glm::vec2 SlotGrid::Corner(std::size_t slot) const {
    const std::size_t across = std::max<std::size_t>(columns, 1);
    return corner + glm::vec2(static_cast<float>(slot % across), static_cast<float>(slot / across)) * (cell + gap);
}

glm::vec2 SlotGrid::Size() const {
    const auto span = [this](std::size_t count) {
        return count == 0 ? 0.0f : (static_cast<float>(count) * (cell + gap)) - gap;
    };
    return {span(columns), span(rows)};
}

SlotGrid LayOutSlots(std::size_t slots, glm::vec2 corner, float height, float most, float gap) {
    SlotGrid grid{.corner = corner, .cell = most, .gap = gap};
    grid.rows = (slots + grid.columns - 1) / grid.columns;
    if (grid.rows > 0) {
        const auto rows = static_cast<float>(grid.rows);
        grid.cell = std::min(most, (height - (gap * (rows - 1.0f))) / rows);
    }
    return grid;
}

glm::quat SlotTurn(const ItemDef& item, float seconds) {
    // A turn in nine seconds: slow enough to read a label as it passes.
    constexpr float kDegreesASecond = 40.0f;
    const glm::quat upright =
        glm::angleAxis(glm::radians(item.turned + (seconds * kDegreesASecond)), glm::vec3(0.0f, 1.0f, 0.0f));
    return glm::angleAxis(glm::radians(item.tilt), glm::vec3(1.0f, 0.0f, 0.0f)) * upright;
}

} // namespace game
