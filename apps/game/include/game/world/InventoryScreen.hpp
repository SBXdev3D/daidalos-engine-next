// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/app/Application.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/renderer/Renderer.hpp>
#include <daidalos/scene/Scene.hpp>
#include <daidalos/ui/Canvas.hpp>
#include <daidalos/ui/Context.hpp>

#include <game/Interface.hpp>
#include <glm/ext/quaternion_float.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "Carrier.hpp"

namespace game {

/// What the inventory's screen asks of its game (ADR-0202): how the player is, what is in their hands, and what comes
/// of using an item.
struct InventoryRules {
    /// How they are, in a word's text key and its color.
    std::string_view condition;
    glm::vec4 conditionColor{1.0f};
    /// The item in their hands, or empty.
    std::string_view inHand;
    /// The rounds loaded in a weapon; none for what is not one.
    std::function<std::optional<int>(std::string_view id)> loaded;
    /// Uses the item in a slot, and leaves what it says in the carrier's message.
    std::function<void(std::size_t slot)> use;
    /// The inventory was changed by hand.
    std::function<void()> changed;
    /// Puts what is in the hands out of the picture, until the game goes on.
    std::function<void()> hideHands;
};

/// The inventory's screen (ADR-0150, ADR-0184), drawn while the game stops. Its slots are a grid, three to a row,
/// and each holds its item's model, in front of the camera where its cell is drawn: the one looked at turns. Beside
/// the grid, what the item is and what is said of it; a slot used shows what can be done with its item there: use
/// it, inspect it or throw it away. At an item box, the box's items are beside the slots, and using one moves it
/// across. Inspecting shows the item's model alone, turned by dragging the mouse or with the right stick; turned so,
/// an item may show something hidden in it.
class InventoryScreen {
public:
    /// At an item box, or not; inspect is a slot to inspect at once.
    void Open(daidalos::app::Application& app, bool box, std::optional<std::size_t> inspect = std::nullopt);
    /// Turns an inspected item, and the one looked at in its slot.
    void Update(daidalos::app::Application& app, daidalos::scene::Scene& scene, Carrier& carrier,
                const InventoryRules& rules, float delta);
    /// True when the player closed it.
    [[nodiscard]] bool Draw(daidalos::ui::Context& ui, daidalos::ui::Canvas& canvas, const InterfaceAssets& hud,
                            daidalos::scene::Scene& scene, Carrier& carrier, const InventoryRules& rules);
    /// Takes the models away.
    void Close(daidalos::scene::Scene& scene);

private:
    enum class Mode : std::uint8_t { Slots, Actions, Inspect };

    /// What a slot shows: its item's model under a pivot, and what it was made for.
    struct Shown {
        daidalos::ecs::Entity pivot;
        std::string id;
        float across = 0.0f;
    };

    void Inspect(daidalos::scene::Scene& scene, const Carrier& carrier, const InventoryRules& rules);
    void StopInspecting(daidalos::scene::Scene& scene);
    /// The dark wall behind what is shown, its lamp, still dark, and the long lens: made before anything is placed
    /// by where it shows. Then the lamp's place and strength; and all of it taken away.
    void SetStage(daidalos::scene::Scene& scene, const InventoryRules& rules);
    void LightStage(daidalos::scene::Scene& scene, const glm::vec3& lamp, float candela);
    void ClearStage(daidalos::scene::Scene& scene);
    /// Puts each slot's model where its cell is drawn, and takes away those whose slot changed.
    void LayShelf(daidalos::scene::Scene& scene, const Inventory& bag, const SlotGrid& grid, glm::vec2 canvas,
                  const InventoryRules& rules);
    void ClearShelf(daidalos::scene::Scene& scene);
    void Switch(daidalos::ui::Context& ui, Mode mode);

    bool m_box = false;
    Mode m_mode = Mode::Slots;
    /// The slot looked at last, and for how long.
    std::size_t m_slot = 0;
    float m_lookedAt = 0.0f;
    /// The slots' models.
    std::vector<Shown> m_shelf;
    /// The inspected model, and how it is turned.
    daidalos::ecs::Entity m_shown;
    glm::quat m_turn{1.0f, 0.0f, 0.0f, 0.0f};
    std::string m_shownId;
    /// The lamp, and a dark wall behind what is shown, which hides the room: its mesh and material, made once.
    daidalos::ecs::Entity m_light;
    daidalos::ecs::Entity m_backdrop;
    daidalos::renderer::MeshHandle m_backdropMesh;
    daidalos::renderer::MaterialHandle m_backdropMaterial;
    bool m_madeBackdrop = false;
    /// The camera's zoom as the screen opened: it has a longer lens while what is shown is in its picture.
    std::optional<float> m_zoomBefore;
    /// The renderer's field of view, across the picture, which places the slots' models.
    float m_fieldOfView = 1.5f;
    /// The last thing that happened here, shown beside the slots.
    std::string m_note;
    /// A slot to inspect on the next frame.
    std::optional<std::size_t> m_pendingInspect;
};

} // namespace game
