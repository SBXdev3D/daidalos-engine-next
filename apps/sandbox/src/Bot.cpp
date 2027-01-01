// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Bot.hpp"

#include <daidalos/app/InputScript.hpp>
#include <daidalos/logging/Log.hpp>

#include <game/world/Puzzles.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <variant>

#include "Combat.hpp"

namespace sandbox {

using namespace daidalos;

namespace {

// How fast it turns, in radians a second, and how far off its way it may look and still walk.
constexpr float kTurns = 7.0f;
constexpr float kFacing = 0.5f;
// Metres around it where the dead fall.
constexpr float kFells = 6.0f;
// Seconds a screen that holds the game stays before it closes it: a file it read.
constexpr float kReads = 0.5f;
// It gives up a level that takes it longer to walk than this.
constexpr double kLongestWalk = 2.0 * 3600.0;

/// Whether something in the level still asks for an item: a dial, or a door's lock.
[[nodiscard]] bool AskedFor(ecs::World& world, std::string_view item) {
    bool asked = false;
    world.Each<game::PuzzleDial>([&](ecs::Entity /*entity*/, const game::PuzzleDial& dial) {
        asked = asked || std::ranges::find(dial.needs, item) != dial.needs.end();
    });
    world.Each<game::Door>([&](ecs::Entity /*entity*/, const game::Door& door) {
        asked = asked || std::ranges::any_of(door.locks,
                                             [item](const std::string& lock) { return game::LockItem(lock) == item; });
    });
    return asked;
}

/// Looks into what it carries, as a player turns it round to find what it hides, and throws away the rest: its hands
/// never get full, and all there is to take is tried.
void SortPockets(ecs::World& world, Player& player) {
    if (!player.inventory.has_value()) {
        return;
    }
    bool changed = false;
    for (std::size_t slot = 0; slot < player.inventory->Capacity(); ++slot) {
        const std::string id = player.inventory->Slots()[slot].id;
        const game::ItemDef* item = game::FindItem(id);
        if (item == nullptr) {
            continue;
        }
        if (item->reveal.has_value()) {
            game::Say(player, game::RevealHidden(player, slot));
            DAI_LOG_INFO("bot", "It opens '{}'", id);
            changed = true;
        } else if (item->use != game::ItemUse::Weapon && item->use != game::ItemUse::Key && !item->kept &&
                   !AskedFor(world, id)) {
            static_cast<void>(player.inventory->TakeSlot(slot));
            changed = true;
        }
    }
    if (changed) {
        ReadInventory(player);
    }
}

} // namespace

void Bot::Hold(std::string_view control, bool held, platform::WindowId window, std::vector<platform::Event>& events) {
    const auto found = std::ranges::find(m_held, control);
    if ((found != m_held.end()) == held) {
        return;
    }
    if (held) {
        m_held.push_back(control);
    } else {
        m_held.erase(found);
    }
    const auto bound = std::ranges::find(m_controls, control, &game::Control::id);
    const std::optional<input::ActionMap::Button> button =
        bound != m_controls.end() ? game::BoundButton(*m_cvars, *bound, input::Device::KeyboardMouse) : std::nullopt;
    if (!button.has_value()) {
        return;
    }
    if (const std::optional<platform::Event> event = app::EventOf(*button, held, window)) {
        events.push_back(*event);
    }
}

void Bot::HoldNothing(platform::WindowId window, std::vector<platform::Event>& events) {
    while (!m_held.empty()) {
        Hold(m_held.back(), false, window, events);
    }
}

void Bot::Report() {
    m_over = true;
    const std::vector<std::string>& problems = m_walker.Problems();
    for (const std::string& problem : problems) {
        DAI_LOG_ERROR("bot", "{}", problem);
    }
    DAI_LOG_INFO("bot", "The bot walked {:.0f} m in {:.0f} minutes and used {} things: {}", m_walker.Metres(),
                 m_walker.Seconds() / 60.0, m_walker.Used(),
                 problems.empty() ? std::string("the level can be walked whole")
                                  : std::format("{} problems", problems.size()));
}

void Bot::Play(app::Application& app, double delta, platform::WindowId window, std::vector<platform::Event>& events) {
    scene::Scene* scene = app.CurrentScene();
    ecs::Entity entity;
    if (scene != nullptr) {
        scene->World().Each<Player>([&entity](ecs::Entity found, const Player& /*player*/) { entity = found; });
    }
    if (m_over || entity.IsNull()) {
        return;
    }
    const auto seconds = static_cast<float>(delta);
    if (scene->IsPaused()) {
        // A file it read, on its screen: closed after a moment. Not the wait for the level.
        HoldNothing(window, events);
        m_paused += seconds;
        if (m_started && m_paused > kReads) {
            m_paused = 0.0f;
            events.emplace_back(platform::KeyPressed{.window = window, .key = platform::Key::Escape});
            events.emplace_back(platform::KeyReleased{.window = window, .key = platform::Key::Escape});
        }
        return;
    }
    m_started = true;
    m_paused = 0.0f;
    Player& player = scene->World().Get<Player>(entity);
    player.unharmed = true;
    if (scene->InCinematic()) {
        HoldNothing(window, events);
        return;
    }
    FellZombies(*scene, player.feet, kFells);
    SortPockets(scene->World(), player);

    const game::Walker::Moves moves = m_walker.Step(*scene, entity, player, seconds);
    if (player.escaped || m_walker.Seconds() > kLongestWalk) {
        m_walker.Conclude(*scene, player);
    }
    if (m_walker.Done()) {
        HoldNothing(window, events);
        Report();
        app.RequestQuit();
        return;
    }
    bool facing = true;
    if (moves.look.has_value() && glm::length(*moves.look) > 1e-3f) {
        const glm::vec3 look = glm::normalize(*moves.look);
        const float yaw = std::remainder(std::atan2(-look.x, -look.z) - player.yaw, glm::two_pi<float>());
        const float pitch = std::asin(std::clamp(look.y, -1.0f, 1.0f)) - player.pitch;
        const float most = kTurns * seconds;
        const float counts = std::max(app.MouseSensitivity() * player.lookScale, 1e-6f);
        events.emplace_back(platform::MouseMoved{
            .window = window,
            .delta = -glm::vec2(std::clamp(yaw, -most, most), std::clamp(pitch, -most, most)) / counts});
        facing = std::abs(yaw) < kFacing;
    }
    Hold("move_forward", moves.forward && facing, window, events);
    Hold("move_back", moves.back && facing, window, events);
    Hold("run", moves.run && facing, window, events);
    Hold("move_left", moves.aside < 0, window, events);
    Hold("move_right", moves.aside > 0, window, events);
    Hold("interact", moves.use, window, events);
}

} // namespace sandbox
