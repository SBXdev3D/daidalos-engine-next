// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/ecs/World.hpp>

#include <game/Menus.hpp>
#include <game/world/FuseBox.hpp>
#include <game/world/Interactables.hpp>
#include <game/world/Lifts.hpp>
#include <game/world/MapScreen.hpp>
#include <glm/common.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <string>
#include <vector>

namespace game {

namespace {

using namespace daidalos;

constexpr glm::vec4 kUnvisited{0.22f, 0.22f, 0.22f, 0.95f};
constexpr glm::vec4 kItemsLeft{0.55f, 0.1f, 0.08f, 0.95f};
constexpr glm::vec4 kCleared{0.12f, 0.24f, 0.52f, 0.95f};
constexpr glm::vec4 kEdge{0.85f, 0.82f, 0.75f, 1.0f};
constexpr glm::vec4 kLockedDoor{0.9f, 0.25f, 0.15f, 1.0f};
constexpr glm::vec4 kOpenDoor{0.85f, 0.82f, 0.75f, 1.0f};
constexpr glm::vec4 kPlayerMark{1.0f, 0.95f, 0.4f, 1.0f};
// A room whose wing has no power (ADR-0216) is barred with dark lines, and the box that feeds it is marked.
constexpr glm::vec4 kNoPower{0.0f, 0.0f, 0.0f, 0.55f};
constexpr glm::vec4 kFuseBox{0.98f, 0.7f, 0.2f, 1.0f};
constexpr glm::vec4 kLift{0.85f, 0.85f, 0.95f, 1.0f};
constexpr float kBar = 4.0f;
constexpr float kBarsApart = 11.0f;
constexpr float kEdgeWidth = 2.0f;
constexpr float kDoorMark = 12.0f;
// Metres beyond a room's box where its doors still are: the walls between the boxes.
constexpr float kDoorReach = 0.7f;

std::string Text(const InterfaceAssets& hud, const std::string& key) {
    return std::string(T(hud, key));
}

void Outline(ui::Canvas& canvas, const ui::Rect& rect, const glm::vec4& color) {
    canvas.FillRect({rect.position, {rect.size.x, kEdgeWidth}}, color);
    canvas.FillRect({{rect.position.x, rect.position.y + rect.size.y - kEdgeWidth}, {rect.size.x, kEdgeWidth}}, color);
    canvas.FillRect({rect.position, {kEdgeWidth, rect.size.y}}, color);
    canvas.FillRect({{rect.position.x + rect.size.x - kEdgeWidth, rect.position.y}, {kEdgeWidth, rect.size.y}}, color);
}

void Bars(ui::Canvas& canvas, const ui::Rect& rect) {
    for (float y = kBarsApart * 0.5f; y + kBar < rect.size.y; y += kBarsApart) {
        canvas.FillRect({{rect.position.x, rect.position.y + y}, {rect.size.x, kBar}}, kNoPower);
    }
}

bool OnFloor(const MapRoom& room, int floor) {
    return std::ranges::find(room.floors, floor) != room.floors.end();
}

} // namespace

void MapScreen::Open(const Carrier& carrier) {
    m_floor = FloorAt(carrier.mapRooms, carrier.feet + glm::vec3(0.0f, 0.5f, 0.0f));
}

bool MapScreen::Draw(ui::Context& ui, ui::Canvas& canvas, const InterfaceAssets& hud, scene::Scene& scene,
                     const Carrier& carrier) {
    if (carrier.mapRooms.empty()) {
        return true;
    }
    const std::vector<MapRoom>& rooms = carrier.mapRooms;
    const auto visited = [&](const MapRoom& room) {
        return std::ranges::find(carrier.visitedRooms, room.id) != carrier.visitedRooms.end();
    };
    // The floors with something to show: a room been in, or a map found.
    std::vector<int> floors;
    for (const int floor : Floors(rooms)) {
        const bool mapped = std::ranges::find(carrier.maps, floor) != carrier.maps.end();
        if (mapped ||
            std::ranges::any_of(rooms, [&](const MapRoom& room) { return OnFloor(room, floor) && visited(room); })) {
            floors.push_back(floor);
        }
    }
    if (floors.empty()) {
        return true;
    }
    if (!m_floor.has_value() || std::ranges::find(floors, *m_floor) == floors.end()) {
        m_floor = floors.front();
    }
    const int floor = *m_floor;
    const bool mapped = std::ranges::find(carrier.maps, floor) != carrier.maps.end();

    DarkenScreen(canvas, 0.88f);
    DrawTitle(canvas, hud, Text(hud, std::format("map.floor.{}", floor)), 90.0f, 64.0f, glm::vec4(1.0f));

    // The floor's whole plan fits the area, whatever shows of it, so that it stays put as it fills in.
    std::vector<const MapRoom*> onFloor;
    for (const MapRoom& room : rooms) {
        if (OnFloor(room, floor)) {
            onFloor.push_back(&room);
        }
    }
    const glm::vec2 size = canvas.Size();
    const MapView view = FitMap(onFloor, {160.0f, 150.0f}, {size.x - 320.0f, size.y - 380.0f});
    const std::vector<glm::vec3> pickups = PickupPlaces(scene);
    std::vector<const MapRoom*> shown;
    bool noPower = false;
    for (const MapRoom* room : onFloor) {
        const bool itemsLeft =
            std::ranges::any_of(pickups, [&](const glm::vec3& place) { return Inside(*room, place, 0.3f); });
        const RoomShade shade = ShadeOf(visited(*room), mapped && !room->secret, itemsLeft);
        if (shade == RoomShade::Hidden) {
            continue;
        }
        shown.push_back(room);
        const glm::vec2 corner = view.ToScreen(room->low.x, room->low.z);
        const ui::Rect rect{corner, view.ToScreen(room->high.x, room->high.z) - corner};
        canvas.FillRect(rect, shade == RoomShade::ItemsLeft ? kItemsLeft
                              : shade == RoomShade::Cleared ? kCleared
                                                            : kUnvisited);
        // Told once she has been in: a map found shows no wiring.
        if (visited(*room) && !scene.Power().IsSupplied(room->id)) {
            Bars(canvas, rect);
            noPower = true;
        }
        Outline(canvas, rect, kEdge);
        // Its name, where it fits.
        const std::string name = Text(hud, "room." + room->id);
        const float textSize = std::clamp(rect.size.y * 0.3f, 14.0f, 26.0f);
        if (ui::MeasureText(*hud.font, name, textSize).x < rect.size.x - 8.0f) {
            canvas.DrawText(*hud.font, name, rect.position + (rect.size * 0.5f),
                            {.size = textSize,
                             .color = {0.95f, 0.93f, 0.88f, 1.0f},
                             .horizontal = ui::Align::Center,
                             .vertical = ui::Align::Center});
        }
    }
    // The doors of the rooms shown: locked ones red, with their key's initial.
    for (const MapDoor& door : MapDoors(scene)) {
        // Nor does the door of a room that no one knows of.
        const bool secret = std::ranges::any_of(onFloor, [&](const MapRoom* room) {
            return room->secret && !visited(*room) && Inside(*room, door.position, kDoorReach);
        });
        const bool ofShown = !secret && std::ranges::any_of(shown, [&](const MapRoom* room) {
            return Inside(*room, door.position, kDoorReach);
        });
        if (!ofShown) {
            continue;
        }
        const glm::vec2 at = view.ToScreen(door.position.x, door.position.z);
        const ui::Rect mark{at - glm::vec2(kDoorMark * 0.5f), glm::vec2(kDoorMark)};
        canvas.FillRect(mark, door.locked ? kLockedDoor : kOpenDoor);
        if (door.locked && !door.lock.empty()) {
            const std::string key = Text(hud, ItemName(LockItem(door.lock)));
            canvas.DrawText(
                *hud.boldFont, key.substr(0, 1), at + glm::vec2(0.0f, -kDoorMark),
                {.size = 22.0f, .color = kLockedDoor, .horizontal = ui::Align::Center, .vertical = ui::Align::End});
        }
    }
    // The fuse box, once its room has been seen, while it has a way left.
    bool fuseBox = false;
    scene.World().Each<FuseBox, ecs::WorldTransform>(
        [&](ecs::Entity /*entity*/, const FuseBox& box, const ecs::WorldTransform& placed) {
            const glm::vec3 place(placed.matrix[3]);
            const bool seen = std::ranges::any_of(
                shown, [&](const MapRoom* room) { return visited(*room) && Inside(*room, place, 0.1f); });
            if (box.Full() || !seen) {
                return;
            }
            const glm::vec2 at = view.ToScreen(place.x, place.z);
            canvas.FillRect({at - glm::vec2(9.0f), glm::vec2(18.0f)}, glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
            canvas.FillRect({at - glm::vec2(7.0f), glm::vec2(14.0f)}, kFuseBox);
            fuseBox = true;
        });
    // The lifts, on each floor they stop at, in the rooms seen.
    bool lifts = false;
    for (const glm::vec3& landing : LiftLandings(scene.World())) {
        const glm::vec3 place = landing + glm::vec3(0.0f, 0.5f, 0.0f);
        if (std::ranges::any_of(shown, [&](const MapRoom* room) { return Inside(*room, place, kDoorReach); })) {
            const glm::vec2 at = view.ToScreen(place.x, place.z);
            canvas.FillRect({at - glm::vec2(11.0f), glm::vec2(22.0f)}, glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
            canvas.FillRect({at - glm::vec2(9.0f, 8.0f), glm::vec2(18.0f, 7.0f)}, kLift);
            canvas.FillRect({at + glm::vec2(-9.0f, 1.0f), glm::vec2(18.0f, 7.0f)}, kLift);
            lifts = true;
        }
    }
    // The player, on their floor: a mark, and a smaller one the way they face.
    if (FloorAt(rooms, carrier.feet + glm::vec3(0.0f, 0.5f, 0.0f)) == floor) {
        const glm::vec2 at = view.ToScreen(carrier.feet.x, carrier.feet.z);
        const glm::vec2 facing(-std::sin(carrier.yaw), -std::cos(carrier.yaw));
        canvas.FillRect({at - glm::vec2(8.0f), glm::vec2(16.0f)}, kPlayerMark);
        canvas.FillRect({at + (facing * 16.0f) - glm::vec2(4.0f), glm::vec2(8.0f)}, kPlayerMark);
    }

    // The key to the colours.
    const float legend = size.y - 215.0f;
    std::vector<std::pair<glm::vec4, std::string_view>> keys{
        {kItemsLeft, "map.items_left"}, {kCleared, "map.cleared"}, {kUnvisited, "map.unvisited"}};
    if (noPower) {
        keys.emplace_back(kUnvisited, "map.no_power");
    }
    if (fuseBox) {
        keys.emplace_back(kFuseBox, "map.fuse_box");
    }
    if (lifts) {
        keys.emplace_back(kLift, "map.lift");
    }
    float x = (size.x * 0.5f) - (150.0f * static_cast<float>(keys.size()));
    for (const auto& [color, label] : keys) {
        const ui::Rect sample{{x, legend - 12.0f}, {24.0f, 24.0f}};
        canvas.FillRect(sample, color);
        if (label == "map.no_power") {
            Bars(canvas, sample);
        }
        canvas.DrawText(*hud.font, T(hud, label), {x + 36.0f, legend},
                        {.size = 28.0f, .color = {0.85f, 0.85f, 0.85f, 1.0f}, .vertical = ui::Align::Center});
        x += 300.0f;
    }

    // Up, down, close.
    const auto here = std::ranges::find(floors, floor);
    const bool up = here + 1 != floors.end();
    const bool down = here != floors.begin();
    std::vector<std::string_view> labels;
    if (up) {
        labels.push_back(T(hud, "map.up"));
    }
    if (down) {
        labels.push_back(T(hud, "map.down"));
    }
    labels.push_back(T(hud, "inventory.close"));
    const float buttons = size.y - 170.0f;
    const float width = 300.0f;
    const float left = (size.x - ((width + 20.0f) * static_cast<float>(labels.size()))) * 0.5f;
    for (std::size_t index = 0; index < labels.size(); ++index) {
        if (!ui.Button(labels[index],
                       {{left + (static_cast<float>(index) * (width + 20.0f)), buttons}, {width, 56.0f}})) {
            continue;
        }
        if (up && index == 0) {
            m_floor = *(here + 1);
            return false;
        }
        if (down && index == (up ? 1U : 0U)) {
            m_floor = *(here - 1);
            return false;
        }
        return true;
    }
    return false;
}

} // namespace game
