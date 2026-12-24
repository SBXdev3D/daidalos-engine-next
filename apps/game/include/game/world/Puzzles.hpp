// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/ecs/World.hpp>

#include <glm/ext/quaternion_float.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <string>
#include <vector>

#include "Carrier.hpp"

namespace game {

/// A puzzle of the level (ADR-0153), from an entity tagged "puzzle": its dials' positions that solve it, and what
/// solving it does: an item given (into the inventory, or the item box when it is full), the doors whose key it
/// names unlocked, a sequence played, a message.
struct Puzzle {
    std::string id;
    std::vector<int> solution;
    std::string gives;
    std::string unlocks;
    std::string sequence;
    std::string message;
    bool solved = false;
};

/// One of a puzzle's dials (ADR-0153), from an entity tagged "puzzle_dial": a portrait, a clock's hand, a valve. The
/// interact key turns it to its next position, about its own axis; each position may have a name it says, and a dial
/// may need things to turn (ADR-0208): an item carried, as a valve needs its handle, or a file read, "file:<name>", as
/// it needs the sheet that says how to set it.
struct PuzzleDial {
    std::string puzzle;
    std::size_t index = 0;
    int positions = 4;
    int position = 0;
    glm::vec3 axis{0.0f, 1.0f, 0.0f};
    glm::quat rest{1.0f, 0.0f, 0.0f, 0.0f};
    std::vector<std::string> names;
    std::vector<std::string> needs;
};

/// Something to look at (ADR-0153), from an entity tagged "examine": the interact key says its text, as a note. One
/// with a "file" is a note or a letter to read (ADR-0166): the key opens the files' screen on it, and it is kept.
struct Examine {
    std::string text;
    std::string file;
};

/// Turns a dial's entity to a position, about its axis: a whole turn over its positions.
void SetDial(daidalos::ecs::World& world, daidalos::ecs::Entity entity, PuzzleDial& dial, int position);

/// What turning a dial did: what to say, whether it turned, and, when it solved its puzzle, the doors' key to unlock
/// and the sequence to play, which the level's code does.
struct DialTurn {
    std::string said;
    bool turned = false;
    bool solved = false;
    std::string unlocks;
    std::string sequence;
};

/// The interact key at a dial: it turns to its next position, unless its puzzle is solved or it needs something the
/// player does not have, whose first is said ("message.needs.key.valve", "message.needs.file.gauge_sheet"); if every
/// dial of the puzzle then shows its solution, the puzzle is solved: what the dials needed is used up, and what it
/// gives goes into the inventory, or the item box when there is no room.
[[nodiscard]] DialTurn TurnDial(daidalos::ecs::World& world, Carrier& carrier, daidalos::ecs::Entity dial);

} // namespace game
