// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "Manor.hpp"

#include <utility>

#include "Game.hpp"
#include "ThirdPerson.hpp"

namespace manor {

namespace {

using namespace daidalos;

/// The player's model (ADR-0143).
constexpr std::string_view kInvestigator = "Manor/Characters/investigator/investigator.gltf";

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
                                                           .runFactor = 3.6f})) {}

    [[nodiscard]] game::GameIdentity Identity() const override { return manor::Identity(); }
    [[nodiscard]] std::span<const game::Control> Controls() const override { return m_factory->Controls(); }
    [[nodiscard]] input::ActionMap MakeActions(const core::CVarRegistry& cvars) const override {
        return m_factory->MakeActions(cvars);
    }
    [[nodiscard]] game::ShellActions Actions() const override { return m_factory->Actions(); }
    core::Result<void> Start(app::Application& app, scene::AssetLibrary& interfaceAssets) override {
        return m_factory->Start(app, interfaceAssets);
    }
    void SetInterface(const game::InterfaceAssets& shared) override { m_factory->SetInterface(shared); }
    [[nodiscard]] bool BuiltIn(std::string_view levelPath) const override { return m_factory->BuiltIn(levelPath); }

    core::Result<void> Build(app::Application& app, scene::Scene& scene, const core::Result<scene::Level>& level,
                             std::string_view levelPath, const input::ActionMap& actions) override {
        DAI_TRY(m_factory->Build(app, scene, level, levelPath, actions));
        return AddThirdPerson(scene, kInvestigator);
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
    void DrawHud(ui::Canvas& canvas, scene::Scene& scene) override { m_factory->DrawHud(canvas, scene); }
    [[nodiscard]] game::MenuChoice DrawEnd(ui::Context& ui, ui::Canvas& canvas, scene::Scene& scene,
                                           game::Ending ending, float playSeconds) override {
        return m_factory->DrawEnd(ui, canvas, scene, ending, playSeconds);
    }
    void AddDevTools(app::Application& app) override { m_factory->AddDevTools(app); }
    void Stop(scene::Scene* scene) override { m_factory->Stop(scene); }

private:
    std::unique_ptr<game::Rules> m_factory;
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
