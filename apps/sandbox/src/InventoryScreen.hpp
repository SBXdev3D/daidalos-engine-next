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

#include <glm/ext/quaternion_float.hpp>

#include <cstddef>
#include <optional>
#include <string>

#include "Hud.hpp"

namespace sandbox {

/// The inventory's screen (ADR-0150), drawn while the game stops. Its slots, in a column the focus moves down: a
/// slot used shows what can be done with its item, use it, inspect it or throw it away. At an item box, the box's
/// items are beside the slots, and using one moves it across. Inspecting shows the item's model in front of the
/// camera, turned by dragging the mouse or with the right stick; turned so, an item may show something hidden in it.
class InventoryScreen {
public:
    /// At an item box, or not; inspect is a slot to inspect at once.
    void Open(bool box, std::optional<std::size_t> inspect = std::nullopt);
    /// Turns an inspected item.
    void Update(daidalos::app::Application& app, daidalos::scene::Scene& scene, float delta);
    /// True when the player closed it.
    [[nodiscard]] bool Draw(daidalos::ui::Context& ui, daidalos::ui::Canvas& canvas, const HudAssets& hud,
                            daidalos::scene::Scene& scene);
    /// Takes the inspected model away.
    void Close(daidalos::scene::Scene& scene);

private:
    enum class Mode : std::uint8_t { Slots, Actions, Inspect };

    void Inspect(daidalos::scene::Scene& scene, Player& player);
    void StopInspecting(daidalos::scene::Scene& scene);
    void AddBackdrop(daidalos::scene::Scene& scene);
    void Switch(daidalos::ui::Context& ui, Mode mode);

    bool m_box = false;
    Mode m_mode = Mode::Slots;
    std::size_t m_slot = 0;
    /// The inspected model, with the light that shows it, and how it is turned.
    daidalos::ecs::Entity m_shown;
    daidalos::ecs::Entity m_light;
    /// A dark wall behind it, which hides the room: its mesh and material, made once.
    daidalos::ecs::Entity m_backdrop;
    daidalos::renderer::MeshHandle m_backdropMesh;
    daidalos::renderer::MaterialHandle m_backdropMaterial;
    bool m_madeBackdrop = false;
    glm::quat m_turn{1.0f, 0.0f, 0.0f, 0.0f};
    std::string m_shownId;
    /// The last thing that happened here, shown under the slots.
    std::string m_note;
    /// A slot to inspect on the next frame.
    std::optional<std::size_t> m_pendingInspect;
};

} // namespace sandbox
