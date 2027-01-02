// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Manor.hpp"

#include <daidalos/logging/Log.hpp>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "Factory.hpp"
#include "FirstPerson.hpp"
#include "Game.hpp"
#include "HerFace.hpp"
#include "ThirdPerson.hpp"

namespace manor {

namespace {

using namespace daidalos;

/// The player's model (ADR-0143), and her pistol (ADR-0177), for the view from behind.
constexpr std::string_view kInvestigator = "Manor/Characters/investigator/investigator.gltf";
constexpr std::string_view kPistol = "Shared/Weapons/pistol_9mm/pistol_9mm.gltf";
/// What her face does (ADR-0245).
/// Her model for the cinematics (ADR-0244), which stands in for her in scenes.
constexpr std::string_view kHerForScenes = "Manor/Characters/investigator/investigator_cinematic.gltf";
constexpr std::string_view kFace = "Manor/Characters/investigator/investigator.face.json";
/// The same pistol with the hands that hold it (ADR-0178), for the first person.
constexpr std::string_view kHands = "Manor/Characters/investigator/pistol_9mm_hands.gltf";
/// And the rifle with them (ADR-0237).
constexpr std::string_view kRifleHands = "Manor/Characters/investigator/bolt_action_rifle_7_62_hands.gltf";
/// What the action button would be used on is marked with these, a hand and an eye (ADR-0193).
constexpr std::string_view kMarks = "Manor/UI/marks.png";
/// The flashlight's candela (ADR-0187). The house is exposed at EV 0 for its candles, three stops over the factory's
/// EV 3, and the factory's 1090 cd burnt out whatever it lit.
constexpr float kFlashlightCandela = 180.0f;

// The manor's controls, after the factory's (ADR-0145): aiming, the quick turn, and the camera's shoulder for the
// view from behind. On a gamepad the left shoulder aims, as in the genre, and running moves to the left stick's
// click. North opens the inventory and Back the map (ADR-0180): Start alone is the menu here, and the flashlight
// moves up the cross, where the factory steps through its weapons.
// clang-format off
constexpr std::array kManorControls{
    game::Control{"aim",           Aim,          game::ControlRole::Button, "MouseRight", "PadLeftShoulder"},
    game::Control{"swap_shoulder", SwapShoulder, game::ControlRole::Button, "V",          ""},
    game::Control{"quick_turn",    QuickTurn,    game::ControlRole::Button, "X",          "PadDpadDown"},
    game::Control{"inventory",     OpenInventory, game::ControlRole::Button, "Tab",       "PadNorth"},
    game::Control{"map",           OpenMap,      game::ControlRole::Button, "M",          "PadBack"},
};
// clang-format on

/// The manor's rules (ADR-0144): the factory's, which still bring its doors, keys, pickups, stand-in monsters and
/// saves, seen through the player's eyes (ADR-0177), or from behind her by manor.third_person.
class ManorRules final : public game::Rules {
public:
    ManorRules()
        : m_factory(sandbox::MakeFactoryRules(Identity(), {.cachePaths = true,
                                                           // Seen from behind, a walk, not the factory's Doom
                                                           // pace: 1.2 m/s, and 4.3 running, mostly the jog's clip
                                                           // (5.4 m/s). The first person moves its own way.
                                                           .walkSpeed = 1.2f,
                                                           .runFactor = 3.6f,
                                                           // What she finds, she carries (ADR-0150), and takes
                                                           // with her hand (ADR-0180).
                                                           .inventory = true,
                                                           .takeByHand = true,
                                                           .liftObjects = false,
                                                           .backOpensMenu = false,
                                                           .flashlightCandela = kFlashlightCandela,
                                                           .flashlightAtChest = true,
                                                           // Its lamps give a lux or less (ADR-0216): five, as
                                                           // right beside one, show her plainly, and an unlit
                                                           // room hides her.
                                                           .litLux = 5.0f,
                                                           .startHolstered = true,
                                                           // Hers (ADR-0192): hurt, killed, out of breath.
                                                           .voice = "Manor/Sounds/Voice",
                                                           // She does not jump (ADR-0192): the button only skips
                                                           // the scenes.
                                                           .jumps = false,
                                                           // Nothing on the screen but the house (ADR-0193): her
                                                           // state in her body and her voice, what she can use
                                                           // marked where it is, and the house's own sound.
                                                           .hud = false,
                                                           .marks = std::string(kMarks),
                                                           .demoTrack = false,
                                                           // The house is the villain (ADR-0194): it has a mind,
                                                           // which its front door's slam wakes.
                                                           .house = true})) {
        const std::span<const game::Control> factory = m_factory->Controls();
        m_controls.assign(factory.begin(), factory.end());
        // The house is saved at its typewriters (ADR-0152): the factory's quick save and load are not offered.
        std::erase_if(m_controls, [](const game::Control& control) {
            // Nor is the jump (ADR-0192): its key still skips a scene, as the action button does.
            return control.id == "quick_save" || control.id == "quick_load" || control.id == "jump";
        });
        for (game::Control& control : m_controls) {
            if (control.id == "run") {
                control.pad = "PadLeftStick";
            } else if (control.id == "flashlight") {
                control.pad = "PadDpadUp";
            } else if (control.id == "next_weapon") {
                control.pad = "";
            }
        }
        m_controls.insert(m_controls.end(), kManorControls.begin(), kManorControls.end());
    }

    [[nodiscard]] game::GameIdentity Identity() const override { return manor::Identity(); }
    [[nodiscard]] std::span<const game::Control> Controls() const override { return m_controls; }
    [[nodiscard]] input::ActionMap MakeActions(const core::CVarRegistry& cvars) const override {
        // The factory's table binds its own; the manor's whole table binds over it, with its run and aim.
        input::ActionMap actions = m_factory->MakeActions(cvars);
        game::BindControls(actions, cvars, kManorControls);
        actions.BindAxis(AimTrigger, platform::GamepadAxis::LeftTrigger);
        return actions;
    }
    [[nodiscard]] game::ShellActions Actions() const override {
        game::ShellActions actions = m_factory->Actions();
        // The button that opened the inventory or the map closes it.
        actions.closeScreen = {OpenInventory, OpenMap};
        return actions;
    }
    core::Result<void> Start(app::Application& app, scene::AssetLibrary& interfaceAssets) override {
        m_holdAim = app.CVars()
                        .Obtain<bool>("manor.hold_aim", false,
                                      "Aim as if the aim button were held, for captures and tests that send no input")
                        .Get();
        // A parameter, not an option of the menu: the game is made for the first person (ADR-0177).
        m_thirdPerson = app.CVars()
                            .Obtain<bool>("manor.third_person", false,
                                          "See the investigator from behind (ADR-0144), not through her eyes "
                                          "(ADR-0177); read at startup")
                            .Get();
        m_body = app.CVars()
                     .Obtain<bool>("manor.body", true,
                                   "Her own body in the first person (ADR-0243): in mirrors, in shadows and when she "
                                   "looks down; read at startup")
                     .Get();
        m_hipReticle = app.CVars()
                           .Obtain<bool>("manor.hip_reticle", false,
                                         "Show how far shots spread around the dot at the hip (ADR-0177)")
                           .Get();
        m_dot = app.CVars()
                    .Obtain<bool>("manor.dot", true,
                                  "A small white dot in the middle of the view while a weapon is out (ADR-0232); "
                                  "without it the raised sights are the only reticle")
                    .Get();
        if (!m_thirdPerson) {
            // No shoulder to swap: the control leaves the options.
            std::erase_if(m_controls, [](const game::Control& control) { return control.id == "swap_shoulder"; });
        }
        m_face = app.CVars().Obtain<std::string>("manor.face", "",
                                                 "An expression that she keeps (ADR-0245), as angry, or several in "
                                                 "turn, separated by commas; for captures");
        m_give =
            app.CVars()
                .Obtain<std::string>("manor.give", "",
                                     "Items put in the inventory at the start, \"id\" or \"id:count\" separated by "
                                     "commas, for captures and tests (ADR-0150)")
                .Get();
        m_openScreen = app.CVars()
                           .Obtain<std::string>(
                               "manor.open_screen", "",
                               "\"inventory\", \"box\", \"map\", \"typewriter\", \"files\", \"file:<name>\" or "
                               "\"inspect:<slot>\": opens it at the start, for captures and tests that send no input "
                               "(ADR-0150)")
                           .Get();
        return m_factory->Start(app, interfaceAssets);
    }
    void SetInterface(const game::InterfaceAssets& shared) override { m_factory->SetInterface(shared); }
    [[nodiscard]] bool BuiltIn(std::string_view levelPath) const override { return m_factory->BuiltIn(levelPath); }

    core::Result<void> Build(app::Application& app, scene::Scene& scene, const core::Result<scene::Level>& level,
                             std::string_view levelPath, const input::ActionMap& actions) override {
        DAI_TRY(m_factory->Build(app, scene, level, levelPath, actions));
        if (!m_give.empty()) {
            scene.World().Each<sandbox::Player>([this](ecs::Entity /*entity*/, sandbox::Player& player) {
                if (const std::string left = sandbox::GiveItems(player, m_give); !left.empty()) {
                    DAI_LOG_WARNING("manor", "No room for: {}", left);
                }
            });
        }
        if (m_thirdPerson) {
            DAI_TRY(AddThirdPerson(scene, {.model = kInvestigator,
                                           .pistol = kPistol,
                                           .input = &app.Input(),
                                           .actions = &actions,
                                           .holdAim = m_holdAim}));
        } else {
            DAI_TRY(AddFirstPerson(scene, {.input = &app.Input(),
                                           .actions = &actions,
                                           .holdAim = m_holdAim,
                                           .hands = std::string(kHands),
                                           .rifleHands = std::string(kRifleHands),
                                           .body = m_body ? std::string(kInvestigator) : std::string()}));
        }
        // Scenes have her as she is for the cinematics (ADR-0244, ADR-0246).
        sandbox::CastPlayer(scene, "her", std::string(kHerForScenes));
        return AddHerFace(scene, std::string(kFace), *m_face);
    }

    [[nodiscard]] game::Instead PlayInsteadOfMenu(app::Application& app, scene::Scene& scene) override {
        return m_factory->PlayInsteadOfMenu(app, scene);
    }
    [[nodiscard]] bool PlaysBeforeMenu() const override { return m_factory->PlaysBeforeMenu(); }
    void Update(app::Application& app, float delta) override { m_factory->Update(app, delta); }
    void SetLoadSave(const std::filesystem::path& save) override { m_factory->SetLoadSave(save); }
    [[nodiscard]] std::span<const std::string_view> Difficulties() const override { return m_factory->Difficulties(); }
    [[nodiscard]] std::string_view Difficulty() const override { return m_factory->Difficulty(); }
    void SetDifficulty(std::string_view difficulty) override { m_factory->SetDifficulty(difficulty); }
    [[nodiscard]] bool QuickSaves() const override { return m_factory->QuickSaves(); }
    core::Result<void> Save(scene::Scene& scene, const std::filesystem::path& file) override {
        return m_factory->Save(scene, file);
    }
    void DescribeState(scene::Scene& scene, scene::SaveData& state) override { m_factory->DescribeState(scene, state); }
    [[nodiscard]] game::Ending CheckEnd(scene::Scene& scene) override { return m_factory->CheckEnd(scene); }
    [[nodiscard]] std::optional<game::PhotoSubject> Photograph(scene::Scene& scene) override {
        return m_factory->Photograph(scene);
    }
    void DrawHud(ui::Canvas& canvas, scene::Scene& scene) override {
        m_factory->DrawHud(canvas, scene);
        if (m_thirdPerson) {
            DrawReticle(canvas, scene);
        } else if (m_dot || m_hipReticle) {
            DrawFirstPersonReticle(canvas, scene, m_hipReticle);
        }
    }
    [[nodiscard]] game::MenuChoice DrawEnd(ui::Context& ui, ui::Canvas& canvas, scene::Scene& scene,
                                           game::Ending ending, float playSeconds) override {
        return m_factory->DrawEnd(ui, canvas, scene, ending, playSeconds);
    }
    [[nodiscard]] bool WantsScreen(app::Application& app, scene::Scene& scene,
                                   const input::ActionMap& actions) override {
        // The inventory's key, or the setting that opens a screen once, as soon as the game plays.
        const std::string open = std::exchange(m_openScreen, {});
        const bool inspect = open.starts_with("inspect:");
        if (open == "typewriter") {
            scene.World().Each<sandbox::Player>(
                [](ecs::Entity /*entity*/, sandbox::Player& player) { player.atTypewriter = true; });
        }
        // The files (ADR-0166), or one of them: "files", "file:<name>".
        if (open == "files" || open.starts_with("file:")) {
            scene.World().Each<sandbox::Player>([&open](ecs::Entity /*entity*/, sandbox::Player& player) {
                player.wantsFiles = true;
                player.openFile = open.starts_with("file:") ? open.substr(5) : std::string{};
            });
        }
        if (actions.WasPressed(app.Input(), OpenMap) || open == "map") {
            scene.World().Each<sandbox::Player>(
                [](ecs::Entity /*entity*/, sandbox::Player& player) { player.wantsMap = true; });
        }
        const bool asked = actions.WasPressed(app.Input(), OpenInventory) || open == "inventory" || inspect;
        if (asked || open == "box") {
            scene.World().Each<sandbox::Player>([&](ecs::Entity /*entity*/, sandbox::Player& player) {
                player.wantsInventory = asked;
                player.atBox = open == "box";
                if (inspect) {
                    player.inspectSlot = static_cast<std::size_t>(std::max(std::atoi(open.c_str() + 8), 0));
                }
            });
        }
        return m_factory->WantsScreen(app, scene, actions);
    }
    void UpdateScreen(app::Application& app, scene::Scene& scene, float delta) override {
        m_factory->UpdateScreen(app, scene, delta);
    }
    [[nodiscard]] bool DrawScreen(ui::Context& ui, ui::Canvas& canvas, app::Application& app,
                                  scene::Scene& scene) override {
        return m_factory->DrawScreen(ui, canvas, app, scene);
    }
    void CloseScreen(app::Application& app, scene::Scene& scene) override { m_factory->CloseScreen(app, scene); }
    void AddDevTools(app::Application& app) override { m_factory->AddDevTools(app); }
    void Stop(scene::Scene* scene) override { m_factory->Stop(scene); }

private:
    std::unique_ptr<game::Rules> m_factory;
    std::vector<game::Control> m_controls;
    bool m_holdAim = false;
    bool m_thirdPerson = false;
    bool m_hipReticle = false;
    bool m_body = true;
    bool m_dot = true;
    std::string m_give;
    std::optional<core::CVar<std::string>> m_face;
    std::string m_openScreen;
};

} // namespace

game::GameIdentity Identity() {
    return {.prefix = "manor",
            .title = "The Manor",
            .level = "Manor/Manor.level.json",
            // The arrival (ADR-0166): the court in the rain, down to her at the gate.
            .opening = "Manor/Sequences/arrival.sequence.json",
            .gear = "Shared/gear.png",
            .textDirectory = "Manor",
            .saves = "saves/manor",
            // The house from its court, at night in the rain (ADR-0191).
            .menuPicture = "Manor/UI/menu.jpg"};
}

std::unique_ptr<game::Rules> MakeRules() {
    return std::make_unique<ManorRules>();
}

} // namespace manor
