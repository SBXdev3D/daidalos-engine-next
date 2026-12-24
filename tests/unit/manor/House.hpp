// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <game/world/Map.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <vector>

#include "Balance.hpp"

// The manor as its level file has it, for the tests that walk it: its rooms, what shuts them, and what each holds.
namespace house {

struct Door {
    std::string a;
    std::string b;
    // The items that open its locks: "key.raven", "crest", or "key.valves", which the boiler's puzzle gives.
    std::vector<std::string> locks;
    // The room its bolt is drawn from, or empty.
    std::string boltedFrom;
};

struct Puzzle {
    std::string id;
    std::string room;
    // What its dials need: items, and files as "file:<name>".
    std::set<std::string, std::less<>> needs;
    // What solving it gives: an item, or the lock it opens.
    std::string gives;
    // Where its dials stand, by their index.
    std::map<int, glm::vec3> dials;
    // Those of the dead its sequence gets up, by the name they wait for.
    std::string wakes;
};

struct House {
    std::vector<game::MapRoom> rooms;
    std::vector<Door> doors;
    std::vector<Puzzle> puzzles;
    // What each room gives that the way on may need: items, those hidden in them too, and files to read.
    std::map<std::string, std::vector<std::string>, std::less<>> things;
    // What each room holds, on the normal difficulty and on the hard one.
    std::array<std::map<std::string, sandbox::RoomStock, std::less<>>, 2> stock;
    // The dead who lie until a puzzle's sequence gets them up, by the name they wait for.
    std::map<std::string, std::vector<sandbox::RoomCreature>, std::less<>> risen;
    std::string exitRoom;

    // The room a place is in: the smallest whose box holds it; or, for what lies against a wall, the smallest whose
    // box holds it with its walls a little out.
    [[nodiscard]] std::string RoomOf(const glm::vec3& place) const;
};

[[nodiscard]] House Load();

// Someone in the house: where they have been, and what they have.
struct Explorer {
    std::set<std::string, std::less<>> visited;
    std::set<std::string, std::less<>> held;
    std::set<std::string, std::less<>> solved;

    // Whether a way leads into a room from those visited, and whether one is open.
    struct Way {
        bool leads = false;
        bool open = false;
    };
    [[nodiscard]] Way WayInto(const House& house, std::string_view room) const;
    // Goes in, takes what is there, and solves what can be: the names of the dead that got up.
    std::vector<std::string> Enter(const House& house, std::string_view room);
};

// The rooms one can come to from the front court, never going into one of them.
[[nodiscard]] std::set<std::string, std::less<>> Reached(const House& house, std::string_view without = {});

} // namespace house
