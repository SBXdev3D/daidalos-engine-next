// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "InventoryScreen.hpp"

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/math/Transform.hpp>
#include <daidalos/renderer/Primitives.hpp>
#include <daidalos/scene/AssetLibrary.hpp>
#include <daidalos/scene/Components.hpp>

#include <glm/common.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <limits>
#include <string_view>
#include <vector>

#include "Inventory.hpp"

namespace sandbox {

namespace {

using namespace daidalos;

constexpr float kColumnWidth = 520.0f;
constexpr float kRowHeight = 58.0f;
constexpr float kRowGap = 8.0f;
constexpr float kTop = 210.0f;
// Where the inspected item is, in front of the camera, and how fast it turns.
constexpr glm::vec3 kShownAt{0.0f, 0.0f, -0.7f};
constexpr float kDragTurn = 0.008f; // Radians a canvas unit of the mouse.
constexpr float kStickTurn = 2.5f;  // Radians a second.
// The dark wall behind it: metres behind it, and across.
constexpr float kBackdropBehind = 0.6f;
constexpr float kBackdropSize = 4.0f;

Player* FindPlayer(scene::Scene& scene) {
    Player* found = nullptr;
    scene.World().Each<Player>([&found](ecs::Entity /*entity*/, Player& player) { found = &player; });
    return found;
}

/// An item's name in the player's language. The key is kept while the text is looked up: a missing text is its key.
std::string Name(const HudAssets& hud, std::string_view id) {
    const std::string key = ItemName(id);
    return std::string(T(hud, key));
}

/// Whether an item is the weapon in the player's hands.
bool InHand(const Player& player, std::string_view id) {
    static constexpr std::array<std::string_view, kWeaponKinds> kWeaponIds{"handgun", "rifle"};
    return id == kWeaponIds[static_cast<std::size_t>(player.weapon)];
}

/// What a slot's button says: the item's name and how many, or that it is empty.
std::string SlotLabel(const HudAssets& hud, const Player& player, const ItemStack& stack) {
    if (stack.Empty()) {
        return std::string(T(hud, "inventory.empty"));
    }
    std::string label = Name(hud, stack.id);
    const ItemDef* item = FindItem(stack.id);
    if (stack.count > 1 || (item != nullptr && item->use == ItemUse::Ammo)) {
        label += std::format("  x{}", stack.count);
    }
    if (InHand(player, stack.id)) {
        label += std::string("  ") + std::string(T(hud, "inventory.in_hand"));
    }
    return label;
}

ui::Rect Row(float left, std::size_t index) {
    return {{left, kTop + (static_cast<float>(index) * (kRowHeight + kRowGap))}, {kColumnWidth, kRowHeight}};
}

/// A model's bounds in its own space, from its nodes' parts.
std::pair<glm::vec3, glm::vec3> ModelBounds(const scene::Model& model) {
    glm::vec3 low(std::numeric_limits<float>::max());
    glm::vec3 high(std::numeric_limits<float>::lowest());
    std::vector<glm::mat4> placed(model.nodes.size(), glm::mat4(1.0f));
    for (std::size_t index = 0; index < model.nodes.size(); ++index) {
        const scene::Model::Node& node = model.nodes[index];
        // Parents come before their children in the file's order, as glTF importers keep them; when not, the parent's
        // own transform is still applied.
        const glm::mat4 parent = node.parent.has_value() ? placed[*node.parent] : glm::mat4(1.0f);
        placed[index] = parent * math::ToMatrix(node.local);
        for (const std::uint32_t part : node.parts) {
            for (const glm::vec3& position : model.parts[part].positions) {
                const glm::vec3 point(placed[index] * glm::vec4(position, 1.0f));
                low = glm::min(low, point);
                high = glm::max(high, point);
            }
        }
    }
    if (low.x > high.x) {
        return {glm::vec3(-0.1f), glm::vec3(0.1f)};
    }
    return {low, high};
}

} // namespace

void InventoryScreen::Open(bool box, std::optional<std::size_t> inspect) {
    m_box = box;
    m_mode = Mode::Slots;
    m_slot = 0;
    m_note.clear();
    m_pendingInspect = inspect;
}

void InventoryScreen::Switch(ui::Context& ui, Mode mode) {
    m_mode = mode;
    ui.ResetFocus();
}

void InventoryScreen::Inspect(scene::Scene& scene, Player& player) {
    StopInspecting(scene);
    if (!player.inventory.has_value() || m_slot >= player.inventory->Capacity()) {
        return;
    }
    const ItemStack& stack = player.inventory->Slots()[m_slot];
    const ItemDef* item = stack.Empty() ? nullptr : FindItem(stack.id);
    if (item == nullptr) {
        return;
    }
    ecs::World& world = scene.World();
    const ecs::Entity camera = scene.ActiveCamera();
    core::Result<const scene::Model*> model = scene.Assets().LoadModel(item->model);
    if (!model || !world.IsAlive(camera)) {
        DAI_LOG_WARNING("sandbox", "Cannot show the item '{}'", stack.id);
        return;
    }
    // A pivot in front of the camera, which turns; the model in it, centred and scaled to the item's size.
    const auto [low, high] = ModelBounds(**model);
    const glm::vec3 extent = high - low;
    const float scale = item->size / std::max({extent.x, extent.y, extent.z, 0.01f});
    m_shown = world.Create();
    ecs::LocalTransform pivot;
    pivot.translation = kShownAt;
    pivot.rotation = m_turn;
    world.Add<ecs::LocalTransform>(m_shown, pivot);
    static_cast<void>(world.SetParent(m_shown, camera));
    if (core::Result<ecs::Entity> instance = scene::Instantiate(world, **model)) {
        ecs::LocalTransform& placed = world.Get<ecs::LocalTransform>(*instance);
        placed.scale = glm::vec3(scale);
        placed.translation = -(low + high) * 0.5f * scale;
        static_cast<void>(world.SetParent(*instance, m_shown));
        // It must not shadow the room behind it.
        world.Each<scene::MeshRenderer>([&world, root = m_shown](ecs::Entity entity, scene::MeshRenderer& renderer) {
            if (world.IsDescendantOf(entity, root)) {
                renderer.castsShadows = false;
            }
        });
    }
    // A lamp above and beside the eye, which lights only what is near.
    m_light = world.Create();
    ecs::LocalTransform lamp;
    lamp.translation = {0.35f, 0.4f, -0.2f};
    world.Add<ecs::LocalTransform>(m_light, lamp);
    world.Add<scene::Light>(m_light, scene::Light{.color = {1.0f, 0.93f, 0.85f}, .intensity = 2.5f, .range = 2.0f});
    static_cast<void>(world.SetParent(m_light, camera));
    AddBackdrop(scene);
    m_shownId = stack.id;
}

void InventoryScreen::AddBackdrop(scene::Scene& scene) {
    ecs::World& world = scene.World();
    const ecs::Entity camera = scene.ActiveCamera();
    if (!m_backdropMesh.IsNull() && !world.IsAlive(m_backdrop) && world.IsAlive(camera)) {
        m_backdrop = world.Create();
        ecs::LocalTransform wall;
        wall.translation = kShownAt + glm::vec3(0.0f, 0.0f, -kBackdropBehind);
        wall.scale = {kBackdropSize, kBackdropSize, 0.02f};
        world.Add<ecs::LocalTransform>(m_backdrop, wall);
        world.Add<scene::MeshRenderer>(
            m_backdrop,
            scene::MeshRenderer{.mesh = m_backdropMesh, .material = m_backdropMaterial, .castsShadows = false});
        static_cast<void>(world.SetParent(m_backdrop, camera));
    }
}

void InventoryScreen::StopInspecting(scene::Scene& scene) {
    ecs::World& world = scene.World();
    for (ecs::Entity* entity : {&m_shown, &m_light, &m_backdrop}) {
        if (world.IsAlive(*entity)) {
            world.Destroy(*entity);
        }
        *entity = {};
    }
    m_shownId.clear();
}

void InventoryScreen::Update(app::Application& app, scene::Scene& scene, float delta) {
    if (!std::exchange(m_madeBackdrop, true)) {
        core::Result<renderer::MeshHandle> mesh =
            app.Renderer().CreateMesh(renderer::MakeCube(), "Inspection backdrop");
        core::Result<renderer::MaterialHandle> material = app.Renderer().CreateMaterial(
            renderer::MaterialDesc{.baseColorFactor = {0.012f, 0.011f, 0.01f, 1.0f}, .roughnessFactor = 1.0f});
        if (mesh && material) {
            m_backdropMesh = *mesh;
            m_backdropMaterial = *material;
        }
    }
    // An item shown before the backdrop was made gets it now.
    if (m_mode == Mode::Inspect && scene.World().IsAlive(m_shown)) {
        AddBackdrop(scene);
    }
    if (m_mode != Mode::Inspect || !scene.World().IsAlive(m_shown)) {
        return;
    }
    const input::InputState& input = app.Input();
    float yaw = 0.0f;
    float pitch = 0.0f;
    if (input.IsDown(platform::MouseButton::Left)) {
        yaw += input.MouseDelta().x * kDragTurn;
        pitch += input.MouseDelta().y * kDragTurn;
    }
    const auto key = [&input](platform::Key k) { return input.IsDown(k) ? 1.0f : 0.0f; };
    yaw += (key(platform::Key::Right) - key(platform::Key::Left)) * kStickTurn * delta;
    pitch += (key(platform::Key::Down) - key(platform::Key::Up)) * kStickTurn * delta;
    for (const platform::GamepadId gamepad : input.Gamepads()) {
        const auto stick = [&](platform::GamepadAxis axis) {
            const float value = input.Axis(gamepad, axis);
            return std::abs(value) < input::ActionMap::kDefaultDeadZone ? 0.0f : value;
        };
        yaw += stick(platform::GamepadAxis::RightX) * kStickTurn * delta;
        pitch += stick(platform::GamepadAxis::RightY) * kStickTurn * delta;
    }
    // Turned about the eye's axes: up for a drag across, sideways for a drag down.
    m_turn =
        glm::normalize(glm::angleAxis(yaw, math::kUp) * glm::angleAxis(pitch, glm::vec3(1.0f, 0.0f, 0.0f)) * m_turn);
    scene.World().Get<ecs::LocalTransform>(m_shown).rotation = m_turn;

    // Turned to its hidden side, it shows what it hid (ADR-0150).
    Player* player = FindPlayer(scene);
    const ItemDef* item = FindItem(m_shownId);
    if (player != nullptr && player->inventory.has_value() && item != nullptr && Revealed(*item, m_turn)) {
        player->inventory->Set(m_slot, {.id = std::string(item->reveal->becomes), .count = 1});
        m_note = std::string(item->reveal->message);
        Inspect(scene, *player);
    }
}

bool InventoryScreen::Draw(ui::Context& ui, ui::Canvas& canvas, const HudAssets& hud, scene::Scene& scene) {
    Player* player = FindPlayer(scene);
    if (player == nullptr || !player->inventory.has_value()) {
        return true;
    }
    if (const std::optional<std::size_t> slot = std::exchange(m_pendingInspect, std::nullopt)) {
        m_slot = *slot;
        m_turn = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        Inspect(scene, *player);
        Switch(ui, Mode::Inspect);
    }
    Inventory& bag = *player->inventory;
    const glm::vec2 size = canvas.Size();
    const auto note = [&](float y) {
        if (!m_note.empty()) {
            game::DrawLine(canvas, hud, T(hud, m_note), y);
        }
    };

    if (m_mode == Mode::Inspect) {
        // The scene shows the item: only words over it.
        game::DrawTitle(canvas, hud, Name(hud, m_shownId), 110.0f, 70.0f, glm::vec4(1.0f));
        note(size.y - 250.0f);
        game::DrawLine(canvas, hud, T(hud, "inventory.turn"), size.y - 190.0f);
        if (ui.Button(T(hud, "inventory.back"),
                      {{(size.x - kColumnWidth) * 0.5f, size.y - 140.0f}, {kColumnWidth, kRowHeight}})) {
            StopInspecting(scene);
            Switch(ui, Mode::Actions);
        }
        return false;
    }

    game::DarkenScreen(canvas, 0.7f);
    if (m_mode == Mode::Actions) {
        const ItemStack stack = m_slot < bag.Capacity() ? bag.Slots()[m_slot] : ItemStack{};
        const ItemDef* item = stack.Empty() ? nullptr : FindItem(stack.id);
        if (item == nullptr) {
            Switch(ui, Mode::Slots);
            return false;
        }
        game::DrawTitle(canvas, hud, Name(hud, stack.id), 140.0f, 80.0f, glm::vec4(1.0f));
        // What can be done with it: use what heals or is a weapon, inspect anything, throw away what is neither a
        // key nor a weapon.
        std::vector<std::string_view> labels;
        std::vector<int> actions;
        if (item->use == ItemUse::Heal || item->use == ItemUse::Weapon) {
            labels.push_back(T(hud, item->use == ItemUse::Weapon ? "inventory.equip" : "inventory.use"));
            actions.push_back(0);
        }
        labels.push_back(T(hud, "inventory.inspect"));
        actions.push_back(1);
        if (item->use != ItemUse::Key && item->use != ItemUse::Weapon) {
            labels.push_back(T(hud, "inventory.discard"));
            actions.push_back(2);
        }
        labels.push_back(T(hud, "inventory.back"));
        actions.push_back(3);
        const std::optional<std::size_t> used = game::MenuButtons(ui, canvas, 260.0f, labels);
        if (!used.has_value()) {
            return false;
        }
        switch (actions[*used]) {
        case 0:
            UseItem(*player, m_slot);
            m_note = player->message;
            Switch(ui, Mode::Slots);
            break;
        case 1:
            m_turn = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            Inspect(scene, *player);
            Switch(ui, Mode::Inspect);
            break;
        case 2:
            static_cast<void>(bag.TakeSlot(m_slot));
            ReadInventory(*player);
            m_note = "inventory.discarded";
            Switch(ui, Mode::Slots);
            break;
        default:
            Switch(ui, Mode::Slots);
            break;
        }
        return false;
    }

    // The slots, and the box's items beside them.
    game::DrawTitle(canvas, hud, T(hud, m_box ? "inventory.box" : "inventory.title"), 120.0f, 80.0f, glm::vec4(1.0f));
    const float bagLeft = m_box ? (size.x * 0.5f) - kColumnWidth - 30.0f : (size.x - kColumnWidth) * 0.5f;
    const float boxLeft = (size.x * 0.5f) + 30.0f;
    std::size_t row = 0;
    for (std::size_t slot = 0; slot < bag.Capacity(); ++slot, ++row) {
        if (!ui.Button(SlotLabel(hud, *player, bag.Slots()[slot]), Row(bagLeft, row))) {
            continue;
        }
        const ItemStack& stack = bag.Slots()[slot];
        if (stack.Empty()) {
            continue;
        }
        if (!m_box) {
            m_slot = slot;
            Switch(ui, Mode::Actions);
            return false;
        }
        // Into the box, but not the weapon in hand.
        if (InHand(*player, stack.id)) {
            m_note = "inventory.in_hand_kept";
            continue;
        }
        ItemStack moved = bag.TakeSlot(slot);
        if (const int left = player->box.Add(moved.id, moved.count); left > 0) {
            bag.Set(slot, {.id = moved.id, .count = left});
            m_note = "inventory.box_full";
        }
        ReadInventory(*player);
    }
    if (m_box) {
        std::size_t shown = 0;
        for (std::size_t slot = 0; slot < player->box.Capacity(); ++slot) {
            const ItemStack& stack = player->box.Slots()[slot];
            if (stack.Empty()) {
                continue;
            }
            if (ui.Button(SlotLabel(hud, *player, stack), Row(boxLeft, shown++))) {
                // Into the slots, as much as fits.
                const int fits = std::min(bag.Room(stack.id), stack.count);
                if (fits <= 0) {
                    m_note = "message.no_room";
                } else {
                    ItemStack moved = player->box.TakeSlot(slot);
                    static_cast<void>(bag.Add(moved.id, fits));
                    if (moved.count > fits) {
                        player->box.Set(slot, {.id = moved.id, .count = moved.count - fits});
                    }
                    ReadInventory(*player);
                }
            }
        }
        if (shown == 0) {
            canvas.DrawText(*hud.font, T(hud, "inventory.box_empty"), {boxLeft + 20.0f, kTop + (kRowHeight * 0.5f)},
                            {.size = 34.0f, .color = {0.6f, 0.6f, 0.6f, 1.0f}, .vertical = ui::Align::Center});
        }
        row = std::max(row, shown);
    }
    const float bottom = kTop + (static_cast<float>(row) * (kRowHeight + kRowGap)) + 20.0f;
    note(bottom + 30.0f);
    // The map, from here too (ADR-0151): the gamepad has no button of its own for it.
    float buttons = bottom + 70.0f;
    if (!m_box && !player->mapRooms.empty()) {
        if (ui.Button(T(hud, "inventory.map"),
                      {{(size.x - kColumnWidth) * 0.5f, buttons}, {kColumnWidth, kRowHeight}})) {
            player->wantsMap = true;
            return true;
        }
        buttons += kRowHeight + kRowGap;
    }
    // The files read (ADR-0166).
    if (!m_box && !player->files.empty()) {
        if (ui.Button(T(hud, "inventory.files"),
                      {{(size.x - kColumnWidth) * 0.5f, buttons}, {kColumnWidth, kRowHeight}})) {
            player->wantsFiles = true;
            return true;
        }
        buttons += kRowHeight + kRowGap;
    }
    return ui.Button(T(hud, "inventory.close"),
                     {{(size.x - kColumnWidth) * 0.5f, buttons}, {kColumnWidth, kRowHeight}});
}

void InventoryScreen::Close(scene::Scene& scene) {
    StopInspecting(scene);
    m_mode = Mode::Slots;
}

} // namespace sandbox
