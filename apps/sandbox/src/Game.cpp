// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Game.hpp"

#include <daidalos/app/Application.hpp>
#if DAI_DEV_TOOLS
#include <daidalos/app/DevTools.hpp>
#endif
#include <daidalos/core/CVarRegistry.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/renderer/CornellBox.hpp>
#include <daidalos/renderer/DarkCorridor.hpp>
#include <daidalos/renderer/MirrorRoom.hpp>
#include <daidalos/renderer/Primitives.hpp>
#include <daidalos/renderer/SceneView.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Level.hpp>

#include <game/Playtest.hpp>
#include <game/Shell.hpp>
#include <game/world/FilesScreen.hpp>
#include <game/world/InventoryScreen.hpp>
#include <game/world/MapScreen.hpp>
#include <game/world/TypewriterScreen.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/trigonometric.hpp>
#include <glm/vec3.hpp>

#include "Balance.hpp"
#include "Bot.hpp"
#include "Combat.hpp"
#include "Controls.hpp"
#include "Factory.hpp"
#include "Hud.hpp"

#if DAI_DEV_TOOLS
#include <imgui.h>
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace daidalos;

/// The value of sandbox.scene that builds the Cornell box instead of loading a level.
constexpr std::string_view kCornellBox = "cornell";
/// The value of sandbox.scene that builds the mirror room.
constexpr std::string_view kMirrorRoom = "mirrors";
/// The value of sandbox.scene that builds the dark corridor (ADR-0045).
constexpr std::string_view kDarkCorridor = "corridor";
/// The legacy demo's flight over the whole factory (ADR-0120), instead of the menu: sandbox.tour.
constexpr std::string_view kTourSequence = "Factory/Sequences/tour.sequence.json";

[[nodiscard]] sandbox::Player* FindPlayer(scene::Scene& scene) {
    sandbox::Player* found = nullptr;
    scene.World().Each<sandbox::Player>([&found](ecs::Entity /*entity*/, sandbox::Player& player) { found = &player; });
    return found;
}

[[nodiscard]] ecs::Entity FindPlayerEntity(scene::Scene& scene) {
    ecs::Entity found;
    scene.World().Each<sandbox::Player>(
        [&found](ecs::Entity entity, const sandbox::Player& /*player*/) { found = entity; });
    return found;
}

/// What the inventory's screen (ADR-0150) asks of the factory: how the player is (ADR-0193), in a word and its color,
/// green while it is safe, amber when a few blows are left, red at the last; and their weapons.
[[nodiscard]] game::InventoryRules InventoryRulesOf(scene::Scene& scene, sandbox::Player& player) {
    using sandbox::Condition;
    const Condition condition = sandbox::ConditionOf(player.health);
    return {.condition = condition == Condition::Fine      ? "inventory.fine"
                         : condition == Condition::Caution ? "inventory.caution"
                                                           : "inventory.danger",
            .conditionColor = condition == Condition::Fine      ? glm::vec4(0.38f, 0.72f, 0.4f, 1.0f)
                              : condition == Condition::Caution ? glm::vec4(0.88f, 0.66f, 0.2f, 1.0f)
                                                                : glm::vec4(0.85f, 0.15f, 0.1f, 1.0f),
            .inHand = sandbox::ItemOf(player.weapon),
            .loaded = [&player](std::string_view id) -> std::optional<int> {
                const std::optional<sandbox::WeaponKind> weapon = sandbox::WeaponOf(id);
                return weapon ? std::optional(player.weapons[static_cast<std::size_t>(*weapon)].magazine)
                              : std::nullopt;
            },
            .use = [&player](std::size_t slot) { static_cast<void>(sandbox::UseItem(player, slot)); },
            .changed = [&player] { sandbox::ReadInventory(player); },
            .hideHands = [&scene] { sandbox::HideWeapons(scene, FindPlayerEntity(scene)); }};
}

// The demo: a dark factory, on the level of the original Daidalos demo (docs/DEMO.md), as the rules of the shared
// game shell (ADR-0140).
class FactoryRules final : public game::Rules {
public:
    FactoryRules(game::GameIdentity identity, sandbox::FactoryOptions options)
        : m_identity(std::move(identity)), m_options(std::move(options)) {}

    [[nodiscard]] game::GameIdentity Identity() const override { return m_identity; }

    [[nodiscard]] std::span<const game::Control> Controls() const override { return sandbox::Controls(); }

    [[nodiscard]] input::ActionMap MakeActions(const core::CVarRegistry& cvars) const override {
        return sandbox::MakeActions(cvars, m_options.backOpensMenu);
    }

    [[nodiscard]] game::ShellActions Actions() const override {
        return {.menu = sandbox::Menu,
                .menuBack = sandbox::MenuBack,
                .toggleMouse = sandbox::ToggleMouse,
                .photograph = sandbox::Photograph,
                .restart = sandbox::Restart,
                .quickSave = sandbox::QuickSave,
                .quickLoad = sandbox::QuickLoad,
                .hold = sandbox::Fire,
                .skip = {sandbox::Jump, sandbox::Interact},
                .camera = {.forward = sandbox::MoveForward,
                           .right = sandbox::MoveRight,
                           .up = sandbox::Jump,
                           .down = sandbox::Crouch,
                           .fast = sandbox::Run}};
    }

    core::Result<void> Start(app::Application& app, scene::AssetLibrary& interfaceAssets) override {
        core::CVarRegistry& cvars = app.CVars();
        m_cvars = &cvars;
        m_settings.mouseSensitivity = app.MouseSensitivity();
        // The options of the controls the rules read (ADR-0192), as the menu changes them.
        m_runMode = cvars.Obtain<std::string>(
            "input.run", "hold",
            "How the run button runs (ADR-0192): \"hold\"; \"toggle\", pressed once, until the player stops or "
            "presses it again; or \"always\", the button then walking");
        m_restlessHouse = cvars
                              .Obtain<bool>("house.restless", false,
                                            "For a test of what the house does (ADR-0195): it hardly rests, and does "
                                            "not wait for the player to go further into it")
                              .Get();
        m_allStages = cvars
                          .Obtain<bool>("house.all_stages", false,
                                        "For a look at what the house does to its rooms (ADR-0196): every stage made "
                                        "as the level starts")
                          .Get();
        m_aimAssist = cvars.Obtain<double>(
            "input.aim_assist", sandbox::kAimAssistDefault,
            "How much a gamepad's aim is helped onto the dead (ADR-0192), from 0, none, to 1; the mouse's never is");
        // The interface's own (ADR-0075), which it declares before the game starts.
        m_textSize = cvars.Obtain<double>("game.text_size", 1.0, "Size of subtitles and captions, 1 by default");
        m_holdToEscape =
            cvars.Obtain<bool>("input.hold_to_escape", false,
                               "Shake free of a grab by holding the action button (ADR-0222), instead of pushing left "
                               "and right in turn");
        m_settings.darkness =
            static_cast<float>(cvars
                                   .Obtain<double>("sandbox.darkness", 1.0,
                                                   "1 is the factory's darkness; 0 shows it brighter, without its haze")
                                   .Get());
        m_levelDarkness = m_settings.darkness;
        m_tourDarkness = static_cast<float>(
            cvars
                .Obtain<double>("sandbox.tour_darkness", 0.5,
                                "The darkness while the tour flies, so that its rooms show (ADR-0120); 1 as in play")
                .Get());
        m_settings.startWithFlashlight =
            cvars.Obtain<bool>("sandbox.flashlight", false, "Start with the flashlight on").Get();
        m_settings.flashlightBattery =
            static_cast<float>(cvars
                                   .Obtain<double>("sandbox.flashlight_battery", 900.0,
                                                   "Seconds a full flashlight battery lasts; 0 never runs down")
                                   .Get());
        m_settings.checkpointSave = game::SavePath(Identity().saves, "checkpoint.save");
        // A game with an inventory has the difficulties (ADR-0167). This one is what a game starts on without the
        // menu, and what the menu's level is first built for: the menu asks, and a save keeps its own.
        if (m_options.inventory) {
            const std::string asked =
                cvars
                    .Obtain<std::string>(m_identity.prefix + ".difficulty", std::string(sandbox::kNormal),
                                         "\"normal\", or \"hard\": the level holds less, a blow takes half as much "
                                         "again, and a save at a typewriter takes an ink ribbon")
                    .Get();
            m_difficulty = asked == sandbox::kHard ? sandbox::kHard : sandbox::kNormal;
        }
        m_settings.classicMusic =
            cvars
                .Obtain<bool>(
                    "sandbox.classic_music", false,
                    "Play the old demo's music track alone, at full volume; otherwise it plays low under the score")
                .Get();
        m_settings.aperture = static_cast<float>(
            cvars
                .Obtain<double>("sandbox.aperture", 0.0,
                                "The camera's f-number for depth of field, as 2.8 or 8; 0 keeps everything sharp")
                .Get());
        m_settings.focusDistance =
            static_cast<float>(cvars.Obtain<double>("sandbox.focus", 3.0, "Meters the camera is focused at").Get());
        m_start =
            cvars.Obtain<std::string>("sandbox.start", "", "Where to start: 'x y z yaw pitch', in meters and degrees")
                .Get();
        m_tour = cvars
                     .Obtain<bool>("sandbox.tour", false,
                                   "Start in the level with the legacy demo's flight over the whole factory "
                                   "(ADR-0120), without the menu; any menu key skips it")
                     .Get();
        m_showcase = cvars
                         .Obtain<bool>("sandbox.showcase", false,
                                       "Put the effects of mesh particles and ribbons in front of the start")
                         .Get();
        m_checkpointAfter = static_cast<float>(
            cvars
                .Obtain<double>("sandbox.checkpoint_after", 0.0,
                                "Save the checkpoint after this many seconds of play, which no input does in a "
                                "test (ADR-0167); 0 does not")
                .Get());
        m_botPlays = cvars
                         .Obtain<bool>(m_identity.prefix + ".bot", false,
                                       "No one plays (ADR-0209): a bot walks the whole level, says what it could not "
                                       "come to, find or open, and quits. With the level's own menu off")
                         .Get();
        const std::int64_t drawnEvery =
            cvars
                .Obtain<std::int64_t>("bot.drawn_every", 600,
                                      "One in how many of the bot's frames is drawn, the game going as fast as it is "
                                      "simulated; 1 draws them all, at the clock's pace, to watch it")
                .Get();
        m_unwatched = m_botPlays && drawnEvery > 1;
        m_drawnEvery = static_cast<std::uint32_t>(std::clamp<std::int64_t>(drawnEvery, 1, 1'000'000));
        if (m_botPlays) {
            m_bot.emplace(cvars, sandbox::Controls());
            app.SetInputSource(
                [this, &app](double delta, platform::WindowId window, std::vector<platform::Event>& events) {
                    m_bot->Play(app, delta, window, events);
                });
        }
        m_playtests =
            cvars
                .Obtain<bool>("playtest.record", false,
                              "Leave a file of each run (ADR-0209): where the player went, was hurt, died and "
                              "shot. In playtests/ beside the saves, for scripts/view_playtests.py; it is "
                              "sent nowhere")
                .Get();
        m_settings.rumble = &app.Rumble();
        m_settings.movement.walkSpeed = m_options.walkSpeed;
        m_settings.movement.runFactor = m_options.runFactor;
        m_settings.demoTrack = m_options.demoTrack;
        m_fieldOfView = cvars.Obtain<double>("view.fov", 90.0,
                                             "Degrees across the view, from 30 to 150, for cameras without their own");
        DAI_TRY_ASSIGN(m_hud, sandbox::LoadHud(interfaceAssets));
        if (!m_options.marks.empty()) {
            DAI_TRY_ASSIGN(m_hud.marks, interfaceAssets.LoadTexture(m_options.marks));
        }
        return {};
    }

    void SetInterface(const game::InterfaceAssets& shared) override {
        static_cast<game::InterfaceAssets&>(m_hud) = shared;
    }

    [[nodiscard]] bool BuiltIn(std::string_view levelPath) const override {
        return levelPath == kCornellBox || levelPath == kMirrorRoom || levelPath == kDarkCorridor;
    }

    core::Result<void> Build(app::Application& app, scene::Scene& target, const core::Result<scene::Level>& level,
                             std::string_view levelPath, const input::ActionMap& actions) override {
        m_levelPath = levelPath;
        m_endShown = false;
        if (levelPath == kCornellBox) {
            const renderer::CornellBox box = renderer::MakeCornellBox();
            DAI_TRY(BuildTestRoom(app, target, box.parts, {&box.light, 1}, 2.75f));
        } else if (levelPath == kMirrorRoom) {
            const renderer::MirrorRoom room = renderer::MakeMirrorRoom();
            DAI_TRY(BuildTestRoom(app, target, room.parts, room.lights, 3.0f));
        } else if (levelPath == kDarkCorridor) {
            // Lit by nothing but the player's flashlight, which is on from the start.
            const renderer::DarkCorridor corridor = renderer::MakeDarkCorridor();
            DAI_TRY(BuildTestRoom(app, target, corridor.parts, {}, 20.0f));
            m_settings.startWithFlashlight = true;
        } else if (level) {
            // The difficulty asked for, or the one of the save this level is put back to (ADR-0167).
            bool hard = m_difficulty == sandbox::kHard;
            if (m_options.inventory && !m_settings.loadSave.empty()) {
                if (const std::optional<sandbox::SaveSummary> saved = sandbox::ReadSaveSummary(m_settings.loadSave)) {
                    hard = saved->hard;
                    // It is the game's from here on: starting over keeps it, and the end's screen names it.
                    m_difficulty = hard ? sandbox::kHard : sandbox::kNormal;
                    DAI_LOG_INFO("sandbox", "Going on from a save made on the {} difficulty", m_difficulty);
                }
            }
            m_settings.savesTakeRibbons = hard;
            core::Result<ecs::Entity> player = sandbox::BuildLevel(target, *level, levelPath,
                                                                   {.cachePaths = m_options.cachePaths,
                                                                    .inventory = m_options.inventory,
                                                                    .hard = hard,
                                                                    .takeByHand = m_options.takeByHand,
                                                                    .liftObjects = m_options.liftObjects,
                                                                    .flashlightCandela = m_options.flashlightCandela,
                                                                    .flashlightAtChest = m_options.flashlightAtChest,
                                                                    .litLux = m_options.litLux,
                                                                    .startHolstered = m_options.startHolstered,
                                                                    .voice = m_options.voice,
                                                                    .jumps = m_options.jumps,
                                                                    .house = m_options.house,
                                                                    .restlessHouse = m_restlessHouse,
                                                                    .allStages = m_allStages});
            if (!player) {
                return tl::unexpected(player.error());
            }
        } else if (level.error().code == core::ErrorCode::NotFound) {
            // Other levels can be tried with sandbox.scene, so a missing one is not fatal.
            DAI_LOG_INFO("sandbox", "No level, showing a test floor: {}", core::Format(level.error()));
            DAI_TRY(BuildTestFloor(app, target));
        } else {
            return tl::unexpected(level.error());
        }
        sandbox::AddSystems(target, app.Input(), actions, m_settings);
        ApplyStart(target);
        m_playtest.reset();
        m_playtestDue = m_playtests;
        if (m_unwatched) {
            app.SetUnwatched(kBotFrame, m_drawnEvery);
        }
        if (m_showcase) {
            // In front of where the player starts; entities are created after the search.
            std::optional<std::pair<glm::vec3, float>> start;
            target.World().Each<sandbox::Player, ecs::LocalTransform>(
                [&](ecs::Entity /*entity*/, const sandbox::Player& player, const ecs::LocalTransform& transform) {
                    start.emplace(transform.translation, player.yaw);
                });
            if (start) {
                sandbox::AddEffectShowcase(target, start->first, start->second);
            }
        }
        return {};
    }

    [[nodiscard]] game::Instead PlayInsteadOfMenu(app::Application& /*app*/, scene::Scene& target) override {
        if (!m_tour) {
            return game::Instead::Nothing;
        }
        // The tour stands in for the menu and the opening: it ends at the player's eyes.
        m_settings.tour = true;
        if (const core::Result<void> played = target.PlaySequenceFile(kTourSequence); !played) {
            DAI_LOG_WARNING("sandbox", "The tour: {}", core::Format(played.error()));
            return game::Instead::Failed;
        }
        m_tourPlaying = true;
        m_settings.darkness = m_tourDarkness;
        return game::Instead::Played;
    }
    [[nodiscard]] bool PlaysBeforeMenu() const override { return m_tour; }

    void Update(app::Application& app, float delta) override {
        m_settings.mouseSensitivity = app.MouseSensitivity();
        m_settings.runMode = sandbox::RunModeOf(m_runMode->Get());
        m_settings.holdToEscape = m_holdToEscape->Get();
        m_settings.aimAssist = std::clamp(static_cast<float>(m_aimAssist->Get()), 0.0f, 1.0f);
        // The prompts name the button of what the player last pressed something on (ADR-0180).
        for (const input::Device device : {input::Device::KeyboardMouse, input::Device::Gamepad}) {
            if (input::FirstPressed(app.Input(), device).has_value()) {
                m_device = device;
            }
        }
        LogPlaytest(app, delta);
        // sandbox.checkpoint_after: a save made by the clock, once.
        if (scene::Scene* current = app.CurrentScene();
            m_checkpointAfter > 0.0f && current != nullptr && !current->IsPaused() && FindPlayer(*current) != nullptr) {
            m_checkpointAfter -= delta;
            if (m_checkpointAfter <= 0.0f) {
                const core::Result<void> saved = sandbox::SaveGame(*current, m_settings.checkpointSave);
                if (saved) {
                    DAI_LOG_INFO("sandbox", "Saved the checkpoint, on the {} difficulty",
                                 FindPlayer(*current)->hard ? sandbox::kHard : sandbox::kNormal);
                } else {
                    DAI_LOG_WARNING("sandbox", "Checkpoint: {}", core::Format(saved.error()));
                }
            }
        }
        if (m_tourPlaying) {
            // Lighter while the tour flies, then back to the level's darkness over two seconds as it hands over.
            const bool flying = app.CurrentScene() != nullptr && app.CurrentScene()->InCinematic();
            const float target = flying ? m_tourDarkness : m_levelDarkness;
            const float step = 0.5f * delta;
            m_settings.darkness = std::clamp(target, m_settings.darkness - step, m_settings.darkness + step);
            m_tourPlaying = flying || m_settings.darkness != m_levelDarkness;
        }
    }

    void SetLoadSave(const std::filesystem::path& save) override { m_settings.loadSave = save; }

    [[nodiscard]] std::span<const std::string_view> Difficulties() const override {
        static constexpr std::array kDifficulties{sandbox::kNormal, sandbox::kHard};
        return m_options.inventory ? std::span<const std::string_view>(kDifficulties)
                                   : std::span<const std::string_view>();
    }
    [[nodiscard]] std::string_view Difficulty() const override { return m_difficulty; }
    void SetDifficulty(std::string_view difficulty) override {
        if (m_options.inventory) {
            m_difficulty = difficulty == sandbox::kHard ? sandbox::kHard : sandbox::kNormal;
        }
    }
    /// With typewriters (ADR-0152), a save is made at one.
    [[nodiscard]] bool QuickSaves() const override { return !m_options.inventory; }

    core::Result<void> Save(scene::Scene& scene, const std::filesystem::path& file) override {
        return sandbox::SaveGame(scene, file);
    }

    void DescribeState(scene::Scene& scene, scene::SaveData& state) override {
        // Without a player there is nothing of the game's to say.
        (void)sandbox::KeepGame(scene, state);
    }

    /// Death, or the way out, or, but in a house with a story of its own, the last zombie's.
    [[nodiscard]] game::Ending CheckEnd(scene::Scene& scene) override {
        const sandbox::Player* player = FindPlayer(scene);
        if (player == nullptr) {
            return game::Ending::None;
        }
        if (player->dead) {
            return game::Ending::Dead;
        }
        return sandbox::IsCleared(*player, !m_options.house) ? game::Ending::Complete : game::Ending::None;
    }

    [[nodiscard]] std::optional<game::PhotoSubject> Photograph(scene::Scene& scene) override {
        const ecs::Entity entity = FindPlayerEntity(scene);
        const sandbox::Player* player = FindPlayer(scene);
        if (player == nullptr || player->dead) {
            return std::nullopt;
        }
        sandbox::HideWeapons(scene, entity);
        return game::PhotoSubject{
            .yaw = player->yaw, .pitch = player->pitch, .body = scene.Physics().CharacterBody(player->character)};
    }

    /// The inventory (ADR-0150), asked for or at an item box.
    [[nodiscard]] bool WantsScreen(app::Application& app, scene::Scene& scene,
                                   const input::ActionMap& /*actions*/) override {
        sandbox::Player* player = FindPlayer(scene);
        if (player == nullptr || !player->inventory.has_value() || player->dead || player->grab.has_value()) {
            return false;
        }
        // A typewriter (ADR-0152), sat down at.
        if (std::exchange(player->atTypewriter, false)) {
            m_screen = Screen::Typewriter;
            m_typewriter.Open(game::SavePath(m_identity.saves, ""), m_settings.checkpointSave,
                              m_settings.savesTakeRibbons);
            return true;
        }
        // The map (ADR-0151), asked for by its key or from the inventory.
        if (std::exchange(player->wantsMap, false)) {
            m_screen = Screen::Map;
            m_map.Open(*player);
            return true;
        }
        // The files (ADR-0166), asked for from the inventory, or one just read.
        if (std::exchange(player->wantsFiles, false)) {
            m_screen = Screen::Files;
            m_files.Open(std::exchange(player->openFile, {}));
            return true;
        }
        const bool box = std::exchange(player->atBox, false);
        const bool asked = std::exchange(player->wantsInventory, false);
        if (!box && !asked) {
            return false;
        }
        m_screen = Screen::Inventory;
        m_inventory.Open(app, box, std::exchange(player->inspectSlot, std::nullopt));
        return true;
    }
    void UpdateScreen(app::Application& app, scene::Scene& scene, float delta) override {
        if (m_screen == Screen::Inventory) {
            if (sandbox::Player* player = FindPlayer(scene)) {
                m_inventory.Update(app, scene, *player, InventoryRulesOf(scene, *player), delta);
            }
        }
    }
    [[nodiscard]] bool DrawScreen(ui::Context& ui, ui::Canvas& canvas, app::Application& /*app*/,
                                  scene::Scene& scene) override {
        sandbox::Player* player = FindPlayer(scene);
        if (player == nullptr) {
            return true;
        }
        if (m_screen == Screen::Map) {
            return m_map.Draw(ui, canvas, m_hud, scene, *player);
        }
        if (m_screen == Screen::Typewriter) {
            return m_typewriter.Draw(ui, canvas, m_hud, *player, [&scene](const std::filesystem::path& file) {
                return sandbox::SaveGame(scene, file);
            });
        }
        if (m_screen == Screen::Files) {
            return m_files.Draw(ui, canvas, m_hud, *player);
        }
        // The inventory's map button closes it for the map, which opens on the next frame of play.
        return m_inventory.Draw(ui, canvas, m_hud, scene, *player, InventoryRulesOf(scene, *player));
    }
    void CloseScreen(app::Application& /*app*/, scene::Scene& scene) override {
        if (m_screen == Screen::Inventory) {
            m_inventory.Close(scene);
        }
    }

    void DrawHud(ui::Canvas& canvas, scene::Scene& scene) override {
        if (const sandbox::Player* player = FindPlayer(scene)) {
            sandbox::HudStyle style{.screen = m_options.hud};
            if (!m_options.hud) {
                style.markAt = MarkAt(canvas, scene, *player);
                style.textSize = static_cast<float>(m_textSize->Get());
            }
            sandbox::DrawHud(canvas, m_hud, *player, ActionButton(), style);
        }
    }

    [[nodiscard]] game::MenuChoice DrawEnd(ui::Context& ui, ui::Canvas& canvas, scene::Scene& scene,
                                           game::Ending ending, float playSeconds) override {
        sandbox::Player* player = FindPlayer(scene);
        if (player == nullptr) {
            return game::MenuChoice::None;
        }
        if (ending == game::Ending::Dead) {
            // The last save, to go on from (ADR-0167): read once, when the screen comes up.
            if (!std::exchange(m_endShown, true)) {
                m_lastSave = sandbox::ReadSaveSummary(m_settings.checkpointSave);
            }
            // The screen says it: the HUD's own line would lie over it.
            player->messageTime = 0.0f;
            return sandbox::DrawDeathScreen(ui, canvas, m_hud, *player, m_lastSave ? &*m_lastSave : nullptr);
        }
        return sandbox::DrawCompleteScreen(ui, canvas, m_hud, *player, playSeconds,
                                           m_options.inventory ? (player->hard ? sandbox::kHard : sandbox::kNormal)
                                                               : std::string_view{});
    }

    /// The game's part of the developer tools: its own window, and the player in the entity inspector.
    void AddDevTools(app::Application& app) override {
#if DAI_DEV_TOOLS
        app::DevTools* tools = app.Tools();
        if (tools == nullptr) {
            return;
        }
        tools->AddWindow("Game", [&app] {
            if (scene::Scene* current = app.CurrentScene()) {
                current->World().Each<sandbox::Player>([](ecs::Entity /*entity*/, const sandbox::Player& player) {
                    ImGui::Text("Zombies %d / %d", player.kills, player.zombieCount);
                });
            }
            ImGui::TextDisabled("WASD: move. Shift: run. Space: jump. C: crouch. E: use. F: flashlight.");
            ImGui::TextDisabled("Esc: menu. F5: restart. Tab: free the mouse.");
            ImGui::TextDisabled("Left button: fire. R: reload. 1, 2, Q or the wheel: weapons.");
        });
        // The house's mind (ADR-0194): its mood and what it measures of her, and a way to wake it or end its rest.
        tools->AddWindow("House", [&app] {
            scene::Scene* current = app.CurrentScene();
            if (current == nullptr) {
                return;
            }
            current->World().Each<sandbox::House, sandbox::Player>(
                [](ecs::Entity /*entity*/, sandbox::House& house, const sandbox::Player& player) {
                    ImGui::Text("Mood: %s%s", std::string(game::NameOf(house.mind.Mood())).c_str(),
                                house.woken ? "" : " (asleep)");
                    ImGui::ProgressBar(house.mind.Menace(), ImVec2(-1.0f, 0.0f), "menace");
                    ImGui::ProgressBar(player.fear, ImVec2(-1.0f, 0.0f), "her fear");
                    ImGui::Text("Rest %.0f s, clock %.0f s", house.mind.Rest(), house.mind.Clock());
                    ImGui::Text("Dark %.2f, noise %.2f, %.0f%% of the house", house.darkness, house.noise,
                                house.progress * 100.0f);
                    if (!house.woken && ImGui::Button("Wake it")) {
                        house.woken = true;
                    }
                    if (ImGui::Button("Fill its menace")) {
                        house.mind.SetMenace(1.0f);
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("End its rest")) {
                        house.mind.EndRest();
                    }
                });
        });
        tools->AddInspector<sandbox::Player>("Player", [](sandbox::Player& player) {
            ImGui::SliderInt("Health", &player.health, 0, 200);
            ImGui::SliderInt("Armor", &player.armor, 0, 200);
            ImGui::Checkbox("Has the flashlight", &player.hasFlashlight);
            ImGui::Checkbox("Has the red card", &player.hasRedCard);
            for (std::size_t kind = 0; kind < sandbox::kWeaponKinds; ++kind) {
                sandbox::WeaponState& weapon = player.weapons[kind];
                ImGui::PushID(static_cast<int>(kind));
                ImGui::Checkbox(kind == 0 ? "Handgun" : "Rifle", &weapon.owned);
                ImGui::SameLine();
                ImGui::SetNextItemWidth(120.0f);
                ImGui::InputInt("Reserve", &weapon.reserve);
                ImGui::PopID();
            }
            ImGui::Text("Feet %.2f %.2f %.2f, %d kills of %d", player.feet.x, player.feet.y, player.feet.z,
                        player.kills, player.zombieCount);
        });
#else
        static_cast<void>(app);
#endif
    }

    void Stop(scene::Scene* scene) override {
        if (scene == nullptr) {
            return;
        }
        if (const sandbox::Player* player = FindPlayer(*scene)) {
            DAI_LOG_INFO("sandbox", "Player's feet at {:.2f} {:.2f} {:.2f}, health {}", player->feet.x, player->feet.y,
                         player->feet.z, player->health);
        }
    }

private:
    /// What the run leaves (ADR-0209): a file begun once the level plays, and what happens in it.
    void LogPlaytest(app::Application& app, float delta) {
        scene::Scene* scene = app.CurrentScene();
        const sandbox::Player* player = scene != nullptr && !scene->IsPaused() ? FindPlayer(*scene) : nullptr;
        if (player == nullptr) {
            return;
        }
        if (std::exchange(m_playtestDue, false)) {
            core::Result<game::PlaytestLog> begun =
                game::PlaytestLog::Begin(game::SavePath("playtests", m_identity.prefix),
                                         {.game = m_identity.prefix,
                                          .version = DAI_VERSION,
                                          .level = m_levelPath,
                                          .difficulty = std::string(player->hard ? sandbox::kHard : sandbox::kNormal),
                                          .bot = m_botPlays,
                                          .continued = !m_settings.loadSave.empty()},
                                         player->mapRooms);
            if (begun) {
                m_playtest = std::move(*begun);
                DAI_LOG_INFO("sandbox", "This run is kept in '{}'", m_playtest->File().string());
            } else {
                DAI_LOG_WARNING("sandbox", "{}", core::Format(begun.error()));
            }
        }
        if (!m_playtest.has_value()) {
            return;
        }
        const game::MapRoom* room = game::RoomOf(*player);
        game::PlaytestLog::Moment moment{.feet = player->feet,
                                         .room = room != nullptr ? std::string_view(room->id) : std::string_view(),
                                         .health = player->health,
                                         .dead = player->dead,
                                         .shots = player->shots};
        for (const sandbox::WeaponState& weapon : player->weapons) {
            moment.rounds += weapon.owned ? weapon.magazine + weapon.reserve : 0;
        }
        if (const sandbox::House* house = scene->World().TryGet<sandbox::House>(FindPlayerEntity(*scene))) {
            moment.menace = house->mind.Menace();
            moment.fear = player->fear;
        }
        m_playtest->Update(moment, delta);
        if (player->escaped) {
            m_playtest->End("escaped");
        }
    }

    void ApplyStart(scene::Scene& target) const {
        glm::vec3 position{0.0f};
        float yaw = 0.0f;
        float pitch = 0.0f;
        // In front of the Cornell box's opening, unless told otherwise.
        std::istringstream text(!m_start.empty()               ? m_start
                                : m_levelPath == kCornellBox   ? std::string("0 1.5 9 0 0")
                                : m_levelPath == kMirrorRoom   ? std::string("0.6 1.6 6 0 -5")
                                : m_levelPath == kDarkCorridor ? std::string("0.2 1.5 -1 0 -3")
                                                               : m_start);
        if (!(text >> position.x >> position.y >> position.z >> yaw >> pitch)) {
            return;
        }
        ecs::World& world = target.World();
        std::vector<ecs::Entity> players;
        world.Each<sandbox::Player>([&](ecs::Entity entity, sandbox::Player& player) {
            player.yaw = glm::radians(yaw);
            player.pitch = glm::radians(pitch);
            players.push_back(entity);
        });
        for (const ecs::Entity entity : players) {
            sandbox::Teleport(target, entity, position);
        }
    }

    static core::Result<void> BuildTestFloor(app::Application& app, scene::Scene& target) {
        DAI_TRY_ASSIGN(renderer::MeshHandle cube, app.Renderer().CreateMesh(renderer::MakeCube(), "Test floor"));
        ecs::World& world = target.World();
        const ecs::Entity floor = world.Create();
        ecs::LocalTransform transform;
        transform.translation = {0.0f, -0.05f, 0.0f};
        transform.scale = {12.0f, 0.1f, 12.0f};
        world.Add<ecs::LocalTransform>(floor, transform);
        world.Add<scene::MeshRenderer>(floor, cube);
        const std::array<glm::vec3, 4> corners{glm::vec3(-6.0f, 0.0f, -6.0f), glm::vec3(-6.0f, 0.0f, 6.0f),
                                               glm::vec3(6.0f, 0.0f, 6.0f), glm::vec3(6.0f, 0.0f, -6.0f)};
        const std::array<std::uint32_t, 6> triangles{0, 1, 2, 0, 2, 3};
        DAI_TRY(target.Physics().AddStaticMesh(corners, triangles));
        DAI_TRY(sandbox::BuildLevel(target, scene::Level{}, ""));
        return {};
    }

    /// A test room built of cubes: the Cornell box (renderer::MakeCornellBox), the test scene of the path
    /// tracer, with sandbox.scene cornell, the mirror room (renderer::MakeMirrorRoom), of reflections and
    /// glass, with sandbox.scene mirrors, or the dark corridor (renderer::MakeDarkCorridor), of indirect
    /// light, with sandbox.scene corridor. Its floor spans x and z from -half to half, and goes on in front.
    static core::Result<void> BuildTestRoom(app::Application& app, scene::Scene& target,
                                            std::span<const renderer::CornellPart> parts,
                                            std::span<const renderer::Light> lights, float half) {
        DAI_TRY_ASSIGN(renderer::MeshHandle cube, app.Renderer().CreateMesh(renderer::MakeCube(), "Test room"));
        ecs::World& world = target.World();
        for (const renderer::CornellPart& part : parts) {
            DAI_TRY_ASSIGN(renderer::MaterialHandle material, app.Renderer().CreateMaterial(part.material));
            const ecs::Entity entity = world.Create();
            ecs::LocalTransform transform;
            transform.translation = part.position;
            transform.rotation = glm::angleAxis(part.yaw, glm::vec3(0.0f, 1.0f, 0.0f));
            transform.scale = part.size;
            world.Add<ecs::LocalTransform>(entity, transform);
            world.Add<scene::MeshRenderer>(entity, cube, material);
        }
        for (const renderer::Light& lamp : lights) {
            const ecs::Entity light = world.Create();
            ecs::LocalTransform lightTransform;
            lightTransform.translation = lamp.position;
            // Lights shine down their entity's -Z.
            lightTransform.rotation = glm::quat(glm::vec3(0.0f, 0.0f, -1.0f), glm::normalize(lamp.direction));
            world.Add<ecs::LocalTransform>(light, lightTransform);
            // The test rooms' colors are in candela already (ADR-0043).
            world.Add<scene::Light>(light, scene::Light{.type = lamp.type,
                                                        .color = lamp.color,
                                                        .range = lamp.range,
                                                        .innerAngle = lamp.innerAngle,
                                                        .outerAngle = lamp.outerAngle});
        }
        // Something to stand on, inside the room and in front of it.
        const std::array<glm::vec3, 4> corners{glm::vec3(-half, 0.0f, -half), glm::vec3(-half, 0.0f, 12.0f),
                                               glm::vec3(half, 0.0f, 12.0f), glm::vec3(half, 0.0f, -half)};
        const std::array<std::uint32_t, 6> triangles{0, 1, 2, 0, 2, 3};
        DAI_TRY(target.Physics().AddStaticMesh(corners, triangles));
        DAI_TRY(sandbox::BuildLevel(target, scene::Level{}, ""));
        return {};
    }

    /// The name of the action button as the player last played: a key's, or a gamepad button's.
    [[nodiscard]] std::string ActionButton() const {
        if (m_cvars == nullptr) {
            return {};
        }
        for (const game::Control& control : sandbox::Controls()) {
            if (control.action == sandbox::Interact) {
                const std::optional<input::ActionMap::Button> button = game::BoundButton(*m_cvars, control, m_device);
                return button.has_value() ? game::ShortName(*button) : std::string{};
            }
        }
        return {};
    }

    /// Seconds a frame of the bot's stands for, when no one watches: two fixed steps.
    static constexpr double kBotFrame = 1.0 / 30.0;
    bool m_botPlays = false;
    bool m_unwatched = false;
    std::uint32_t m_drawnEvery = 1;
    std::optional<sandbox::Bot> m_bot;
    bool m_playtests = false;
    /// A file is to be begun for the level just built.
    bool m_playtestDue = false;
    std::optional<game::PlaytestLog> m_playtest;

    const core::CVarRegistry* m_cvars = nullptr;
    /// Where what the action button would be used on shows on the canvas, through the active camera (ADR-0193).
    std::optional<glm::vec2> MarkAt(const ui::Canvas& canvas, scene::Scene& scene,
                                    const sandbox::Player& player) const {
        const ecs::Entity camera = scene.ActiveCamera();
        const ecs::WorldTransform* placed = scene.World().TryGet<ecs::WorldTransform>(camera);
        if (player.use.kind == sandbox::UseKind::None || placed == nullptr) {
            return std::nullopt;
        }
        const glm::vec2 size = canvas.Size();
        const scene::Camera* lens = scene.World().TryGet<scene::Camera>(camera);
        const float across = glm::radians(m_fieldOfView ? static_cast<float>(m_fieldOfView->Get()) : 90.0f);
        const float unzoomed = lens != nullptr && lens->verticalFov.has_value()
                                   ? *lens->verticalFov
                                   : 2.0f * std::atan(std::tan(across * 0.5f) / std::max(size.x / size.y, 0.01f));
        const float vertical = renderer::ZoomedFieldOfView(unzoomed, lens != nullptr ? lens->zoom : 1.0f);
        return sandbox::ToCanvas(placed->matrix, vertical, size, player.use.place);
    }

    std::optional<core::CVar<std::string>> m_runMode;
    std::optional<core::CVar<bool>> m_holdToEscape;
    std::optional<core::CVar<double>> m_textSize;
    std::optional<core::CVar<double>> m_fieldOfView;
    std::optional<core::CVar<double>> m_aimAssist;
    bool m_restlessHouse = false;
    bool m_allStages = false;
    input::Device m_device = input::Device::KeyboardMouse;
    game::GameIdentity m_identity;
    sandbox::FactoryOptions m_options;
    sandbox::Settings m_settings;
    sandbox::HudAssets m_hud;
    /// The difficulty a new game is built for (ADR-0167); empty where there is one way to play.
    std::string_view m_difficulty;
    /// The last save, as the death screen offers it, read when that screen comes up.
    std::optional<sandbox::SaveSummary> m_lastSave;
    bool m_endShown = false;
    game::InventoryScreen m_inventory;
    game::MapScreen m_map;
    game::TypewriterScreen m_typewriter;
    game::FilesScreen m_files;
    /// The game's own screen showing (ADR-0150..0152).
    enum class Screen : std::uint8_t { Inventory, Map, Typewriter, Files };
    Screen m_screen = Screen::Inventory;
    std::string m_levelPath;
    std::string m_start;
    bool m_tour = false;
    bool m_tourPlaying = false;
    float m_tourDarkness = 0.5f;
    /// The darkness the level is played at (sandbox.darkness), which the tour lightens while it flies.
    float m_levelDarkness = 1.0f;
    /// sandbox.showcase: the effects of mesh particles and ribbons in front of the start.
    bool m_showcase = false;
    /// sandbox.checkpoint_after: seconds of play left before the checkpoint is saved; 0 when it is not.
    float m_checkpointAfter = 0.0f;
};

class Sandbox final : public sandbox::Game {
public:
    explicit Sandbox(sandbox::GameOptions options) : m_shell(sandbox::MakeFactoryRules(), std::move(options)) {}

    core::Result<void> OnStart(app::Application& app) override { return m_shell.OnStart(app); }
    void OnUpdate(app::Application& app, const core::FrameTime& time) override { m_shell.OnUpdate(app, time); }
    void OnDescribeState(app::Application& app, app::RunState& state) override { m_shell.OnDescribeState(app, state); }
    void OnStop(app::Application& app) override { m_shell.OnStop(app); }
    [[nodiscard]] const std::optional<core::Error>& Failure() const override { return m_shell.Failure(); }

private:
    game::Shell m_shell;
};

} // namespace

game::GameIdentity sandbox::FactoryIdentity() {
    return {.prefix = "sandbox",
            .title = "Daidalos Sandbox",
            .level = "Factory/Factory.level.json",
            .opening = "Factory/Sequences/opening.sequence.json",
            .menuPicture = "Factory/UI/menu.jpg"};
}

std::unique_ptr<game::Rules> sandbox::MakeFactoryRules(game::GameIdentity identity, FactoryOptions options) {
    return std::make_unique<FactoryRules>(std::move(identity), std::move(options));
}

std::unique_ptr<sandbox::Game> sandbox::Game::Create(GameOptions options) {
    return std::make_unique<Sandbox>(std::move(options));
}
