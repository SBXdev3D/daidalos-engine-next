// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Footwork.hpp>
#include <daidalos/audio/Audio.hpp>
#include <daidalos/core/FrameTimer.hpp>
#include <daidalos/core/Random.hpp>
#include <daidalos/core/WorkerPool.hpp>
#include <daidalos/ecs/Schedule.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/navigation/Crowd.hpp>
#include <daidalos/navigation/NavMesh.hpp>
#include <daidalos/physics/PhysicsWorld.hpp>
#include <daidalos/renderer/Renderer.hpp>
#include <daidalos/renderer/SceneView.hpp>
#include <daidalos/scene/Actors.hpp>
#include <daidalos/scene/AssetLibrary.hpp>
#include <daidalos/scene/Bodies.hpp>
#include <daidalos/scene/Links.hpp>
#include <daidalos/scene/Movers.hpp>
#include <daidalos/scene/Perception.hpp>
#include <daidalos/scene/Ragdolls.hpp>
#include <daidalos/scene/Sequence.hpp>
#include <daidalos/scene/Systems.hpp>
#include <daidalos/scene/Text.hpp>

#include <glm/vec4.hpp>

#include <algorithm>
#include <chrono>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace daidalos::scene {

/// A world and what it needs to run: its entities, its assets, its physics, its systems and the camera
/// it is seen through (ADR-0017). Assets live at least as long as the entities that use them: a scene holds its
/// library, alone or with the scene that takes its place (ADR-0167). A level is a glTF file loaded into the
/// scene's library, plus the code that builds on it: there is no scene file format.
///
/// The renderer must outlive the scene. app::Application takes care of that for its current scene.
class Scene {
public:
    /// Assets are found under the root.
    /// The audio engine is optional: without one, the scene is silent. It must outlive the scene.
    Scene(renderer::Renderer& renderer, std::filesystem::path assetRoot, audio::AudioEngine* audio = nullptr);
    /// A scene that shares another's library (SharedAssets), for the same level built again: what is loaded is
    /// found, not read and made a second time while the first scene is still shown (ADR-0167). The library lives
    /// until the last scene holding it is gone.
    Scene(std::shared_ptr<AssetLibrary> assets, audio::AudioEngine* audio = nullptr);
    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;

    [[nodiscard]] ecs::World& World() { return m_world; }
    [[nodiscard]] AssetLibrary& Assets() { return *m_assets; }
    /// The library, to give to the scene that takes this one's place.
    [[nodiscard]] std::shared_ptr<AssetLibrary> SharedAssets() const { return m_assets; }
    /// Where its assets are found.
    [[nodiscard]] const std::filesystem::path& AssetRoot() const { return m_assetRoot; }
    [[nodiscard]] physics::PhysicsWorld& Physics() { return m_physics; }
    /// Where walkers can go (ADR-0069), once the game has built it from the level; null before.
    [[nodiscard]] navigation::NavMesh* Navigation() { return m_navigation.has_value() ? &*m_navigation : nullptr; }
    /// The mesh, and the ways off it that it was built with (ADR-0224).
    void SetNavigation(navigation::NavMesh mesh, std::vector<WayOff> ways = {});
    [[nodiscard]] const std::vector<WayOff>& Ways() const { return m_ways; }
    /// Those that walk on it, out of each other's way (ADR-0210); null with no mesh.
    [[nodiscard]] navigation::Crowd* Walkers() { return m_walkers.has_value() ? &*m_walkers : nullptr; }
    [[nodiscard]] audio::SoundWorld& Sounds() { return m_sounds; }

    /// Runs first on every fixed step, after the movers (ADR-0218), for what moves with others on it or against it, as
    /// doors. The
    /// kinematic bodies then get the places they are at after the step, and the characters that the fixed systems move
    /// go with what carries them in the same step (ADR-0217).
    [[nodiscard]] ecs::Schedule& CarrierSystems() { return m_carrierSystems; }
    /// Runs on every fixed step (60 Hz by default), for what must not depend on the frame rate.
    [[nodiscard]] ecs::Schedule& FixedSystems() { return m_fixedSystems; }
    /// Runs once per frame.
    [[nodiscard]] ecs::Schedule& FrameSystems() { return m_frameSystems; }

    /// The entity seen through, which needs a Camera. Without one, or if it is gone, the camera with
    /// the lowest entity index is used.
    void SetActiveCamera(ecs::Entity camera) { m_activeCamera = camera; }
    [[nodiscard]] ecs::Entity ActiveCamera() const { return m_activeCamera; }

    /// Ambient light and fog of the scene, in the view handed to the renderer. Lights are entities.
    void SetAtmosphere(const renderer::Atmosphere& atmosphere) { m_atmosphere = atmosphere; }
    [[nodiscard]] const renderer::Atmosphere& Atmosphere() const { return m_atmosphere; }

    /// Emits particles once, in this frame's view: count of them, leaving along direction, which stands for
    /// the effect's own direction (+Y unless it says otherwise). For impacts, flashes and the like.
    /// Throws the loose objects within radius of center away from it (ADR-0127): an impulse of strength
    /// kilogram-meters per second at the center, falling to none at the radius as the square of what is left, lifted a
    /// little, at most what gives a body 25 m/s, at a point a little off its center so that it spins, and a fifth of
    /// it behind a wall. Joints pulled past their force break. Returns how many bodies it pushed.
    std::size_t Blast(const glm::vec3& center, float radius, float strength);

    /// Turns a model with an Animator into a ragdoll as it stands (ADR-0130), moving at velocity, from a
    /// .ragdoll.json file relative to the asset root, read the first time. Its bones fall where its parts do, and
    /// freeze once they settle.
    core::Result<void> StartRagdoll(ecs::Entity model, std::string_view file, const glm::vec3& velocity = {});
    /// Gives a model with morph targets a face (ADR-0245), from a .face.json file relative to the asset root.
    core::Result<void> GiveFace(ecs::Entity model, std::string_view file);
    /// A blow on a model that lives, at a point in the world, with its .ragdoll.json file: it bends where it is struck
    /// and its clips take it back (Strike, ADR-0221).
    core::Result<void> StrikeBody(ecs::Entity model, std::string_view file, const glm::vec3& point,
                                  const glm::vec3& impulse);
    /// A limb of a model that lives hangs from now on (LetHang, ADR-0221).
    core::Result<void> LetLimbHang(ecs::Entity model, std::string_view file, std::string_view bone);

    void SpawnParticles(renderer::ParticleEffectHandle effect, const glm::vec3& position, const glm::vec3& direction,
                        std::uint32_t count);

    /// How many particles are worth emitting, and how wide the camera sees (EmissionView), from the next
    /// Extract: renderer.particle_density and the field of view.
    void SetEmission(float density, float fieldOfView) {
        m_emission.density = density;
        m_emission.fieldOfView = fieldOfView;
    }
    /// The thunder that reached the camera since the last call (Lightning), for sounds.
    [[nodiscard]] std::vector<Thunder> TakeThunder() { return std::exchange(m_thunder, {}); }

    /// Stops time in the scene, for a game's pause menu: its systems, physics, animations, particles and
    /// sounds hold where they are, and it is still drawn as it was.
    /// The power circuits lights are on (ADR-0057): game code cuts and restores them.
    [[nodiscard]] PowerCircuits& Power() { return m_power; }
    /// Seconds of unpaused frames, which animated lights follow.
    [[nodiscard]] double LightClock() const { return m_lightClock; }

    /// A decal that comes and goes (ADR-0060): a bullet hole, a splash of blood. It lies on the surface at
    /// position, facing along normal, turned by a random angle, and fades out over the last seconds of its life.
    /// The oldest go first once there are kMaxTransientDecals.
    struct DecalSpawn {
        glm::vec3 position{0.0f};
        glm::vec3 normal{0.0f, 1.0f, 0.0f};
        /// The way the image's X lies on the surface (ADR-0185), for a mark thrown one way; none for any angle.
        std::optional<glm::vec3> along;
        /// Meters across, and how deep it reaches into the surface and out of it.
        float size = 0.1f;
        float depth = 0.1f;
        rhi::TextureHandle albedo;
        rhi::TextureHandle normalMap;
        glm::vec3 color{1.0f};
        float roughness = 0.6f;
        float metallic = 0.0f;
        float lifetime = 60.0f;
        float fade = 5.0f;
        /// Seconds over which it spreads to its size from `from` of it (ADR-0185), as a pool does; 0 for a mark that
        /// is whole at once.
        float grow = 0.0f;
        float from = 0.2f;
    };
    static constexpr std::size_t kMaxTransientDecals = 96;
    /// Rings on still water (ADR-0061): a step in a puddle, a shot into it. The 16 most recent show.
    void AddRipple(const glm::vec3& position, float strength = 1.0f);
    /// Plays a sequence of cues from now (ADR-0071), alongside those already playing.
    void PlaySequence(std::shared_ptr<const Sequence> sequence);
    /// Plays a .sequence.json file, relative to the asset root, reading it the first time.
    core::Result<void> PlaySequenceFile(std::string_view path);
    [[nodiscard]] std::size_t PlayingSequences() const { return m_sequences.size(); }
    /// The names of the event cues played since the last call, for the game's code.
    [[nodiscard]] std::vector<std::string> TakeEvents() { return std::exchange(m_events, {}); }
    /// What the movers did since the last call (ADR-0218), the last kMaxMoverEvents of it.
    [[nodiscard]] std::vector<MoverEvent> TakeMoverEvents() { return std::exchange(m_moverEvents, {}); }
    static constexpr std::size_t kMaxMoverEvents = 64;
    /// A shot cue played (ADR-0129): the game fires it, from a point toward a point of a loose object, with a
    /// weapon it knows by name.
    struct CueShot {
        glm::vec3 from{0.0f};
        glm::vec3 to{0.0f};
        std::string weapon;
    };
    /// The shot cues played since the last call, for the game's code.
    [[nodiscard]] std::vector<CueShot> TakeShots() { return std::exchange(m_shots, {}); }
    /// Whether a scene has the picture or the player's character: a camera cue, or a cue that has them act
    /// (ADR-0246). Nobody plays meanwhile.
    [[nodiscard]] bool InCinematic() const;
    /// Where the camera cue has the camera now, if one has it: for the game to open doors on its way (ADR-0120). Or
    /// where it will have it, seconds ahead (ADR-0192): at its last key once past it.
    [[nodiscard]] std::optional<glm::vec3> CinematicPosition(float ahead = 0.0f) const;
    /// What a camera cue's camera looks at, while it has it: a game that takes the view back knows where from.
    [[nodiscard]] std::optional<glm::vec3> CinematicTarget() const;
    /// Gives the camera back at once, as when a player skips a cinematic (ADR-0086), and lifts a fade
    /// (ADR-0122). The sequence's other cues go on, but for one that characters act in (ADR-0246): what it changes in
    /// the level is changed at once, and they are where it would have left them.
    void StopCinematic();
    /// Whether a scene has a character: the entity of the level, or that of its Role.
    [[nodiscard]] bool OnStage(ecs::Entity character) const;
    /// What loads the models that stand in for characters while the game goes on (ADR-0246). Without it, they are
    /// loaded as the scene starts. It must outlive the scene.
    void SetWorkers(core::WorkerPool* workers) { m_workers = workers; }
    /// Loads what a sequence will show, if it is not there, and keeps it a few seconds: called again until it plays.
    /// The level's triggers do it when the player comes near.
    void PrepareSequenceFile(std::string_view path);
    /// What covers the picture now, from fade cues (ADR-0122): a linear color, and how much, 0 for nothing.
    /// The game draws it over the scene, under its menus.
    [[nodiscard]] glm::vec4 Fade() const;
    /// Shows a subtitle or a sound's caption (ADR-0075) for its seconds; the same text shown again starts
    /// over rather than showing twice. The game draws them, as its settings say.
    void ShowCaption(Caption caption);
    [[nodiscard]] std::span<const Caption> Captions() const { return m_captions; }
    static constexpr std::size_t kMaxCaptions = 4;
    /// Where everything that happens by chance in this scene comes from (ADR-0205): the same seed, given before its
    /// level is built, gives the same run. Without one, it is the machine's chance.
    void Seed(std::uint32_t seed) { m_seeds = core::SeedSequence(seed); }
    /// The seed of one more generator, for what a game draws.
    [[nodiscard]] std::uint32_t NextSeed() { return m_seeds.Next(); }
    /// How much the camera shakes, from 0 (not at all) to 1 (ADR-0075): an accessibility setting.
    void SetShakeScale(float scale) { m_shakeScale = std::clamp(scale, 0.0f, 1.0f); }
    [[nodiscard]] float ShakeScale() const { return m_shakeScale; }

    /// A sound that AI can hear (ADR-0070), kept for kNoiseMemory seconds.
    void MakeNoise(const Noise& noise) {
        m_noises.push_back(noise);
        m_noises.back().number = ++m_noisesMade;
    }
    [[nodiscard]] std::span<const Noise> Noises() const { return m_noises; }
    void SpawnDecal(const DecalSpawn& spawn);
    [[nodiscard]] std::size_t TransientDecalCount() const { return m_transientDecals.size(); }
    /// Leaves the marks of the particles that landed (ADR-0185): for each impact of an effect whose file gives a
    /// "hitDecal", a decal there, unless another of its image is within its spacing. The application gives the
    /// renderer's impacts each frame.
    void LeaveMarks(std::span<const renderer::ParticleHit> hits);

    void SetPaused(bool paused);
    [[nodiscard]] bool IsPaused() const { return m_paused; }
    /// Physics holds still while everything else runs: an editor's scene, until it simulates (ADR-0110).
    void SetPhysicsPaused(bool paused);
    [[nodiscard]] bool IsPhysicsPaused() const { return m_physicsPaused; }

    /// The sounds and dust of loose objects hitting, rolling and scraping (ADR-0125), from a directory under the
    /// asset root that holds hit_<surface>_light_<n>.wav, hit_<surface>_heavy_<n>.wav, roll_<surface>.wav,
    /// scrape_<surface>.wav and snap_<surface>.wav (a joint breaking, ADR-0126) for the surfaces it has, and a dust
    /// effect if any. Without them, bodies are silent.
    void LoadPhysicsSounds(std::string_view directory, std::string_view dustEffect = {});
    [[nodiscard]] const PhysicsFeedback& Feedback() const { return m_feedback; }

    /// Runs the fixed systems, then moves the physics to where they left the entities. Does nothing
    /// while paused.
    void RunFixedStep(core::Seconds step);
    /// Runs the frame systems, then plays the animations. fixedAlpha is how far this frame is into the
    /// next fixed step, in [0, 1). Does nothing while paused.
    void RunFrame(core::Seconds delta, float fixedAlpha = 0.0f);
    /// For frame systems that draw between two fixed steps.
    [[nodiscard]] float FixedAlpha() const { return m_fixedAlpha; }
    /// Computes the world transforms and fills the view. Sounds follow the same transforms, and the
    /// listener is the camera.
    void Extract(renderer::SceneView& view);
    /// The next view does not follow from the last one, after a teleport: temporal antialiasing starts
    /// over instead of smearing the jump (ADR-0037). A scene's first view is always one.
    void CutView() { m_cut = true; }

    /// Reads again the particle effect files changed on disk (AssetLibrary::ReloadChangedParticleEffects),
    /// and gives their emitters the files' emission. Development builds do it twice a second in Extract.
    void ReloadChangedParticleEffects();

private:
    // In this order, so that entities are gone before the assets they refer to.
    std::shared_ptr<AssetLibrary> m_assets;
    ecs::World m_world;
    bool m_physicsPaused = false;
    physics::PhysicsWorld m_physics;
    std::optional<navigation::NavMesh> m_navigation;
    std::vector<WayOff> m_ways;
    std::optional<navigation::Crowd> m_walkers; // After the mesh it is on.
    std::vector<Noise> m_noises;
    std::uint64_t m_noisesMade = 0;
    // Sequences (ADR-0071): those playing, the files read, and what their cues set going.
    struct PlayingSequence {
        std::shared_ptr<const Sequence> sequence;
        float time = 0.0f;
        std::size_t next = 0;
        /// Whether characters act in it, and whether what shows them is there: its time waits for that.
        bool acted = false;
        bool ready = false;
    };
    /// A character that a scene has (ADR-0246).
    struct CastMember {
        std::string name;
        /// What acts: the level's entity, or the one made for the model that stands in.
        ecs::Entity entity;
        /// The game's own entity of it, with its Role; null for one the game does not move.
        ecs::Entity role;
        /// The model that stands in, or empty.
        std::string standIn;
        audio::VoiceHandle voice;
    };
    /// A model loaded to stand in for a character, and the seconds since a scene last wanted it.
    struct StandIn {
        bool loaded = false;
        float unused = 0.0f;
    };
    /// Loads the models that a sequence's characters need; whether they are all there.
    bool PrepareCast(const Sequence& sequence);
    /// The character of a name, brought on stage if it is not; null for none that can act.
    Actor* ActorOf(std::string_view name);
    void RunActorCue(const Cue& cue, bool skipped);
    /// Gives back the characters whose scene is over, and lets their models go.
    void UpdateCast();
    [[nodiscard]] Around AroundActors();
    [[nodiscard]] ecs::Entity RoleNamed(std::string_view name);

    struct Moving {
        ecs::Entity entity;
        glm::vec3 from{0.0f};
        glm::vec3 to{0.0f};
        float seconds = 0.0f;
        float time = 0.0f;
    };
    struct Fading {
        glm::vec3 color{0.0f};
        float from = 0.0f;
        float to = 0.0f;
        float seconds = 0.0f;
        float time = 0.0f;
    };
    struct Cinematic {
        std::vector<CameraKey> keys;
        CameraPath path = CameraPath::Eased;
        float time = 0.0f;
    };
    void UpdateTriggers();
    void RunSequences();
    void RunCue(const Cue& cue);
    /// The world transforms, with what fixed steps move drawn between the last two (BetweenSteps).
    void PlaceForDrawing();
    [[nodiscard]] animation::GroundProbe GroundUnder() const;
    [[nodiscard]] ecs::Entity Named(std::string_view name);
    std::filesystem::path m_assetRoot;
    std::vector<PlayingSequence> m_sequences;
    std::map<std::string, std::shared_ptr<const Sequence>, std::less<>> m_sequenceFiles;
    /// A .ragdoll.json file, read the first time.
    core::Result<const RagdollFile*> RagdollOf(std::string_view file);
    std::map<std::string, RagdollFile, std::less<>> m_ragdollFiles;
    std::vector<CastMember> m_cast;
    std::map<std::string, std::shared_ptr<StandIn>, std::less<>> m_standIns;
    /// Sequences read because a trigger of theirs was near, whether that went well or not.
    std::vector<std::string> m_prepared;
    core::WorkerPool* m_workers = nullptr;
    std::vector<Moving> m_moving;
    std::optional<Cinematic> m_cinematic;
    Fading m_fade;
    float m_shake = 0.0f;
    float m_shakeTime = 0.0f;
    float m_shakeLength = 0.0f;
    float m_shakeScale = 1.0f;
    std::vector<Caption> m_captions;
    std::vector<std::string> m_events;
    std::vector<CueShot> m_shots;
    std::vector<MoverEvent> m_moverEvents;
    audio::SoundWorld m_sounds;
    PhysicsFeedback m_feedback;
    ecs::Schedule m_carrierSystems;
    ecs::Schedule m_fixedSystems;
    ecs::Schedule m_frameSystems;
    ecs::Entity m_activeCamera;
    renderer::Atmosphere m_atmosphere;
    float m_fixedAlpha = 0.0f;
    bool m_paused = false;
    bool m_cut = true;
    /// Seconds of the last frame, for the particles of the next view.
    float m_frameDelta = 0.0f;
    double m_lightClock = 0.0;
    struct TransientDecal {
        renderer::Decal decal;
        float age = 0.0f;
        float lifetime = 0.0f;
        float fade = 0.0f;
        float grow = 0.0f;
        float from = 1.0f;
    };
    std::deque<TransientDecal> m_transientDecals;
    std::deque<renderer::Ripple> m_ripples;
    core::SeedSequence m_seeds{core::ChanceSeed()};
    std::uint32_t m_decalSeed = 0x9e3779b9U;
    /// From 0 to 1, the next of the decals' own numbers.
    [[nodiscard]] float DecalRandom();
    /// The blasts' spin, the same in every run (ADR-0127).
    std::uint32_t m_blastSeed = 0x2545f491U;
    PowerCircuits m_power;
    std::vector<renderer::ParticleSpawn> m_bursts;
    EmissionView m_emission;
    std::vector<Thunder> m_thunder;
    /// When Extract last looked for changed effect files.
    std::chrono::steady_clock::time_point m_effectsChecked;
};

} // namespace daidalos::scene
