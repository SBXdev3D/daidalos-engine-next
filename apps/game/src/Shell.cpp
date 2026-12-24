// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/app/Application.hpp>

#include <game/Credits.hpp>
#include <game/Shell.hpp>
#include <game/world/Saves.hpp>
#if DAI_DEV_TOOLS
#include <daidalos/app/DevTools.hpp>
#endif
#include <daidalos/core/Profile.hpp>
#include <daidalos/core/Random.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/platform/Platform.hpp>
#include <daidalos/rhi/Device.hpp>
#include <daidalos/scene/ModelBatch.hpp>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <system_error>
#include <utility>
#include <variant>
#include <vector>

namespace game {

using namespace daidalos;

std::filesystem::path FindAssetRoot() {
    constexpr const char* kName = "assets";
    std::error_code error;
    if (std::filesystem::is_directory(kName, error)) {
        return kName;
    }
    std::filesystem::path directory = platform::ExecutableDirectory();
    while (!directory.empty()) {
        std::filesystem::path candidate = directory / kName;
        if (std::filesystem::is_directory(candidate, error)) {
            return candidate;
        }
        if (directory == directory.parent_path()) {
            break;
        }
        directory = directory.parent_path();
    }
    return kName; // The load then reports what is missing.
}

namespace {

// game.save_directory: where the saves go instead of beside the executable, when not empty.
std::filesystem::path& SaveRoot() {
    static std::filesystem::path root;
    return root;
}

} // namespace

std::filesystem::path SavePath(std::string_view directory, std::string_view name) {
    const std::filesystem::path& root = SaveRoot();
    return (root.empty() ? platform::ExecutableDirectory() : root) / std::filesystem::path(directory) /
           std::filesystem::path(name);
}

struct Shell::State {
    State(std::unique_ptr<Rules> gameRules, ShellOptions shellOptions)
        : rules(std::move(gameRules)), options(std::move(shellOptions)), identity(rules->Identity()),
          keys(rules->Actions()) {}

    [[nodiscard]] std::string Setting(std::string_view name) const {
        return std::format("{}.{}", identity.prefix, name);
    }

    core::Result<void> Start(app::Application& app) {
        core::CVarRegistry& cvars = app.CVars();
        // Until the first level is shown.
        app.HoldInputScript(true);
        frameLimit =
            cvars.Obtain<std::int64_t>(Setting("frames"), 0,
                                       "Quit after this many frames of the level, not counting those behind its "
                                       "loading screen; 0 runs until closed");
        levelPath = cvars
                        .Obtain<std::string>(Setting("scene"), identity.level,
                                             "Level file or glTF model to load from the assets directory, or a level "
                                             "the game builds in code")
                        .Get();
        opening = cvars
                      .Obtain<std::string>(Setting("opening"), identity.opening,
                                           "The sequence a new game opens with, under assets/; empty for none")
                      .Get();
        startSequence = cvars
                            .Obtain<std::string>(Setting("sequence"), "",
                                                 "A sequence under assets/ to play at the start instead of the menu "
                                                 "(ADR-0122); any menu key skips its camera")
                            .Get();
        menuAtStart =
            cvars.Obtain<bool>(Setting("menu"), true, "Show the main menu at the start; false plays at once").Get();
        creditsAtStart =
            cvars.Obtain<bool>(Setting("credits"), false, "Show the credits at the start, to look at them").Get();
        screenAtStart = cvars
                            .Obtain<std::string>(Setting("screen"), "",
                                                 "A menu shown at the start, to look at it: \"main\" or \"difficulty\"")
                            .Get();
        newGameAtStart = cvars
                             .Obtain<std::string>(Setting("new_game"), "",
                                                  "Start a new game on this difficulty once the level is there, as "
                                                  "the menu does when asked, which no input does in a test")
                             .Get();
        if (const std::int64_t seed = cvars
                                          .Obtain<std::int64_t>(Setting("seed"), 0,
                                                                "What the level draws by chance follows from this "
                                                                "number, for a test that is to go the same way each "
                                                                "time (ADR-0205); 0 draws one")
                                          .Get();
            seed > 0) {
            runSeed = static_cast<std::uint32_t>(seed);
        }
        // Where the saves go, when not beside the executable: a test's or a film's own, away from the player's.
        SaveRoot() = cvars
                         .Obtain<std::string>("game.save_directory", "",
                                              "The directory the games' saves go under instead of the executable's")
                         .Get();
        calibrated = cvars
                         .Obtain<bool>(Setting("calibrated"), false,
                                       "The brightness was calibrated; false shows its screen before the menu")
                         .Get();
        // The controls, as the player bound them (ADR-0076).
        RegisterControls(cvars, rules->Controls());
        actions = rules->MakeActions(cvars);
        assetRoot = FindAssetRoot();
        DAI_LOG_INFO(identity.prefix, "Assets in '{}'", assetRoot.string());
        // Continue from the last checkpoint, if there is one (ADR-0072).
        if (std::error_code missing;
            cvars.Obtain<bool>(Setting("continue"), false, "Start from the last checkpoint instead of the beginning")
                .Get() &&
            std::filesystem::exists(SavePath(identity.saves, "checkpoint.save"), missing)) {
            const std::filesystem::path save = SavePath(identity.saves, "checkpoint.save");
            if (RefuseSave(save).empty()) {
                LoadFrom(save);
            }
        }

        // A run to play again (ADR-0205) starts as it did, not as this start asks.
        if (const app::RecordedRun* run = app.RunToPlay()) {
            StartAsRecorded(*run, cvars.Find("run.play")->value);
        }

        // The interface outlives the levels, which come and go with their scenes.
        interfaceAssets = std::make_unique<scene::AssetLibrary>(app.Renderer(), assetRoot);
        if (core::Result<void> loaded = LoadInterface(*interfaceAssets, identity.gear, hud).and_then([&] {
                return rules->Start(app, *interfaceAssets);
            });
            !loaded) {
            interfaceAssets.reset();
            return loaded;
        }
        // What the player reads and how (ADR-0075).
        languageSetting = cvars.Obtain<std::string>(
            "game.language", "en", "The language of the interface, subtitles and captions: a file of assets/Text");
        subtitles = cvars.Obtain<bool>("game.subtitles", true, "Show what is said");
        captions = cvars.Obtain<bool>("game.captions", false, "Show what sounds are heard, and from which side");
        textSize = cvars.Obtain<double>("game.text_size", 1.0, "Size of subtitles and captions, 1 by default");
        cameraShake = cvars.Obtain<double>("view.camera_shake", 1.0, "How much the camera shakes, from 0 to 1");
        LoadText();
        credits = LoadCredits(assetRoot);
        if (!options.embedded) {
            AddDevTools(app);
        }

        // The main menu stands over the game's picture, and the level is built when a game begins (ADR-0191):
        // nothing is built, heard or simulated behind the menu. What plays instead of it, or a start without it,
        // needs the level at once.
        if (menuAtStart && startSequence.empty() && !rules->PlaysBeforeMenu()) {
            ShowFront(app);
            return {};
        }
        // The first scene is current at once: the renderer's owner then releases it on any failure. Started inside
        // the editor's loop, it becomes current at the next frame, so it is loaded through its own reference.
        auto first = std::make_unique<scene::Scene>(app.Renderer(), assetRoot, app.Audio());
        scene::Scene& target = *first;
        app.SetScene(std::move(first));
        LoadLevel(app, target);
        app.MainWindow().SetMouseCaptured(true);
        return {};
    }

    /// Puts the start of a recorded run in place of the menu: its level, its difficulty and the save it goes on from.
    /// What it saves goes beside its file, never over the player's saves.
    void StartAsRecorded(const app::RecordedRun& run, const core::CVarValue& file) {
        const auto fact = [&run](std::string_view name) {
            const auto found = run.start.facts.find(name);
            return found != run.start.facts.end() ? found->second : std::string();
        };
        menuAtStart = false;
        creditsAtStart = false;
        calibrated = true;
        startSequence.clear();
        screenAtStart.clear();
        newGameAtStart.clear();
        if (const std::string level = fact("level"); !level.empty()) {
            levelPath = level;
        }
        if (const std::string difficulty = fact("difficulty"); !difficulty.empty()) {
            rules->SetDifficulty(difficulty);
        }
        playsOpening = fact("opening") == "true";
        runSeed = run.start.seed;
        SaveRoot() = std::get<std::string>(file);
        SaveRoot() += ".saves";
        LoadFrom({});
        if (run.start.save.empty()) {
            return;
        }
        const std::filesystem::path save = SavePath(identity.saves, "start.save");
        std::error_code error;
        std::filesystem::create_directories(save.parent_path(), error);
        std::ofstream stream(save, std::ios::binary | std::ios::trunc);
        stream << run.start.save;
        stream.close();
        if (!stream.good()) {
            DAI_LOG_ERROR(identity.prefix, "The run's save cannot be put in '{}'", save.string());
        }
        LoadFrom(save);
    }

    /// The level just built is a run from here (ADR-0205): recorded, or played as recorded.
    void BeginRun(app::Application& app, bool opens) {
        app::RunStart start;
        start.game = identity.prefix;
        start.version = DAI_VERSION;
        start.seed = levelSeed;
        start.facts.emplace("level", levelPath);
        start.facts.emplace("difficulty", rules->Difficulty());
        start.facts.emplace("opening", opens ? "true" : "false");
        start.save = levelSave;
        app.BeginRun(std::move(start));
    }

    /// The main menu over the game's picture, with no level built (ADR-0191); the first start begins with the
    /// brightness.
    void ShowFront(app::Application& app) {
        if (!identity.menuPicture.empty()) {
            if (const core::Result<rhi::TextureHandle> picture = interfaceAssets->LoadTexture(identity.menuPicture)) {
                menuPicture = *picture;
                menuPictureSize = app.Renderer().Device().TextureExtent(*picture);
            } else {
                DAI_LOG_WARNING(identity.prefix, "The menu's picture: {}", core::Format(picture.error()));
            }
        }
        DAI_LOG_INFO(identity.prefix, "The main menu over its picture: the level is built when a game begins");
        // Filmed when record.directory says where (ADR-0123), to look at it: until the frame limit, or a game begun
        // from it to its end. The front has no sequence that ends it.
        if (app.RecordingAvailable()) {
            StartRecording(app);
            recordingSequence = false;
        }
        if (calibrated) {
            OpenScreen(app, Screen::Main);
        } else {
            screen = Screen::Main;
            OpenScreen(app, Screen::Calibration);
        }
        ShowScreensAtStart(app);
    }

    /// The credits, or a menu, asked for at the start to look at them, over whatever the game started with.
    void ShowScreensAtStart(app::Application& app) {
        if (std::exchange(creditsAtStart, false)) {
            OpenScreen(app, Screen::Credits);
        }
        if (screenAtStart == "main") {
            OpenScreen(app, Screen::Main);
        } else if (screenAtStart == "difficulty" && !rules->Difficulties().empty()) {
            OpenScreen(app, Screen::Difficulty);
        }
    }

    /// Records the sequence that starts, when record.directory says where (ADR-0123), without the developer
    /// tools' frame summary.
    void StartRecording(app::Application& app) {
        if (!app.RecordingAvailable()) {
            // A flight whose frames are logged (ADR-0168) ends the game where it ends, as a filmed one does.
            recordingSequence = app.LoggingFrames();
            return;
        }
#if DAI_DEV_TOOLS
        if (app::DevTools* tools = app.Tools()) {
            tools->SetSummaryShown(false);
        }
#endif
        if (const core::Result<void> started = app.StartRecording(); !started) {
            DAI_LOG_WARNING(identity.prefix, "Cannot record: {}", core::Format(started.error()));
            return;
        }
        recordingSequence = true;
    }

    void Update(app::Application& app, const core::FrameTime& time) {
        const input::InputState& input = app.Input();
        const auto delta = static_cast<float>(time.delta.count());
        // A restart asked for begins once a frame with the loading screen has been shown.
        if (restartIn > 0 && --restartIn == 0) {
            BeginRestart(app);
        }
        // A recorded sequence (ADR-0123) ends the recording when it ends, and the game once it is written: its last
        // cue, and its camera's path.
        const scene::Scene* playing = app.CurrentScene();
        // One that ends the game (ADR-0166) is filmed to its end screen, which stays a moment: the game stands
        // still behind that screen, and its sequences with it.
        constexpr float kEndFilmed = 3.0f;
        const bool ended = screen == Screen::Dead || screen == Screen::Complete;
        endShown = ended ? endShown + delta : 0.0f;
        creditsSeconds = screen == Screen::Credits ? creditsSeconds + delta : 0.0f;
        // (Not while a level loads: what is filmed goes on in it.)
        if (recordingSequence && !loading &&
            (playing == nullptr || (playing->PlayingSequences() == 0 && !playing->InCinematic()) ||
             endShown >= kEndFilmed)) {
            recordingSequence = false;
            quitAfterRecording = true;
            app.StopRecording();
        }
        // An input script (ADR-0177) plays the level, not the wait for it.
        app.HoldInputScript(loading || !levelShown);
        // Its play is filmed to its last event.
        if (recordingScript && !loading && !app.InputScriptPlays()) {
            recordingScript = false;
            quitAfterRecording = true;
            app.StopRecording();
        }
        if (quitAfterRecording && !app.Recording()) {
            app.RequestQuit();
        }
        // <prefix>.new_game: the menu's new game, without the menu: from its picture, or from the level built.
        if (!loading && !newGameAtStart.empty()) {
            BeginNewGame(app, std::exchange(newGameAtStart, {}));
        }
        // A menu closes in one frame and the game goes on in a later one, once the button that closed it
        // is released: the guns fire for as long as it is held. A level built again goes on once it is the one
        // shown: it was built paused (ADR-0189), and the old one is still the current scene until the next frame.
        if (resumePending && !app.ScenePending() && !app.RunPending() && !actions.IsDown(input, keys.hold)) {
            resumePending = false;
            if (app.CurrentScene() != nullptr) {
                app.CurrentScene()->SetPaused(false);
            }
        }
        if (languageSetting->Get() != language) {
            LoadText();
        }
        if (app.CurrentScene() != nullptr) {
            app.CurrentScene()->SetShakeScale(static_cast<float>(cameraShake->Get()));
        }
        rules->Update(app, delta);

        if (loading) {
            loadingSeconds += delta;
        } else if (app.RunPending()) {
            // The run begins at the next frame: nothing of the game happens before.
        } else if (screen == Screen::None) {
            scene::Scene* current = app.CurrentScene();
            if (current != nullptr && current->InCinematic()) {
                // A cinematic is skipped by the menu and the game's skip keys, not by a shot (ADR-0086).
                if (actions.WasPressed(input, keys.menu) ||
                    std::ranges::any_of(keys.skip, [&](input::Action key) { return actions.WasPressed(input, key); })) {
                    current->StopCinematic();
                    // The flight's muffled mix lifts with it, rather than at the end it would have had.
                    current->Sounds().SetSnapshot({}, 1.0f);
                }
            } else if (actions.WasPressed(input, keys.menu)) {
                OpenScreen(app, Screen::Pause);
            } else if (current != nullptr && rules->WantsScreen(app, *current, actions)) {
                // The game's own screen (ADR-0150).
                OpenScreen(app, Screen::Game);
            } else {
                if (actions.WasPressed(input, keys.toggleMouse)) {
                    mouseCaptured = !mouseCaptured;
                    app.MainWindow().SetMouseCaptured(mouseCaptured);
                }
                // Photo mode (ADR-0077): the game stops and the camera leaves the player.
                if (actions.WasPressed(input, keys.photograph) && current != nullptr) {
                    if (const std::optional<PhotoSubject> subject = rules->Photograph(*current)) {
                        OpenScreen(app, Screen::Photo);
                        photo.Enter(app, *current, *subject);
                        mouseCaptured = true;
                        app.MainWindow().SetMouseCaptured(true);
                    }
                }
                if (actions.WasPressed(input, keys.restart)) {
                    LoadFrom({});
                    Restart(app);
                }
                // Saves (ADR-0072): one key saves where the player is, the other starts over as it was saved, or
                // at the last checkpoint. Where the game saves at places of its own (ADR-0152), the first does
                // nothing and the second loads the last of those saves.
                const bool quickSaves = rules->QuickSaves();
                if (quickSaves && actions.WasPressed(input, keys.quickSave) && current != nullptr) {
                    if (const core::Result<void> saved = rules->Save(*current, SavePath(identity.saves, "quick.save"));
                        !saved) {
                        DAI_LOG_WARNING(identity.prefix, "Save: {}", core::Format(saved.error()));
                    }
                }
                if (actions.WasPressed(input, keys.quickLoad)) {
                    std::error_code missing;
                    const std::filesystem::path quick = SavePath(identity.saves, "quick.save");
                    const std::filesystem::path save = quickSaves && std::filesystem::exists(quick, missing)
                                                           ? quick
                                                           : SavePath(identity.saves, "checkpoint.save");
                    if (std::filesystem::exists(save, missing) && RefuseSave(save).empty()) {
                        LoadFrom(save);
                        Restart(app);
                    }
                }
                playSeconds += delta;
                WatchTheEnd(app, delta);
            }
        } else if (screen == Screen::Photo) {
            if (actions.WasPressed(input, keys.toggleMouse)) {
                mouseCaptured = !mouseCaptured;
                app.MainWindow().SetMouseCaptured(mouseCaptured);
            }
            if (actions.WasPressed(input, keys.menu) || actions.WasPressed(input, keys.photograph)) {
                LeavePhotoMode(app);
            } else if (app.CurrentScene() != nullptr) {
                photo.Update(app, *app.CurrentScene(), actions, keys.camera, mouseCaptured, delta);
            }
        } else if (screen == Screen::Game) {
            scene::Scene* current = app.CurrentScene();
            if (current == nullptr) {
                OpenScreen(app, Screen::None);
            } else if (actions.WasPressed(input, keys.menu) || actions.WasPressed(input, keys.menuBack) ||
                       std::ranges::any_of(keys.closeScreen,
                                           [&](input::Action key) { return actions.WasPressed(input, key); })) {
                rules->CloseScreen(app, *current);
                OpenScreen(app, Screen::None);
            } else {
                rules->UpdateScreen(app, *current, delta);
            }
        } else if ((actions.WasPressed(input, keys.menu) || actions.WasPressed(input, keys.menuBack)) &&
                   !optionsState.capturing.has_value()) {
            if (screen == Screen::Pause) {
                OpenScreen(app, Screen::None);
            } else if (screen == Screen::Options) {
                CloseOptions(app);
            } else if (screen == Screen::Calibration) {
                CloseCalibration(app);
            } else if (screen == Screen::Credits) {
                OpenScreen(app, creditsReturn);
            } else if (screen == Screen::Difficulty) {
                OpenScreen(app, Screen::Main);
            }
        }
        ++totalFrames;
        // The limit is for tests that play a level for a while: the frames behind its loading screen do not count,
        // or a level that takes long to load would never be played (ADR-0165).
        if (!loading) {
            ++playedFrames;
        }
        if (frameLimit->Get() > 0 && playedFrames >= frameLimit->Get()) {
            Quit(app);
        }

        ++frames;
        elapsed += time.unclampedDelta;
        if (elapsed >= core::Seconds{1.0}) {
            const double fps = static_cast<double>(frames) / elapsed.count();
            if (!options.embedded) {
                app.MainWindow().SetTitle(std::format("{} - {:.0f} FPS", identity.title, fps));
            }
            frames = 0;
            elapsed = core::Seconds::zero();
        }
        DrawInterface(app);
    }

    void Stop(app::Application& app) {
        nextScene.reset();
        interfaceAssets.reset();
        DAI_LOG_INFO(identity.prefix, "Stopping after {} frames, {} presented", totalFrames,
                     app.Renderer().Device().PresentedFrameCount());
        rules->Stop(app.CurrentScene());
    }

    /// Quits the application, or, played inside the editor, ends the game (ADR-0110).
    void Quit(app::Application& app) {
        if (options.quit) {
            options.quit();
        } else {
            app.RequestQuit();
        }
    }

    void LoadLevel(app::Application& app, scene::Scene& target) {
        app.EndRun();
        app.BeginLoading();
        // Everything drawn by chance from here on follows from this (ADR-0205).
        levelSeed = std::exchange(runSeed, std::nullopt).value_or(core::ChanceSeed());
        levelSave.clear();
        if (loadsSave) {
            // As it is now: the level's own checkpoints will be written over it.
            std::ifstream stream(loadedSave, std::ios::binary);
            levelSave.assign(std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>());
        }
        loading = true;
        loadingSeconds = 0.0f;
        if (rules->BuiltIn(levelPath)) {
            OnLevelLoaded(app, target, core::MakeError(core::ErrorCode::NotFound, identity.prefix, "Built in code"));
            return;
        }
        // A level file (ADR-0054), or a bare glTF model as a level of one entity. Its models load on workers,
        // behind the loading screen; the entities are made once they are all there.
        const bool bareModel = !levelPath.ends_with(".level.json");
        core::Result<scene::Level> level = bareModel
                                               ? core::Result<scene::Level>(scene::LevelOfModel(levelPath))
                                               : scene::LoadLevelFile(assetRoot / std::filesystem::path(levelPath));
        if (!level) {
            OnLevelLoaded(app, target, tl::unexpected(level.error()));
            return;
        }
        const std::vector<std::string> models = scene::LevelModels(*level, levelPath);
        if (models.empty()) {
            OnLevelLoaded(app, target, std::move(level));
            return;
        }
        auto loaded = std::make_shared<scene::Level>(std::move(*level));
        batch = scene::ModelBatch::Start(target.Assets(), app.Workers(), models,
                                         [this, &app, &target, loaded, bareModel](const scene::ModelBatch& done) {
                                             // A level file's missing model is logged when its entity is made; a bare
                                             // model is the level.
                                             if (bareModel && !done.Failures().empty()) {
                                                 OnLevelLoaded(app, target, tl::unexpected(done.Failures().front()));
                                             } else {
                                                 OnLevelLoaded(app, target, std::move(*loaded));
                                             }
                                         });
    }

    void OnLevelLoaded(app::Application& app, scene::Scene& target, const core::Result<scene::Level>& level) {
        loading = false;
        const bool builtAgain = std::exchange(levelShown, true);
        // Its sounds wait (ADR-0189): building it takes seconds, and the menu, or the game going on, says when they
        // are heard.
        target.SetPaused(true);
        target.Seed(levelSeed);
        const core::Result<void> built = [&] {
            DAI_PROFILE_SCOPE("game::BuildLevel");
            return rules->Build(app, target, level, levelPath, actions);
        }();
        if (!built) {
            DAI_LOG_ERROR(identity.prefix, "{}", core::Format(built.error()));
            failure = built.error();
            Quit(app);
            return;
        }
        app.LoadingDone();
        // What the level takes of what there is: a level built while another is still held takes both.
        const rhi::MemoryStats memory = app.Renderer().Device().Memory();
        DAI_LOG_INFO(identity.prefix,
                     "Level built: {} of {} buffer slots and {} of {} texture slots taken, {} MB of video memory",
                     memory.bufferSlotsUsed, memory.bufferSlots, memory.textureSlotsUsed, memory.textureSlots,
                     memory.usedBytes / (1024 * 1024));
        playSeconds = 0.0f;
        endSeconds = 0.0f;
        if (nextScene) {
            app.SetScene(std::move(nextScene));
            OpenScreen(app, Screen::None);
            // A new game that had to be built again, for its difficulty (ADR-0167), opens as the first would have.
            const bool opens = std::exchange(openingPending, false);
            BeginRun(app, opens && !opening.empty() && !openingPlayed);
            if (opens) {
                DAI_LOG_INFO(identity.prefix, "A new game on the '{}' difficulty: its level was built{}",
                             rules->Difficulty(), builtAgain ? " again" : "");
                PlayOpening(target);
            }
            return;
        }
        // The first level waits behind the main menu, and the first start begins with the brightness.
        const Instead instead = rules->PlayInsteadOfMenu(app, target);
        if (instead != Instead::Nothing) {
            // It stands in for the menu and the opening, and ends at the player's eyes.
            BeginRun(app, false);
            OpenScreen(app, Screen::None);
            openingPlayed = true;
            if (instead == Instead::Played) {
                StartRecording(app);
            }
        } else if (!startSequence.empty()) {
            // A sequence of its own instead of the menu and the opening (ADR-0122), filmed: without the developer
            // tools' frame summary.
            OpenScreen(app, Screen::None);
#if DAI_DEV_TOOLS
            if (app::DevTools* tools = app.Tools()) {
                tools->SetSummaryShown(false);
            }
#endif
            openingPlayed = true;
            if (const core::Result<void> played = target.PlaySequenceFile(startSequence); !played) {
                DAI_LOG_WARNING(identity.prefix, "{}: {}", Setting("sequence"), core::Format(played.error()));
            } else {
                StartRecording(app);
            }
        } else if (menuAtStart && !calibrated) {
            screen = Screen::Main;
            OpenScreen(app, Screen::Calibration);
        } else {
            if (!menuAtStart) {
                BeginRun(app, playsOpening);
            }
            OpenScreen(app, menuAtStart ? Screen::Main : Screen::None);
            if (std::exchange(playsOpening, false)) {
                PlayOpening(target);
            }
            // Played by an input script (ADR-0177), the game is filmed when record.directory says where, as a
            // sequence is, and ends with the script.
            if (!menuAtStart && app.InputScriptPlays() && app.RecordingAvailable()) {
                StartRecording(app);
                recordingScript = std::exchange(recordingSequence, false);
            }
        }
        ShowScreensAtStart(app);
    }

    /// The text key of why a save cannot be gone on from (ADR-0204), or nothing when it can. The save is left as it is:
    /// another build may read it, until the next one is made in its place.
    std::string_view RefuseSave(const std::filesystem::path& save) const {
        const core::Result<scene::LevelSaves> level = scene::LoadLevelSaves(assetRoot, levelPath);
        const core::Result<scene::SaveData> opened =
            level ? OpenSave(save, *level) : core::Result<scene::SaveData>(tl::unexpected(level.error()));
        if (opened) {
            return {};
        }
        DAI_LOG_WARNING(identity.prefix, "'{}' cannot be gone on from: {}", save.filename().string(),
                        core::Format(opened.error()));
        return RefusalText(opened.error());
    }

    /// The save the next level is put back to, or none to start anew.
    void LoadFrom(const std::filesystem::path& save) {
        rules->SetLoadSave(save);
        loadsSave = !save.empty();
        loadedSave = save;
    }

    /// The opening, once.
    void PlayOpening(scene::Scene& current) {
        if (opening.empty() || std::exchange(openingPlayed, true)) {
            return;
        }
        if (const core::Result<void> played = current.PlaySequenceFile(opening); !played) {
            DAI_LOG_WARNING(identity.prefix, "The opening: {}", core::Format(played.error()));
        }
    }

    /// A new game from the main menu, on a difficulty if the game has them (ADR-0167). Over the game's picture, the
    /// level is built (ADR-0191). A level that waits behind the menu is played if it was built for that; otherwise it
    /// is built again.
    void BeginNewGame(app::Application& app, std::string_view difficulty) {
        if (levelShown && rules->Difficulty() == difficulty && !loadsSave) {
            OpenScreen(app, Screen::None);
            BeginRun(app, !opening.empty() && !openingPlayed);
            if (scene::Scene* current = app.CurrentScene()) {
                PlayOpening(*current);
            }
            return;
        }
        rules->SetDifficulty(difficulty);
        LoadFrom({});
        openingPending = true;
        Restart(app);
    }

    /// Starts the level over in a new scene, which replaces this one once it is built. The new scene shares what
    /// this one loaded (ADR-0167): the level is the same one, so nothing is read again, and nothing is held twice
    /// on the GPU while both scenes are there.
    void Restart(app::Application& app) {
        if (loading) {
            return;
        }
        app.EndRun();
        screen = Screen::None;
        widgets.ResetFocus();
        // The loading screen is shown first: with nothing left to read, the level is built in one frame, which
        // takes seconds for a large one.
        loading = true;
        loadingSeconds = 0.0f;
        restartIn = 2;
    }

    void BeginRestart(app::Application& app) {
        const scene::Scene* shown = app.CurrentScene();
        nextScene = shown != nullptr && levelShown
                        ? std::make_unique<scene::Scene>(shown->SharedAssets(), app.Audio())
                        : std::make_unique<scene::Scene>(app.Renderer(), assetRoot, app.Audio());
        LoadLevel(app, *nextScene);
    }

    /// Shows a screen, or none to play. The scene stops behind every screen, and the mouse is free to
    /// point at buttons.
    void OpenScreen(app::Application& app, Screen next) {
        if (next == Screen::Options) {
            optionsReturn = screen;
            settingsChanged = false;
            optionsState.capturing.reset();
            widgets.Hold(false);
        } else if (next == Screen::Calibration) {
            calibrationReturn = screen;
        } else if (next == Screen::Credits) {
            creditsReturn = screen;
            creditsSeconds = 0.0f;
        } else if (next == Screen::Main) {
            // A save to go on from (ADR-0167): the last one made, at a checkpoint or at a typewriter.
            std::error_code missing;
            const std::filesystem::path save = SavePath(identity.saves, "checkpoint.save");
            const bool saved = std::filesystem::exists(save, missing);
            saveRefused = saved ? RefuseSave(save) : std::string_view{};
            canContinue = saved && saveRefused.empty();
        }
        screen = next;
        widgets.ResetFocus();
        const bool playing = next == Screen::None;
        mouseCaptured = playing;
        app.MainWindow().SetMouseCaptured(playing);
        if (playing) {
            resumePending = true;
        } else {
            // A screen opened before the game went on again keeps it stopped.
            resumePending = false;
            // The pads go still with the game.
            app.Rumble().Stop();
            if (scene::Scene* current = app.CurrentScene()) {
                current->SetPaused(true);
            }
        }
    }

    void LeavePhotoMode(app::Application& app) {
        if (app.CurrentScene() != nullptr) {
            photo.Leave(app, *app.CurrentScene());
        }
        OpenScreen(app, Screen::None);
    }

    void CloseOptions(app::Application& app) {
        if (settingsChanged) {
            if (core::Result<void> saved = app.SaveSettings(); !saved) {
                DAI_LOG_ERROR(identity.prefix, "{}", core::Format(saved.error()));
            }
        }
        OpenScreen(app, optionsReturn);
    }

    /// Saves the brightness, and that it was calibrated, before going back.
    void CloseCalibration(app::Application& app) {
        if (!calibrated) {
            calibrated = true;
            if (core::Result<void> marked = app.ChangeSetting(Setting("calibrated"), "true"); !marked) {
                DAI_LOG_WARNING(identity.prefix, "{}", core::Format(marked.error()));
            }
            settingsChanged = true;
        }
        if (calibrationReturn == Screen::Options) {
            // The options save what changed when they close.
            screen = Screen::Options;
            widgets.ResetFocus();
            return;
        }
        if (settingsChanged) {
            if (core::Result<void> saved = app.SaveSettings(); !saved) {
                DAI_LOG_ERROR(identity.prefix, "{}", core::Format(saved.error()));
            }
            settingsChanged = false;
        }
        OpenScreen(app, calibrationReturn);
    }

    /// The end, death or victory, shows its screen after a moment, the time to see it happen.
    void WatchTheEnd(app::Application& app, float delta) {
        constexpr float kEndDelay = 2.0f;
        scene::Scene* current = app.CurrentScene();
        const Ending now = current != nullptr ? rules->CheckEnd(*current) : Ending::None;
        if (now == Ending::None) {
            endSeconds = 0.0f;
            return;
        }
        endSeconds += delta;
        if (endSeconds >= kEndDelay) {
            ending = now;
            OpenScreen(app, now == Ending::Dead ? Screen::Dead : Screen::Complete);
        }
    }

    void HandleChoice(app::Application& app, MenuChoice choice) {
        switch (choice) {
        case MenuChoice::None:
            break;
        case MenuChoice::Play:
            // A game with difficulties asks which first (ADR-0167).
            if (rules->Difficulties().empty()) {
                BeginNewGame(app, rules->Difficulty());
            } else {
                OpenScreen(app, Screen::Difficulty);
            }
            break;
        case MenuChoice::Continue:
            // From the last save, on the difficulty it was played on; the opening is not for a game under way.
            openingPlayed = true;
            LoadFrom(SavePath(identity.saves, "checkpoint.save"));
            Restart(app);
            break;
        case MenuChoice::Resume:
            OpenScreen(app, Screen::None);
            break;
        case MenuChoice::Restart:
            Restart(app);
            break;
        case MenuChoice::StartOver:
            LoadFrom({});
            Restart(app);
            break;
        case MenuChoice::Options:
            OpenScreen(app, Screen::Options);
            break;
        case MenuChoice::Calibrate:
            OpenScreen(app, Screen::Calibration);
            break;
        case MenuChoice::Credits:
            OpenScreen(app, Screen::Credits);
            break;
        case MenuChoice::Back:
            if (screen == Screen::Credits) {
                OpenScreen(app, creditsReturn);
            } else if (screen == Screen::Difficulty) {
                OpenScreen(app, Screen::Main);
            } else if (screen == Screen::Calibration) {
                CloseCalibration(app);
            } else {
                CloseOptions(app);
            }
            break;
        case MenuChoice::Quit:
            Quit(app);
            break;
        }
    }

    /// Reads the text of the language the player chose, and the names of the others (ADR-0075).
    void LoadText() {
        language = languageSetting->Get();
        text = game::LoadText(assetRoot, language, identity.textDirectory);
        hud.text = &text;
        hud.languages.clear();
        for (const std::string& code : scene::TextTable::Languages(assetRoot)) {
            const scene::TextTable table = scene::TextTable::Load(assetRoot, code);
            hud.languages.emplace_back(code, std::string(table.Get("language.name")));
        }
        ui::WidgetStyle style = MenuStyle(hud);
        style.onText = std::string(text.Get("options.on"));
        style.offText = std::string(text.Get("options.off"));
        widgets.SetStyle(style);
        rules->SetInterface(hud);
        DAI_LOG_INFO(identity.prefix, "Text in '{}': {} strings", language, text.Size());
    }

    /// The game's own interface, in every build.
    void DrawInterface(app::Application& app) {
        ui::Canvas& canvas = app.Canvas();
        const platform::Extent window = app.MainWindow().Size();
        widgets.Begin(canvas, app.Input(), {static_cast<float>(window.width), static_cast<float>(window.height)});
        if (loading) {
            DrawLoading(canvas, hud, !levelShown, loadingSeconds);
            return;
        }
        // Before a level is built, the main menu and its screens stand over the game's picture (ADR-0191).
        if (!levelShown && !menuPicture.IsNull()) {
            DrawPicture(canvas, menuPicture, menuPictureSize);
        }
        scene::Scene* current = app.CurrentScene();
        // A cinematic shows the scene alone, with its subtitles (ADR-0086).
        const bool cinematic = current != nullptr && current->InCinematic();
        if (current != nullptr && !cinematic && (screen == Screen::None || screen == Screen::Dead)) {
            rules->DrawHud(canvas, *current);
        }
        // A fade cue covers the scene (ADR-0122), under the menus.
        if (current != nullptr) {
            if (const glm::vec4 fade = current->Fade(); fade.a > 0.0f) {
                canvas.FillRect({{0.0f, 0.0f}, canvas.Size()}, fade);
            }
        }
        if (current != nullptr && screen == Screen::None) {
            const ecs::Entity camera = current->ActiveCamera();
            const ecs::WorldTransform* eye =
                current->World().IsAlive(camera) ? current->World().TryGet<ecs::WorldTransform>(camera) : nullptr;
            if (eye != nullptr) {
                const glm::vec3 position(eye->matrix[3]);
                const glm::quat rotation = glm::quat_cast(glm::mat3(eye->matrix));
                DrawCaptions(canvas, hud, current->Captions(), position, glm::normalize(rotation),
                             {.subtitles = subtitles->Get(),
                              .sounds = captions->Get(),
                              .size = static_cast<float>(textSize->Get())});
            }
        }

        MenuChoice choice = MenuChoice::None;
        switch (screen) {
        case Screen::None:
            break;
        case Screen::Main:
            // After a crash, where its report is (ADR-0080), as long as the game has not started again.
            choice = DrawMainMenu(
                widgets, canvas, hud,
                !saveRefused.empty() ? std::string(T(hud, saveRefused))
                : app.CrashReports().empty()
                    ? std::string{}
                    : Tf(hud, "menu.crashed",
                         (app.CrashReports().back().parent_path().filename() / app.CrashReports().back().filename())
                             .generic_string()),
                canContinue);
            break;
        case Screen::Difficulty: {
            const std::span<const std::string_view> difficulties = rules->Difficulties();
            if (const std::optional<std::size_t> picked = DrawDifficultyMenu(widgets, canvas, hud, difficulties)) {
                if (*picked < difficulties.size()) {
                    BeginNewGame(app, difficulties[*picked]);
                } else {
                    choice = MenuChoice::Back;
                }
            }
            break;
        }
        case Screen::Pause:
            choice = DrawPauseMenu(widgets, canvas, hud);
            break;
        case Screen::Options:
            choice = DrawOptions(widgets, canvas, hud, app, rules->Controls(), optionsState, settingsChanged);
            if (std::exchange(optionsState.rebound, false)) {
                actions = rules->MakeActions(app.CVars());
            }
            break;
        case Screen::Calibration:
            choice = DrawCalibration(widgets, canvas, hud, app, settingsChanged);
            break;
        case Screen::Credits:
            choice = DrawCredits(widgets, canvas, hud, credits, creditsSeconds);
            break;
        case Screen::Photo:
            if (current != nullptr && photo.Draw(widgets, canvas, hud, app, *current)) {
                LeavePhotoMode(app);
            }
            break;
        case Screen::Game:
            if (current != nullptr && rules->DrawScreen(widgets, canvas, app, *current)) {
                rules->CloseScreen(app, *current);
                OpenScreen(app, Screen::None);
            }
            break;
        case Screen::Dead:
        case Screen::Complete:
            if (current != nullptr) {
                choice = rules->DrawEnd(widgets, canvas, *current, ending, playSeconds);
            }
            break;
        }
        HandleChoice(app, choice);
    }

    /// The developer tools: a restart command, and the game's own windows.
    void AddDevTools(app::Application& app) {
#if DAI_DEV_TOOLS
        app::DevTools* tools = app.Tools();
        if (tools == nullptr) {
            return;
        }
        tools->GetConsole().AddCommand(
            "restart", "Starts the level over",
            [this, &app](app::Console& /*console*/, std::span<const std::string> /*args*/) { Restart(app); });
        rules->AddDevTools(app);
#else
        static_cast<void>(app);
#endif
    }

    std::unique_ptr<Rules> rules;
    ShellOptions options;
    GameIdentity identity;
    ShellActions keys;
    input::ActionMap actions;
    std::filesystem::path assetRoot;
    std::string levelPath;
    std::unique_ptr<scene::Scene> nextScene;
    std::unique_ptr<scene::AssetLibrary> interfaceAssets;
    InterfaceAssets hud;
    /// What the main menu stands over before a level is built (ADR-0191), and its size in pixels.
    rhi::TextureHandle menuPicture;
    rhi::Extent menuPictureSize{};
    /// The interface's text in the player's language, which hud points to (ADR-0075).
    scene::TextTable text;
    std::string language;
    std::optional<core::CVar<std::string>> languageSetting;
    std::optional<core::CVar<bool>> subtitles;
    std::optional<core::CVar<bool>> captions;
    std::optional<core::CVar<double>> textSize;
    std::optional<core::CVar<double>> cameraShake;
    /// The opening camera flight (ADR-0086), played once, when a new game starts from the main menu.
    std::string opening;
    bool openingPlayed = false;
    // Recording the start sequence (ADR-0123), and quitting once it is written.
    bool recordingSequence = false;
    bool recordingScript = false;
    bool quitAfterRecording = false;
    /// <prefix>.sequence: a sequence played at the start instead of the menu (ADR-0122).
    std::string startSequence;
    OptionsState optionsState;
    PhotoMode photo;
    ui::Context widgets;
    Screen screen = Screen::None;
    Ending ending = Ending::None;
    /// Where the options go back to.
    Screen optionsReturn = Screen::Main;
    /// Where the brightness calibration goes back to.
    Screen calibrationReturn = Screen::Main;
    /// Who made the games (ADR-0166), where that screen goes back to, and for how long it has been shown.
    Credits credits;
    Screen creditsReturn = Screen::Main;
    float creditsSeconds = 0.0f;
    bool creditsAtStart = false;
    /// <prefix>.screen: a menu shown at the start, to look at it.
    std::string screenAtStart;
    /// <prefix>.new_game: the difficulty of a new game started without the menu, until it has been.
    std::string newGameAtStart;
    /// The main menu offers to go on from the last save (ADR-0167); the level being built is put back to a save;
    /// and the opening waits for a new game's level to be built again.
    bool canContinue = false;
    /// Why the last save cannot be gone on from, as a text key, when it cannot (ADR-0204).
    std::string_view saveRefused;
    bool loadsSave = false;
    /// The save itself, its text as the level was loaded, and what the level's chance came from (ADR-0205).
    std::filesystem::path loadedSave;
    std::string levelSave;
    std::uint32_t levelSeed = 0;
    /// A recorded run's, for the first level: its seed, and whether it began with the opening.
    std::optional<std::uint32_t> runSeed;
    bool playsOpening = false;
    bool openingPending = false;
    /// Seconds the end's screen has been shown.
    float endShown = 0.0f;
    bool calibrated = false;
    bool settingsChanged = false;
    bool menuAtStart = true;
    bool resumePending = false;
    /// Seconds of play in this level, and since it ended, by death or victory.
    float playSeconds = 0.0f;
    float endSeconds = 0.0f;
    float loadingSeconds = 0.0f;
    bool loading = false;
    /// Frames until a restart asked for begins; 0 when none is.
    int restartIn = 0;
    /// The models of the level being loaded (ADR-0105).
    std::shared_ptr<scene::ModelBatch> batch;
    /// False until the first level is built: loading covers the screen until then, or the main menu stands over the
    /// game's picture (ADR-0191).
    bool levelShown = false;
    bool mouseCaptured = true;
    std::optional<core::Error> failure;
    std::optional<core::CVar<std::int64_t>> frameLimit;
    std::int64_t totalFrames = 0;
    /// Those with a level on the screen.
    std::int64_t playedFrames = 0;
    int frames = 0;
    core::Seconds elapsed{};
};

Shell::Shell(std::unique_ptr<Rules> rules, ShellOptions options)
    : m_state(std::make_unique<State>(std::move(rules), std::move(options))) {}

Shell::~Shell() = default;

core::Result<void> Shell::OnStart(app::Application& app) {
    DAI_LOG_INFO(m_state->identity.prefix, "{} {} started", m_state->identity.title, DAI_VERSION);
    return m_state->Start(app);
}

void Shell::OnUpdate(app::Application& app, const core::FrameTime& time) {
    m_state->Update(app, time);
}

void Shell::OnDescribeState(app::Application& app, app::RunState& state) {
    // Said even with nothing built: without it, the game's program does not pass this on.
    state.insert_or_assign("game", m_state->identity.prefix);
    if (app.CurrentScene() == nullptr) {
        return;
    }
    scene::SaveData data;
    m_state->rules->DescribeState(*app.CurrentScene(), data);
    for (const auto& [name, value] : data.Values()) {
        // The clock's time is the one thing a save says that is not the game's.
        if (name != "save.when") {
            state.insert_or_assign(name, value);
        }
    }
}

void Shell::OnStop(app::Application& app) {
    m_state->Stop(app);
}

const std::optional<core::Error>& Shell::Failure() const {
    return m_state->failure;
}

void Shell::Restart(app::Application& app) {
    m_state->Restart(app);
}

} // namespace game
