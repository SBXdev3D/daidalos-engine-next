// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "InventoryScreen.hpp"

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/math/Projection.hpp>
#include <daidalos/math/Transform.hpp>
#include <daidalos/renderer/Primitives.hpp>
#include <daidalos/renderer/SceneView.hpp>
#include <daidalos/scene/AssetLibrary.hpp>
#include <daidalos/scene/Components.hpp>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat3x3.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <limits>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "Balance.hpp"
#include "Combat.hpp"
#include "Files.hpp"

namespace sandbox {

namespace {

using namespace daidalos;

// The layout, in canvas units: the slots on the left and a panel beside them, the two centred as one.
constexpr float kTop = 200.0f;
constexpr float kMostCell = 208.0f;
constexpr float kCellGap = 12.0f;
constexpr float kGridWidth = (kMostCell * 3.0f) + (kCellGap * 2.0f);
constexpr float kGridHeight = 760.0f;
constexpr float kBetween = 80.0f;
constexpr float kPanelWidth = 560.0f;
constexpr float kRowHeight = 58.0f;
constexpr float kRowGap = 8.0f;
constexpr glm::vec4 kAccent{0.85f, 0.15f, 0.1f, 1.0f};
constexpr glm::vec4 kFaint{0.62f, 0.62f, 0.62f, 1.0f};
// What is shown is a model in the scene, in front of the camera, before a dark wall that hides the room. A wall of
// the room nearer than that one would stand before it: both are closer to the eye than the player's body lets
// anything come, and what is shown is made small to match. The numbers below are for an item held at kHeldAt, as
// the eye would hold it, and are brought to kShownAt by kNear.
constexpr float kHeldAt = 0.7f;
constexpr float kShownAt = 0.2f;
constexpr float kNear = kShownAt / kHeldAt;
constexpr float kBackdropAt = 0.29f;
constexpr float kBackdropSize = 3.0f;
// The game's view is wide, and a wide view stretches what is at its sides: a model in a corner slot would be a
// sixth longer than one in the middle. While the screen is open the camera has a long lens, so many times the
// game's, and what is shown is made as much smaller.
constexpr float kLens = 3.0f;
constexpr float kDragTurn = 0.008f; // Radians a canvas unit of the mouse.
constexpr float kStickTurn = 2.5f;  // Radians a second.
// How much of its cell a slot's model takes, from corner to corner.
constexpr float kFill = 0.92f;
// The lamp over an inspected item, beside the eye; the slots' is over the middle of them, behind the eye, so that
// all are lit alike. A lamp brought nearer by kNear gives the same light with kNear squared of its candela.
constexpr glm::vec3 kInspectLamp{0.35f * kNear, 0.4f * kNear, -0.2f * kNear};
constexpr float kInspectCandela = 2.5f * kNear * kNear;
constexpr float kShelfLampUp = 0.45f * kNear;
constexpr float kShelfLampBack = 0.3f * kNear;
constexpr float kShelfCandela = 10.0f * kNear * kNear;

Player* FindPlayer(scene::Scene& scene) {
    Player* found = nullptr;
    scene.World().Each<Player>([&found](ecs::Entity /*entity*/, Player& player) { found = &player; });
    return found;
}

ecs::Entity FindPlayerEntity(scene::Scene& scene) {
    ecs::Entity found;
    scene.World().Each<Player>([&found](ecs::Entity entity, const Player& /*player*/) { found = entity; });
    return found;
}

/// An item's name in the player's language. The key is kept while the text is looked up: a missing text is its key.
std::string Name(const HudAssets& hud, std::string_view id) {
    const std::string key = ItemName(id);
    return std::string(T(hud, key));
}

/// Whether an item is the weapon in the player's hands.
constexpr std::array<std::string_view, kWeaponKinds> kWeaponIds{"handgun", "rifle"};

bool InHand(const Player& player, std::string_view id) {
    return id == kWeaponIds[static_cast<std::size_t>(player.weapon)];
}

/// The weapon an item is, by its place in the player's weapons; none for what is not one.
std::optional<std::size_t> WeaponIndexOf(std::string_view id) {
    for (std::size_t index = 0; index < kWeaponIds.size(); ++index) {
        if (id == kWeaponIds[index]) {
            return index;
        }
    }
    return std::nullopt;
}

/// Whether a slot's count is worth writing: more than one, or rounds, of which one is still a count.
bool Counted(const ItemStack& stack) {
    const ItemDef* item = FindItem(stack.id);
    return stack.count > 1 || (item != nullptr && item->use == ItemUse::Ammo);
}

/// What a row of the item box says: the item's name and how many.
std::string BoxLabel(const HudAssets& hud, const ItemStack& stack) {
    std::string label = Name(hud, stack.id);
    if (Counted(stack)) {
        label += std::format("  x{}", stack.count);
    }
    return label;
}

ui::Rect Row(float left, float top, std::size_t index) {
    return {{left, top + (static_cast<float>(index) * (kRowHeight + kRowGap))}, {kPanelWidth, kRowHeight}};
}

/// The edge of a rectangle, inside it.
void DrawEdge(ui::Canvas& canvas, const ui::Rect& rect, float width, const glm::vec4& color) {
    const glm::vec2 corner = rect.position;
    const glm::vec2 size = rect.size;
    canvas.FillRect({corner, {size.x, width}}, color);
    canvas.FillRect({{corner.x, corner.y + size.y - width}, {size.x, width}}, color);
    canvas.FillRect({{corner.x, corner.y + width}, {width, size.y - (width * 2.0f)}}, color);
    canvas.FillRect({{corner.x + size.x - width, corner.y + width}, {width, size.y - (width * 2.0f)}}, color);
}

/// A slot's cell over its model: an edge, how many it holds, and a mark on the weapon in hand. The model is in the
/// scene, so nothing is filled over it but a breath of red on the one looked at.
void DrawCell(ui::Canvas& canvas, const HudAssets& hud, const Player& player, const ItemStack& stack,
              const ui::Rect& cell, bool lookedAt) {
    if (lookedAt) {
        // The picture is blended as light: a fiftieth of red is already a red seen over the dark.
        canvas.FillRect(cell, {kAccent.r, kAccent.g, kAccent.b, 0.02f});
        DrawEdge(canvas, cell, 3.0f, kAccent);
    } else {
        DrawEdge(canvas, cell, 2.0f, {1.0f, 1.0f, 1.0f, stack.Empty() ? 0.07f : 0.16f});
    }
    if (stack.Empty()) {
        return;
    }
    const glm::vec4 shadow{0.0f, 0.0f, 0.0f, 0.9f};
    if (Counted(stack)) {
        canvas.DrawText(
            *hud.boldFont, std::format("{}", stack.count), cell.position + cell.size - glm::vec2(12.0f, 8.0f),
            {.size = 30.0f, .horizontal = ui::Align::End, .vertical = ui::Align::End, .shadowColor = shadow});
    }
    // A weapon's rounds in it (ADR-0193): the HUD no longer says them.
    if (const std::optional<std::size_t> weapon = WeaponIndexOf(stack.id); weapon.has_value()) {
        const WeaponState& state = player.weapons[*weapon];
        canvas.DrawText(*hud.boldFont, std::format("{}", state.magazine),
                        cell.position + cell.size - glm::vec2(12.0f, 8.0f),
                        {.size = 30.0f,
                         .color = state.magazine > 0 ? glm::vec4(0.55f, 0.85f, 0.5f, 1.0f) : kAccent,
                         .horizontal = ui::Align::End,
                         .vertical = ui::Align::End,
                         .shadowColor = shadow});
    }
    if (InHand(player, stack.id)) {
        canvas.FillRect({cell.position + glm::vec2(10.0f, 12.0f), {4.0f, 20.0f}}, kAccent);
        canvas.DrawText(*hud.font, T(hud, "inventory.in_hand"), cell.position + glm::vec2(22.0f, 10.0f),
                        {.size = 22.0f, .shadowColor = shadow});
    }
}

/// How the player is (ADR-0193), in a word and its color, under its name: no number, no bar.
void DrawHealth(ui::Canvas& canvas, const HudAssets& hud, const Player& player, glm::vec2 corner, float width) {
    // Green while it is safe, amber when a few blows are left, red at the last.
    const Condition condition = ConditionOf(player.health);
    const glm::vec4 color = condition == Condition::Fine      ? glm::vec4(0.38f, 0.72f, 0.4f, 1.0f)
                            : condition == Condition::Caution ? glm::vec4(0.88f, 0.66f, 0.2f, 1.0f)
                                                              : kAccent;
    const std::string_view word = condition == Condition::Fine      ? "inventory.fine"
                                  : condition == Condition::Caution ? "inventory.caution"
                                                                    : "inventory.danger";
    canvas.DrawText(*hud.font, T(hud, "inventory.health"), corner, {.size = 28.0f, .color = kFaint});
    canvas.DrawText(*hud.boldFont, T(hud, word), {corner.x + width, corner.y},
                    {.size = 28.0f, .color = color, .horizontal = ui::Align::End});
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

/// An item's model under a pivot that hangs from the camera: the model's middle at the pivot, and the model scaled
/// to so many meters across, along its longest side or from corner to corner. Null when it cannot be shown.
ecs::Entity ShowModel(scene::Scene& scene, const ItemDef& item, float across, bool cornerToCorner) {
    ecs::World& world = scene.World();
    const ecs::Entity camera = scene.ActiveCamera();
    core::Result<const scene::Model*> model = scene.Assets().LoadModel(item.model);
    if (!model || !world.IsAlive(camera)) {
        DAI_LOG_WARNING("sandbox", "Cannot show the item '{}'", item.id);
        return {};
    }
    const auto [low, high] = ModelBounds(**model);
    const glm::vec3 extent = high - low;
    const float longest = cornerToCorner ? glm::length(extent) : std::max({extent.x, extent.y, extent.z});
    const float scale = across / std::max(longest, 0.01f);
    const ecs::Entity pivot = world.Create();
    world.Add<ecs::LocalTransform>(pivot, ecs::LocalTransform{});
    static_cast<void>(world.SetParent(pivot, camera));
    if (core::Result<ecs::Entity> instance = scene::Instantiate(world, **model)) {
        ecs::LocalTransform& placed = world.Get<ecs::LocalTransform>(*instance);
        placed.scale = glm::vec3(scale);
        placed.translation = -(low + high) * 0.5f * scale;
        static_cast<void>(world.SetParent(*instance, pivot));
        // It must not shadow the room behind it.
        world.Each<scene::MeshRenderer>([&world, pivot](ecs::Entity entity, scene::MeshRenderer& renderer) {
            if (world.IsDescendantOf(entity, pivot)) {
                renderer.castsShadows = false;
            }
        });
    }
    return pivot;
}

/// The turn that makes what is at a place of the camera's space face the camera, upright: its +Z towards the eye.
/// Off the middle of the view, a thing that only looked along the camera would be seen from its side.
glm::quat Facing(const glm::vec3& at) {
    const glm::vec3 toEye = glm::normalize(-at);
    const glm::vec3 right = glm::normalize(glm::cross(math::kUp, toEye));
    return glm::quat_cast(glm::mat3(right, glm::cross(toEye, right), toEye));
}

} // namespace

void InventoryScreen::Open(app::Application& app, bool box, std::optional<std::size_t> inspect) {
    // The dark wall's mesh, made once: the first picture of the screen already has it.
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
    m_fieldOfView = app.Renderer().FieldOfView();
    m_box = box;
    m_mode = Mode::Slots;
    m_slot = 0;
    m_lookedAt = 0.0f;
    m_note.clear();
    m_pendingInspect = inspect;
}

void InventoryScreen::Switch(ui::Context& ui, Mode mode) {
    m_mode = mode;
    ui.ResetFocus();
}

void InventoryScreen::Inspect(scene::Scene& scene, Player& player) {
    StopInspecting(scene);
    ClearShelf(scene);
    if (!player.inventory.has_value() || m_slot >= player.inventory->Capacity()) {
        return;
    }
    const ItemStack& stack = player.inventory->Slots()[m_slot];
    const ItemDef* item = stack.Empty() ? nullptr : FindItem(stack.id);
    if (item == nullptr) {
        return;
    }
    // A pivot in front of the camera, which turns; the model in it, centred and as large as the item held would look.
    SetStage(scene);
    m_shown = ShowModel(scene, *item, item->size * kNear / kLens, false);
    if (!scene.World().IsAlive(m_shown)) {
        return;
    }
    ecs::LocalTransform& pivot = scene.World().Get<ecs::LocalTransform>(m_shown);
    pivot.translation = {0.0f, 0.0f, -kShownAt};
    pivot.rotation = m_turn;
    LightStage(scene, kInspectLamp, kInspectCandela);
    m_shownId = stack.id;
}

void InventoryScreen::LightStage(scene::Scene& scene, const glm::vec3& lamp, float candela) {
    ecs::World& world = scene.World();
    if (world.IsAlive(m_light)) {
        world.Get<ecs::LocalTransform>(m_light).translation = lamp;
        world.Get<scene::Light>(m_light).intensity = candela;
    }
}

void InventoryScreen::SetStage(scene::Scene& scene) {
    ecs::World& world = scene.World();
    const ecs::Entity camera = scene.ActiveCamera();
    if (!world.IsAlive(camera)) {
        return;
    }
    // A lamp that lights only what is near, dark until it is placed. The weapon in hand would stand in the picture:
    // it is put away until the game goes on, as for a cutscene. And the long lens, before anything is placed by where
    // it shows.
    if (!world.IsAlive(m_light)) {
        m_light = world.Create();
        world.Add<ecs::LocalTransform>(m_light, ecs::LocalTransform{});
        world.Add<scene::Light>(m_light, scene::Light{.color = {1.0f, 0.93f, 0.85f}, .intensity = 0.0f, .range = 1.5f});
        static_cast<void>(world.SetParent(m_light, camera));
        HideWeapons(scene, FindPlayerEntity(scene));
        if (scene::Camera* lens = world.TryGet<scene::Camera>(camera)) {
            m_zoomBefore = std::exchange(lens->zoom, kLens);
        }
    }
    if (!m_backdropMesh.IsNull() && !world.IsAlive(m_backdrop)) {
        m_backdrop = world.Create();
        ecs::LocalTransform wall;
        wall.translation = {0.0f, 0.0f, -kBackdropAt};
        wall.scale = {kBackdropSize, kBackdropSize, 0.004f};
        world.Add<ecs::LocalTransform>(m_backdrop, wall);
        world.Add<scene::MeshRenderer>(
            m_backdrop,
            scene::MeshRenderer{.mesh = m_backdropMesh, .material = m_backdropMaterial, .castsShadows = false});
        static_cast<void>(world.SetParent(m_backdrop, camera));
    }
}

void InventoryScreen::ClearStage(scene::Scene& scene) {
    ecs::World& world = scene.World();
    // The game's own lens again.
    scene::Camera* lens =
        world.IsAlive(scene.ActiveCamera()) ? world.TryGet<scene::Camera>(scene.ActiveCamera()) : nullptr;
    if (const std::optional<float> zoom = std::exchange(m_zoomBefore, std::nullopt);
        zoom.has_value() && lens != nullptr) {
        lens->zoom = *zoom;
    }
    for (ecs::Entity* entity : {&m_light, &m_backdrop}) {
        if (world.IsAlive(*entity)) {
            world.Destroy(*entity);
        }
        *entity = {};
    }
}

void InventoryScreen::StopInspecting(scene::Scene& scene) {
    if (scene.World().IsAlive(m_shown)) {
        scene.World().Destroy(m_shown);
    }
    m_shown = {};
    m_shownId.clear();
}

void InventoryScreen::LayShelf(scene::Scene& scene, const Inventory& bag, const SlotGrid& grid, glm::vec2 canvas) {
    ecs::World& world = scene.World();
    const ecs::Entity camera = scene.ActiveCamera();
    if (!world.IsAlive(camera) || canvas.x <= 0.0f || canvas.y <= 0.0f) {
        return;
    }
    SetStage(scene);
    // Where a place of the canvas is in the camera's space: by the field of view the renderer draws it with.
    const scene::Camera* lens = world.TryGet<scene::Camera>(camera);
    const float aspect = canvas.x / canvas.y;
    const float fieldOfView =
        renderer::VerticalFieldOfView({.verticalFov = lens != nullptr ? lens->verticalFov : std::nullopt,
                                       .zoom = lens != nullptr ? lens->zoom : 1.0f},
                                      m_fieldOfView, aspect);
    const float metersAUnit = math::HeightInView(fieldOfView, kShownAt) / canvas.y;
    const auto placeOf = [&](glm::vec2 point) {
        return math::PointInView(point / canvas, fieldOfView, aspect, kShownAt);
    };

    const std::span<const ItemStack> slots = bag.Slots();
    for (std::size_t slot = slots.size(); slot < m_shelf.size(); ++slot) {
        if (world.IsAlive(m_shelf[slot].pivot)) {
            world.Destroy(m_shelf[slot].pivot);
        }
    }
    m_shelf.resize(slots.size());
    const float across = grid.cell * metersAUnit * kFill;
    for (std::size_t slot = 0; slot < slots.size(); ++slot) {
        Shown& shown = m_shelf[slot];
        const ItemDef* item = slots[slot].Empty() ? nullptr : FindItem(slots[slot].id);
        const std::string_view id = item != nullptr ? std::string_view(slots[slot].id) : std::string_view{};
        // Another item in the slot, or a cell of another size: its model is made anew.
        if (shown.id != id || std::abs(shown.across - across) > 1e-4f ||
            (item != nullptr && !world.IsAlive(shown.pivot))) {
            if (world.IsAlive(shown.pivot)) {
                world.Destroy(shown.pivot);
            }
            shown = {.pivot = item != nullptr ? ShowModel(scene, *item, across, true) : ecs::Entity{},
                     .id = std::string(id),
                     .across = across};
        }
        if (item == nullptr || !world.IsAlive(shown.pivot)) {
            continue;
        }
        const glm::vec3 at = placeOf(grid.Middle(slot));
        ecs::LocalTransform& pivot = world.Get<ecs::LocalTransform>(shown.pivot);
        pivot.translation = at;
        pivot.rotation = Facing(at) * SlotTurn(*item, slot == m_slot ? m_lookedAt : 0.0f);
    }
    // One lamp for all of them: over the middle of the grid, behind the eye.
    const glm::vec3 middle = placeOf(grid.corner + (grid.Size() * 0.5f));
    LightStage(scene, {middle.x, middle.y + kShelfLampUp, kShelfLampBack}, kShelfCandela);
}

void InventoryScreen::ClearShelf(scene::Scene& scene) {
    for (const Shown& shown : m_shelf) {
        if (scene.World().IsAlive(shown.pivot)) {
            scene.World().Destroy(shown.pivot);
        }
    }
    m_shelf.clear();
}

void InventoryScreen::Update(app::Application& app, scene::Scene& scene, float delta) {
    m_fieldOfView = app.Renderer().FieldOfView();
    m_lookedAt += delta;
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

    if (m_mode == Mode::Inspect) {
        // The scene shows the item: only words over it.
        game::DrawTitle(canvas, hud, Name(hud, m_shownId), 110.0f, 70.0f, glm::vec4(1.0f));
        if (!m_note.empty()) {
            game::DrawLine(canvas, hud, T(hud, m_note), size.y - 250.0f);
        }
        game::DrawLine(canvas, hud, T(hud, "inventory.turn"), size.y - 190.0f);
        if (ui.Button(T(hud, "inventory.back"),
                      {{(size.x - kPanelWidth) * 0.5f, size.y - 140.0f}, {kPanelWidth, kRowHeight}})) {
            // The item stays for this frame, whose words are its own; the slots take its place on the next.
            Switch(ui, Mode::Actions);
        }
        return false;
    }
    StopInspecting(scene);

    // The slots and the panel beside them, centred as one.
    const float left = (size.x - (kGridWidth + kBetween + kPanelWidth)) * 0.5f;
    const float panel = left + kGridWidth + kBetween;
    const SlotGrid grid = LayOutSlots(bag.Capacity(), {left, kTop}, kGridHeight, kMostCell, kCellGap);
    canvas.DrawText(*hud.boldFont, T(hud, m_box ? "inventory.box" : "inventory.title"), {left, 92.0f}, {.size = 64.0f});
    canvas.FillRect({{left, 172.0f}, {kGridWidth + kBetween + kPanelWidth, 2.0f}}, {1.0f, 1.0f, 1.0f, 0.18f});
    DrawHealth(canvas, hud, *player, {panel, 104.0f}, kPanelWidth);

    // The slots. While one's actions are chosen, they are only drawn.
    const bool choosing = m_mode == Mode::Slots;
    std::optional<std::size_t> used;
    bool onASlot = !choosing;
    for (std::size_t slot = 0; slot < bag.Capacity(); ++slot) {
        const ui::Rect cell{grid.Corner(slot), {grid.cell, grid.cell}};
        if (choosing) {
            const ui::Context::Cell area = ui.Area(cell);
            if (area.focused) {
                onASlot = true;
                if (m_slot != slot) {
                    m_slot = slot;
                    m_lookedAt = 0.0f;
                }
            }
            if (area.used) {
                used = slot;
            }
        }
    }
    m_slot = std::min(m_slot, bag.Capacity() > 0 ? bag.Capacity() - 1 : 0);
    for (std::size_t slot = 0; slot < bag.Capacity(); ++slot) {
        DrawCell(canvas, hud, *player, bag.Slots()[slot], {grid.Corner(slot), {grid.cell, grid.cell}},
                 onASlot && slot == m_slot);
    }
    const ItemStack looked = m_slot < bag.Capacity() ? bag.Slots()[m_slot] : ItemStack{};
    const ItemDef* item = looked.Empty() ? nullptr : FindItem(looked.id);

    float y = kTop;
    if (m_box) {
        // What is looked at, under the slots; the panel is the box's.
        if (item != nullptr) {
            canvas.DrawText(*hud.font, Name(hud, looked.id), {left, kTop + grid.Size().y + 14.0f},
                            {.size = 30.0f, .color = kFaint});
        }
    } else if (item != nullptr) {
        // What it is, how many, and what is said of it.
        canvas.DrawText(*hud.boldFont, Name(hud, looked.id), {panel, y}, {.size = 50.0f});
        y += 66.0f;
        std::string line;
        if (Counted(looked)) {
            line = std::format("x{}", looked.count);
        }
        if (InHand(*player, looked.id)) {
            line += (line.empty() ? "" : "   ") + std::string(T(hud, "inventory.in_hand"));
        }
        if (!line.empty()) {
            canvas.DrawText(*hud.font, line, {panel, y}, {.size = 28.0f, .color = kAccent});
        }
        y += 44.0f;
        const std::string aboutKey = ItemAbout(looked.id);
        const std::string_view about = T(hud, aboutKey);
        if (about != aboutKey) {
            constexpr float kAboutSize = 28.0f;
            const std::vector<std::string> lines = WrapText(about, kPanelWidth, [&hud](std::string_view piece) {
                return ui::MeasureText(*hud.font, piece, kAboutSize).x;
            });
            for (std::size_t index = 0; index < std::min<std::size_t>(lines.size(), 4); ++index) {
                canvas.DrawText(*hud.font, lines[index], {panel, y + (static_cast<float>(index) * 38.0f)},
                                {.size = kAboutSize, .color = kFaint});
            }
        }
    }
    // The buttons, at one height whatever is looked at.
    const float buttons = kTop + 300.0f;
    const auto note = [&](float at) {
        if (!m_note.empty()) {
            canvas.DrawText(*hud.font, T(hud, m_note), {panel, at}, {.size = 30.0f});
        }
    };

    if (m_mode == Mode::Actions) {
        LayShelf(scene, bag, grid, size);
        if (item == nullptr) {
            Switch(ui, Mode::Slots);
            return false;
        }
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
        std::optional<std::size_t> chosen;
        for (std::size_t index = 0; index < labels.size(); ++index) {
            if (ui.Button(labels[index], Row(panel, buttons, index))) {
                chosen = index;
            }
        }
        if (!chosen.has_value()) {
            return false;
        }
        switch (actions[*chosen]) {
        case 0:
            UseItem(*player, m_slot);
            m_note = player->message;
            Switch(ui, Mode::Slots);
            break;
        case 1:
            // On the next frame: this one's picture is already the slots'.
            m_pendingInspect = m_slot;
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

    // A slot used: its actions, or at a box its item into the box, but not the weapon in hand.
    if (used.has_value() && !bag.Slots()[*used].Empty()) {
        const ItemStack& stack = bag.Slots()[*used];
        if (!m_box) {
            m_slot = *used;
            LayShelf(scene, bag, grid, size);
            Switch(ui, Mode::Actions);
            return false;
        }
        if (InHand(*player, stack.id)) {
            m_note = "inventory.in_hand_kept";
        } else {
            ItemStack moved = bag.TakeSlot(*used);
            if (const int kept = player->box.Add(moved.id, moved.count); kept > 0) {
                bag.Set(*used, {.id = moved.id, .count = kept});
                m_note = "inventory.box_full";
            }
            ReadInventory(*player);
        }
    }

    float bottom = buttons;
    if (m_box) {
        // The box's items, in the panel: using one moves as much of it as fits into the slots.
        std::size_t shown = 0;
        for (std::size_t slot = 0; slot < player->box.Capacity(); ++slot) {
            const ItemStack& stack = player->box.Slots()[slot];
            if (stack.Empty()) {
                continue;
            }
            if (ui.Button(BoxLabel(hud, stack), Row(panel, kTop, shown++))) {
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
            canvas.DrawText(*hud.font, T(hud, "inventory.box_empty"), {panel, kTop + (kRowHeight * 0.5f)},
                            {.size = 34.0f, .color = kFaint, .vertical = ui::Align::Center});
            shown = 1;
        }
        bottom = kTop + (static_cast<float>(shown) * (kRowHeight + kRowGap)) + 56.0f;
        note(bottom - 44.0f);
    } else {
        note(buttons - 50.0f);
    }
    LayShelf(scene, bag, grid, size);

    // The map, from here too (ADR-0151), and the files read (ADR-0166).
    std::size_t row = 0;
    if (!m_box && !player->mapRooms.empty() && ui.Button(T(hud, "inventory.map"), Row(panel, bottom, row++))) {
        player->wantsMap = true;
        return true;
    }
    if (!m_box && !player->files.empty() && ui.Button(T(hud, "inventory.files"), Row(panel, bottom, row++))) {
        player->wantsFiles = true;
        return true;
    }
    return ui.Button(T(hud, "inventory.close"), Row(panel, bottom, row));
}

void InventoryScreen::Close(scene::Scene& scene) {
    StopInspecting(scene);
    ClearShelf(scene);
    ClearStage(scene);
    m_mode = Mode::Slots;
}

} // namespace sandbox
