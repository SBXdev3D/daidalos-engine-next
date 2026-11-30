// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Manor.hpp"

#include <array>
#include <span>
#include <utility>
#include <vector>

#include "Game.hpp"
#include "ThirdPerson.hpp"

namespace manor {

namespace {

using namespace daidalos;

/// The player's model (ADR-0143), and her pistol (the factory's until the manor's arms, 28.2).
constexpr std::string_view kInvestigator = "Manor/Characters/investigator/investigator.gltf";
constexpr std::string_view kPistol = "Factory/Showcase/service_pistol/service_pistol.gltf";

// The manor's controls, after the factory's (ADR-0145): aiming, the camera's shoulder and the quick turn. On a
// gamepad the left shoulder aims, as in the genre, and running moves to the left stick's click.
// clang-format off
constexpr std::array kManorControls{
    game::Control{"aim",           Aim,          game::ControlRole::Button, "MouseRight", "PadLeftShoulder"},
    game::Control{"swap_shoulder", SwapShoulder, game::ControlRole::Button, "V",          ""},
    game::Control{"quick_turn",    QuickTurn,    game::ControlRole::Button, "X",          "PadDpadDown"},
};
// clang-format on

/// The manor's rules (ADR-0144): the factory's, which still bring its doors, keys, pickups, stand-in monsters and
/// saves, with the player seen from behind. They give way part by part to the manor's own (Phases 25 and 26).
class ManorRules final : public game::Rules {
public:
    ManorRules()
        : m_factory(sandbox::MakeFactoryRules(Identity(), {.content = "Factory",
                                                           .cachePaths = true,
                                                           // A walk, not the factory's Doom pace: 1.2 m/s, and
                                                           // 4.3 running, mostly the jog's clip (5.4 m/s).
                                                           .walkSpeed = 1.2f,
                                                           .runFactor = 3.6f})) {
        const std::span<const game::Control> factory = m_factory->Controls();
        m_controls.assign(factory.begin(), factory.end());
        for (game::Control& control : m_controls) {
            if (control.id == "run") {
                control.pad = "PadLeftStick";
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
    [[nodiscard]] game::ShellActions Actions() const override { return m_factory->Actions(); }
    core::Result<void> Start(app::Application& app, scene::AssetLibrary& interfaceAssets) override {
        m_holdAim = app.CVars()
                        .Obtain<bool>("manor.hold_aim", false,
                                      "Aim as if the aim button were held, for captures and tests that send no input")
                        .Get();
        return m_factory->Start(app, interfaceAssets);
    }
    void SetInterface(const game::InterfaceAssets& shared) override { m_factory->SetInterface(shared); }
    [[nodiscard]] bool BuiltIn(std::string_view levelPath) const override { return m_factory->BuiltIn(levelPath); }

    core::Result<void> Build(app::Application& app, scene::Scene& scene, const core::Result<scene::Level>& level,
                             std::string_view levelPath, const input::ActionMap& actions) override {
        DAI_TRY(m_factory->Build(app, scene, level, levelPath, actions));
        return AddThirdPerson(scene, {.model = kInvestigator,
                                      .pistol = kPistol,
                                      .input = &app.Input(),
                                      .actions = &actions,
                                      .holdAim = m_holdAim});
    }

    [[nodiscard]] game::Instead PlayInsteadOfMenu(app::Application& app, scene::Scene& scene) override {
        return m_factory->PlayInsteadOfMenu(app, scene);
    }
    void Update(app::Application& app, float delta) override { m_factory->Update(app, delta); }
    void SetLoadSave(const std::filesystem::path& save) override { m_factory->SetLoadSave(save); }
    core::Result<void> Save(scene::Scene& scene, const std::filesystem::path& file) override {
        return m_factory->Save(scene, file);
    }
    [[nodiscard]] game::Ending CheckEnd(scene::Scene& scene) override { return m_factory->CheckEnd(scene); }
    [[nodiscard]] std::optional<game::PhotoSubject> Photograph(scene::Scene& scene) override {
        return m_factory->Photograph(scene);
    }
    void DrawHud(ui::Canvas& canvas, scene::Scene& scene) override {
        m_factory->DrawHud(canvas, scene);
        DrawReticle(canvas, scene);
    }
    [[nodiscard]] game::MenuChoice DrawEnd(ui::Context& ui, ui::Canvas& canvas, scene::Scene& scene,
                                           game::Ending ending, float playSeconds) override {
        return m_factory->DrawEnd(ui, canvas, scene, ending, playSeconds);
    }
    void AddDevTools(app::Application& app) override { m_factory->AddDevTools(app); }
    void Stop(scene::Scene* scene) override { m_factory->Stop(scene); }

private:
    std::unique_ptr<game::Rules> m_factory;
    std::vector<game::Control> m_controls;
    bool m_holdAim = false;
};

} // namespace

game::GameIdentity Identity() {
    return {.prefix = "manor",
            .title = "The Manor",
            .level = "Manor/Manor.level.json",
            .opening = "",
            .gear = "Factory/gear.png",
            .textDirectory = "Manor",
            .saves = "saves/manor"};
}

std::unique_ptr<game::Rules> MakeRules() {
    return std::make_unique<ManorRules>();
}

} // namespace manor
