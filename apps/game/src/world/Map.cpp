// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <game/world/Map.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace game {

RoomShade ShadeOf(bool visited, bool mapped, bool itemsLeft) {
    if (visited) {
        return itemsLeft ? RoomShade::ItemsLeft : RoomShade::Cleared;
    }
    return mapped ? RoomShade::Unvisited : RoomShade::Hidden;
}

bool Inside(const MapRoom& room, const glm::vec3& point, float margin) {
    return point.x >= room.low.x - margin && point.x <= room.high.x + margin && point.y >= room.low.y - margin &&
           point.y <= room.high.y + margin && point.z >= room.low.z - margin && point.z <= room.high.z + margin;
}

const MapRoom* RoomAt(std::span<const MapRoom> rooms, const glm::vec3& point) {
    const MapRoom* found = nullptr;
    float smallest = std::numeric_limits<float>::max();
    for (const MapRoom& room : rooms) {
        const glm::vec3 size = room.high - room.low;
        const float volume = size.x * size.y * size.z;
        if (Inside(room, point) && volume < smallest) {
            smallest = volume;
            found = &room;
        }
    }
    return found;
}

std::optional<int> FloorAt(std::span<const MapRoom> rooms, const glm::vec3& point) {
    const MapRoom* room = RoomAt(rooms, point);
    if (room == nullptr || room->floors.empty()) {
        return std::nullopt;
    }
    if (room->floors.size() == 1) {
        return room->floors.front();
    }
    // Where each floor's own rooms start, from those on one floor only.
    std::optional<int> best;
    float bestHeight = std::numeric_limits<float>::lowest();
    for (const int floor : room->floors) {
        float base = std::numeric_limits<float>::max();
        for (const MapRoom& other : rooms) {
            if (other.floors.size() == 1 && other.floors.front() == floor) {
                base = std::min(base, other.low.y);
            }
        }
        // The highest floor that starts at or below the point, with a step's height spare.
        if (base != std::numeric_limits<float>::max() && base <= point.y + 0.5f && base > bestHeight) {
            bestHeight = base;
            best = floor;
        }
    }
    return best.has_value() ? best : std::optional<int>(room->floors.front());
}

std::vector<int> Floors(std::span<const MapRoom> rooms) {
    std::vector<int> floors;
    for (const MapRoom& room : rooms) {
        for (const int floor : room.floors) {
            if (std::ranges::find(floors, floor) == floors.end()) {
                floors.push_back(floor);
            }
        }
    }
    std::ranges::sort(floors);
    return floors;
}

MapView FitMap(std::span<const MapRoom* const> rooms, glm::vec2 areaPosition, glm::vec2 areaSize) {
    MapView view;
    if (rooms.empty()) {
        view.origin = areaPosition + (areaSize * 0.5f);
        return view;
    }
    float minX = std::numeric_limits<float>::max();
    float minZ = std::numeric_limits<float>::max();
    float maxX = std::numeric_limits<float>::lowest();
    float maxZ = std::numeric_limits<float>::lowest();
    for (const MapRoom* room : rooms) {
        minX = std::min(minX, room->low.x);
        minZ = std::min(minZ, room->low.z);
        maxX = std::max(maxX, room->high.x);
        maxZ = std::max(maxZ, room->high.z);
    }
    const float width = std::max(maxX - minX, 0.1f);
    const float depth = std::max(maxZ - minZ, 0.1f);
    view.scale = std::min(areaSize.x / width, areaSize.y / depth);
    view.minX = minX;
    view.minZ = minZ;
    view.origin = areaPosition + ((areaSize - (glm::vec2(width, depth) * view.scale)) * 0.5f);
    return view;
}

} // namespace game
