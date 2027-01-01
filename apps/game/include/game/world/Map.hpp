// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <optional>
#include <span>
#include <string>
#include <vector>

namespace game {

/// A room of the map (ADR-0151): a box of the level, from an entity tagged "map_room", with its name's id and the
/// floors it is drawn on (a stairwell, or a hall with a landing, is on two).
struct MapRoom {
    std::string id;
    std::vector<int> floors;
    glm::vec3 low{0.0f};
    glm::vec3 high{0.0f};
    /// A save room (ADR-0152): nothing hunts in it, and its music plays instead of the score.
    bool safe = false;
    std::string music;
    /// Not told by a floor's map (ADR-0239): it shows once she has been in it.
    bool secret = false;
};

/// How a room shows: not at all, known from the floor's map but not entered, entered with items still in it, or
/// entered and emptied.
enum class RoomShade { Hidden, Unvisited, ItemsLeft, Cleared };

[[nodiscard]] RoomShade ShadeOf(bool visited, bool mapped, bool itemsLeft);

/// Whether a point is in a room's box, its walls a margin out.
[[nodiscard]] bool Inside(const MapRoom& room, const glm::vec3& point, float margin = 0.0f);

/// The room a point is in: the smallest that holds it, as a hall holds its landing.
[[nodiscard]] const MapRoom* RoomAt(std::span<const MapRoom> rooms, const glm::vec3& point);

/// The floor a point is on. In a room on one floor, that floor; in a room on several, the one whose rooms' floors
/// are nearest below the point's height. None outside every room.
[[nodiscard]] std::optional<int> FloorAt(std::span<const MapRoom> rooms, const glm::vec3& point);

/// The floors the rooms are on, from the lowest.
[[nodiscard]] std::vector<int> Floors(std::span<const MapRoom> rooms);

/// The level's ground plan fitted into a rectangle of the screen, north (-Z) up, its scale the same both ways.
struct MapView {
    glm::vec2 origin{0.0f};
    float scale = 1.0f;
    float minX = 0.0f;
    float minZ = 0.0f;

    [[nodiscard]] glm::vec2 ToScreen(float x, float z) const {
        return origin + (glm::vec2(x - minX, z - minZ) * scale);
    }
};

/// Fits the rooms' ground plans (x across, z down) into the area, centred.
[[nodiscard]] MapView FitMap(std::span<const MapRoom* const> rooms, glm::vec2 areaPosition, glm::vec2 areaSize);

} // namespace game
