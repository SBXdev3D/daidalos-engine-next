// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>

#include <game/world/Puzzles.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>

namespace game {

using namespace daidalos;

void SetDial(ecs::World& world, ecs::Entity entity, PuzzleDial& dial, int position) {
    dial.positions = std::max(dial.positions, 1);
    dial.position = ((position % dial.positions) + dial.positions) % dial.positions;
    if (auto* transform = world.TryGet<ecs::LocalTransform>(entity)) {
        transform->rotation = dial.rest * glm::angleAxis(glm::two_pi<float>() * static_cast<float>(dial.position) /
                                                             static_cast<float>(dial.positions),
                                                         dial.axis);
    }
}

DialTurn TurnDial(ecs::World& world, Carrier& carrier, ecs::Entity entity) {
    DialTurn turn;
    PuzzleDial* dial = world.TryGet<PuzzleDial>(entity);
    if (dial == nullptr) {
        return turn;
    }
    Puzzle* puzzle = nullptr;
    world.Each<Puzzle>([&](ecs::Entity /*entity*/, Puzzle& candidate) {
        if (candidate.id == dial->puzzle) {
            puzzle = &candidate;
        }
    });
    if (puzzle != nullptr && puzzle->solved) {
        turn.said = "message.puzzle_done";
        return turn;
    }
    const auto lacks = [&carrier](const std::string& need) { return !Meets(carrier, need); };
    if (const auto lacked = std::ranges::find_if(dial->needs, lacks); lacked != dial->needs.end()) {
        turn.said = "message.needs." + *lacked;
        std::ranges::replace(turn.said, ':', '.');
        return turn;
    }
    SetDial(world, entity, *dial, dial->position + 1);
    turn.turned = true;
    if (!dial->names.empty()) {
        turn.said = dial->names[static_cast<std::size_t>(dial->position) % dial->names.size()];
    }
    if (puzzle == nullptr) {
        return turn;
    }

    // Solved when every dial of the puzzle shows its part of the solution.
    bool solved = true;
    std::size_t dials = 0;
    std::vector<std::string> needed;
    world.Each<PuzzleDial>([&](ecs::Entity /*entity*/, const PuzzleDial& other) {
        if (other.puzzle != puzzle->id) {
            return;
        }
        ++dials;
        solved = solved && other.index < puzzle->solution.size() && puzzle->solution[other.index] == other.position;
        for (const std::string& need : other.needs) {
            if (std::ranges::find(needed, need) == needed.end()) {
                needed.push_back(need);
            }
        }
    });
    if (!solved || dials == 0) {
        return turn;
    }
    puzzle->solved = true;
    turn.solved = true;
    turn.unlocks = puzzle->unlocks;
    turn.sequence = puzzle->sequence;
    turn.said = puzzle->message;
    // What the dials needed has served: a valve's handle stays on its valve. A file is kept: it is no item to take.
    if (carrier.inventory.has_value()) {
        for (const std::string& item : needed) {
            static_cast<void>(carrier.inventory->Take(item, 1));
        }
    }
    if (!puzzle->gives.empty()) {
        if (carrier.inventory.has_value()) {
            if (carrier.inventory->Add(puzzle->gives, 1) > 0) {
                static_cast<void>(carrier.box.Add(puzzle->gives, 1));
                turn.said = "message.puzzle_to_box";
            }
        } else if (const std::string_view key = KeyName(puzzle->gives); !key.empty()) {
            carrier.keys.emplace_back(key);
        }
    }
    if (carrier.inventory.has_value()) {
        carrier.keys = carrier.inventory->Keys();
    }
    return turn;
}

} // namespace game
