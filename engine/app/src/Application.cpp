// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/app/Application.hpp>
#include <daidalos/core/Assert.hpp>
#include <daidalos/core/Profile.hpp>
#include <daidalos/platform/CrashHandler.hpp>
#include <daidalos/platform/CrashReport.hpp>
#include <daidalos/resources/ImageFile.hpp>
#include <daidalos/resources/WavFile.hpp>
#include <daidalos/scene/RunState.hpp>

#include <glm/trigonometric.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <format>
#include <fstream>
#include <functional>
#include <iterator>
#include <thread>
#include <utility>
#include <variant>

namespace daidalos::app {

namespace {

constexpr std::string_view kModule = "app";
constexpr std::int64_t kMaxWindowSize = 32768;
// While minimized there is nothing to draw: wait for events instead of spinning.
constexpr std::chrono::milliseconds kMinimizedWait{100};
// Asset decoding is the only customer: more threads than this would only compete for the disk.
constexpr std::uint32_t kMaxWorkerThreads = 4;
// The first launch measures High after this many frames with a scene, while the GPU and the histories
// settle, over this many (ADR-0052).
constexpr std::uint32_t kProbeWarmupFrames = 90;
constexpr std::uint32_t kProbeFrames = 120;
/// Frames of a recording being encoded at once (ADR-0123): drawing waits beyond, so that they do not pile up
/// in memory.
constexpr std::size_t kMaxRecordedFramesWriting = 8;
/// audio.gain by default (ADR-0190): sounds made at loudness.py's references (a loop at -23 LUFS, a sound played
/// once at -30 at its loudest) and played at the volumes the games give them sit about 6 dB under the level a game
/// is played at, measured in the manor's hall and court and in the factory.
constexpr double kMixGainDecibels = 6.0;
// The settings the presets decide, which ChooseQuality puts back to the preset.
constexpr std::array<std::string_view, 17> kPresetSettings{"renderer.render_scale",
                                                           "renderer.min_render_scale",
                                                           "renderer.indirect_light",
                                                           "renderer.gi_bounces",
                                                           "renderer.gi_rays",
                                                           "renderer.gi_new_rays",
                                                           "renderer.gi_pixels_per_ray",
                                                           "renderer.reflections",
                                                           "renderer.reflection_roughness",
                                                           "renderer.reflection_pixels_per_ray",
                                                           "renderer.restir_spatial",
                                                           "renderer.restir_candidates",
                                                           "renderer.volumetric_fog",
                                                           "renderer.fog_slices",
                                                           "renderer.fog_tile",
                                                           "renderer.particle_density",
                                                           "renderer.traced_particles"};

/// The variable's value if something set it, the preset's otherwise.
template <class T>
T Preset(const core::CVar<T>& variable, T presetValue) {
    return variable.IsSet() ? variable.Get() : presetValue;
}
#ifdef NDEBUG
constexpr bool kValidationByDefault = false;
#else
constexpr bool kValidationByDefault = true;
#endif

float FieldOfViewRadians(const core::CVar<double>& degrees) {
    return glm::radians(static_cast<float>(std::clamp(degrees.Get(), 30.0, 150.0)));
}

float ReflectionRoughness(double roughness) {
    return static_cast<float>(std::clamp(roughness, 0.0, 1.0));
}

std::uint32_t FogSlices(std::int64_t slices) {
    return static_cast<std::uint32_t>(std::clamp<std::int64_t>(slices, 16, 256));
}

std::uint32_t FogTile(std::int64_t pixels) {
    return static_cast<std::uint32_t>(std::clamp<std::int64_t>(pixels, 8, 32));
}

float ViewDistanceMeters(const core::CVar<double>& meters) {
    return static_cast<float>(std::max(meters.Get(), 1.0));
}

/// The view named by renderer.debug_view; an unknown name shows the lit scene, with a warning once.
renderer::DebugView DebugViewMode(const core::CVar<std::string>& cvar) {
    const std::string& name = cvar.Get();
    if (name == "rays") {
        return renderer::DebugView::Rays;
    }
    if (name == "path") {
        return renderer::DebugView::Path;
    }
    if (name == "motion") {
        return renderer::DebugView::Motion;
    }
    if (name == "normals") {
        return renderer::DebugView::Normals;
    }
    if (name == "indirect") {
        return renderer::DebugView::Indirect;
    }
    if (name == "radiance_cache") {
        return renderer::DebugView::RadianceCache;
    }
    if (name == "reflections") {
        return renderer::DebugView::Reflections;
    }
    if (name == "lights") {
        return renderer::DebugView::Lights;
    }
    if (name == "bloom") {
        return renderer::DebugView::Bloom;
    }
    if (name == "fog") {
        return renderer::DebugView::Fog;
    }
    if (name == "layers") {
        return renderer::DebugView::Layers;
    }
    if (name == "decals") {
        return renderer::DebugView::Decals;
    }
    if (name == "wetness") {
        return renderer::DebugView::Wetness;
    }
    if (name == "base_color") {
        return renderer::DebugView::BaseColor;
    }
    if (name == "lighting_only") {
        return renderer::DebugView::LightingOnly;
    }
    if (name == "light_count") {
        return renderer::DebugView::LightCount;
    }
    static std::string warned;
    if (name != "off" && name != warned) {
        warned = name;
        DAI_LOG_WARNING(
            kModule,
            "Unknown debug view '{}': use off, rays, path, motion, normals, indirect, radiance_cache, "
            "reflections, lights, bloom, fog, layers, decals, wetness, base_color, lighting_only or light_count",
            name);
    }

    return renderer::DebugView::Off;
}

/// The mode named by renderer.antialiasing; any other name, such as the fxaa and msaa modes that TAA
/// replaced (ADR-0037), gives TAA, with a warning once.
renderer::Antialiasing AntialiasingMode(const core::CVar<std::string>& cvar) {
    const std::string& name = cvar.Get();
    if (name == "off") {
        return renderer::Antialiasing::Off;
    }
    if (name == "taa") {
        return renderer::Antialiasing::Taa;
    }
    static std::string reported;
    if (reported != name) {
        reported = name;
        DAI_LOG_WARNING(kModule, "Unknown antialiasing '{}', using taa: use off or taa", name);
    }
    return renderer::Antialiasing::Taa;
}

/// The tone mapper named by renderer.tonemap; any other name gives AgX, with a warning once.
renderer::Upscaler UpscalerNamed(const core::CVar<std::string>& cvar) {
    const std::string& name = cvar.Get();
    if (name == "fsr") {
        return renderer::Upscaler::Fsr3;
    }
    static std::string reported;
    if (name != "engine" && reported != name) {
        reported = name;
        DAI_LOG_WARNING(kModule, "Unknown upscaler '{}', using engine: use engine or fsr", name);
    }
    return renderer::Upscaler::Engine;
}

renderer::ColorVision ColorVisionNamed(const std::string& name) {
    if (name == "protanopia") {
        return renderer::ColorVision::Protanopia;
    }
    if (name == "deuteranopia") {
        return renderer::ColorVision::Deuteranopia;
    }
    if (name == "tritanopia") {
        return renderer::ColorVision::Tritanopia;
    }
    return renderer::ColorVision::Normal;
}

renderer::ToneMapper ToneMapperNamed(const core::CVar<std::string>& cvar) {
    const std::string& name = cvar.Get();
    if (name == "neutral") {
        return renderer::ToneMapper::Neutral;
    }
    static std::string reported;
    if (name != "agx" && reported != name) {
        reported = name;
        DAI_LOG_WARNING(kModule, "Unknown tone mapper '{}', using agx: use agx or neutral", name);
    }
    return renderer::ToneMapper::AgX;
}

core::Result<std::uint32_t> WindowDimension(const core::CVar<std::int64_t>& cvar) {
    const std::int64_t value = cvar.Get();
    if (value < 1 || value > kMaxWindowSize) {
        return core::MakeError(
            core::ErrorCode::InvalidArgument, kModule,
            std::format("{} is {}; it must be between 1 and {}", cvar.Name(), value, kMaxWindowSize));
    }
    return static_cast<std::uint32_t>(value);
}

// Names the step in the message of its failure: "Starting renderer failed: ...".
template <class T>
core::Result<T> Starting(std::string_view step, core::Result<T> result) {
    if (!result) {
        result.error().message = std::format("Starting {} failed: {}", step, result.error().message);
    }
    return result;
}

} // namespace

Application::Application(ApplicationConfig config) : m_config(std::move(config)) {}

Application::~Application() = default;

platform::Window& Application::MainWindow() {
    DAI_ASSERT(m_window.has_value(), "The main window exists only while the application runs");
    return *m_window;
}

core::WorkerPool& Application::Workers() {
    DAI_ASSERT(m_workers.has_value(), "The worker pool exists only while the application runs");
    return *m_workers;
}

void Application::SetScene(std::unique_ptr<scene::Scene> scene) {
    if (m_looping) {
        m_pendingScene = std::move(scene);
        m_scenePending = true;
    } else {
        m_currentScene = std::move(scene);
    }
}

std::unique_ptr<scene::Scene> Application::ExchangeScene(std::unique_ptr<scene::Scene> scene) {
    // A scene set but not yet applied goes first, so that the one given back is the one shown.
    ApplyPendingScene();
    std::unique_ptr<scene::Scene> previous = std::move(m_currentScene);
    m_currentScene = std::move(scene);
    m_sceneFrames = 0;
    m_probeMilliseconds = 0.0;
    return previous;
}

void Application::ApplyPendingScene() {
    if (m_scenePending) {
        m_scenePending = false;
        m_currentScene = std::move(m_pendingScene);
        // A new level: the first launch's measurement starts over on it.
        m_sceneFrames = 0;
        m_probeMilliseconds = 0.0;
        m_probeFrames = 0;
    }
}

renderer::Renderer& Application::Renderer() {
    DAI_ASSERT(m_renderer.has_value(), "The renderer exists only with ApplicationConfig::rendering, while running");
    return *m_renderer;
}

core::Result<void> Application::Run(IApplicationHandler& handler) {
    DAI_ASSERT(!m_running, "Application::Run is already running");
    m_running = true;
    m_quitRequested = false;
    m_failure.reset();
    m_input = {};

    core::Result<void> result = Start(handler);
    if (result) {
        ReportConfigurationProblems();
        DAI_LOG_INFO(kModule, "Running");
        MainLoop(handler);
        DAI_LOG_INFO(kModule, "Shutting down");
        handler.OnStop(*this);
    }
    Stop();

    m_running = false;
    if (m_failure.has_value()) {
        return tl::unexpected(std::move(*m_failure));
    }
    return result;
}

core::Result<void> Application::Start(IApplicationHandler& handler) {
    logging::LogConfig log = m_config.log;
#if DAI_DEV_TOOLS
    m_consoleLog.Clear();
    log.sinks.push_back(&m_consoleLog);
#endif
    DAI_TRY(Starting("logging", logging::Initialize(log)));
    m_loggingStarted = true;
    if (!m_config.crashDumpDirectory.empty()) {
        DAI_TRY(Starting("crash handler", platform::InstallCrashHandler({m_config.crashDumpDirectory, "crash"})));
        m_crashHandlerInstalled = true;
        // Dumps of runs that crashed since the last start get a report beside them (ADR-0080).
        if (platform::CrashReportsSupported()) {
            m_crashReports = platform::ReportNewCrashes(m_config.crashDumpDirectory,
                                                        logging::PreviousLogPath(m_config.log.filePath));
            for (const std::filesystem::path& report : m_crashReports) {
                DAI_LOG_WARNING(kModule, "A run crashed: its report is {}", report.generic_string());
            }
        }
    }
    DAI_TRY(Starting("configuration", LoadConfiguration()));

    platform::PlatformConfig platformConfig = m_config.platform;
    if (m_directInput.has_value()) {
        platformConfig.directInputGamepads = platformConfig.directInputGamepads || m_directInput->Get();
    }
    DAI_TRY_ASSIGN(platform::Platform platform, Starting("platform", platform::Platform::Create(platformConfig)));
    m_platform.emplace(std::move(platform));
    DAI_TRY(Starting("main window", CreateMainWindow()));

    const std::uint32_t cores = std::thread::hardware_concurrency();
    m_workers.emplace(std::clamp<std::uint32_t>(cores > 1 ? cores - 1 : 1, 1, kMaxWorkerThreads));
    CreateAudio();
    DAI_TRY(Starting("renderer", CreateRenderer()));
    DAI_TRY(Starting("debug overlay", CreateDebugOverlay()));
    return Starting("application", handler.OnStart(*this));
}

void Application::Stop() {
    m_zones.Stop();
    m_loading.reset();
    FinishFrameLog();
    // A recording cut short keeps the frames read back so far, and its sound.
    if (m_recording.has_value() && m_workers.has_value()) {
        m_recording->stopping = true;
        while (m_recording->writing > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            m_workers->Deliver();
        }
        FinishRecording();
    }
    // The scene first, because its assets and sounds belong to the renderer and the audio engine. The
    // handler may have created one before failing in OnStart.
    m_pendingScene.reset();
    m_scenePending = false;
    m_currentScene.reset();
#if DAI_DEV_TOOLS
    m_devTools.reset();
    m_debugUi.reset();
#endif
    m_renderer.reset();
    m_audio.reset();
    m_workers.reset();
    m_window.reset();
    if (m_platform.has_value()) {
        // A pad keeps shaking for what it was last told, after the game is gone.
        m_platform->RumbleGamepads(0.0f, 0.0f, std::chrono::milliseconds(0));
    }
    m_platform.reset();
    if (std::exchange(m_crashHandlerInstalled, false)) {
        platform::UninstallCrashHandler();
    }
    if (std::exchange(m_loggingStarted, false)) {
        logging::Shutdown();
    }
}

core::Result<void> Application::LoadConfiguration() {
    if (!m_windowWidth) {
        m_windowWidth = m_cvars.Register<std::int64_t>("window.width", m_config.window.width,
                                                       "Main window width, in screen coordinates");
        m_windowHeight = m_cvars.Register<std::int64_t>("window.height", m_config.window.height,
                                                        "Main window height, in screen coordinates");
        m_fullscreen = m_cvars.Register<bool>("window.fullscreen", m_config.window.fullscreen,
                                              "Cover the display without borders, at its own resolution");
        m_vsync = m_cvars.Register<bool>("renderer.vsync", true, "Synchronize presentation with the display");
        m_exposure = m_cvars.Register<double>("renderer.exposure_compensation", 0.0,
                                              "Stops added to the scene's exposure: +1 is twice as bright");
        m_autoExposure = m_cvars.Register<bool>(
            "renderer.auto_exposure", true,
            "The eye adapts to the light within the level's range; off, it stays at the level's exposure");
        m_bloom = m_cvars.Register<double>("renderer.bloom", 0.04,
                                           "Share of the image that is its bloom, from 0 (none) to 1");
        m_sharpness = m_cvars.Register<double>("renderer.sharpness", 0.25,
                                               "Sharpening of the antialiased image, from 0 (none) to 1");
        m_filmGrain = m_cvars.Register<double>("renderer.film_grain", 0.2, "Film grain, from 0 (none) to 1");
        m_vignette =
            m_cvars.Register<double>("renderer.vignette", 0.5, "Darker corners, as through a lens, from 0 (none) to 1");
        m_chromaticAberration = m_cvars.Register<double>("renderer.chromatic_aberration", 0.0,
                                                         "Red and blue split towards the edges, from 0 (none) to 1");
        m_lensDirt = m_cvars.Register<double>("renderer.lens_dirt", 0.5,
                                              "Smudges on the lens that bright light lights up, from 0 (none) to 1");
        m_colorGrading = m_cvars.Register<bool>(
            "renderer.color_grading", true,
            "The level's colour grade; off shows the image ungraded, to compare before and after");
        m_colorVision = m_cvars.Register<std::string>(
            "renderer.color_vision", "normal",
            "Correct the image for color blindness: normal, protanopia, deuteranopia or tritanopia");
        m_motionBlur =
            m_cvars.Register<double>("renderer.motion_blur", 0.0,
                                     "Motion blur: the fraction of a frame the shutter is open, from 0 (none) to 1");
        m_renderScale = m_cvars.Register<double>(
            "renderer.render_scale", 1.0,
            "Render size over the window's, from 0.5 to 1, upscaled by temporal antialiasing; with dynamic "
            "resolution, the most it goes up to");
        m_dynamicResolution = m_cvars.Register<bool>(
            "renderer.dynamic_resolution", true,
            "Lower the render size when the GPU cannot hold the target frame rate, and raise it back after");
        m_minRenderScale = m_cvars.Register<double>("renderer.min_render_scale", 0.5,
                                                    "Lowest render size over the window's with dynamic resolution");
        m_logFrames = m_cvars.Register<std::string>(
            "renderer.log_frames", "",
            "A CSV file that gets each frame of the level played (its time, the GPU's, the render scale, the "
            "camera's place) when the game stops, their summary going to the log; empty for none");
        m_logGpuTimes = m_cvars.Register<std::int64_t>(
            "renderer.log_gpu_times", 0,
            "Logs the GPU time of each group of passes, and of each pass with renderer.pass_times, once this many "
            "frames of the level are drawn, averaged over the next hundred; 0 for none");
        m_targetFps = m_cvars.Register<std::int64_t>(
            "renderer.target_fps", 60, "Frames per second dynamic resolution holds on the GPU, from 30 to 240");
        m_upscaler = m_cvars.Register<std::string>(
            "renderer.upscaler", "engine",
            "What upscales the render resolution with temporal antialiasing: engine, or fsr (AMD FSR 3.1)");
        m_toneMapper = m_cvars.Register<std::string>(
            "renderer.tonemap", "agx", "Tone mapping: agx, or neutral (Khronos PBR Neutral) for comparison");
        m_hdr = m_cvars.Register<bool>("renderer.hdr", true, "HDR10 output on a display with HDR turned on");
        m_hdrPaperWhite = m_cvars.Register<double>("renderer.hdr_paper_white", 0.0,
                                                   "Nits of the interface's white in HDR10; 0 takes the system's");
        m_hdrPeak = m_cvars.Register<double>("renderer.hdr_peak", 0.0,
                                             "Nits of the brightest light in HDR10; 0 takes the display's");
        m_anisotropy = m_cvars.Register<std::int64_t>(
            "renderer.anisotropy", 16, "Anisotropic filtering of textures, from 1 (off) to 16, read at startup");
        m_asyncCompute = m_cvars.Register<bool>(
            "renderer.async_compute", false,
            "Run the radiance cache and the fog on a compute queue beside the G-buffer, read at startup");
        m_pipelineStatistics = m_cvars.Register<bool>(
            "renderer.log_pipeline_statistics", false,
            "Log the driver's registers and instructions of each compute shader, read at startup");
        m_indirectLight = m_cvars.Register<bool>("renderer.indirect_light", true,
                                                 "Light that bounces off surfaces; off leaves direct light only");
        m_denoiser = m_cvars.Register<bool>(
            "renderer.denoiser", true, "Filter the noise of soft shadows and indirect light; off shows it as traced");
        m_passTimes = m_cvars.Register<bool>(
            "renderer.pass_times", false,
            "Time each pass, not only each group, in the developer tools and the GPU times' log; a little slower");
        m_countRays = m_cvars.Register<bool>(
            "renderer.count_rays", false,
            "Count the radiance cache's lookups and anchor rays per pass, in the developer tools; slows those passes");
        m_lightGrid = m_cvars.Register<bool>(
            "renderer.light_grid", true,
            "Draw each point's lights mostly from those that light its part of the world most; off, by power alone");
        m_reflections = m_cvars.Register<bool>("renderer.reflections", true,
                                               "Ray-traced reflections; off, the indirect light stands in for them");
        m_reflectionRoughness = m_cvars.Register<double>(
            "renderer.reflection_roughness", 0.6,
            "Surfaces rougher than this, from 0 to 1, trace no reflection: the indirect light stands in for it");
        m_reflectionPixelsPerRay = m_cvars.Register<std::int64_t>(
            "renderer.reflection_pixels_per_ray", 1,
            "Pixels per reflection ray on rough surfaces: 1, or 2 in a checkerboard, the others from last frame");
        m_volumetricFog = m_cvars.Register<bool>("renderer.volumetric_fog", true,
                                                 "Fog lit by the lights, with light shafts; off, the air is clear");
        m_fogSlices = m_cvars.Register<std::int64_t>(
            "renderer.fog_slices", 64, "Slices of the volumetric fog in depth, from 16 to 256: finer, for their cost");
        m_fogTile = m_cvars.Register<std::int64_t>(
            "renderer.fog_tile", 16, "Pixels across a cell of the volumetric fog, from 8 to 32: finer, for their cost");
        m_particleDensity = m_cvars.Register<double>(
            "renderer.particle_density", 1.0,
            "Multiplies the particles that emitters and weather emit, from 0 to 1: fewer, for their cost");
        m_tracedParticles = m_cvars.Register<bool>(
            "renderer.traced_particles", true,
            "Particles in the ray-traced scene: smoke casts shadows, sparks show in mirrors; off, rays pass them");
        m_quality = m_cvars.Register<std::string>(
            "renderer.quality", "auto",
            "Quality preset: low, medium, high or ultra; auto measures the GPU at the first launch and chooses. "
            "The settings it decides follow it unless set themselves");
        m_restirSpatial =
            m_cvars.Register<bool>("renderer.restir_spatial", true,
                                   "Pixels reuse the lights their neighbours chose; off, only their own past");
        m_restirCandidates = m_cvars.Register<std::int64_t>(
            "renderer.restir_candidates", 8, "Lights each pixel draws before it keeps one, from 1 to 32");
        m_restirUnbiased = m_cvars.Register<bool>(
            "renderer.restir_unbiased", false,
            "Test every reused light for shadows, to compare with the path tracer: twice the rays");
        m_giBounces = m_cvars.Register<std::int64_t>(
            "renderer.gi_bounces", 1,
            "Surfaces lit along each ray of indirect light before the radiance cache is read, from 0 to 3");
        m_giLightCandidates =
            m_cvars.Register<std::int64_t>("renderer.gi_light_candidates", 4,
                                           "Lights weighed at each surface indirect light bounces off, from 1 to 8");
        m_giClamp = m_cvars.Register<double>(
            "renderer.gi_clamp", 16.0,
            "Brightest bounced light, as on screen before tone mapping, against fireflies; 0 for no limit");
        m_giRays = m_cvars.Register<std::int64_t>(
            "renderer.gi_rays", 1, "Rays of indirect light per pixel, from 1 to 16: less noise, for their cost");
        m_giNewRays = m_cvars.Register<std::int64_t>(
            "renderer.gi_new_rays", 1,
            "Rays of indirect light per pixel where the surface just came into view, from 1 to 16: less noise "
            "while the camera turns");
        m_giPixelsPerRay = m_cvars.Register<std::int64_t>(
            "renderer.gi_pixels_per_ray", 1,
            "Pixels per ray of indirect light: 1, 2 in a checkerboard or 4, the others filled from their neighbours");
        m_normalStrength = m_cvars.Register<double>(
            "renderer.normal_strength", 1.0, "Multiplies the relief of normal maps: 0 flattens them, 1 as authored");
        m_fieldOfView = m_cvars.Register<double>(
            "view.fov", 90.0, "Degrees across the view, from 30 to 150, for cameras without their own");
        m_viewDistance =
            m_cvars.Register<double>("view.distance", 150.0, "Meters to the far plane: farther, nothing is drawn");
        m_antialiasing =
            m_cvars.Register<std::string>("renderer.antialiasing", "taa", "Smoothing of edges: off or taa");
        m_validation = m_cvars.Register<bool>("renderer.validation", kValidationByDefault,
                                              "Enable the Vulkan validation layers, read at startup");
        m_debugView = m_cvars.Register<std::string>(
            "renderer.debug_view", "off",
            "Shows a debug view instead of the lit scene: off, rays, path, motion, normals, indirect, "
            "radiance_cache, reflections, lights, bloom, fog, layers, decals, wetness, base_color, "
            "lighting_only or light_count");
        m_pathBounces = m_cvars.Register<std::int64_t>(
            "renderer.path_bounces", 4, "Surfaces a path of the path tracer meets at most; 1 is direct light only");
        m_pathSamples = m_cvars.Register<std::int64_t>(
            "renderer.path_samples", 4096, "Paths per pixel after which the path tracer's image stops changing");
        m_syncValidation = m_cvars.Register<bool>(
            "renderer.sync_validation", false,
            "With validation, also check the synchronization between passes (slow), read at startup");
        m_volume = m_cvars.Register<double>("audio.volume", 1.0, "Overall volume, from 0 to 1");
        m_recordDirectory = m_cvars.Register<std::string>(
            "record.directory", "",
            "Where a recording goes (ADR-0123): a numbered image per frame and sound.wav; the sandbox records its "
            "start sequence or tour into it, then quits. Empty for none; set, the sound plays on no device");
        m_recordFps = m_cvars.Register<std::int64_t>(
            "record.fps", 60, "Frames per second of a recording, from 1 to 240, however long they take to draw");
        m_inputScriptFile = m_cvars.Register<std::string>(
            "input.script", "",
            "A file of timed key presses, mouse buttons and looks played as the player's input while a scene plays "
            "(ADR-0177), for recordings and tests, read at startup. Empty for none");
        m_inputScriptQuits = m_cvars.Register<bool>("input.script_quit", false,
                                                    "Quit once the input script has played to its end, for tests");
        m_inputScriptInPauses = m_cvars.Register<bool>(
            "input.script_in_pauses", false,
            "Play the input script on while its scene is paused, to script a game's own screens and its menus");
        m_runRecord = m_cvars.Register<std::string>(
            "run.record", "",
            "A file that gets the run as it is played (ADR-0205): its input, its frames' times and what it started "
            "from, to play it again with run.play. The levels after the first go to a numbered file each. Empty for "
            "none");
        m_runPlay = m_cvars.Register<std::string>(
            "run.play", "",
            "A file of run.record to play again (ADR-0205), with its settings: what differs from what was recorded is "
            "logged. Empty for none");
        m_runPlayQuits = m_cvars.Register<bool>(
            "run.play_quit", false, "Quit at the end of the run played again; false hands the game to the player");
        m_recordFormat =
            m_cvars.Register<std::string>("record.format", "jpg", "Image files of a recording: jpg or png");
        m_recordQuality =
            m_cvars.Register<std::int64_t>("record.quality", 95, "Quality of a recording's JPEG frames, from 1 to 100");
        m_recordNormalize = m_cvars.Register<bool>(
            "record.normalize", true,
            "Raise or lower a recording's sound so that its loudest sample is at -1 dBFS; off, it is as mixed");
        m_effectsVolume = m_cvars.Register<double>("audio.effects", 1.0, "Volume of sound effects, from 0 to 1");
        m_musicVolume = m_cvars.Register<double>("audio.music", 1.0, "Volume of music, from 0 to 1");
        m_mixGain = m_cvars.Register<double>(
            "audio.gain", kMixGainDecibels,
            "The mix's level over its sounds' own, in decibels (ADR-0190): sounds are made with room to spare, and "
            "a limiter holds the output under -2 dBFS. Not an option: the player's volumes lower it");
        m_audioLog = m_cvars.Register<bool>(
            "audio.log", false,
            "Log each sound as it starts, with its volume and how far it is (ADR-0192): to find which one is heard");
        m_mouseSensitivity =
            m_cvars.Register<double>("input.mouse_sensitivity", 0.0025, "Radians of turn per mouse unit");
        m_rumbleStrength =
            m_cvars.Register<double>("input.rumble", 1.0, "Strength of the gamepads' rumble, from 0 (off) to 1");
        m_directInput = m_cvars.Register<bool>(
            "input.directinput", false,
            "Gamepads through DirectInput, for old pads; on some machines it delays the start by tens of seconds");
    }

    for (const std::filesystem::path& configFile : m_config.configFiles) {
        const std::filesystem::path path =
            configFile.is_relative() ? platform::ExecutableDirectory() / configFile : configFile;
        if (core::Result<void> loaded = m_cvars.LoadConfigFile(path); loaded) {
            DAI_LOG_INFO(kModule, "Configuration loaded from '{}'", path.generic_string());
            NotePresetSettings(path);
        } else if (loaded.error().code == core::ErrorCode::NotFound) {
            DAI_LOG_INFO(kModule, "No configuration file '{}', using defaults", path.generic_string());
        } else {
            return loaded;
        }
    }
    DAI_TRY(LoadUserSettings());
    DAI_TRY(m_cvars.ApplyCommandLine(m_config.arguments));
    return LoadRun();
}

void Application::NotePresetSettings(const std::filesystem::path& file) {
    // ADR-0133: a file that sets what the presets decide fixes it on every preset, which measurements and the
    // menu's presets then do not show. Each setting is noted once, for the first file that set it.
    for (const std::string_view name : kPresetSettings) {
        const core::CVarEntry* entry = m_cvars.Find(name);
        if (entry == nullptr || !entry->set) {
            continue;
        }
        const std::string prefix = std::string(name) + " ";
        if (std::ranges::any_of(m_presetSettingsFromFiles,
                                [&prefix](const std::string& noted) { return noted.starts_with(prefix); })) {
            continue;
        }
        m_presetSettingsFromFiles.push_back(
            std::format("{} {} ({})", name, core::ToString(entry->value), file.filename().generic_string()));
        DAI_LOG_WARNING(kModule,
                        "'{}' sets {} to {}: every quality preset keeps that value. Delete the line to let "
                        "the presets decide it.",
                        file.generic_string(), name, core::ToString(entry->value));
    }
}

std::filesystem::path Application::UserConfigPath() const {
    const std::filesystem::path& file = m_config.userConfigFile;
    return file.is_relative() ? platform::ExecutableDirectory() / file : file;
}

core::Result<void> Application::LoadUserSettings() {
    m_userSettings.clear();
    if (m_config.userConfigFile.empty()) {
        return {};
    }
    const std::filesystem::path path = UserConfigPath();
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error)) {
        return {};
    }
    std::ifstream file(path, std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (!file.is_open() || file.bad()) {
        return core::MakeError(core::ErrorCode::IoError, kModule,
                               std::format("Cannot read '{}'", path.generic_string()));
    }
    DAI_TRY_ASSIGN(const std::vector<core::ConfigLine> lines, core::ParseConfigLines(text, path.generic_string()));
    for (const core::ConfigLine& line : lines) {
        if (core::Result<void> set = m_cvars.Set(line.name, line.value); !set) {
            return core::MakeError(core::ErrorCode::ParseError, kModule,
                                   std::format("{}:{}: {}", path.generic_string(), line.number, set.error().message));
        }
        m_userSettings.insert_or_assign(line.name, line.value);
    }
    DAI_LOG_INFO(kModule, "Player's settings loaded from '{}'", path.generic_string());
    return {};
}

core::Result<void> Application::ChangeSetting(std::string_view name, std::string_view value) {
    if (m_cvars.Find(name) == nullptr) {
        return core::MakeError(core::ErrorCode::NotFound, kModule, std::format("No setting '{}'", name));
    }
    DAI_TRY(m_cvars.Set(name, value));
    m_userSettings.insert_or_assign(std::string(name), std::string(value));
    return {};
}

core::Result<void> Application::SaveSettings() {
    // A run played again has another player's settings: they are not this one's to keep.
    if (m_config.userConfigFile.empty() || m_runToPlay.has_value()) {
        return {};
    }
    std::string text = "# The player's settings, written by the game's options. They override daidalos.cfg and the\n"
                       "# game's own file; command-line arguments override them. Delete a line to go back to those.\n";
    for (const auto& [name, value] : m_userSettings) {
        text += core::FormatConfigLine(name, value);
        text += '\n';
    }

    // A new file replaces the old one only once it is complete.
    const std::filesystem::path path = UserConfigPath();
    std::filesystem::path temporary = path;
    temporary += ".new";
    {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!file.flush()) {
            return core::MakeError(core::ErrorCode::IoError, kModule,
                                   std::format("Cannot write '{}'", temporary.generic_string()));
        }
    }
    std::error_code error;
    std::filesystem::rename(temporary, path, error);
    if (error) {
        std::filesystem::remove(temporary, error);
        return core::MakeError(core::ErrorCode::IoError, kModule,
                               std::format("Cannot replace '{}': {}", path.generic_string(), error.message()));
    }
    DAI_LOG_INFO(kModule, "Player's settings saved to '{}'", path.generic_string());
    return {};
}

void Application::CaptureFrame(std::filesystem::path base, bool exr) {
    if (!m_renderer.has_value()) {
        DAI_LOG_WARNING(kModule, "Nothing to capture without rendering");
        return;
    }
    if (m_recording.has_value()) {
        DAI_LOG_WARNING(kModule, "No photo while recording");
        return;
    }
    m_capture = PendingCapture{.base = std::move(base), .exr = exr};
    m_renderer->RequestCapture();
}

std::vector<std::filesystem::path> Application::TakeSavedCaptures() {
    return std::exchange(m_savedCaptures, {});
}

std::filesystem::path Application::CaptureDirectory() const {
    return m_config.userConfigFile.parent_path() / "Screenshots";
}

std::filesystem::path Application::NewCapturePath() const {
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    const std::filesystem::path base = CaptureDirectory() / std::format("daidalos-{:%Y-%m-%d-%H%M%S}", now);
    std::filesystem::path path = base;
    std::error_code error;
    for (int index = 2; std::filesystem::exists(std::filesystem::path(path).replace_extension(".png"), error);
         ++index) {
        path = std::filesystem::path(base.string() + std::format("-{}", index));
    }
    return path;
}

namespace {

/// Encodes and writes a capture, on a worker. Returns the PNG's path.
core::Result<std::filesystem::path> WriteCapture(const std::filesystem::path& base, bool exr,
                                                 const renderer::CapturedFrame& frame) {
    std::filesystem::path png = base;
    png += ".png";
    DAI_TRY_ASSIGN(const std::vector<std::byte> encoded,
                   resources::EncodePng(frame.width, frame.height, frame.display));
    DAI_TRY(resources::WriteFile(png, encoded));
    if (exr && !frame.scene.empty()) {
        std::filesystem::path light = base;
        light += ".exr";
        DAI_TRY_ASSIGN(const std::vector<std::byte> linear,
                       resources::EncodeExr(frame.sceneWidth, frame.sceneHeight, frame.scene));
        DAI_TRY(resources::WriteFile(light, linear));
    }
    return png;
}

} // namespace

bool Application::InputScriptPlays() const {
    // The loop reads the file as it starts: until then, one named is yet to play.
    if (!m_looping) {
        return m_inputScriptFile.has_value() && !m_inputScriptFile->Get().empty();
    }
    return m_inputScript.has_value() && !m_inputScript->Done();
}

bool Application::RecordingAvailable() const {
    return m_recordDirectory.has_value() && !m_recordDirectory->Get().empty();
}

core::Result<void> Application::StartRecording() {
    if (!RecordingAvailable()) {
        return core::MakeError(core::ErrorCode::InvalidArgument, kModule, "record.directory is empty");
    }
    if (!m_renderer.has_value()) {
        return core::MakeError(core::ErrorCode::InvalidArgument, kModule, "Nothing to record without rendering");
    }
    if (m_recording.has_value()) {
        return core::MakeError(core::ErrorCode::InvalidArgument, kModule, "Already recording");
    }
    if (m_runToPlay.has_value()) {
        return core::MakeError(core::ErrorCode::InvalidArgument, kModule,
                               "A run played again has its own frames' times: it cannot be filmed");
    }
    ActiveRecording recording;
    recording.directory = std::filesystem::path(m_recordDirectory->Get());
    std::error_code error;
    std::filesystem::create_directories(recording.directory, error);
    if (error) {
        return core::MakeError(
            core::ErrorCode::IoError, kModule,
            std::format("Cannot make '{}': {}", recording.directory.generic_string(), error.message()));
    }
    const std::string format = m_recordFormat->Get();
    if (format != "jpg" && format != "jpeg" && format != "png") {
        DAI_LOG_WARNING(kModule, "record.format '{}' is not jpg or png: jpg it is", format);
    }
    recording.extension = format == "png" ? ".png" : ".jpg";
    recording.quality = static_cast<int>(std::clamp<std::int64_t>(m_recordQuality->Get(), 1, 100));
    recording.fps = static_cast<double>(std::clamp<std::int64_t>(m_recordFps->Get(), 1, 240));
    recording.normalize = m_recordNormalize->Get();
    const audio::AudioConfig sound;
    recording.sampleRate = sound.sampleRate;
    recording.channels = sound.channels;
    if (!m_soundForRecording) {
        DAI_LOG_WARNING(kModule, "Recording without sound: record.directory was not set at the start");
    }
    m_renderer->SetFixedFrameTime(static_cast<float>(1.0 / recording.fps));
    DAI_LOG_INFO(kModule, "Recording into '{}' at {} frames per second", recording.directory.generic_string(),
                 recording.fps);
    m_recording = std::move(recording);
    return {};
}

void Application::StopRecording() {
    if (m_recording.has_value() && !m_recording->stopping) {
        m_recording->stopping = true;
        DAI_LOG_INFO(kModule, "Recording stopped after {} frames; writing the last ones", m_recording->framesAsked);
    }
}

void Application::RecordFrame() {
    if (!m_recording.has_value() || m_recording->stopping || !m_renderer.has_value()) {
        return;
    }
    ActiveRecording& recording = *m_recording;
    m_renderer->RequestCapture(true);
    ++recording.framesAsked;
    // The sound of the time this frame stands for, from where the last one ended, so that rounding never drifts.
    const auto until = static_cast<std::uint64_t>(
        std::llround(static_cast<double>(recording.framesAsked) * recording.sampleRate / recording.fps));
    const std::size_t count = static_cast<std::size_t>(until - recording.soundFrames) * recording.channels;
    const std::size_t start = recording.sound.size();
    recording.sound.resize(start + count, 0.0f);
    if (m_audio.has_value() && m_soundForRecording) {
        m_audio->Read(std::span(recording.sound).subspan(start, count));
    }
    recording.soundFrames = until;
}

void Application::WriteRecording() {
    ActiveRecording& recording = *m_recording;
    while (std::optional<renderer::CapturedFrame> frame = m_renderer->TakeCapture()) {
        const std::filesystem::path path =
            recording.directory / std::format("frame_{:06}{}", recording.framesTaken++, recording.extension);
        auto shared = std::make_shared<renderer::CapturedFrame>(std::move(*frame));
        ++recording.writing;
        Workers().Submit(
            [shared, path, png = recording.extension == ".png", quality = recording.quality]() -> core::Result<void> {
                DAI_TRY_ASSIGN(const std::vector<std::byte> encoded,
                               png ? resources::EncodePng(shared->width, shared->height, shared->display)
                                   : resources::EncodeJpeg(shared->width, shared->height, shared->display, quality));
                return resources::WriteFile(path, encoded);
            },
            [this](core::Result<void> written) {
                if (!m_recording.has_value()) {
                    return;
                }
                --m_recording->writing;
                if (!written) {
                    if (m_recording->framesFailed++ == 0) {
                        DAI_LOG_WARNING(kModule, "Recording: {}", core::Format(written.error()));
                    }
                }
            });
        if (recording.framesTaken % static_cast<std::uint64_t>(recording.fps * 10.0) == 0) {
            DAI_LOG_INFO(kModule, "Recorded {} frames ({:.0f} s)", recording.framesTaken,
                         static_cast<double>(recording.framesTaken) / recording.fps);
        }
        // The frames are drawn faster than they are encoded: wait rather than hold them all in memory.
        while (recording.writing > kMaxRecordedFramesWriting) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            m_workers->Deliver();
        }
    }
    if (recording.stopping && m_renderer->CapturesInFlight() == 0 && recording.writing == 0) {
        FinishRecording();
    }
}

void Application::FinishRecording() {
    ActiveRecording recording = std::move(*m_recording);
    m_recording.reset();
    if (m_renderer.has_value()) {
        m_renderer->SetFixedFrameTime(std::nullopt);
    }
    if (m_currentScene) {
        m_currentScene->Sounds().SetFixedStep(std::nullopt);
    }
    // As many samples as the frames written stand for.
    const auto samples = static_cast<std::size_t>(std::llround(static_cast<double>(recording.framesTaken) *
                                                               recording.sampleRate / recording.fps)) *
                         recording.channels;
    recording.sound.resize(std::min(samples, recording.sound.size()));
    // Mixed to be heard at the player's volume, the sound is far quieter than a video's: brought up as one, so
    // that what is loud stays louder than what is quiet.
    if (recording.normalize) {
        float peak = 0.0f;
        for (const float sample : recording.sound) {
            peak = std::max(peak, std::isfinite(sample) ? std::abs(sample) : 0.0f);
        }
        if (peak > 1.0e-4f) {
            constexpr float kTarget = 0.891f; // -1 dBFS.
            // Near silence is left as it is rather than raised into noise.
            constexpr float kMostGain = 16.0f; // +24 dB.
            const float gain = std::min(kTarget / peak, kMostGain);
            for (float& sample : recording.sound) {
                sample *= gain;
            }
            DAI_LOG_INFO(kModule, "Recording's sound raised or lowered by {:+.1f} dB, to a peak of {:.1f} dBFS",
                         20.0f * std::log10(gain), 20.0f * std::log10(peak * gain));
        }
    }
    const std::filesystem::path soundPath = recording.directory / "sound.wav";
    core::Result<void> written =
        resources::EncodeWav(recording.sampleRate, recording.channels, recording.sound)
            .and_then([&](const std::vector<std::byte>& wav) { return resources::WriteFile(soundPath, wav); });
    if (!written) {
        DAI_LOG_WARNING(kModule, "Recording's sound: {}", core::Format(written.error()));
    }
    DAI_LOG_INFO(kModule, "Recorded {} frames ({:.1f} s) into '{}'{}", recording.framesTaken,
                 static_cast<double>(recording.framesTaken) / recording.fps, recording.directory.generic_string(),
                 recording.framesFailed > 0 ? std::format(", {} of them not written", recording.framesFailed) : "");
}

void Application::WriteCaptures() {
    if (m_recording.has_value() && m_renderer.has_value()) {
        WriteRecording();
        return;
    }
    if (!m_capture.has_value() || !m_renderer.has_value()) {
        return;
    }
    std::optional<renderer::CapturedFrame> frame = m_renderer->TakeCapture();
    if (!frame.has_value()) {
        return;
    }
    const PendingCapture capture = *std::exchange(m_capture, std::nullopt);
    ++m_capturesWriting;
    auto shared = std::make_shared<renderer::CapturedFrame>(std::move(*frame));
    Workers().Submit([capture, shared] { return WriteCapture(capture.base, capture.exr, *shared); },
                     [this](core::Result<std::filesystem::path> written) {
                         --m_capturesWriting;
                         if (written) {
                             DAI_LOG_INFO(kModule, "Captured '{}'", written->string());
                             m_savedCaptures.push_back(*written);
                         } else {
                             DAI_LOG_WARNING(kModule, "Capture: {}", core::Format(written.error()));
                         }
                     });
}

float Application::MouseSensitivity() const {
    return m_mouseSensitivity ? static_cast<float>(m_mouseSensitivity->Get()) : 0.0025f;
}

core::Result<void> Application::CreateMainWindow() {
    platform::WindowConfig config = m_config.window;
    const core::Result<std::uint32_t> width = WindowDimension(*m_windowWidth);
    if (!width) {
        return tl::unexpected(width.error());
    }
    const core::Result<std::uint32_t> height = WindowDimension(*m_windowHeight);
    if (!height) {
        return tl::unexpected(height.error());
    }
    config.width = *width;
    config.height = *height;
    config.fullscreen = m_fullscreen->Get();
    config.vulkan = m_config.rendering;

    DAI_TRY_ASSIGN(platform::Window window, platform::Window::Create(*m_platform, config));
    m_window.emplace(std::move(window));
    return {};
}

float Application::MixGain() const {
    const double decibels = m_mixGain.has_value() ? std::clamp(m_mixGain->Get(), -40.0, 24.0) : kMixGainDecibels;
    return static_cast<float>(std::pow(10.0, decibels / 20.0));
}

void Application::CreateAudio() {
    if (!m_config.audio) {
        return;
    }
    // A recording reads the sound itself, at the pace of its frames (ADR-0123).
    const bool recordable = RecordingAvailable();
    if (recordable) {
        DAI_LOG_INFO(kModule, "record.directory is set: the sound goes to recordings, not to a device");
    }
    core::Result<audio::AudioEngine> created = audio::AudioEngine::Create({
        .useDevice = !recordable,
        .volume = static_cast<float>(m_volume->Get()),
        .effectsVolume = static_cast<float>(m_effectsVolume->Get()),
        .musicVolume = static_cast<float>(m_musicVolume->Get()),
        .gain = MixGain(),
    });
    if (created) {
        m_audio.emplace(std::move(*created));
        m_soundForRecording = recordable;
    } else {
        DAI_LOG_WARNING(kModule, "Running without sound: {}", core::Format(created.error()));
    }
}

core::Result<void> Application::CreateRenderer() {
    if (!m_config.rendering) {
        return {};
    }
    const QualitySettings quality = EffectiveQualitySettings();
    DAI_TRY_ASSIGN(
        renderer::Renderer created,
        renderer::Renderer::Create(
            *m_window,
            {.validation = m_validation->Get(),
             .synchronizationValidation = m_syncValidation->Get(),
             .vsync = m_vsync->Get(),
             .exposureCompensation = static_cast<float>(m_exposure->Get()),
             .image = Image(),
             .resolution = Resolution(),
             .anisotropy = static_cast<float>(std::clamp<std::int64_t>(m_anisotropy->Get(), 1, 16)),
             .asyncCompute = m_asyncCompute->Get(),
             .pipelineStatistics = m_pipelineStatistics->Get(),
             .pipelineCacheFile = PipelineCachePath(),
             .normalStrength = static_cast<float>(m_normalStrength->Get()),
             .indirectLight = quality.indirectLight,
             .denoiser = m_denoiser->Get(),
             .lightGrid = m_lightGrid->Get(),
             .reflections = quality.reflections,
             .reflectionRoughness = ReflectionRoughness(quality.reflectionRoughness),
             .volumetricFog = quality.volumetricFog,
             .tracedParticles = quality.tracedParticles,
             .fogSlices = FogSlices(quality.fogSlices),
             .fogTile = FogTile(quality.fogTile),
             .restirSpatial = quality.restirSpatial,
             .restirUnbiased = m_restirUnbiased->Get(),
             .restirCandidates = static_cast<std::uint32_t>(std::clamp<std::int64_t>(quality.restirCandidates, 1, 32)),
             .indirect = IndirectLight(),
             .fieldOfView = FieldOfViewRadians(*m_fieldOfView),
             .viewDistance = ViewDistanceMeters(*m_viewDistance),
             .antialiasing = AntialiasingMode(*m_antialiasing),
             .debugView = DebugViewMode(*m_debugView),
             .pathBounces = static_cast<std::uint32_t>(std::clamp<std::int64_t>(m_pathBounces->Get(), 1, 64)),
             .pathSamples = static_cast<std::uint32_t>(std::clamp<std::int64_t>(m_pathSamples->Get(), 1, 1 << 20))}));
    m_renderer.emplace(std::move(created));
    return {};
}

renderer::ImageConfig Application::Image() const {
    return {.autoExposure = m_autoExposure->Get(),
            .bloom = static_cast<float>(std::clamp(m_bloom->Get(), 0.0, 1.0)),
            .toneMapper = ToneMapperNamed(*m_toneMapper),
            .hdr = m_hdr->Get(),
            .hdrPaperWhite = static_cast<float>(std::max(m_hdrPaperWhite->Get(), 0.0)),
            .hdrPeak = static_cast<float>(std::max(m_hdrPeak->Get(), 0.0)),
            .sharpness = static_cast<float>(std::clamp(m_sharpness->Get(), 0.0, 1.0)),
            .filmGrain = static_cast<float>(std::clamp(m_filmGrain->Get(), 0.0, 1.0)),
            .vignette = static_cast<float>(std::clamp(m_vignette->Get(), 0.0, 1.0)),
            .chromaticAberration = static_cast<float>(std::clamp(m_chromaticAberration->Get(), 0.0, 1.0)),
            .lensDirt = static_cast<float>(std::clamp(m_lensDirt->Get(), 0.0, 1.0)),
            .motionBlur = static_cast<float>(std::clamp(m_motionBlur->Get(), 0.0, 1.0)),
            .colorVision = ColorVisionNamed(m_colorVision->Get()),
            .colorGrading = m_colorGrading->Get()};
}

renderer::ResolutionConfig Application::Resolution() const {
    const auto scale = [](double value) { return static_cast<float>(std::clamp(value, 0.5, 1.0)); };
    const QualitySettings quality = EffectiveQualitySettings();
    // The first launch measures High at its full scale, which dynamic resolution would hide.
    const bool probing = ChoosingQuality();
    return {.scale = scale(probing ? SettingsOf(Quality::High).renderScale : quality.renderScale),
            .dynamic = !probing && m_dynamicResolution->Get(),
            .minScale = scale(quality.minRenderScale),
            .targetFps = static_cast<float>(std::clamp<std::int64_t>(m_targetFps->Get(), 30, 240)),
            .upscaler = UpscalerNamed(*m_upscaler)};
}

renderer::IndirectLightConfig Application::IndirectLight() const {
    const auto count = [](const core::CVar<std::int64_t>& value, std::int64_t low, std::int64_t high) {
        return static_cast<std::uint32_t>(std::clamp(value.Get(), low, high));
    };
    const QualitySettings quality = EffectiveQualitySettings();
    return {.bounces = static_cast<std::uint32_t>(std::clamp<std::int64_t>(quality.giBounces, 0, 3)),
            .lightCandidates = count(*m_giLightCandidates, 1, 8),
            .clamp = static_cast<float>(std::max(m_giClamp->Get(), 0.0)),
            .rays = static_cast<std::uint32_t>(std::clamp<std::int64_t>(quality.giRays, 1, 16)),
            .newRays = static_cast<std::uint32_t>(std::clamp<std::int64_t>(quality.giNewRays, 1, 16)),
            .pixelsPerRay = static_cast<std::uint32_t>(std::clamp<std::int64_t>(quality.giPixelsPerRay, 1, 4)),
            .reflectionPixelsPerRay =
                static_cast<std::uint32_t>(std::clamp<std::int64_t>(quality.reflectionPixelsPerRay, 1, 2))};
}

Quality Application::CurrentQuality() const {
    return QualityNamed(m_quality->Get()).value_or(Quality::High);
}

bool Application::ChoosingQuality() const {
    return m_renderer.has_value() && !QualityNamed(m_quality->Get()).has_value();
}

bool Application::QualityIsCustom() const {
    return std::ranges::any_of(kPresetSettings, [this](std::string_view name) {
        const core::CVarEntry* entry = m_cvars.Find(name);
        return entry != nullptr && entry->set;
    });
}

core::Result<void> Application::ChooseQuality(Quality quality) {
    DAI_TRY(ChangeSetting("renderer.quality", NameOf(quality)));
    for (const std::string_view name : kPresetSettings) {
        ResetSetting(name);
    }
    return {};
}

void Application::ResetSetting(std::string_view name) {
    m_cvars.Reset(name);
    if (const auto found = m_userSettings.find(name); found != m_userSettings.end()) {
        m_userSettings.erase(found);
    }
}

QualitySettings Application::EffectiveQualitySettings() const {
    const QualitySettings preset = SettingsOf(CurrentQuality());
    return {.renderScale = Preset(*m_renderScale, preset.renderScale),
            .minRenderScale = Preset(*m_minRenderScale, preset.minRenderScale),
            .indirectLight = Preset(*m_indirectLight, preset.indirectLight),
            .giBounces = Preset(*m_giBounces, preset.giBounces),
            .giRays = Preset(*m_giRays, preset.giRays),
            .giNewRays = Preset(*m_giNewRays, preset.giNewRays),
            .giPixelsPerRay = Preset(*m_giPixelsPerRay, preset.giPixelsPerRay),
            .reflections = Preset(*m_reflections, preset.reflections),
            .reflectionRoughness = Preset(*m_reflectionRoughness, preset.reflectionRoughness),
            .reflectionPixelsPerRay = Preset(*m_reflectionPixelsPerRay, preset.reflectionPixelsPerRay),
            .restirSpatial = Preset(*m_restirSpatial, preset.restirSpatial),
            .restirCandidates = Preset(*m_restirCandidates, preset.restirCandidates),
            .volumetricFog = Preset(*m_volumetricFog, preset.volumetricFog),
            .fogSlices = Preset(*m_fogSlices, preset.fogSlices),
            .fogTile = Preset(*m_fogTile, preset.fogTile),
            .particleDensity = Preset(*m_particleDensity, preset.particleDensity),
            .tracedParticles = Preset(*m_tracedParticles, preset.tracedParticles)};
}

std::filesystem::path Application::PipelineCachePath() const {
    if (m_config.pipelineCacheFile.empty()) {
        return {};
    }
    const std::filesystem::path& file = m_config.pipelineCacheFile;
    return file.is_relative() ? platform::ExecutableDirectory() / file : file;
}

bool Application::LoggingFrames() const {
    return m_logFrames.has_value() && !m_logFrames->Get().empty();
}

void Application::LogFrame() {
    // The first frames of a level make its pipelines and fill its histories: they say nothing of the play.
    constexpr std::uint32_t kWarmupFrames = 60;
    if (!LoggingFrames() || m_recording.has_value() || m_sceneFrames <= kWarmupFrames || m_currentScene->IsPaused()) {
        return;
    }
    FrameSample sample;
    m_frameLogSeconds += m_frameSamples.empty() ? 0.0 : m_frameMilliseconds / 1000.0;
    sample.seconds = m_frameLogSeconds;
    for (const renderer::PassTime& group : m_renderer->GpuTimes()) {
        // Passes on the compute queue run beside the others (ADR-0095).
        sample.gpuMilliseconds += group.beside ? 0.0 : group.milliseconds;
        sample.parts.push_back(
            {m_partNames.Of(group.beside ? "gpu beside" : "gpu", group.name), static_cast<float>(group.milliseconds)});
    }
    sample.renderScale = m_renderer->Stats().renderScale;
    sample.eye = glm::vec3(glm::inverse(m_scene.camera->view)[3]);
    // Kept by the loop, which knows what the frame's parts took.
    m_frameSample = sample;
}

void Application::TakeTimes() {
    if (!m_zones.IsRecording()) {
        if (LoggingFrames()) {
            m_zones.Start();
        }
        return;
    }
    const core::ZoneTimes times = m_zones.Take();
    if (std::exchange(m_frameOpen, false)) {
        FrameSample& frame = m_frameSamples.back();
        frame.frameMilliseconds = m_frameMilliseconds;
        for (const auto& [name, milliseconds] : times) {
            frame.parts.push_back({m_partNames.Of("cpu", name), static_cast<float>(milliseconds)});
        }
    }
    if (m_loading.has_value()) {
        core::AddTimes(m_loading->times, times);
        if (m_loading->built && !m_scenePending && m_sceneFrames > 0) {
            FinishLoading();
        }
    }
    if (!m_loading.has_value() && !LoggingFrames()) {
        m_zones.Stop();
    }
}

void Application::BeginLoading() {
    m_loading = Loading{.began = std::chrono::steady_clock::now()};
    m_workers->RecordZones(true);
    (void)m_workers->TakeZones();
    m_zones.Start();
    (void)m_zones.Take();
}

void Application::LoadingDone() {
    if (m_loading.has_value()) {
        m_loading->built = true;
    }
}

void Application::FinishLoading() {
    const Loading loading = *std::exchange(m_loading, std::nullopt);
    m_workers->RecordZones(false);
    const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - loading.began).count();
    DAI_LOG_INFO(kModule, "Level loaded in {:.1f} s, its first frame drawn. {}\n{}", seconds,
                 DescribeTimes("The main thread", loading.times, seconds * 1000.0),
                 DescribeTimes(std::format("{} workers", m_workers->ThreadCount()), m_workers->TakeZones(),
                               seconds * 1000.0 * static_cast<double>(m_workers->ThreadCount())));
}

void Application::FinishFrameLog() {
    // The last frame has no next one to say how long it was.
    if (std::exchange(m_frameOpen, false)) {
        m_frameSamples.pop_back();
    }
    if (m_frameSamples.empty() || !LoggingFrames()) {
        return;
    }
    const double budget = 1000.0 / static_cast<double>(std::clamp<std::int64_t>(m_targetFps->Get(), 30, 240));
    DAI_LOG_INFO(kModule, "Frames: {}", Describe(Summarize(m_frameSamples, budget), budget));
    const std::filesystem::path file = m_logFrames->Get();
    if (const core::Result<void> written = WriteFrameLog(file, m_frameSamples, m_partNames); !written) {
        DAI_LOG_WARNING(kModule, "{}", core::Format(written.error()));
    } else {
        DAI_LOG_INFO(kModule, "Frame log written to '{}'", file.generic_string());
    }
    m_frameSamples.clear();
}

void Application::LogGpuTimes() {
    // Averages each pass over a hundred frames from the frame asked for, then logs them, slowest first.
    const std::int64_t from = m_logGpuTimes.has_value() ? m_logGpuTimes->Get() : 0;
    if (from <= 0 || m_sceneFrames < static_cast<std::uint64_t>(from) || m_gpuTimesLogged) {
        return;
    }
    constexpr std::uint32_t kFrames = 100;
    static constexpr const char* kBeside = " (compute queue)";
    // Passes on the compute queue run beside the others (ADR-0095): they are shown apart, out of the sum.
    const auto named = [](std::string_view name, bool beside) {
        return beside ? std::string(name) + kBeside : std::string(name);
    };
    for (const renderer::PassTime& group : m_renderer->GpuTimes()) {
        m_gpuTimes[named(group.name, group.beside)] += group.milliseconds / kFrames;
    }
    for (const renderer::PassTime& pass : m_renderer->GpuPassTimes()) {
        m_gpuPassTimes[named(pass.group, pass.beside)][std::string(pass.name)] += pass.milliseconds / kFrames;
    }
    m_soundMilliseconds += m_currentScene->Sounds().LastSimulationMilliseconds() / kFrames;
    if (++m_gpuTimeFrames < kFrames) {
        return;
    }
    const auto slowestFirst = [](const std::map<std::string, double>& times) {
        std::vector<std::pair<std::string, double>> sorted(times.begin(), times.end());
        std::ranges::sort(sorted, std::greater{}, &std::pair<std::string, double>::second);
        return sorted;
    };
    double total = 0.0;
    for (const auto& [name, milliseconds] : slowestFirst(m_gpuTimes)) {
        if (!name.ends_with(kBeside)) {
            total += milliseconds;
        }
        DAI_LOG_INFO(kModule, "GPU {:7.3f} ms  {}", milliseconds, name);
        // A group of several passes lists them under it, so a step can say which pass it changed.
        const std::map<std::string, double>& passes = m_gpuPassTimes[name];
        if (passes.size() > 1 || (passes.size() == 1 && passes.begin()->first != name)) {
            for (const auto& [pass, passMilliseconds] : slowestFirst(passes)) {
                DAI_LOG_INFO(kModule, "GPU {:7.3f} ms      {}", passMilliseconds, pass);
            }
        }
    }
    DAI_LOG_INFO(kModule, "GPU {:7.3f} ms  in all, over {} frames", total, kFrames);
    // ADR-0133: with renderer.count_rays, the last counts read back, which change little from frame to frame.
    if (const renderer::FrameStats stats = m_renderer->Stats(); stats.raysCounted) {
        const auto counts = [](const char* pass, const renderer::CacheCounts& counted) {
            DAI_LOG_INFO(kModule, "Radiance cache, {}: {} lookups, {} anchor rays", pass, counted.lookups,
                         counted.anchorRays);
        };
        counts("cache update", stats.cacheUpdate);
        counts("indirect light", stats.indirectLight);
        counts("reflections", stats.reflections);
    }
    DAI_LOG_INFO(kModule, "CPU {:7.3f} ms  sound simulation, {} voices; {:.3f} ms a round of its worker",
                 m_soundMilliseconds, m_currentScene->Sounds().VoiceCount(),
                 m_currentScene->Sounds().WorkerMilliseconds());
    logging::Flush();
    m_gpuTimesLogged = true;
}

void Application::AfterSceneFrame() {
    // Only frames that draw a level count: a loading screen measures nothing.
    if (!m_currentScene || !m_renderer.has_value() || !m_scene.camera.has_value() || m_scene.draws.empty()) {
        return;
    }
    ++m_sceneFrames;
    LogGpuTimes();
    LogFrame();
    rhi::Device& device = m_renderer->Device();
    if (!device.PipelineCreationLocked()) {
        // Every pipeline is made by now: one made later stalls a frame (ADR-0052).
        device.LockPipelineCreation(true);
        DAI_LOG_INFO(kModule, "Pipelines created in {:.0f} ms, {}", device.PipelineCreationSeconds() * 1000.0,
                     device.Info().pipelineCacheLoaded ? "from the cache" : "without a cache");
    }
    if (!ChoosingQuality()) {
        return;
    }
    // Only frames of the game being played count: a paused scene behind a menu renders much less, and once
    // chose Ultra for a GPU that High already kept busy (ADR-0087). After a pause, frames warm up again.
    if (m_currentScene == nullptr || m_currentScene->IsPaused()) {
        m_playingFrames = 0;
        m_probeMilliseconds = 0.0;
        m_probeFrames = 0;
        return;
    }
    if (++m_playingFrames <= kProbeWarmupFrames) {
        return;
    }
    double milliseconds = 0.0;
    for (const renderer::PassTime& pass : m_renderer->GpuTimes()) {
        milliseconds += pass.milliseconds;
    }
    if (milliseconds <= 0.0) {
        return;
    }
    m_probeMilliseconds += milliseconds;
    if (++m_probeFrames < kProbeFrames) {
        return;
    }
    const double high = m_probeMilliseconds / static_cast<double>(m_probeFrames);
    const double fps = static_cast<double>(std::clamp<std::int64_t>(m_targetFps->Get(), 30, 240));
    const Quality chosen = app::ChooseQuality(high, fps);
    DAI_LOG_INFO(kModule, "Quality preset {}: a frame at High took {:.2f} ms on the GPU, for {:.0f} fps",
                 NameOf(chosen), high, fps);
    if (core::Result<void> changed = ChooseQuality(chosen).and_then([this] { return SaveSettings(); }); !changed) {
        DAI_LOG_WARNING(kModule, "The quality preset was not saved: {}", core::Format(changed.error()));
    }
}

core::Result<void> Application::CreateDebugOverlay() {
#if DAI_DEV_TOOLS
    if (m_renderer.has_value()) {
        DAI_TRY_ASSIGN(debugui::DebugUi created,
                       debugui::DebugUi::Create(m_renderer->Device(), m_renderer->ColorFormat()));
        m_debugUi.emplace(std::move(created));
        m_devTools.emplace(*this);
    }
#endif
    return {};
}

void Application::SetUnwatched(double frameSeconds, std::uint32_t drawnEvery) {
    m_unwatchedSeconds = std::max(frameSeconds, 0.0);
    m_drawnEvery = m_unwatchedSeconds > 0.0 ? std::max(drawnEvery, 1U) : 1U;
    m_undrawn = 0;
    if (m_unwatchedSeconds <= 0.0 && m_currentScene) {
        m_currentScene->Sounds().SetFixedStep(std::nullopt);
    }
}

void Application::FillView() {
    m_scene.camera.reset();
    m_scene.draws.clear();
    m_scene.atmosphere = {};
    m_scene.lights.clear();
    m_scene.particleSpawns.clear();
    m_scene.ribbons.clear();
    m_scene.timeStep = 0.0f;
    if (m_currentScene) {
        const QualitySettings emission = EffectiveQualitySettings();
        m_currentScene->SetEmission(static_cast<float>(std::clamp(emission.particleDensity, 0.0, 1.0)),
                                    FieldOfViewRadians(*m_fieldOfView));
        // Where the particles of the last frames landed, some leave a mark (ADR-0185).
        if (m_renderer.has_value()) {
            m_currentScene->LeaveMarks(m_renderer->ParticleHits());
        }
        m_currentScene->Extract(m_scene);
    }
}

void Application::SkipFrame() {
    FillView();
#if DAI_DEV_TOOLS
    m_debugUi->EndFrame();
#endif
}

void Application::RenderFrame(IApplicationHandler& handler) {
    FillView();
    handler.OnRender(*this, m_scene);

    renderer::OverlayRecorder overlay;
    core::Result<void> overlayResult;
#if DAI_DEV_TOOLS
    m_debugUi->EndFrame();
    overlay = [this, &overlayResult](rhi::CommandList& commands, rhi::Extent extent) {
        overlayResult = m_debugUi->Draw(commands, extent);
    };
#endif

    m_window->SetFullscreen(m_fullscreen->Get());
    m_renderer->SetVsync(m_vsync->Get());
    m_renderer->SetExposureCompensation(static_cast<float>(m_exposure->Get()));
    m_renderer->SetImage(Image());
    m_renderer->SetResolution(Resolution());
    m_renderer->SetNormalStrength(static_cast<float>(m_normalStrength->Get()));
    const QualitySettings quality = EffectiveQualitySettings();
    m_renderer->SetIndirectLight(quality.indirectLight);
    m_renderer->SetDenoiser(m_denoiser->Get());
    m_renderer->SetCountRays(m_countRays->Get());
    m_renderer->SetTimePasses(m_passTimes->Get());
    m_renderer->SetLightGrid(m_lightGrid->Get());
    m_renderer->SetReflections(quality.reflections);
    m_renderer->SetReflectionRoughness(ReflectionRoughness(quality.reflectionRoughness));
    m_renderer->SetVolumetricFog(quality.volumetricFog, FogSlices(quality.fogSlices), FogTile(quality.fogTile));
    m_renderer->SetRestir(quality.restirSpatial, m_restirUnbiased->Get(),
                          static_cast<std::uint32_t>(std::clamp<std::int64_t>(quality.restirCandidates, 1, 32)));
    m_renderer->SetTracedParticles(quality.tracedParticles);
    m_renderer->SetIndirectLightConfig(IndirectLight());
    m_renderer->SetFieldOfView(FieldOfViewRadians(*m_fieldOfView));
    m_renderer->SetViewDistance(ViewDistanceMeters(*m_viewDistance));
    m_renderer->SetAntialiasing(AntialiasingMode(*m_antialiasing));
    m_renderer->SetDebugView(DebugViewMode(*m_debugView));
    m_renderer->SetPathTracer(static_cast<std::uint32_t>(std::clamp<std::int64_t>(m_pathBounces->Get(), 1, 64)),
                              static_cast<std::uint32_t>(std::clamp<std::int64_t>(m_pathSamples->Get(), 1, 1 << 20)));
    core::Result<void> rendered = m_renderer->Render(m_scene, &m_canvas, overlay);
    if (rendered && !overlayResult) {
        rendered = std::move(overlayResult);
    }
    if (!rendered) {
        DAI_LOG_ERROR(kModule, "Rendering failed: {}", core::Format(rendered.error()));
        m_failure = std::move(rendered.error());
        RequestQuit();
        return;
    }
    AfterSceneFrame();
}

void Application::ReportConfigurationProblems() {
    // Every module has registered its cvars by now, so the remaining problems are mistakes in the
    // config file or on the command line.
    for (const core::Error& error : m_cvars.TakeErrors()) {
        DAI_LOG_WARNING(kModule, "Ignored setting: {}", error.message);
    }
    for (const std::string& name : m_cvars.UnregisteredNames()) {
        // A setting the game no longer has leaves the player's file at its next save, instead of coming back
        // at every start.
        const bool forgotten = m_userSettings.erase(name) > 0;
        DAI_LOG_WARNING(kModule, "Unknown setting '{}' was ignored{}", name,
                        forgotten ? ", and leaves the player's settings when they are next saved" : "");
    }
}

void Application::MainLoop(IApplicationHandler& handler) {
    core::FrameTimer timer(m_config.frameTimer);
    std::vector<platform::Event> events;
    auto previous = std::chrono::steady_clock::now();
    // What the last frame lasted: an input script's clock runs at the game's pace.
    double played = 0.0;
    if (m_inputScriptFile.has_value() && !m_inputScriptFile->Get().empty()) {
        const std::string& file = m_inputScriptFile->Get();
        std::ifstream stream(file, std::ios::binary);
        const std::string text{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
        if (!stream.is_open()) {
            DAI_LOG_ERROR(kModule, "input.script: '{}' cannot be read", file);
        } else if (core::Result<InputScript> script = InputScript::Parse(text)) {
            DAI_LOG_INFO(kModule, "input.script: playing '{}', {:.1f} s", file, script->Length());
            m_inputScript = std::move(*script);
        } else {
            DAI_LOG_ERROR(kModule, "input.script: {}", core::Format(script.error()));
        }
    }

    m_looping = true;
    while (!m_quitRequested) {
        ApplyPendingScene();
        StartPendingRun(timer);
        // The run's own frame, when one is played again, or what this one is recorded from.
        const RunFrame* replayed = m_runPlaying ? &m_runToPlay->frames[m_runFrame] : nullptr;
        {
            DAI_PROFILE_SCOPE("Events");
            m_input.BeginFrame();
            events.clear();
            if (m_window->IsMinimized()) {
                m_platform->WaitEvents(kMinimizedWait, events);
            } else {
                m_platform->PollEvents(events);
            }
            // A script's input (ADR-0177), after the window's own: while its scene plays, not in its cinematics,
            // which take no input, and not in its pauses unless the script is one for a screen that pauses the game.
            const bool inPauses = m_inputScriptInPauses.has_value() && m_inputScriptInPauses->Get();
            if (m_inputScript.has_value() && !m_runToPlay.has_value() && !m_inputScriptHeld && m_currentScene &&
                (inPauses || !m_currentScene->IsPaused()) && !m_currentScene->InCinematic()) {
                m_inputScript->Advance(played, m_window->Id(), events);
                if (m_inputScript->Done() && !std::exchange(m_inputScriptEnded, true)) {
                    DAI_LOG_INFO(kModule, "input.script: played to its end");
                    if (m_inputScriptQuits.has_value() && m_inputScriptQuits->Get()) {
                        RequestQuit();
                    }
                }
            }
            if (m_inputSource && !m_runToPlay.has_value()) {
                m_inputSource(played, m_window->Id(), events);
            }
            if (replayed != nullptr) {
                for (const platform::Event& event : replayed->events) {
                    m_input.Process(event);
                }
            }
            const auto process = [&](const platform::Event& event) {
                if (replayed != nullptr) {
                    return;
                }
                m_input.Process(event);
                if (m_runWriter.has_value() && RunKeeps(event)) {
                    m_runKept.push_back(event);
                }
            };
            for (const platform::Event& event : events) {
#if DAI_DEV_TOOLS
                if (const auto* key = std::get_if<platform::KeyPressed>(&event);
                    key != nullptr && key->key == platform::Key::Grave && !key->repeat && m_devTools.has_value()) {
                    SetToolsOpen(!m_devTools->IsOpen());
                    continue;
                }
                // The tools take the keyboard and the mouse while they are open.
                const bool forTools = m_devTools.has_value() && m_devTools->IsOpen() &&
                                      (std::holds_alternative<platform::KeyPressed>(event) ||
                                       std::holds_alternative<platform::KeyReleased>(event) ||
                                       std::holds_alternative<platform::TextEntered>(event) ||
                                       std::holds_alternative<platform::MouseMoved>(event) ||
                                       std::holds_alternative<platform::MouseButtonPressed>(event) ||
                                       std::holds_alternative<platform::MouseButtonReleased>(event) ||
                                       std::holds_alternative<platform::MouseWheelScrolled>(event));
                if (!forTools) {
                    process(event);
                }
#else
                process(event);
#endif
                HandleEvent(handler, event);
                if (const auto* key = std::get_if<platform::KeyPressed>(&event);
                    key != nullptr && key->key == platform::Key::F12 && !key->repeat) {
                    CaptureFrame(NewCapturePath(), false);
                }
#if DAI_DEV_TOOLS
                if (m_debugUi.has_value()) {
                    m_debugUi->ProcessEvent(event);
                }
#endif
                handler.OnEvent(*this, event);
            }
        }
        if (m_quitRequested) {
            break;
        }

        m_workers->Deliver();
        if (m_audio.has_value() && m_recording.has_value()) {
            // A recording is mixed as the game is made to sound, not at the player's volumes (ADR-0123).
            m_audio->SetVolumes(1.0f, 1.0f, 1.0f);
        } else if (m_audio.has_value()) {
            m_audio->SetVolumes(static_cast<float>(m_volume->Get()), static_cast<float>(m_effectsVolume->Get()),
                                static_cast<float>(m_musicVolume->Get()));
        }
        // The gain is the game's, in a recording too (ADR-0190).
        if (m_audio.has_value()) {
            m_audio->SetGain(MixGain());
            m_audio->SetLogging(m_audioLog->Get());
        }

        const auto now = std::chrono::steady_clock::now();
        // A recording's frames each stand for the same time, however long they take (ADR-0123).
        const core::Seconds elapsed = replayed != nullptr        ? core::Seconds(replayed->delta)
                                      : m_recording.has_value()  ? core::Seconds(1.0 / m_recording->fps)
                                      : m_unwatchedSeconds > 0.0 ? core::Seconds(m_unwatchedSeconds)
                                                                 : std::max(core::Seconds(now - previous), {});
        const core::FrameTime time = timer.Advance(elapsed);
        if (m_runWriter.has_value()) {
            m_runWriter->Frame(m_runKept, elapsed.count());
            m_runKept.clear();
        }
        previous = now;
        played = time.delta.count();
        m_frameMilliseconds = time.unclampedDelta.count() * 1000.0;
        TakeTimes();
        if (m_recording.has_value() && m_currentScene) {
            m_currentScene->Sounds().SetFixedStep(static_cast<float>(1.0 / m_recording->fps));
        } else if (m_unwatchedSeconds > 0.0 && m_currentScene) {
            m_currentScene->Sounds().SetFixedStep(static_cast<float>(m_unwatchedSeconds));
        }

        // What the frame's parts take, for the frame log (ADR-0168).
        const auto millisecondsSince = [](std::chrono::steady_clock::time_point from) {
            return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - from).count();
        };
        const auto fixedStart = std::chrono::steady_clock::now();
        {
            DAI_PROFILE_SCOPE("FixedUpdate");
            for (std::uint32_t step = 0; step < time.fixedSteps; ++step) {
                handler.OnFixedUpdate(*this, timer.Config().fixedStep);
                if (m_currentScene) {
                    m_currentScene->RunFixedStep(timer.Config().fixedStep);
                }
            }
        }
        const double fixedMilliseconds = millisecondsSince(fixedStart);
        if (m_renderer.has_value()) {
            const platform::Extent pixels = m_window->PixelSize();
            m_canvas.Begin({pixels.width, pixels.height});
        }
#if DAI_DEV_TOOLS
        if (m_debugUi.has_value()) {
            m_debugUi->BeginFrame(time.unclampedDelta, m_window->Size(), m_window->PixelSize());
        }
#endif
        const auto updateStart = std::chrono::steady_clock::now();
        {
            DAI_PROFILE_SCOPE("Update");
            handler.OnUpdate(*this, time);
            if (m_currentScene) {
                m_currentScene->SetWorkers(&*m_workers);
                m_currentScene->RunFrame(time.delta, static_cast<float>(time.alpha));
            }
        }
        const double updateMilliseconds = millisecondsSince(updateStart);
        LookAtState(handler, time.fixedSteps);
        if (const std::optional<input::RumbleLevel> rumble = m_rumble.Update(static_cast<float>(time.delta.count()));
            rumble.has_value() && m_platform.has_value()) {
            const float strength =
                m_rumbleStrength ? std::clamp(static_cast<float>(m_rumbleStrength->Get()), 0.0f, 1.0f) : 1.0f;
            m_platform->RumbleGamepads(
                rumble->low * strength, rumble->high * strength,
                std::chrono::milliseconds(static_cast<int>(input::RumbleMixer::kSentSeconds * 1000.0f)));
        }
#if DAI_DEV_TOOLS
        if (m_devTools.has_value()) {
            DAI_PROFILE_SCOPE("DevTools");
            m_devTools->Draw(time);
        }
#endif
        ++m_undrawn;
        if (m_renderer.has_value() && !m_recording.has_value() && m_undrawn < m_drawnEvery) {
            SkipFrame();
        } else if (m_renderer.has_value()) {
            m_undrawn = 0;
            DAI_PROFILE_SCOPE("Render");
            const auto renderStart = std::chrono::steady_clock::now();
            RecordFrame();
            RenderFrame(handler);
            WriteCaptures();
            if (m_frameSample.has_value()) {
                m_frameSample->fixedSteps = time.fixedSteps;
                m_frameSample->fixedMilliseconds = fixedMilliseconds;
                m_frameSample->updateMilliseconds = updateMilliseconds;
                m_frameSample->renderMilliseconds = millisecondsSince(renderStart);
                m_frameSamples.push_back(*std::exchange(m_frameSample, std::nullopt));
                m_frameOpen = true;
            }
        }
        DAI_PROFILE_FRAME();
    }
    EndRun();
    m_looping = false;
}

#if DAI_DEV_TOOLS
void Application::SetToolsOpen(bool open) {
    if (!m_devTools.has_value() || m_devTools->IsOpen() == open) {
        return;
    }
    m_devTools->SetOpen(open);
    if (open) {
        m_mouseCapturedBeforeTools = m_window->IsMouseCaptured();
        m_window->SetMouseCaptured(false);
        // Keys held now would never be released for the game.
        if (!m_runPlaying) {
            const platform::WindowFocusLost lost{m_window->Id()};
            m_input.Process(lost);
            if (m_runWriter.has_value()) {
                m_runKept.emplace_back(lost);
            }
        }
    } else if (m_mouseCapturedBeforeTools) {
        m_window->SetMouseCaptured(true);
    }
    m_window->SetTextInput(open);
}
#endif

namespace {

/// Settings that change nothing of what happens in the game: what draws, plays and writes it, and where its files are.
/// A run is played again with those of whoever plays it.
bool RunNeeds(std::string_view setting) {
    constexpr std::array<std::string_view, 9> kOutputs{"window.", "renderer.",    "audio.",
                                                       "record.", "run.",         "input.script",
                                                       "log.",    "input.rumble", "game.save_directory"};
    return std::ranges::none_of(kOutputs, [setting](std::string_view output) { return setting.starts_with(output); });
}

} // namespace

core::Result<void> Application::LoadRun() {
    m_runToPlay.reset();
    m_runPending.reset();
    m_runWriter.reset();
    m_runsRecorded = 0;
    m_runPlaying = false;
    m_runPlayed = false;
    const std::string& file = m_runPlay->Get();
    if (file.empty()) {
        return {};
    }
    DAI_TRY_ASSIGN(RecordedRun run, ReadRun(file));
    if (run.frames.empty()) {
        return core::MakeError(core::ErrorCode::ParseError, kModule, std::format("'{}' has no frame to play", file));
    }
    DAI_LOG_INFO(kModule, "run.play: '{}', {} frames of {} {}{}", file, run.frames.size(), run.start.game,
                 run.start.version, run.complete ? "" : ", cut short as by a crash");
    // Those set here and not there go back to their defaults, as they were there.
    std::vector<std::string> others;
    m_cvars.ForEach([&](const core::CVarEntry& entry) {
        if (entry.set && RunNeeds(entry.name) && !run.start.settings.contains(entry.name)) {
            others.push_back(entry.name);
        }
    });
    for (const std::string& name : m_cvars.UnregisteredNames()) {
        if (RunNeeds(name) && !run.start.settings.contains(name)) {
            others.push_back(name);
        }
    }
    for (const std::string& name : others) {
        m_cvars.Reset(name);
    }
    for (const auto& [name, value] : run.start.settings) {
        if (RunNeeds(name)) {
            DAI_TRY(m_cvars.Set(name, value));
        }
    }
    m_runToPlay = std::move(run);
    return {};
}

void Application::BeginRun(RunStart start) {
    EndRun();
    const bool records = m_runRecord.has_value() && !m_runRecord->Get().empty() && !m_runToPlay.has_value();
    if (records || (m_runToPlay.has_value() && !m_runPlayed)) {
        m_runPending = std::move(start);
    }
}

void Application::EndRun() {
    m_runPending.reset();
    if (m_runWriter.has_value()) {
        m_runWriter->End();
        if (!m_runWriter->Good()) {
            DAI_LOG_WARNING(kModule, "run.record: the file could not be written to its end");
        }
        m_runWriter.reset();
    }
    if (m_runPlaying) {
        FinishPlayedRun();
    }
}

void Application::StartPendingRun(core::FrameTimer& timer) {
    if (m_runPlaying && m_runFrame >= m_runToPlay->frames.size()) {
        FinishPlayedRun();
    }
    if (!m_runPending.has_value()) {
        return;
    }
    RunStart start = *std::exchange(m_runPending, std::nullopt);
    m_runFrame = 0;
    m_runSteps = 0;
    m_runLooks = 0;
    m_runDifferences = 0;
    m_runState.clear();
    m_runKept.clear();
    // Nothing held, no time left over: the same start for the one recorded and the one played.
    const std::vector<platform::GamepadId> pads = m_input.Gamepads();
    m_input = {};
    timer = core::FrameTimer(m_config.frameTimer);
    const platform::Extent window = m_window->PixelSize();
    if (m_runToPlay.has_value()) {
        const RunStart& recorded = m_runToPlay->start;
        if (recorded.game != start.game || recorded.version != start.version) {
            DAI_LOG_WARNING(kModule, "run.play: recorded in {} {}, played in {} {}: it may not be the same",
                            recorded.game, recorded.version, start.game, start.version);
        }
        if (recorded.window != window) {
            DAI_LOG_WARNING(kModule,
                            "run.play: recorded in a window of {}x{}, played in one of {}x{}: what the pointer chose "
                            "in a menu may not be the same",
                            recorded.window.width, recorded.window.height, window.width, window.height);
        }
        m_runPlaying = true;
        return;
    }
    start.window = window;
    m_cvars.ForEach([&start](const core::CVarEntry& entry) {
        if (entry.set && RunNeeds(entry.name)) {
            start.settings.insert_or_assign(entry.name, core::ToString(entry.value));
        }
    });
    std::filesystem::path file(m_runRecord->Get());
    if (++m_runsRecorded > 1) {
        file.replace_filename(std::format("{}-{}{}", file.stem().string(), m_runsRecorded, file.extension().string()));
    }
    core::Result<RunWriter> writer = RunWriter::Create(file, start);
    if (!writer) {
        DAI_LOG_WARNING(kModule, "run.record: {}", core::Format(writer.error()));
        return;
    }
    DAI_LOG_INFO(kModule, "run.record: this run goes to '{}'", file.generic_string());
    m_runWriter = std::move(*writer);
    // The pads there are, before the first frame's input.
    for (const platform::GamepadId pad : pads) {
        const platform::GamepadConnected connected{pad};
        m_input.Process(connected);
        m_runKept.emplace_back(connected);
    }
}

void Application::FinishPlayedRun() {
    m_runPlaying = false;
    m_runPlayed = true;
    // From here the input is the player's again, with nothing the run left held.
    m_input = {};
    const std::size_t frames = m_runToPlay->frames.size();
    // The frame that ends it may be the one under way.
    if (m_runFrame + 1 < frames) {
        ++m_runDifferences;
        DAI_LOG_ERROR(kModule, "run.play: ended after {} frames of {}", m_runFrame, frames);
    }
    if (m_runDifferences == 0) {
        DAI_LOG_INFO(kModule, "run.play: played to its end, {} frames, the same each of the {} times it was looked at",
                     frames, m_runLooks);
    } else {
        DAI_LOG_ERROR(kModule, "run.play: not the same run: {} of the {} looks at it differ", m_runDifferences,
                      m_runLooks);
    }
    if (m_runPlayQuits->Get()) {
        RequestQuit();
    }
}

void Application::CompareState(const RunState& recorded, const RunState& now) {
    const RunState changed = Changes(m_runState, now);
    if (changed == recorded) {
        return;
    }
    // Once two runs part, everything after differs: the first names are what tells why.
    constexpr std::uint32_t kReported = 3;
    constexpr std::size_t kNames = 12;
    if (++m_runDifferences > kReported) {
        return;
    }
    std::string text;
    std::size_t count = 0;
    const auto note = [&](std::string_view name, std::string_view was, std::string_view is) {
        if (++count <= kNames) {
            text += std::format("\n  {}: recorded {}, now {}", name, was, is);
        }
    };
    const auto valueIn = [](const RunState& state, const std::string& name) -> std::string_view {
        const auto found = state.find(name);
        return found == state.end() ? "as before" : found->second.empty() ? "gone" : std::string_view(found->second);
    };
    for (const auto& [name, value] : recorded) {
        if (valueIn(changed, name) != valueIn(recorded, name)) {
            note(name, valueIn(recorded, name), valueIn(changed, name));
        }
    }
    for (const auto& [name, value] : changed) {
        if (!recorded.contains(name)) {
            note(name, valueIn(recorded, name), valueIn(changed, name));
        }
    }
    DAI_LOG_ERROR(kModule, "run.play: at frame {}, {} values are not as recorded:{}{}", m_runFrame + 1, count, text,
                  count > kNames ? "\n  ..." : "");
}

void Application::LookAtState(IApplicationHandler& handler, std::uint32_t fixedSteps) {
    if (!m_runWriter.has_value() && !m_runPlaying) {
        return;
    }
    // After the first frame, then once in every second of the game's.
    constexpr std::uint32_t kStepsBetween = 60;
    m_runSteps += fixedSteps;
    const bool looks = m_runFrame == 0 || m_runSteps >= kStepsBetween;
    const std::optional<RunState>* recorded = m_runPlaying ? &m_runToPlay->frames[m_runFrame].state : nullptr;
    if (looks) {
        m_runSteps = m_runFrame == 0 ? m_runSteps : m_runSteps - kStepsBetween;
        RunState state;
        if (m_currentScene) {
            scene::DescribeState(*m_currentScene, state);
        }
        handler.OnDescribeState(*this, state);
        ++m_runLooks;
        if (m_runWriter.has_value()) {
            m_runWriter->State(state);
        } else if (recorded->has_value()) {
            CompareState(**recorded, state);
        }
        m_runState = std::move(state);
    }
    ++m_runFrame;
}

void Application::HandleEvent(IApplicationHandler& handler, const platform::Event& event) {
    if (std::holds_alternative<platform::QuitRequested>(event)) {
        DAI_LOG_INFO(kModule, "Quit requested by the system");
        if (handler.OnCloseRequested(*this)) {
            RequestQuit();
        }
    } else if (const auto* close = std::get_if<platform::WindowCloseRequested>(&event);
               close != nullptr && close->window == m_window->Id()) {
        DAI_LOG_INFO(kModule, "Main window closed");
        if (handler.OnCloseRequested(*this)) {
            RequestQuit();
        }
    }
}

} // namespace daidalos::app
