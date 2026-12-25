// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <glm/ext/quaternion_float.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace game {

/// What an item does when used (ADR-0150).
enum class ItemUse {
    /// Nothing: it is kept, shown, or given to a puzzle.
    None,
    /// It heals by its amount.
    Heal,
    /// A weapon, held while it is carried.
    Weapon,
    /// Rounds for a weapon, which its reload takes.
    Ammo,
    /// It opens the doors that name it, and is thrown away once none is left locked.
    Key,
    /// It frees whoever carries it from a grab, by itself, and is spent (ADR-0222).
    Defend,
};

/// A side of an item that, turned towards the eye while it is inspected, shows something hidden in it: the item
/// becomes another, as a box opens on a key.
struct Reveal {
    /// The side, in the model's space.
    glm::vec3 side{0.0f, -1.0f, 0.0f};
    /// Degrees from the eye the side may be and still show.
    float within = 25.0f;
    /// What it becomes.
    std::string_view becomes;
    /// The message that says so.
    std::string_view message;
    /// Another item it hid, or none, and the message instead when there is no room left for that one.
    std::string_view also;
    std::string_view messageToBox;
};

/// One kind of item: its text key, how many go in a slot, what it does, and the model shown when it is inspected.
struct ItemDef {
    std::string_view id;
    std::string_view name;
    int stack = 1;
    ItemUse use = ItemUse::None;
    int amount = 0;
    /// Under the asset root.
    std::string_view model;
    /// Metres the model is scaled to across, for inspection.
    float size = 0.3f;
    std::optional<Reveal> reveal;
    /// The way on needs it: it is never thrown away. No key and no weapon is.
    bool kept = false;
    /// How it shows in a slot (ADR-0184), in degrees: turned about its own upright, then tilted towards the eye.
    /// What lies on a table shows its top; a weapon, modelled along +X, its side.
    float turned = -20.0f;
    float tilt = 55.0f;
};

/// The kind of an item by its id, or null. A key is "key.<name>": every name is a key, its text "item.key.<name>".
[[nodiscard]] const ItemDef* FindItem(std::string_view id);
/// The text key of an item's name.
[[nodiscard]] std::string ItemName(std::string_view id);
/// The key's name of a key's id, or empty.
[[nodiscard]] std::string_view KeyName(std::string_view id);
/// The text key of what is said of an item under its name: its name's key and ".about". A text may lack it.
[[nodiscard]] std::string ItemAbout(std::string_view id);

/// Items in a slot: none when the id is empty.
struct ItemStack {
    std::string id;
    int count = 0;

    [[nodiscard]] bool Empty() const { return id.empty() || count <= 0; }
};

/// A grid of slots (ADR-0150): the player's, which grows with each hip pouch, or an item box's. Items of a kind fill
/// the slots that hold them up to their stack before taking empty ones.
class Inventory {
public:
    explicit Inventory(std::size_t slots = 0) : m_slots(slots) {}

    [[nodiscard]] std::size_t Capacity() const { return m_slots.size(); }
    void Grow(std::size_t slots) { m_slots.resize(m_slots.size() + slots); }
    [[nodiscard]] std::span<const ItemStack> Slots() const { return m_slots; }
    [[nodiscard]] bool Full() const;

    /// How many of an item would fit.
    [[nodiscard]] int Room(std::string_view id) const;
    /// Puts in as many as fit; returns how many did not.
    int Add(std::string_view id, int count);
    [[nodiscard]] int Count(std::string_view id) const;
    [[nodiscard]] bool Has(std::string_view id) const { return Count(id) > 0; }
    /// Takes up to count, from the fullest slots last; returns how many it took.
    int Take(std::string_view id, int count);
    /// Empties a slot, and returns what was in it.
    ItemStack TakeSlot(std::size_t slot);
    /// Puts a stack into a slot, which must be empty, as a saved game was.
    void Set(std::size_t slot, ItemStack stack);
    /// The ids of the keys carried.
    [[nodiscard]] std::vector<std::string> Keys() const;

private:
    std::vector<ItemStack> m_slots;
};

/// Whether an item turned by turn, seen along -Z, shows its hidden side.
[[nodiscard]] bool Revealed(const ItemDef& item, const glm::quat& turn);

/// An inventory's slots laid out on the screen (ADR-0184): square cells in rows of three, from a corner down, in
/// canvas units.
struct SlotGrid {
    glm::vec2 corner{0.0f};
    float cell = 0.0f;
    float gap = 0.0f;
    std::size_t columns = 3;
    std::size_t rows = 0;

    /// A slot's top left corner, and its middle.
    [[nodiscard]] glm::vec2 Corner(std::size_t slot) const;
    [[nodiscard]] glm::vec2 Middle(std::size_t slot) const { return Corner(slot) + glm::vec2(cell * 0.5f); }
    /// What all the rows take.
    [[nodiscard]] glm::vec2 Size() const;
};

/// The grid of so many slots: cells as large as most allows, and smaller when the rows would take more than height.
[[nodiscard]] SlotGrid LayOutSlots(std::size_t slots, glm::vec2 corner, float height, float most, float gap);

/// How an item in a slot is turned, seen along -Z with +Y up: by its own turn and tilt, and about its upright as
/// on a turntable for the seconds it has been looked at.
[[nodiscard]] glm::quat SlotTurn(const ItemDef& item, float seconds);

} // namespace game
