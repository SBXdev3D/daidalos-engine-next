// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/animation/Face.hpp>
#include <daidalos/core/Profile.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/scene/Cloths.hpp>
#include <daidalos/scene/Decals.hpp>
#include <daidalos/scene/Hair.hpp>
#include <daidalos/scene/Ladders.hpp>
#include <daidalos/scene/Level.hpp>
#include <daidalos/scene/Reactions.hpp>
#include <daidalos/scene/Scene.hpp>
#include <daidalos/scene/Systems.hpp>

#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/matrix.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <fstream>
#include <iterator>
#include <utility>

namespace daidalos::scene {

namespace {
constexpr std::string_view kModule = "scene";
/// How near to a trigger what its sequence shows is loaded, in meters (ADR-0246).
constexpr float kPreparesWithin = 8.0f;
/// A camera's cue that begins that many seconds after the last one ended follows it without a gap.
constexpr float kCutWithin = 0.05f;
} // namespace

namespace {

/// The shortest rotation that turns one unit vector into another.
glm::quat RotationBetween(const glm::vec3& from, const glm::vec3& to) {
    const float cosine = glm::dot(from, to);
    if (cosine < -0.9999f) {
        // Opposite: half a turn around any axis across from.
        const glm::vec3 axis = std::abs(from.x) < 0.9f ? glm::vec3(1.0f, 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, 1.0f);
        return glm::angleAxis(glm::pi<float>(), glm::normalize(glm::cross(from, axis)));
    }
    const glm::vec3 axis = glm::cross(from, to);
    return glm::normalize(glm::quat(1.0f + cosine, axis.x, axis.y, axis.z));
}

} // namespace

Scene::Scene(renderer::Renderer& renderer, std::filesystem::path assetRoot, audio::AudioEngine* audio)
    : m_assets(std::make_shared<AssetLibrary>(renderer, assetRoot)), m_assetRoot(assetRoot),
      m_sounds(audio, std::move(assetRoot)) {}

Scene::Scene(std::shared_ptr<AssetLibrary> assets, audio::AudioEngine* audio)
    : m_assets(std::move(assets)), m_assetRoot(m_assets->Root()), m_sounds(audio, m_assets->Root()) {}

void Scene::SetNavigation(navigation::NavMesh mesh, std::vector<WayOff> ways) {
    m_ways = std::move(ways);
    // The blockers of the mesh before are not in this one.
    m_world.Each<Blocker>([](ecs::Entity, Blocker& blocker) { blocker.id = 0; });
    m_walkers.reset();
    m_navigation.emplace(std::move(mesh));
    if (core::Result<navigation::Crowd> walkers = navigation::Crowd::Create(*m_navigation)) {
        m_walkers.emplace(std::move(*walkers));
    } else {
        DAI_LOG_WARNING(kModule, "Nobody keeps out of the others' way: {}", core::Format(walkers.error()));
    }
}

void Scene::SetPaused(bool paused) {
    m_paused = paused;
    m_sounds.SetPaused(paused);
}

void Scene::SetPhysicsPaused(bool paused) {
    m_physicsPaused = paused;
    if (paused) {
        m_feedback.Stop(m_sounds);
    }
}

void Scene::LoadPhysicsSounds(std::string_view directory, std::string_view dustEffect) {
    PhysicsSounds bank;
    const std::filesystem::path root = m_assetRoot / std::filesystem::path(std::string(directory));
    const auto load = [&](const std::string& name) -> audio::ClipHandle {
        if (!std::filesystem::exists(root / name)) {
            return {};
        }
        core::Result<audio::ClipHandle> clip = m_sounds.Load(std::format("{}/{}", directory, name));
        if (!clip) {
            DAI_LOG_WARNING(kModule, "{}", core::Format(clip.error()));
            return {};
        }
        return *clip;
    };
    for (const std::string_view surface : kBodySurfaces) {
        for (const char* weight : {"light", "heavy"}) {
            auto& hits = std::string_view(weight) == "light" ? bank.lightHits : bank.heavyHits;
            for (int variant = 1; variant <= 4; ++variant) {
                const audio::ClipHandle clip = load(std::format("hit_{}_{}_{}.wav", surface, weight, variant));
                if (!clip.IsNull()) {
                    hits[std::string(surface)].push_back(clip);
                }
            }
        }
        if (const audio::ClipHandle roll = load(std::format("roll_{}.wav", surface)); !roll.IsNull()) {
            bank.rolls.emplace(surface, roll);
        }
        if (const audio::ClipHandle scrape = load(std::format("scrape_{}.wav", surface)); !scrape.IsNull()) {
            bank.scrapes.emplace(surface, scrape);
        }
        if (const audio::ClipHandle snap = load(std::format("snap_{}.wav", surface)); !snap.IsNull()) {
            bank.snaps.emplace(surface, snap);
        }
    }
    if (!dustEffect.empty()) {
        if (core::Result<ParticleEffectAsset> dust = m_assets->LoadParticleEffect(dustEffect)) {
            bank.dust = dust->effect;
        } else {
            DAI_LOG_WARNING(kModule, "{}", core::Format(dust.error()));
        }
    }
    m_feedback.SetSounds(std::move(bank));
}

void Scene::RunFixedStep(core::Seconds step) {
    if (m_paused) {
        return;
    }
    const auto seconds = static_cast<float>(step.count());
    m_world.Each<BetweenSteps, ecs::LocalTransform>(
        [](ecs::Entity, BetweenSteps& between, const ecs::LocalTransform& transform) { between.before = transform; });
    // What carries first, then who is on it, then the simulation (ADR-0217).
    if (!m_physicsPaused) {
        UpdateMovers(m_world, m_physics, seconds, m_moverEvents);
        if (m_moverEvents.size() > kMaxMoverEvents) {
            m_moverEvents.erase(m_moverEvents.begin(),
                                m_moverEvents.end() - static_cast<std::ptrdiff_t>(kMaxMoverEvents));
        }
    }
    m_carrierSystems.Run(m_world, step);
    if (!m_physicsPaused) {
        SyncKinematicBodies(m_world, m_physics, seconds);
    }
    m_fixedSystems.Run(m_world, step);
    if (m_physicsPaused) {
        return;
    }
    // Again, for what the fixed systems moved.
    SyncKinematicBodies(m_world, m_physics, seconds);
    DriveReactions(m_world, m_physics, seconds);
    m_physics.Step(seconds);
    ReadReactions(m_world, m_physics, seconds);
    // Loose objects go where physics put them (ADR-0073).
    m_world.Each<RigidBody, ecs::LocalTransform>(
        [this](ecs::Entity, const RigidBody& body, ecs::LocalTransform& transform) {
            transform.translation = m_physics.BodyPosition(body.body);
            transform.rotation = m_physics.BodyRotation(body.body);
        });
    // What lies in the walkers' way changes where they can go (ADR-0224): a tile of the mesh a step.
    if (m_navigation.has_value()) {
        UpdateBlockers(m_world, m_physics, *m_navigation, seconds);
        m_navigation->Rebuild();
    }
    m_world.Each<BetweenSteps, ecs::LocalTransform>(
        [](ecs::Entity, BetweenSteps& between, const ecs::LocalTransform& transform) { between.after = transform; });
    // And bones where their ragdolls' parts are (ADR-0130).
    UpdateRagdolls(m_world, m_physics, seconds);
    // What they hit, roll and scrape along is heard, and heavy landings raise dust (ADR-0125).
    const renderer::ParticleEffectHandle dust = m_feedback.Sounds().dust;
    m_feedback.Update(
        m_world, m_physics, m_sounds,
        [this, dust](const glm::vec3& position, const glm::vec3& direction, std::uint32_t count) {
            SpawnParticles(dust, position, direction, count);
        },
        seconds);
}

std::size_t Scene::Blast(const glm::vec3& center, float radius, float strength) {
    // ADR-0127. How much a blast lifts what it throws, the fastest it throws anything, and how much of it passes a
    // wall: a blast wraps around corners.
    constexpr float kLift = 0.3f;
    constexpr float kTopSpeed = 25.0f;
    constexpr float kShielded = 0.2f;
    const std::vector<physics::BodyId> bodies = m_physics.DynamicBodiesInSphere(center, radius);
    std::size_t pushed = 0;
    for (const physics::BodyId body : bodies) {
        const glm::vec3 at = m_physics.BodyPosition(body);
        const glm::vec3 away = at - center;
        const float distance = glm::length(away);
        const glm::vec3 direction = glm::normalize((distance > 1e-3f ? away / distance : glm::vec3(0.0f, 1.0f, 0.0f)) +
                                                   glm::vec3(0.0f, kLift, 0.0f));
        const float left = std::clamp(1.0f - distance / radius, 0.0f, 1.0f);
        float impulse = std::min(strength * left * left, m_physics.BodyMass(body) * kTopSpeed);
        // A wall between the blast and the body takes most of it.
        if (distance > 1e-3f) {
            const std::optional<physics::RayHit> hit = m_physics.CastRay(center, away / distance, distance);
            if (hit.has_value() && hit->body != body && !m_physics.IsDynamic(hit->body)) {
                impulse *= kShielded;
            }
        }
        if (impulse <= 0.0f) {
            continue;
        }
        // A little off the center, from a seed of the scene's, so that it spins and a recording repeats.
        const auto random = [this] {
            m_blastSeed = m_blastSeed * 1664525U + 1013904223U;
            return static_cast<float>(m_blastSeed >> 8U) / static_cast<float>(1U << 24U) - 0.5f;
        };
        const glm::vec3 offset = glm::vec3(random(), random(), random()) * 0.3f;
        m_physics.AddImpulseAt(body, direction * impulse, at + offset);
        ++pushed;
    }
    return pushed;
}

void Scene::SpawnParticles(renderer::ParticleEffectHandle effect, const glm::vec3& position, const glm::vec3& direction,
                           std::uint32_t count) {
    const float length = glm::length(direction);
    const glm::quat rotation = length > 0.0f ? RotationBetween(glm::vec3(0.0f, 1.0f, 0.0f), direction / length)
                                             : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    m_bursts.push_back({.effect = effect, .position = position, .rotation = rotation, .count = count});
}

void Scene::RunFrame(core::Seconds delta, float fixedAlpha) {
    if (m_paused) {
        // Particles hold still too: they move by the time of the last frame.
        m_frameDelta = 0.0f;
        return;
    }
    m_fixedAlpha = fixedAlpha;
    m_frameDelta = static_cast<float>(delta.count());
    m_lightClock += delta.count();
    for (TransientDecal& decal : m_transientDecals) {
        decal.age += m_frameDelta;
    }
    std::erase_if(m_transientDecals, [](const TransientDecal& decal) { return decal.age >= decal.lifetime; });
    for (renderer::Ripple& ripple : m_ripples) {
        ripple.age += m_frameDelta;
    }
    std::erase_if(m_ripples, [](const renderer::Ripple& ripple) { return ripple.age > 2.0f; });
    // Noises fade from memory (ADR-0070).
    for (Noise& noise : m_noises) {
        noise.age += m_frameDelta;
    }
    std::erase_if(m_noises, [](const Noise& noise) { return noise.age > kNoiseMemory; });
    // Triggers set off sequences, and sequences play their cues (ADR-0071).
    UpdateTriggers();
    RunSequences();
    // Wet places dry (ADR-0061).
    m_world.Each<WetVolume>([this](ecs::Entity, WetVolume& volume) {
        volume.wetness = std::max(volume.wetness - volume.dryingRate * m_frameDelta / 60.0f, 0.0f);
    });
    m_frameSystems.Run(m_world, delta);
    // Over what the game's own systems did with them (ADR-0246).
    const Around around = AroundActors();
    UpdateActors(m_world, m_frameDelta, around);
    animation::UpdateFaces(m_world, m_frameDelta);
    UpdateClimbers(m_world, m_physics, static_cast<float>(delta.count()));
    ShowReactions(m_world, m_fixedAlpha);
    animation::UpdateAnimators(m_world, static_cast<float>(delta.count()), GroundUnder());
    CarryThings(m_world, around);
}

void Scene::ReloadChangedParticleEffects() {
    for (const ParticleEffectAsset& reloaded : m_assets->ReloadChangedParticleEffects()) {
        m_world.Each<ParticleEmitter>([&](ecs::Entity /*entity*/, ParticleEmitter& emitter) {
            if (emitter.effect == reloaded.effect) {
                emitter.emission = reloaded.emission;
            }
        });
    }
}

animation::GroundProbe Scene::GroundUnder() const {
    return [this](const glm::vec3& from, float down) -> std::optional<animation::Ground> {
        const std::optional<physics::RayHit> hit = m_physics.CastRayAtLevel(from, glm::vec3(0.0f, -1.0f, 0.0f), down);
        return hit ? std::optional(animation::Ground{hit->position.y, hit->normal}) : std::nullopt;
    };
}

void Scene::PlaceForDrawing() {
    std::vector<std::pair<ecs::Entity, math::Transform>> moved;
    if (!m_physicsPaused) {
        m_world.Each<BetweenSteps, ecs::LocalTransform>(
            [&](ecs::Entity entity, const BetweenSteps& between, ecs::LocalTransform& transform) {
                math::Transform& now = transform;
                // Unless something else has put it elsewhere since, as a loaded game.
                if (between.before == between.after || !(now == between.after)) {
                    return;
                }
                moved.emplace_back(entity, now);
                now.translation = glm::mix(between.before.translation, between.after.translation, m_fixedAlpha);
                now.rotation = glm::slerp(between.before.rotation, between.after.rotation, m_fixedAlpha);
            });
    }
    // Hair follows what is drawn, not the steps between (ADR-0231).
    MoveHair(m_world, m_frameDelta, GroundUnder());
    ecs::PropagateTransforms(m_world);
    for (const auto& [entity, transform] : moved) {
        static_cast<math::Transform&>(m_world.Get<ecs::LocalTransform>(entity)) = transform;
    }
}

void Scene::Extract(renderer::SceneView& view) {
    DAI_PROFILE_SCOPE("scene::Extract");
#if DAI_DEV_TOOLS
    // Effect files edited while the game runs (ADR-0053).
    constexpr std::chrono::milliseconds kEffectCheckPeriod{500};
    if (const auto now = std::chrono::steady_clock::now(); now - m_effectsChecked >= kEffectCheckPeriod) {
        m_effectsChecked = now;
        ReloadChangedParticleEffects();
    }
#endif
    PlaceForDrawing();
    AnimateLights(m_world, m_lightClock, m_power);
    AdvanceDecalFlows(m_world, m_frameDelta);
    {
        // Cloths hang from where their entities are now, and move by the frame's time (ADR-0186): held still, as
        // the particles are, while the scene is paused.
        ClothEye eye;
        if (m_cinematic.has_value()) {
            const CameraKey key = CameraAt(m_cinematic->keys, m_cinematic->time, m_cinematic->path);
            const glm::vec3 toward = key.target - key.position;
            eye = {.position = key.position,
                   .forward = glm::dot(toward, toward) > 1e-8f ? glm::normalize(toward) : glm::vec3(0.0f)};
        } else if (const ecs::WorldTransform* camera = m_world.TryGet<ecs::WorldTransform>(m_activeCamera)) {
            eye = {.position = glm::vec3(camera->matrix[3]), .forward = -glm::normalize(glm::vec3(camera->matrix[2]))};
        }
        StepCloths(m_world, m_physics, m_atmosphere, eye, m_frameDelta, static_cast<float>(m_lightClock));
    }
    ExtractScene(m_world, view, m_activeCamera);
    // A camera cue has the camera, and a shake shakes whichever has it (ADR-0071).
    if (view.camera.has_value()) {
        if (m_cinematic.has_value()) {
            const CameraKey key = CameraAt(m_cinematic->keys, m_cinematic->time, m_cinematic->path);
            const glm::vec3 forward = key.target - key.position;
            if (const float length = glm::length(forward); length > 1e-4f) {
                // Straight up or down, world up tells nothing: the top of the picture is then towards -Z.
                const bool vertical = std::abs(forward.y) > 0.99999f * length;
                view.camera->view = glm::lookAt(key.position, key.target,
                                                vertical ? glm::vec3(0.0f, 0.0f, -1.0f) : glm::vec3(0.0f, 1.0f, 0.0f));
            }
            view.camera->aperture = key.aperture;
            view.camera->focusDistance = key.focus;
        }
        if (m_shakeTime > 0.0f && m_shakeLength > 0.0f) {
            // Handheld: two slow sines on each axis, fading out.
            const float left = m_shakeTime / m_shakeLength;
            const auto t = static_cast<float>(m_lightClock);
            const float amount = m_shake * m_shakeScale * left * glm::radians(1.5f);
            const float pitch = amount * (std::sin(t * 17.0f) + 0.5f * std::sin(t * 29.0f));
            const float yaw = amount * (std::sin(t * 13.0f + 1.0f) + 0.5f * std::sin(t * 23.0f));
            const glm::mat4 shake = glm::rotate(glm::rotate(glm::mat4(1.0f), pitch, glm::vec3(1.0f, 0.0f, 0.0f)), yaw,
                                                glm::vec3(0.0f, 1.0f, 0.0f));
            view.camera->view = shake * view.camera->view;
        }
    }
    view.atmosphere = m_atmosphere;
    view.timeStep = m_frameDelta;
    view.cut = std::exchange(m_cut, false);
    view.particleSpawns = std::move(m_bursts);
    m_bursts.clear();
    // Who sees the particles: the view's camera.
    m_emission.camera =
        view.camera.has_value() ? std::optional<glm::mat4>(glm::inverse(view.camera->view)) : std::nullopt;
    EmissionView emission = m_emission;
    if (view.camera.has_value() && view.camera->verticalFov.has_value()) {
        // A camera of its own field of view, top to bottom: across, as wide as 21:9 at most.
        emission.fieldOfView = 2.0f * std::atan(std::tan(*view.camera->verticalFov * 0.5f) * 21.0f / 9.0f);
    }
    EmitParticles(m_world, m_frameDelta, view.particleSpawns, emission);
    EmitWeather(m_world, m_frameDelta, view.particleSpawns, emission);
    ExtractEmitterLights(m_world, view);
    view.ripples.assign(m_ripples.begin(), m_ripples.end());
    // Decals that come and go, fading at the end of their lives (ADR-0060).
    for (const TransientDecal& transient : m_transientDecals) {
        renderer::Decal decal = transient.decal;
        const float left = transient.lifetime - transient.age;
        decal.opacity *= transient.fade > 0.0f ? std::clamp(left / transient.fade, 0.0f, 1.0f) : 1.0f;
        // One that spreads (ADR-0185) is as wide as its age makes it; its depth is its own.
        const float grown = DecalGrowth(transient.age, transient.grow, transient.from);
        decal.world[0] *= grown;
        decal.world[1] *= grown;
        view.decals.push_back(decal);
    }
    ExtractRibbons(m_world, m_frameDelta, view);
    UpdateLightning(m_world, m_frameDelta, view, emission, m_thunder);

    SyncSoundEmitters(m_world, m_sounds);
    SyncMovingAcoustics(m_world, m_sounds);
    if (view.camera.has_value()) {
        const glm::mat4 camera = glm::inverse(view.camera->view);
        m_sounds.SetListener(glm::vec3(camera[3]), glm::normalize(-glm::vec3(camera[2])),
                             glm::normalize(glm::vec3(camera[1])));
    }
    m_sounds.Update();
}

void Scene::PlaySequence(std::shared_ptr<const Sequence> sequence) {
    if (sequence != nullptr) {
        const bool acted = std::ranges::any_of(sequence->cues, [](const Cue& cue) { return IsForAnActor(cue.kind); });
        m_sequences.push_back({.sequence = std::move(sequence), .acted = acted, .ready = !acted});
    }
}

glm::vec4 Scene::Fade() const {
    // Eased in and out, as the camera's keys.
    const float t = m_fade.seconds > 0.0f ? std::clamp(m_fade.time / m_fade.seconds, 0.0f, 1.0f) : 1.0f;
    return {m_fade.color, glm::mix(m_fade.from, m_fade.to, t * t * (3.0f - 2.0f * t))};
}

std::optional<glm::vec3> Scene::CinematicPosition(float ahead) const {
    if (!m_cinematic.has_value()) {
        return std::nullopt;
    }
    return CameraAt(m_cinematic->keys, m_cinematic->time + ahead, m_cinematic->path).position;
}

std::optional<glm::vec3> Scene::CinematicTarget() const {
    if (!m_cinematic.has_value()) {
        return std::nullopt;
    }
    return CameraAt(m_cinematic->keys, m_cinematic->time, m_cinematic->path).target;
}

core::Result<void> Scene::PlaySequenceFile(std::string_view path) {
    auto found = m_sequenceFiles.find(path);
    if (found == m_sequenceFiles.end()) {
        const std::filesystem::path file = m_assetRoot / path;
        std::ifstream stream(file, std::ios::binary);
        if (!stream) {
            return core::MakeError(core::ErrorCode::NotFound, kModule,
                                   std::format("Missing sequence '{}'", file.generic_string()));
        }
        const std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
        DAI_TRY_ASSIGN(Sequence sequence, ParseSequence(text, path));
        found = m_sequenceFiles.emplace(std::string(path), std::make_shared<const Sequence>(std::move(sequence))).first;
    }
    PlaySequence(found->second);
    return {};
}

core::Result<const RagdollFile*> Scene::RagdollOf(std::string_view file) {
    auto found = m_ragdollFiles.find(file);
    if (found == m_ragdollFiles.end()) {
        const std::filesystem::path path = m_assetRoot / file;
        std::ifstream stream(path, std::ios::binary);
        if (!stream) {
            return core::MakeError(core::ErrorCode::NotFound, kModule,
                                   std::format("Missing ragdoll '{}'", path.generic_string()));
        }
        const std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
        DAI_TRY_ASSIGN(RagdollFile ragdoll, ParseRagdoll(text, file));
        found = m_ragdollFiles.emplace(std::string(file), std::move(ragdoll)).first;
    }
    return &found->second;
}

core::Result<void> Scene::StartRagdoll(ecs::Entity model, std::string_view file, const glm::vec3& velocity) {
    DAI_TRY_ASSIGN(const RagdollFile* ragdoll, RagdollOf(file));
    return scene::StartRagdoll(m_world, m_physics, model, *ragdoll, velocity);
}

core::Result<void> Scene::GiveFace(ecs::Entity model, std::string_view file) {
    const std::filesystem::path path = m_assetRoot / file;
    std::ifstream stream(path, std::ios::binary);
    if (!stream) {
        return core::MakeError(core::ErrorCode::NotFound, kModule,
                               std::format("Missing face '{}'", path.generic_string()));
    }
    const std::string text((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
    DAI_TRY_ASSIGN(const animation::FaceSet face, animation::ParseFace(text, file));
    if (!animation::GiveFace(m_world, model, face, NextSeed())) {
        return core::MakeError(core::ErrorCode::InvalidArgument, kModule,
                               std::format("'{}' needs a model with morph targets", file));
    }
    return {};
}

core::Result<void> Scene::StrikeBody(ecs::Entity model, std::string_view file, const glm::vec3& point,
                                     const glm::vec3& impulse) {
    DAI_TRY_ASSIGN(const RagdollFile* ragdoll, RagdollOf(file));
    return Strike(m_world, m_physics, model, *ragdoll, point, impulse);
}

core::Result<void> Scene::LetLimbHang(ecs::Entity model, std::string_view file, std::string_view bone) {
    DAI_TRY_ASSIGN(const RagdollFile* ragdoll, RagdollOf(file));
    return LetHang(m_world, m_physics, model, *ragdoll, bone);
}

ecs::Entity Scene::Named(std::string_view name) {
    ecs::Entity found;
    m_world.Each<NodeName>([&](ecs::Entity entity, const NodeName& node) {
        if (found.IsNull() && node.value == name) {
            found = entity;
        }
    });
    return found;
}

void Scene::UpdateTriggers() {
    std::vector<glm::vec3> activators;
    m_world.Each<TriggerActivator, ecs::WorldTransform>(
        [&](ecs::Entity, const TriggerActivator&, const ecs::WorldTransform& transform) {
            activators.emplace_back(transform.matrix[3]);
        });
    std::vector<std::string> fired;
    std::vector<std::string> near;
    m_world.Each<Trigger, ecs::WorldTransform>(
        [&](ecs::Entity entity, const Trigger& trigger, const ecs::WorldTransform& transform) {
            TriggerState& state = m_world.Has<TriggerState>(entity) ? m_world.Get<TriggerState>(entity)
                                                                    : m_world.Add<TriggerState>(entity);
            const glm::mat4 inverse = glm::inverse(transform.matrix);
            bool inside = false;
            const bool waits = trigger.enabled && !(trigger.once && state.fired);
            for (const glm::vec3& position : activators) {
                const glm::vec3 local = glm::vec3(inverse * glm::vec4(position, 1.0f));
                // What it shows is loaded before it is reached (ADR-0246).
                const glm::vec3 size(glm::length(transform.matrix[0]), glm::length(transform.matrix[1]),
                                     glm::length(transform.matrix[2]));
                const glm::vec3 off = glm::max(glm::abs(local) - 0.5f, glm::vec3(0.0f)) * size;
                if (waits && glm::length(off) < kPreparesWithin) {
                    near.push_back(trigger.sequence);
                }
                inside = inside || glm::all(glm::lessThanEqual(glm::abs(local), glm::vec3(0.5f)));
            }
            if (inside && !state.inside && trigger.enabled && !(trigger.once && state.fired)) {
                state.fired = true;
                fired.push_back(trigger.sequence);
            }
            state.inside = inside;
        });
    for (const std::string& sequence : near) {
        PrepareSequenceFile(sequence);
    }
    for (const std::string& sequence : fired) {
        DAI_LOG_INFO(kModule, "A trigger plays '{}'", sequence);
        if (const core::Result<void> played = PlaySequenceFile(sequence); !played) {
            DAI_LOG_WARNING(kModule, "Trigger: {}", core::Format(played.error()));
        }
    }
}

void Scene::RunSequences() {
    // Cues due this frame, in order.
    for (std::size_t index = 0; index < m_sequences.size(); ++index) {
        PlayingSequence& playing = m_sequences[index];
        if (!playing.ready) {
            playing.ready = PrepareCast(*playing.sequence);
            if (!playing.ready) {
                continue;
            }
        }
        playing.time += m_frameDelta;
        while (playing.next < playing.sequence->cues.size() &&
               playing.sequence->cues[playing.next].at <= playing.time) {
            const Cue cue = playing.sequence->cues[playing.next++];
            RunCue(cue);
        }
    }
    std::erase_if(m_sequences,
                  [](const PlayingSequence& playing) { return playing.next >= playing.sequence->cues.size(); });
    for (Moving& moving : m_moving) {
        moving.time = std::min(moving.time + m_frameDelta, moving.seconds);
        if (ecs::LocalTransform* transform = m_world.TryGet<ecs::LocalTransform>(moving.entity)) {
            const float t = moving.seconds > 0.0f ? moving.time / moving.seconds : 1.0f;
            transform->translation = glm::mix(moving.from, moving.to, t * t * (3.0f - 2.0f * t));
        }
    }
    std::erase_if(m_moving, [](const Moving& moving) { return moving.time >= moving.seconds; });
    if (m_cinematic.has_value()) {
        m_cinematic->time += m_frameDelta;
        // One that ends as another begins stays for the frame between them: a cut shows nothing else.
        const bool next = std::ranges::any_of(m_sequences, [this](const PlayingSequence& playing) {
            for (std::size_t cue = playing.next; cue < playing.sequence->cues.size(); ++cue) {
                if (playing.sequence->cues[cue].at > playing.time + m_frameDelta + kCutWithin) {
                    return false;
                }
                if (playing.sequence->cues[cue].kind == Cue::Kind::Camera) {
                    return true;
                }
            }
            return false;
        });
        if (m_cinematic->keys.empty() || (m_cinematic->time > m_cinematic->keys.back().at && !next)) {
            m_cinematic.reset();
            m_cut = true;
        }
    }
    UpdateCast();
    m_fade.time = std::min(m_fade.time + m_frameDelta, m_fade.seconds);
    m_shakeTime = std::max(m_shakeTime - m_frameDelta, 0.0f);
    for (Caption& caption : m_captions) {
        caption.age += m_frameDelta;
    }
    std::erase_if(m_captions, [](const Caption& caption) { return caption.age >= caption.seconds; });
}

void Scene::ShowCaption(Caption caption) {
    caption.age = 0.0f;
    if (const auto same = std::find_if(
            m_captions.begin(), m_captions.end(),
            [&](const Caption& shown) { return shown.text == caption.text && shown.speaker == caption.speaker; });
        same != m_captions.end()) {
        *same = std::move(caption);
        return;
    }
    if (m_captions.size() >= kMaxCaptions) {
        m_captions.erase(m_captions.begin());
    }
    m_captions.push_back(std::move(caption));
}

void Scene::RunCue(const Cue& cue) {
    const auto entityPosition = [this](ecs::Entity entity) -> std::optional<glm::vec3> {
        if (const ecs::WorldTransform* transform = m_world.TryGet<ecs::WorldTransform>(entity)) {
            return glm::vec3(transform->matrix[3]);
        }
        return std::nullopt;
    };
    switch (cue.kind) {
    case Cue::Kind::Power:
        m_power.Set(cue.name, cue.on, m_lightClock);
        break;
    case Cue::Kind::Light:
        if (Light* light = m_world.TryGet<Light>(Named(cue.name))) {
            light->enabled = cue.on;
        }
        break;
    case Cue::Kind::Sound: {
        const core::Result<audio::ClipHandle> clip = m_sounds.Load(cue.path);
        if (!clip) {
            DAI_LOG_WARNING(kModule, "Sequence: {}", core::Format(clip.error()));
            break;
        }
        const std::optional<glm::vec3> at = cue.name.empty() ? std::nullopt : entityPosition(Named(cue.name));
        m_sounds.Play(*clip, {.position = at, .volume = cue.volume, .ducking = cue.ducking});
        if (!cue.caption.empty()) {
            ShowCaption({.text = cue.caption, .position = at, .reach = at.has_value() ? 25.0f : 0.0f});
        }
        break;
    }
    case Cue::Kind::Particles: {
        const core::Result<ParticleEffectAsset> effect = m_assets->LoadParticleEffect(cue.path);
        const ecs::Entity entity = Named(cue.name);
        const std::optional<glm::vec3> at = entityPosition(entity);
        if (effect && at.has_value()) {
            // The effect's +Y is the entity's (ADR-0122): a hit on a wall sprays out of it.
            glm::vec3 up(0.0f, 1.0f, 0.0f);
            if (const ecs::WorldTransform* transform = m_world.TryGet<ecs::WorldTransform>(entity)) {
                const glm::vec3 turned = glm::mat3(transform->matrix) * up;
                if (const float length = glm::length(turned); length > 1e-6f) {
                    up = turned / length;
                }
            }
            SpawnParticles(effect->effect, *at, up, cue.count);
        } else if (!effect) {
            DAI_LOG_WARNING(kModule, "Sequence: {}", core::Format(effect.error()));
        }
        break;
    }
    case Cue::Kind::Move: {
        const ecs::Entity entity = Named(cue.name);
        if (const ecs::LocalTransform* transform = m_world.TryGet<ecs::LocalTransform>(entity)) {
            m_moving.push_back({entity, transform->translation, cue.position, cue.seconds, 0.0f});
        }
        break;
    }
    case Cue::Kind::Visible: {
        const ecs::Entity entity = Named(cue.name);
        if (m_world.IsAlive(entity)) {
            RayVisibility& visibility = m_world.Has<RayVisibility>(entity) ? m_world.Get<RayVisibility>(entity)
                                                                           : m_world.Add<RayVisibility>(entity);
            visibility = {cue.on, cue.on, cue.on, cue.on};
        }
        break;
    }
    case Cue::Kind::Shake:
        m_shake = std::max(cue.strength, 0.0f);
        m_shakeLength = std::max(cue.seconds, 0.01f);
        m_shakeTime = m_shakeLength;
        break;
    case Cue::Kind::Fade:
        // From where the fade is now, so that a fade cut short turns back without a jump.
        m_fade = {cue.color, Fade().a, cue.strength, std::max(cue.seconds, 0.0f), 0.0f};
        break;
    case Cue::Kind::Camera:
        m_cinematic = Cinematic{cue.keys, cue.cameraPath, 0.0f};
        m_cut = true;
        break;
    case Cue::Kind::Mix:
        m_sounds.SetSnapshot(cue.mix, cue.seconds);
        break;
    case Cue::Kind::Event:
        m_events.push_back(cue.name);
        break;
    case Cue::Kind::Ride: {
        // Among movers only, as below (ADR-0218).
        ecs::Entity mover;
        m_world.Each<NodeName, Mover>([&](ecs::Entity named, const NodeName& node, const Mover&) {
            if (mover.IsNull() && node.value == cue.name) {
                mover = named;
            }
        });
        if (!(cue.on ? SendMover(m_world, mover, cue.stop) : HaltMover(m_world, mover))) {
            DAI_LOG_WARNING(kModule, "Sequence: '{}' is no mover, or has no stop {}", cue.name, cue.stop);
        }
        break;
    }
    case Cue::Kind::Subtitle:
        ShowCaption({.text = cue.caption, .speaker = cue.name, .seconds = cue.seconds});
        break;
    case Cue::Kind::Blast: {
        // From where the entity is (ADR-0127).
        const ecs::Entity entity = Named(cue.name);
        if (m_world.IsAlive(entity)) {
            ecs::PropagateTransforms(m_world);
            Blast(glm::vec3(m_world.Get<ecs::WorldTransform>(entity).matrix[3]), cue.radius, cue.strength);
        }
        break;
    }
    case Cue::Kind::Ragdoll: {
        // ADR-0132: the model the entity places, with the ragdoll file beside it.
        const ecs::Entity entity = Named(cue.name);
        const ModelInstance* placed = entity.IsNull() ? nullptr : m_world.TryGet<ModelInstance>(entity);
        if (placed == nullptr || placed->model == nullptr || !placed->model->path.ends_with(".gltf")) {
            DAI_LOG_WARNING(kModule, "Sequence: '{}' places no model to turn into a ragdoll", cue.name);
            break;
        }
        const std::string& model = placed->model->path;
        const std::string file = model.substr(0, model.size() - 5) + ".ragdoll.json";
        if (const core::Result<void> fell = StartRagdoll(placed->root, file, cue.vector); !fell) {
            DAI_LOG_WARNING(kModule, "Sequence: '{}' cannot fall: {}", cue.name, core::Format(fell.error()));
        }
        break;
    }
    case Cue::Kind::Act:
    case Cue::Kind::Walk:
    case Cue::Kind::Turn:
    case Cue::Kind::Look:
    case Cue::Kind::Say:
    case Cue::Kind::Wear:
    case Cue::Kind::Take:
    case Cue::Kind::Put:
        RunActorCue(cue, false);
        break;
    case Cue::Kind::Impulse:
    case Cue::Kind::Release:
    case Cue::Kind::Break:
    case Cue::Kind::Motor:
    case Cue::Kind::Shot: {
        // A shot at something that is no loose object, such as a zombie, aims at a point in its frame (ADR-0131).
        if (cue.kind == Cue::Kind::Shot) {
            bool loose = false;
            m_world.Each<NodeName, RigidBody>(
                [&](ecs::Entity, const NodeName& node, const RigidBody&) { loose = loose || node.value == cue.name; });
            const ecs::Entity target = loose ? ecs::Entity{} : Named(cue.name);
            ecs::PropagateTransforms(m_world);
            if (const auto* placed = target.IsNull() ? nullptr : m_world.TryGet<ecs::WorldTransform>(target)) {
                m_shots.push_back({cue.position, glm::vec3(placed->matrix * glm::vec4(cue.point, 1.0f)), cue.path});
                break;
            }
        }
        // Among loose objects only: a model's node may have the same name.
        ecs::Entity entity;
        m_world.Each<NodeName, RigidBody>([&](ecs::Entity named, const NodeName& node, const RigidBody&) {
            if (entity.IsNull() && node.value == cue.name) {
                entity = named;
            }
        });
        const RigidBody* body = entity.IsNull() ? nullptr : m_world.TryGet<RigidBody>(entity);
        if (body == nullptr) {
            DAI_LOG_WARNING(kModule, "Sequence: '{}' is no loose object to {}", cue.name, CueKindName(cue.kind));
            break;
        }
        if (cue.kind == Cue::Kind::Impulse) {
            const glm::vec3 point = m_physics.BodyPosition(body->body) + m_physics.BodyRotation(body->body) * cue.point;
            m_physics.ReleaseBody(body->body);
            m_physics.AddImpulseAt(body->body, cue.vector, point);
        } else if (cue.kind == Cue::Kind::Release) {
            m_physics.ReleaseBody(body->body);
        } else if (cue.kind == Cue::Kind::Shot) {
            // The game casts the shot, from where it is fired through this point (ADR-0129).
            const glm::vec3 point = m_physics.BodyPosition(body->body) + m_physics.BodyRotation(body->body) * cue.point;
            m_shots.push_back({cue.position, point, cue.path});
        } else {
            const Joints* joints = m_world.TryGet<Joints>(entity);
            if (joints == nullptr || cue.joint >= joints->handles.size()) {
                DAI_LOG_WARNING(kModule, "Sequence: '{}' has no joint {}", cue.name, cue.joint);
            } else if (cue.kind == Cue::Kind::Break) {
                m_physics.BreakJoint(joints->handles[cue.joint]);
            } else {
                m_physics.SetJointMotor(joints->handles[cue.joint], cue.motor);
            }
        }
        break;
    }
    }
}

void Scene::SpawnDecal(const DecalSpawn& spawn) {
    if (spawn.albedo.IsNull()) {
        return;
    }
    // A frame on the surface: Z out of it, the image along the way it was thrown, or turned by a random angle.
    const glm::mat3 frame = DecalFrame(spawn.normal, spawn.along, DecalRandom() * 6.2831853f);
    // The box projects along its -Z, which points into the surface.
    glm::mat4 world(1.0f);
    world[0] = glm::vec4(frame[0] * spawn.size, 0.0f);
    world[1] = glm::vec4(frame[1] * spawn.size, 0.0f);
    world[2] = glm::vec4(frame[2] * spawn.depth, 0.0f);
    world[3] = glm::vec4(spawn.position, 1.0f);
    if (m_transientDecals.size() >= kMaxTransientDecals) {
        m_transientDecals.pop_front();
    }
    m_transientDecals.push_back({.decal = {.world = world,
                                           .albedo = spawn.albedo,
                                           .normal = spawn.normalMap,
                                           .color = spawn.color,
                                           .roughness = spawn.roughness,
                                           .metallic = spawn.metallic,
                                           .angleFade = 0.2f},
                                 .lifetime = spawn.lifetime,
                                 .fade = spawn.fade,
                                 .grow = spawn.grow,
                                 .from = spawn.from});
}

float Scene::DecalRandom() {
    m_decalSeed = m_decalSeed * 1664525U + 1013904223U;
    return static_cast<float>(m_decalSeed >> 8U) / static_cast<float>(1U << 24U);
}

void Scene::LeaveMarks(std::span<const renderer::ParticleHit> hits) {
    for (const renderer::ParticleHit& hit : hits) {
        const ParticleHitDecal* mark = m_assets->HitDecalOf(hit.effect);
        if (mark == nullptr || mark->image.IsNull() || DecalRandom() >= mark->chance) {
            continue;
        }
        // Drops that land together are one stain: no mark where one of the same image already is.
        std::vector<glm::vec3> same;
        for (const TransientDecal& transient : m_transientDecals) {
            if (transient.decal.albedo == mark->image) {
                same.emplace_back(transient.decal.world[3]);
            }
        }
        if (mark->spacing > 0.0f && !ClearOfMarks(same, hit.position, mark->spacing)) {
            continue;
        }
        // And only so many of them: the oldest makes room.
        if (same.size() >= mark->most) {
            const auto oldest = std::ranges::find_if(m_transientDecals, [mark](const TransientDecal& transient) {
                return transient.decal.albedo == mark->image;
            });
            m_transientDecals.erase(oldest);
        }
        SpawnDecal({.position = hit.position,
                    .normal = hit.normal,
                    .size = glm::mix(mark->size.x, mark->size.y, DecalRandom()),
                    .depth = 0.12f,
                    .albedo = mark->image,
                    .roughness = mark->roughness,
                    .lifetime = mark->lifetime,
                    .fade = mark->fade});
    }
}

void Scene::AddRipple(const glm::vec3& position, float strength) {
    if (m_ripples.size() >= 16) {
        m_ripples.pop_front();
    }
    m_ripples.push_back({.position = position, .age = 0.0f, .strength = strength});
}

} // namespace daidalos::scene
