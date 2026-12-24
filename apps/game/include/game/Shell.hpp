// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/app/Application.hpp>
#include <daidalos/core/Error.hpp>
#include <daidalos/core/Result.hpp>
#include <daidalos/input/ActionMap.hpp>
#include <daidalos/scene/AssetLibrary.hpp>
#include <daidalos/scene/Level.hpp>
#include <daidalos/scene/SaveGame.hpp>
#include <daidalos/scene/Scene.hpp>
#include <daidalos/ui/Canvas.hpp>
#include <daidalos/ui/Context.hpp>

#include <game/Controls.hpp>
#include <game/Interface.hpp>
#include <game/Menus.hpp>
#include <game/PhotoMode.hpp>

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace game {

/// What a game is called, and where its things are (ADR-0140).
struct GameIdentity {
    /// The first word of the shell's settings and the log's module: "sandbox" gives sandbox.scene, sandbox.frames,
    /// sandbox.menu, and so on.
    std::string prefix;
    /// The window's title, which the frame rate follows.
    std::string title;
    /// The level that loads unless <prefix>.scene says otherwise, under the asset root.
    std::string level;
    /// The sequence a new game opens with, under the asset root; empty for none.
    std::string opening;
    /// The loading screen's gear, and the brightness calibration's symbol.
    std::string gear = "Shared/gear.png";
    /// The directory under the asset root whose Text/ holds the game's own text over the engine's; empty for none.
    std::string textDirectory;
    /// Where the saves go, beside the executable: two games in one archive keep theirs apart.
    std::string saves = "saves";
    /// The picture the main menu stands over at the start, under the asset root (ADR-0191): no level is built until a
    /// game begins. Empty for a black screen.
    std::string menuPicture;
};

/// The game's actions that the shell answers to: the menus, the mouse's capture, photo mode, the restart and
/// the saves.
struct ShellActions {
    daidalos::input::Action menu = 0;
    /// Goes back from a menu, as menu does, but only there: the gamepad's East.
    daidalos::input::Action menuBack = 0;
    daidalos::input::Action toggleMouse = 0;
    daidalos::input::Action photograph = 0;
    daidalos::input::Action restart = 0;
    daidalos::input::Action quickSave = 0;
    daidalos::input::Action quickLoad = 0;
    /// A menu closes in one frame and the game goes on once this is released: fire, so that a click on a
    /// button does not shoot.
    daidalos::input::Action hold = 0;
    /// What skips a cinematic, besides the menu (ADR-0086).
    std::vector<daidalos::input::Action> skip;
    /// What closes a game's own screen, besides the menu and going back: the buttons that open one (ADR-0180).
    std::vector<daidalos::input::Action> closeScreen;
    /// How photo mode's camera moves.
    FreeCameraActions camera;
};

/// How a game ended, which the shell shows a screen for after a moment.
enum class Ending : std::uint8_t { None, Dead, Complete };

/// What a game played before the main menu, at its first start, in place of it.
enum class Instead : std::uint8_t { Nothing, Played, Failed };

/// What makes a game of the shell (ADR-0140): its controls, how it builds a level, its HUD and its endings.
/// The shell keeps the rest: the menus and options, the loading screen, the saves' keys, photo mode, captions,
/// recording and the frame limit.
class Rules {
public:
    virtual ~Rules() = default;

    [[nodiscard]] virtual GameIdentity Identity() const = 0;
    /// The controls the player can bind, in the options' order.
    [[nodiscard]] virtual std::span<const Control> Controls() const = 0;
    /// The game's actions, from the controls' settings and its fixed bindings.
    [[nodiscard]] virtual daidalos::input::ActionMap MakeActions(const daidalos::core::CVarRegistry& cvars) const = 0;
    [[nodiscard]] virtual ShellActions Actions() const = 0;

    /// At the start: registers the game's settings and loads what its HUD draws with, beside the interface.
    [[nodiscard]] virtual daidalos::core::Result<void> Start(daidalos::app::Application& app,
                                                             daidalos::scene::AssetLibrary& interfaceAssets) = 0;
    /// The interface's text changed language, or was loaded.
    virtual void SetInterface(const InterfaceAssets& /*interface*/) {}
    /// Whether a level path names a level built in code, which is not loaded from a file.
    [[nodiscard]] virtual bool BuiltIn(std::string_view /*levelPath*/) const { return false; }
    /// Makes the level's entities and the game's systems in a new scene. A level that could not be loaded comes
    /// as an error: the game may build something else instead. The actions outlive the scene.
    [[nodiscard]] virtual daidalos::core::Result<void>
    Build(daidalos::app::Application& app, daidalos::scene::Scene& scene,
          const daidalos::core::Result<daidalos::scene::Level>& level, std::string_view levelPath,
          const daidalos::input::ActionMap& actions) = 0;
    /// At the first start, before the menu: something the game plays instead of it, as the factory's tour.
    [[nodiscard]] virtual Instead PlayInsteadOfMenu(daidalos::app::Application& /*app*/,
                                                    daidalos::scene::Scene& /*scene*/) {
        return Instead::Nothing;
    }
    /// Whether PlayInsteadOfMenu will play something, once the game has started: the first level is then built at
    /// the start, for it, rather than when a game begins from the main menu (ADR-0191).
    [[nodiscard]] virtual bool PlaysBeforeMenu() const { return false; }
    /// Every frame, before the shell's own work.
    virtual void Update(daidalos::app::Application& /*app*/, float /*delta*/) {}

    /// The save the next level is put back to once built; empty starts anew.
    virtual void SetLoadSave(const std::filesystem::path& /*save*/) {}
    /// The difficulties a new game is started on (ADR-0167), as its text keys name them: difficulty.<name>, and
    /// difficulty.<name>.about for a line on what it changes. None for a game with one way to play: the menu
    /// then starts it without asking.
    [[nodiscard]] virtual std::span<const std::string_view> Difficulties() const { return {}; }
    /// The one the next level is built for, unless a save it is put back to says otherwise.
    [[nodiscard]] virtual std::string_view Difficulty() const { return {}; }
    virtual void SetDifficulty(std::string_view /*difficulty*/) {}
    /// Whether the quick save key saves. Not where the game saves at places of its own, at a cost (ADR-0152): the
    /// quick load key then loads the last of those saves.
    [[nodiscard]] virtual bool QuickSaves() const { return true; }
    [[nodiscard]] virtual daidalos::core::Result<void> Save(daidalos::scene::Scene& /*scene*/,
                                                            const std::filesystem::path& /*file*/) {
        return {};
    }
    /// The game's values as a save keeps them, for comparing two runs (ADR-0205). Changes nothing.
    virtual void DescribeState(daidalos::scene::Scene& /*scene*/, daidalos::scene::SaveData& /*state*/) {}
    /// Whether the game is over, for its end screen.
    [[nodiscard]] virtual Ending CheckEnd(daidalos::scene::Scene& /*scene*/) { return Ending::None; }
    /// Where photo mode starts, if the player can take one now; the game hides what should not be in it.
    [[nodiscard]] virtual std::optional<PhotoSubject> Photograph(daidalos::scene::Scene& /*scene*/) {
        return std::nullopt;
    }

    /// The HUD, while playing and behind the end screens.
    virtual void DrawHud(daidalos::ui::Canvas& /*canvas*/, daidalos::scene::Scene& /*scene*/) {}
    /// The end screen.
    [[nodiscard]] virtual MenuChoice DrawEnd(daidalos::ui::Context& /*ui*/, daidalos::ui::Canvas& /*canvas*/,
                                             daidalos::scene::Scene& /*scene*/, Ending /*ending*/,
                                             float /*playSeconds*/) {
        return MenuChoice::None;
    }

    /// The game's part of the developer tools, in development builds.
    virtual void AddDevTools(daidalos::app::Application& /*app*/) {}
    /// The game's own screen (ADR-0150), as the manor's inventory: asked for on a frame of play, it stops the game
    /// as the pause menu does. The shell asks WantsScreen on each frame of play, updates the screen on each of its
    /// frames, draws it until DrawScreen says it closed, and closes it on the menu and back keys too.
    [[nodiscard]] virtual bool WantsScreen(daidalos::app::Application& /*app*/, daidalos::scene::Scene& /*scene*/,
                                           const daidalos::input::ActionMap& /*actions*/) {
        return false;
    }
    virtual void UpdateScreen(daidalos::app::Application& /*app*/, daidalos::scene::Scene& /*scene*/, float /*delta*/) {
    }
    [[nodiscard]] virtual bool DrawScreen(daidalos::ui::Context& /*ui*/, daidalos::ui::Canvas& /*canvas*/,
                                          daidalos::app::Application& /*app*/, daidalos::scene::Scene& /*scene*/) {
        return true;
    }
    virtual void CloseScreen(daidalos::app::Application& /*app*/, daidalos::scene::Scene& /*scene*/) {}
    /// When the application stops, with the scene there is.
    virtual void Stop(daidalos::scene::Scene* /*scene*/) {}
};

/// How the shell runs: on its own, or inside the level editor (ADR-0110).
struct ShellOptions {
    /// Played inside another application, the editor: the developer windows and the window's title are the
    /// host's, and quitting ends the game, not the application.
    bool embedded = false;
    /// Called instead of quitting the application, when embedded.
    std::function<void()> quit;
};

/// Finds "assets" in the working directory, then beside the executable and in the directories above it, so a
/// game starts from a double-click in the build tree.
[[nodiscard]] std::filesystem::path FindAssetRoot();

/// A save file of the game, in its saves' directory beside the executable.
[[nodiscard]] std::filesystem::path SavePath(std::string_view directory, std::string_view name);

/// A game as an application handler (ADR-0140): its rules, in the shell every game shares. The level loads in
/// the background behind the loading screen, and a restart builds it again in a new scene, which replaces the
/// old one once it is ready.
class Shell final : public daidalos::app::IApplicationHandler {
public:
    Shell(std::unique_ptr<Rules> rules, ShellOptions options);
    ~Shell() override;
    Shell(const Shell&) = delete;
    Shell& operator=(const Shell&) = delete;

    daidalos::core::Result<void> OnStart(daidalos::app::Application& app) override;
    void OnUpdate(daidalos::app::Application& app, const daidalos::core::FrameTime& time) override;
    void OnDescribeState(daidalos::app::Application& app, daidalos::app::RunState& state) override;
    void OnStop(daidalos::app::Application& app) override;

    /// Why the game stopped, if it failed.
    [[nodiscard]] const std::optional<daidalos::core::Error>& Failure() const;
    /// Starts the level over in a new scene.
    void Restart(daidalos::app::Application& app);

private:
    struct State;
    std::unique_ptr<State> m_state;
};

} // namespace game
