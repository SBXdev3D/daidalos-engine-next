// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/platform/Window.hpp>
#include <daidalos/renderer/DisplayTransform.hpp>
#include <daidalos/renderer/Material.hpp>
#include <daidalos/renderer/Primitives.hpp>
#include <daidalos/renderer/SceneView.hpp>
#include <daidalos/rhi/Device.hpp>
#include <daidalos/ui/Canvas.hpp>

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace daidalos::renderer {

/// How the edges of what is drawn are smoothed (ADR-0037).
enum class Antialiasing {
    Off,
    /// Temporal antialiasing: the camera moves by a fraction of a pixel each frame, and each frame is
    /// blended with the earlier ones, reprojected with motion vectors.
    Taa,
};

/// What the frame shows instead of the lit scene, to check the renderer.
enum class DebugView {
    Off,
    /// The frame's acceleration structure traced from the camera: each instance in its own color (ADR-0033).
    Rays,
    /// The reference path tracer (ADR-0034), which averages a path per pixel per frame while the view stays.
    Path,
    /// The motion vectors of the G-buffer, in color (ADR-0037): grey where nothing moved.
    Motion,
    /// The world normals of the G-buffer, normal maps included, in color: times 0.5 plus 0.5.
    Normals,
    /// The indirect diffuse light of each pixel, as its ray found it, before the denoiser (ADR-0040).
    Indirect,
    /// The light the radiance cache holds at each pixel's surface (ADR-0040): its cells show.
    RadianceCache,
    /// The light each pixel's specular lobe reflects, as its ray found it, before the denoiser (ADR-0042).
    Reflections,
    /// The light each pixel's reservoir chose, one hue per light (ADR-0044); black where none.
    Lights,
    /// The bloom alone, as the output pass would mix it in (ADR-0048).
    Bloom,
    /// The light the volumetric fog scatters towards the camera alone, over black (ADR-0051).
    Fog,
    /// The material layers of the G-buffer (ADR-0056): the clear coat in red, the sheen in green.
    Layers,
    /// The lit scene, with what decals cover in magenta (ADR-0060).
    Decals,
    /// The lit scene, tinted blue as wet as surfaces are (ADR-0061).
    Wetness,
    /// The base color of the G-buffer, unlit (ADR-0105): what each surface is painted, decals and water included.
    BaseColor,
    /// The scene lit as it is, every surface a mid grey without metal (ADR-0105): the light alone, without the
    /// textures, in reflections and bounced light too.
    LightingOnly,
    /// How many lights reach each pixel by their range, shadows ignored (ADR-0106): black for none, blue for one,
    /// through green and yellow to red at 16 and more.
    LightCount,
};

/// How indirect light is traced (ADR-0045).
struct IndirectLightConfig {
    /// Surfaces lit by the frame's lights along each pixel's ray before the radiance cache is read, from 0
    /// to 3; 0 reads the cache where the ray first hits.
    std::uint32_t bounces = 1;
    /// Lights weighed at each of those surfaces before one is kept, from 1 to 8.
    std::uint32_t lightCandidates = 4;
    /// The luminance bounced light is clamped to, as shown on screen before tone mapping; 0 for none.
    /// Direct light is never clamped.
    float clamp = 16.0f;
    /// Rays per pixel, from 1 to 16: less noise, for their cost.
    std::uint32_t rays = 1;
    /// Rays per pixel, from rays to 16, where the denoiser has little history of the surface, which just came
    /// into view (ADR-0121): its light is one frame's, which the denoiser can only blur.
    std::uint32_t newRays = 1;
    /// Pixels per ray (ADR-0093): 1 traces every pixel, 2 half of them in a checkerboard, 4 one of each two by
    /// two. They take turns, and the others take their neighbours' light: fewer rays, for more noise.
    std::uint32_t pixelsPerRay = 1;
    /// Pixels per reflection ray on rough surfaces (ADR-0096): 1 or 2, in a checkerboard that takes turns, the
    /// others brought forward from last frame. Sharp reflections trace every pixel.
    std::uint32_t reflectionPixelsPerRay = 1;
};

/// How the frame's light becomes the image a display shows (ADR-0048).
/// What the image is corrected for, for viewers who tell colors apart less (ADR-0075): the confusion of each
/// kind of color blindness is moved into differences they see.
enum class ColorVision : std::uint8_t {
    Normal,
    Protanopia,   // Red weak.
    Deuteranopia, // Green weak.
    Tritanopia,   // Blue weak.
};

struct ImageConfig {
    /// The eye adapts to the light, within the range the scene's atmosphere sets. Off, it stays at the
    /// atmosphere's ev100.
    bool autoExposure = true;
    /// The share of the image that is its bloom, from 0 (none) to 1.
    float bloom = 0.04f;
    ToneMapper toneMapper = ToneMapper::AgX;
    /// HDR10 output on a display with HDR turned on; sRGB otherwise.
    bool hdr = true;
    /// Nits of paper white and of the display's peak in HDR10; 0 takes the system's.
    float hdrPaperWhite = 0.0f;
    float hdrPeak = 0.0f;
    /// Contrast-adaptive sharpening of the antialiased image, from 0 (none) to 1 (ADR-0049).
    float sharpness = 0.25f;
    /// The camera's lens and film (ADR-0063), each from 0 (none) to 1: grain that moves each frame, most in
    /// the mid-tones; darker corners; red and blue split towards the edges; smudges and specks on the lens
    /// that bright light in the view, as the flashlight on a near wall, lights up.
    float filmGrain = 0.0f;
    float vignette = 0.0f;
    float chromaticAberration = 0.0f;
    float lensDirt = 0.0f;
    /// Motion blur with temporal antialiasing: the fraction of the frame's time the shutter is open, 0 for
    /// none.
    float motionBlur = 0.0f;
    /// Corrects the whole image, interface included, for a kind of color blindness.
    ColorVision colorVision = ColorVision::Normal;
    /// The scene's colour grade (SceneView::grade, ADR-0197). Off shows the image ungraded, for comparisons.
    bool colorGrading = true;
};

/// The resolution the scene is rendered at, below the output's, and how it moves to hold the frame rate
/// (ADR-0049). Temporal antialiasing upscales it to the output; without it, and in debug views, the scene
/// renders at the output's resolution.
/// What upscales the frame from the render resolution to the output's, with temporal antialiasing.
enum class Upscaler : std::uint8_t {
    /// The engine's own (ADR-0049).
    Engine,
    /// AMD FSR 3.1, run by the engine (ADR-0050).
    Fsr3,
};

struct ResolutionConfig {
    /// Render size over output size, per axis, from 0.25 to 1: the scale without dynamic resolution, its
    /// ceiling with it.
    float scale = 1.0f;
    /// The scale moves between minScale and scale to hold the target frame rate on the GPU.
    bool dynamic = true;
    float minScale = 0.5f;
    /// Frames per second the GPU's budget is set for: 90% of a frame's time.
    float targetFps = 60.0f;
    Upscaler upscaler = Upscaler::Engine;
};

struct RendererConfig {
    /// Enables the Vulkan validation layers if they are installed.
    bool validation = false;
    /// With validation, also checks that barriers order every use of every resource. Slow.
    bool synchronizationValidation = false;
    bool vsync = true;
    /// Stops added to the scene's exposure (Atmosphere::ev100): +1 shows the scene twice as bright (ADR-0043).
    float exposureCompensation = 0.0f;
    ImageConfig image;
    ResolutionConfig resolution;
    /// Anisotropic filtering of textures, from 1 (off) to 16.
    float anisotropy = 16.0f;
    /// The radiance cache and the fog run on a compute queue beside the G-buffer, when the GPU has one
    /// (ADR-0095). Off by default: on an RTX 3090 in the factory, the frame was slower.
    bool asyncCompute = false;
    /// Logs the driver's statistics of each compute pipeline (rhi::DeviceConfig::pipelineStatistics).
    bool pipelineStatistics = false;
    /// Where the pipeline cache is kept between runs (rhi::DeviceConfig::pipelineCacheFile); empty for none.
    std::filesystem::path pipelineCacheFile;
    /// Multiplies the tilt of every normal map: 0 flattens them, 1 keeps them as authored.
    float normalStrength = 1.0f;
    /// Light that bounces off surfaces (ADR-0040). Off leaves direct light only: what no light reaches is black.
    bool indirectLight = true;
    /// Filters the noise of soft shadows and indirect light (ADR-0039). Off shows the light as the rays
    /// found it.
    bool denoiser = true;
    /// Points draw most of their lights from those that light their cell of the world most (ADR-0124). Off,
    /// they draw every light by its power alone, as a strong lamp in another room is drawn more than a weak
    /// one beside them.
    bool lightGrid = true;
    /// Reflections traced along each pixel's specular lobe (ADR-0042), with indirect light. Off, the indirect
    /// diffuse light stands in for them.
    bool reflections = true;
    /// Surfaces rougher than this trace no reflection, from 0 (none do) to 1 (all do).
    float reflectionRoughness = 0.6f;
    /// Volumetric fog (ADR-0051): the atmosphere's fog and the view's fog volumes, lit by the frame's lights.
    /// Off, the air is clear.
    bool volumetricFog = true;
    /// Particles in the frame's acceleration structure (ADR-0062): smoke's shadows, sparks in mirrors.
    bool tracedParticles = true;
    /// Froxels of the fog in depth, from the near plane to the far plane, from 16 to 256.
    std::uint32_t fogSlices = 64;
    /// Pixels of the output across a froxel, from 8 to 32: finer fog for its cost (ADR-0052).
    std::uint32_t fogTile = 16;
    /// ReSTIR DI (ADR-0044): pixels reuse the lights their neighbours chose, as well as their own past.
    bool restirSpatial = true;
    /// ReSTIR DI tests every sample it reuses for visibility, for comparisons with the path tracer: twice the
    /// rays.
    bool restirUnbiased = false;
    /// ReSTIR DI: lights each pixel draws before it keeps one, from 1 to 32 (ADR-0093).
    std::uint32_t restirCandidates = 8;
    /// How indirect light is traced (ADR-0045).
    IndirectLightConfig indirect;
    /// Radians across the view, for cameras that set no field of view of their own.
    float fieldOfView = glm::radians(90.0f);
    /// Meters: farther, nothing is drawn or lit.
    float viewDistance = 150.0f;
    Antialiasing antialiasing = Antialiasing::Taa;
    DebugView debugView = DebugView::Off;
    /// The path tracer's settings: surfaces a path meets at most (1 is direct light only), paths per pixel
    /// after which the image stops changing, and the radiance a path that leaves the scene sees.
    std::uint32_t pathBounces = 4;
    std::uint32_t pathSamples = 4096;
    glm::vec3 pathBackground{0.0f};
};

/// What a pass asked of the radiance cache in one frame (ADR-0133).
struct CacheCounts {
    /// Cells looked up.
    std::uint32_t lookups = 0;
    /// Rays traced to check that a point sees the anchor of the cell it found.
    std::uint32_t anchorRays = 0;
};

/// What the renderer did in the last frame it drew, and what it holds, for diagnostics.
struct FrameStats {
    /// Draws in the view, and those within the view distance.
    std::uint32_t draws = 0;
    std::uint32_t drawnDraws = 0;
    /// Triangles of the drawn draws, once each.
    std::uint64_t triangles = 0;
    /// Analytic lights and emissive triangles that light (ADR-0044).
    std::uint32_t lights = 0;
    std::uint32_t particleSpawns = 0;
    /// Particle impacts read back by the last frame (ParticleHits), and the particles alive then.
    std::uint32_t particleHits = 0;
    std::uint32_t particlesAlive = 0;
    /// Instances of the frame's acceleration structure, and how many skinned draws had one built.
    std::uint32_t rayInstances = 0;
    std::uint32_t skinnedStructures = 0;
    /// Skinned draws whose pose changed, or whose turn came: the others kept their vertices (ADR-0207).
    std::uint32_t posedDraws = 0;
    /// Paths per pixel the path tracer has averaged, with DebugView::Path.
    std::uint32_t pathSamples = 0;
    /// The eye's exposure, what the frame last metered (NaN before the first metering, or without
    /// auto-exposure), and the range the eye adapts within (ADR-0048).
    float ev100 = 0.0f;
    float meteredEv100 = 0.0f;
    float ev100Min = 0.0f;
    float ev100Max = 0.0f;
    /// The size the last frame was rendered at, and its scale of the output's (ADR-0049).
    std::uint32_t renderWidth = 0;
    std::uint32_t renderHeight = 0;
    float renderScale = 1.0f;
    /// Objects the renderer holds.
    std::size_t meshes = 0;
    std::size_t materials = 0;
    std::size_t particleEffects = 0;
    /// With SetCountRays, the radiance cache's counts of a frame the GPU finished, per pass (ADR-0133).
    bool raysCounted = false;
    CacheCounts cacheUpdate;
    CacheCounts indirectLight;
    CacheCounts reflections;
};

/// A frame read back for a photo (ADR-0077).
struct CapturedFrame {
    /// The image as displayed, without the interface, in SDR: RGBA8 in sRGB, rows from the top, at the window's
    /// size. Bloom, the display transform and the lens are in it.
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> display;
    /// The scene's light it was made from: linear RGB floats, rows from the top, exposed as displayed but
    /// before bloom and the display transform. Empty in debug views other than the path tracer's.
    std::uint32_t sceneWidth = 0;
    std::uint32_t sceneHeight = 0;
    std::vector<float> scene;
};

/// A small grid of the scene's depth (ADR-0106), read back a frame or two after it was drawn: an editor draws what
/// lies behind a surface faint.
struct DepthPicture {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    /// Meters along the camera's forward axis, rows from the top; 1e9 where the sky shows. Each cell is the
    /// farthest of the pixels it covers.
    std::vector<float> meters;
    /// The view and projection the frame was drawn with, without jitter.
    glm::mat4 viewProjection{1.0f};
};

/// How long a group of passes, or one pass, took on the GPU (ADR-0133).
struct PassTime {
    std::string_view name;
    double milliseconds = 0.0;
    /// Timed on the compute queue, beside the graphics queue's passes (ADR-0095): not part of the frame's sum.
    bool beside = false;
    /// A pass's group, as GpuTimes names it; empty in GpuTimes itself.
    std::string_view group;
};

/// Records into the interface layer after the canvas, inside a rendering scope without depth.
using OverlayRecorder = std::function<void(rhi::CommandList& commands, rhi::Extent extent)>;

/// Draws scenes to a window. The window must have been created with WindowConfig::vulkan and must
/// outlive the renderer. Meshes and materials are released with it.
class Renderer {
public:
    /// Returns the errors of rhi::Device::Create and rhi::Swapchain::Create.
    static core::Result<Renderer> Create(platform::Window& window, const RendererConfig& config);

    Renderer(Renderer&& other) noexcept;
    Renderer& operator=(Renderer&& other) noexcept;
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;
    ~Renderer();

    [[nodiscard]] core::Result<MeshHandle> CreateMesh(const resources::MeshData& data, const std::string& name);
    /// Safe at any time: the GPU buffers go away once frames in flight are finished.
    void DestroyMesh(MeshHandle mesh);

    [[nodiscard]] core::Result<MaterialHandle> CreateMaterial(const MaterialDesc& desc);
    /// Changes a material in place, as the editor's material panel does (ADR-0079): what draws with it, the path
    /// tracer included, shows the change from the next frame. False if the material is gone.
    bool UpdateMaterial(MaterialHandle material, const MaterialDesc& desc);
    /// Draws using the material fall back to the default one.
    void DestroyMaterial(MaterialHandle material);

    /// The texture must outlive the effect.
    [[nodiscard]] core::Result<ParticleEffectHandle> CreateParticleEffect(const ParticleEffectDesc& desc);
    /// Changes an effect in place, as when its file is edited: particles alive take the change at once.
    /// False if the effect is gone.
    bool UpdateParticleEffect(ParticleEffectHandle effect, const ParticleEffectDesc& desc);
    void DestroyParticleEffect(ParticleEffectHandle effect);

    void SetVsync(bool vsync);
    void SetExposureCompensation(float stops);
    void SetImage(const ImageConfig& config);
    void SetResolution(const ResolutionConfig& config);
    void SetNormalStrength(float strength);
    void SetIndirectLight(bool enabled);
    void SetDenoiser(bool enabled);
    /// Counts the radiance cache's lookups and anchor rays per pass, into Stats (ADR-0133). Counting slows
    /// the passes it counts: time them without it.
    void SetCountRays(bool enabled);
    /// See RendererConfig::lightGrid.
    void SetLightGrid(bool enabled);
    void SetReflections(bool enabled);
    void SetReflectionRoughness(float roughness);
    /// See RendererConfig::volumetricFog, fogSlices and fogTile.
    void SetVolumetricFog(bool enabled, std::uint32_t slices, std::uint32_t tile);
    /// Particles in the frame's acceleration structure (ADR-0062); off, rays pass through them.
    void SetTracedParticles(bool enabled);
    /// See RendererConfig::restirSpatial, restirUnbiased and restirCandidates.
    void SetRestir(bool spatial, bool unbiased, std::uint32_t candidates = 8);
    void SetIndirectLightConfig(const IndirectLightConfig& config);
    /// From the next frame; see RendererConfig.
    void SetFieldOfView(float radians);
    /// Radians across the view, for cameras without a field of view of their own (VerticalFieldOfView).
    [[nodiscard]] float FieldOfView() const;
    void SetViewDistance(float meters);
    void SetAntialiasing(Antialiasing antialiasing);
    void SetDebugView(DebugView view);
    /// The path tracer starts over when they change; see RendererConfig.
    void SetPathTracer(std::uint32_t bounces, std::uint32_t samples);

    /// Writes a small grid of each frame's depth for the CPU (ADR-0106), off by default.
    void SetDepthProbe(bool enabled);
    /// The latest grid of depth read back, while the probe is on.
    [[nodiscard]] const std::optional<DepthPicture>& LatestDepth() const;

    /// Reads the next frame drawn back (ADR-0077), which TakeCapture returns once the GPU has finished it, a
    /// frame or two later. A video frame (ADR-0123) keeps the interface, which draws the fades, and leaves the
    /// scene's light out; asked for before each frame, every frame comes back.
    void RequestCapture(bool video = false);
    /// The frames captured, oldest first, each once.
    [[nodiscard]] std::optional<CapturedFrame> TakeCapture();
    /// Captures drawn and not read back yet.
    [[nodiscard]] std::size_t CapturesInFlight() const;
    /// Seconds each frame stands for, instead of the time between them, for a recording (ADR-0123): the
    /// upscaler is told so, and dynamic resolution holds the render scale. Nothing for the clock.
    void SetFixedFrameTime(std::optional<float> seconds);

    /// GPU time of each group of passes of a recent frame, which the GPU finished a frame or two ago, in the
    /// order they ran. Empty on a device without timestamps, and for the first frames.
    [[nodiscard]] std::span<const PassTime> GpuTimes() const;
    /// With SetTimePasses, the same frame's time of each pass, with its group (ADR-0133): a group's time is the sum
    /// of its passes'. Empty otherwise.
    [[nodiscard]] std::span<const PassTime> GpuPassTimes() const;
    /// Times each pass, not only each group. A timestamp between two passes keeps them from overlapping on the
    /// GPU: the frame takes a little longer.
    void SetTimePasses(bool enabled);
    /// The impacts that effects reporting hits made in the frame rendered kFramesInFlight frames before the
    /// last (ADR-0053): the GPU has finished it. For decals and sounds.
    [[nodiscard]] std::vector<ParticleHit> ParticleHits() const;
    /// Counts of the last frame drawn, and of the objects held now.
    [[nodiscard]] FrameStats Stats() const;
    /// The last luminance histogram auto-exposure read back: weights by bin, from black to bright, in log2
    /// nits from -10 to 16 (ADR-0048). Empty without auto-exposure.
    [[nodiscard]] std::span<const std::uint32_t> ExposureHistogram() const;

    /// Draws one frame, following the window's size: the scene, then the canvas if there is one, then
    /// the overlay. A minimized window draws nothing. An error means that the device is unusable and the
    /// application should stop.
    [[nodiscard]] core::Result<void> Render(const SceneView& view, const ui::Canvas* canvas = nullptr,
                                            const OverlayRecorder& overlay = {});

    [[nodiscard]] rhi::Device& Device();
    /// The format of the layer that the interface and the overlay draw into: sRGB, whatever the display's.
    [[nodiscard]] rhi::Format ColorFormat() const;
    /// Compiler output of the last failed shader reload; empty when the shaders are up to date.
    /// Reloads exist in builds with DAI_DEV_TOOLS only.
    [[nodiscard]] const std::string& ShaderError() const;

private:
    struct Impl;

    explicit Renderer(std::unique_ptr<Impl> impl);

    std::unique_ptr<Impl> m_impl;
};

} // namespace daidalos::renderer
