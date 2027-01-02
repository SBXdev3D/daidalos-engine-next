// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Level.hpp>
#include <daidalos/scene/Scene.hpp>

#include <algorithm>
#include <format>
#include <fstream>
#include <iterator>
#include <set>

// The characters a sequence has (ADR-0246): who plays them, what stands in for them, and the game that has them back.
namespace daidalos::scene {

namespace {

constexpr std::string_view kModule = "scene";
/// A model that stood in for a character is let go that many seconds after a scene last wanted it.
constexpr float kLetGoAfter = 5.0f;

core::Result<std::string> ReadText(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        return core::MakeError(core::ErrorCode::NotFound, kModule, std::format("Missing '{}'", file.generic_string()));
    }
    return std::string((std::istreambuf_iterator<char>(stream)), std::istreambuf_iterator<char>());
}

/// A file beside another, its last ending replaced.
std::string Beside(const std::string& file, std::string_view ending) {
    const std::size_t dot = file.rfind('.');
    const std::size_t slash = file.rfind('/');
    const bool ends = dot != std::string::npos && (slash == std::string::npos || dot > slash);
    return (ends ? file.substr(0, dot) : file) + std::string(ending);
}

/// Whether a cue changes the level, and not only what is seen or heard as it plays: a scene that is skipped does the
/// first all the same.
bool Lasts(Cue::Kind kind) {
    switch (kind) {
    case Cue::Kind::Sound:
    case Cue::Kind::Particles:
    case Cue::Kind::Shake:
    case Cue::Kind::Camera:
    case Cue::Kind::Subtitle:
    case Cue::Kind::Fade:
        return false;
    default:
        return true;
    }
}

} // namespace

bool Scene::InCinematic() const {
    if (m_cinematic.has_value()) {
        return true;
    }
    return std::ranges::any_of(m_cast, [this](const CastMember& member) {
        const Role* role = m_world.TryGet<Role>(member.role);
        return role != nullptr && role->played;
    });
}

bool Scene::OnStage(ecs::Entity character) const {
    return !character.IsNull() && std::ranges::any_of(m_cast, [character](const CastMember& member) {
        return member.role == character || member.entity == character;
    });
}

ecs::Entity Scene::RoleNamed(std::string_view name) {
    ecs::Entity found;
    m_world.Each<Role>([&](ecs::Entity entity, const Role& role) {
        if (found.IsNull() && !role.name.empty() && role.name == name) {
            found = entity;
        }
    });
    return found;
}

void Scene::PrepareSequenceFile(std::string_view path) {
    if (std::ranges::find(m_prepared, path) == m_prepared.end()) {
        m_prepared.emplace_back(path);
        // One that cannot be read says so when it is played.
        if (!m_sequenceFiles.contains(path)) {
            if (const core::Result<std::string> text = ReadText(m_assetRoot / path)) {
                if (core::Result<Sequence> sequence = ParseSequence(*text, path)) {
                    m_sequenceFiles.emplace(std::string(path), std::make_shared<const Sequence>(std::move(*sequence)));
                }
            }
        }
    }
    if (const auto found = m_sequenceFiles.find(path); found != m_sequenceFiles.end()) {
        static_cast<void>(PrepareCast(*found->second));
    }
}

bool Scene::PrepareCast(const Sequence& sequence) {
    bool ready = true;
    std::set<std::string_view> asked;
    for (const Cue& cue : sequence.cues) {
        if (!IsForAnActor(cue.kind) || !asked.insert(cue.name).second) {
            continue;
        }
        const ecs::Entity character = RoleNamed(cue.name);
        const Role* role = character.IsNull() ? nullptr : m_world.TryGet<Role>(character);
        if (role == nullptr || role->model.empty()) {
            continue;
        }
        auto found = m_standIns.find(role->model);
        if (found == m_standIns.end()) {
            found = m_standIns.emplace(role->model, std::make_shared<StandIn>()).first;
            if (m_workers != nullptr) {
                m_assets->LoadModelAsync(role->model, *m_workers,
                                         [state = found->second](const core::Result<const Model*>& model) {
                                             // One that cannot be loaded says so as it comes on stage.
                                             if (!model) {
                                                 DAI_LOG_WARNING(kModule, "{}", core::Format(model.error()));
                                             }
                                             state->loaded = true;
                                         });
            } else {
                found->second->loaded = true;
            }
        }
        found->second->unused = 0.0f;
        ready = ready && found->second->loaded;
    }
    return ready;
}

Around Scene::AroundActors() {
    return {.way =
                [this](const glm::vec3& from, const glm::vec3& to) {
                    // As if every door were open: a scene opens those on its way.
                    return m_navigation.has_value() ? m_navigation->FindPathThroughDoors(from, to)
                                                    : std::vector<glm::vec3>{};
                },
            .ground = GroundUnder(),
            .physics = &m_physics};
}

Actor* Scene::ActorOf(std::string_view name) {
    for (const CastMember& member : m_cast) {
        if (member.name == name) {
            return m_world.TryGet<Actor>(member.entity);
        }
    }
    CastMember member{.name = std::string(name), .role = RoleNamed(name)};
    member.entity = member.role.IsNull() ? Named(name) : member.role;
    if (member.role.IsNull() && m_world.Has<Role>(member.entity)) {
        member.role = member.entity;
    }
    const auto refuse = [&name](std::string_view why) {
        DAI_LOG_WARNING(kModule, "Sequence: '{}' cannot act: {}", name, why);
        return nullptr;
    };
    if (member.entity.IsNull()) {
        return refuse("there is nobody of that name");
    }
    const Role* role = member.role.IsNull() ? nullptr : m_world.TryGet<Role>(member.role);
    if (role != nullptr && !role->model.empty()) {
        // Another model stands in for it, where it is.
        const core::Result<const Model*> model = m_assets->LoadModel(role->model);
        if (!model) {
            return refuse(core::Format(model.error()));
        }
        const core::Result<ecs::Entity> root = Instantiate(m_world, **model);
        if (!root) {
            return refuse(core::Format(root.error()));
        }
        member.standIn = role->model;
        member.entity = m_world.Create();
        ecs::LocalTransform at;
        if (role->place) {
            static_cast<math::Transform&>(at) = role->place();
        }
        m_world.Add<ecs::LocalTransform>(member.entity, at);
        m_world.Add<ModelInstance>(member.entity, *model, *root);
        static_cast<void>(m_world.SetParent(*root, member.entity));
    }
    const auto leave = [&](std::string_view why) {
        if (!member.standIn.empty()) {
            m_world.Destroy(member.entity);
        }
        return refuse(why);
    };
    const ModelInstance* placed = m_world.TryGet<ModelInstance>(member.entity);
    if (placed == nullptr || placed->model == nullptr) {
        return leave("it places no model");
    }
    // One file for all the models of somebody, in their folder.
    const std::string file = (std::filesystem::path(placed->model->path).parent_path() / "actor.json").generic_string();
    const core::Result<std::string> text = ReadText(m_assetRoot / file);
    if (!text) {
        return leave(core::Format(text.error()));
    }
    const core::Result<ActorRig> rig = ParseActor(*text, file);
    if (!rig) {
        return leave(core::Format(rig.error()));
    }
    const ecs::Entity root = placed->root;
    if (!rig->face.empty() && !m_world.Has<animation::Face>(root)) {
        const std::string face = (std::filesystem::path(file).parent_path() / rig->face).generic_string();
        if (const core::Result<void> given = GiveFace(root, face); !given) {
            DAI_LOG_WARNING(kModule, "'{}': {}", name, core::Format(given.error()));
        }
    }
    std::optional<Actor> actor = Actor::Make(m_world, member.entity, root, *rig, NextSeed());
    if (!actor) {
        return leave(std::format("its model lacks a clip or a bone of '{}'", file));
    }
    if (role = member.role.IsNull() ? nullptr : m_world.TryGet<Role>(member.role); role != nullptr && role->taken) {
        role->taken();
    }
    DAI_LOG_INFO(kModule, "'{}' is on stage{}", name, member.standIn.empty() ? "" : ", played by " + member.standIn);
    m_cast.push_back(member);
    return &m_world.Add<Actor>(member.entity, std::move(*actor));
}

void Scene::RunActorCue(const Cue& cue, bool skipped) {
    Actor* actor = ActorOf(cue.name);
    if (actor == nullptr) {
        return;
    }
    const auto aim = [&]() -> std::optional<Aim> {
        if (cue.target.empty()) {
            return Aim{.point = cue.position};
        }
        // Who acts is looked at where the scene has them.
        for (const CastMember& member : m_cast) {
            if (member.name == cue.target) {
                return Aim{.entity = member.entity};
            }
        }
        ecs::Entity at = RoleNamed(cue.target);
        at = at.IsNull() ? Named(cue.target) : at;
        if (at.IsNull()) {
            DAI_LOG_WARNING(kModule, "Sequence: '{}' finds no '{}'", cue.name, cue.target);
            return std::nullopt;
        }
        return Aim{.entity = at};
    };
    const Actor::Hand hand = cue.left ? Actor::Hand::Left : Actor::Hand::Right;
    switch (cue.kind) {
    case Cue::Kind::Act:
        if (skipped && !cue.path.empty() && !cue.loop && !cue.hold) {
            break; // It would be over.
        }
        if (!actor->Play(m_world, {.clip = cue.path,
                                   .blend = cue.seconds,
                                   .speed = cue.speed,
                                   .upper = cue.upper,
                                   .loop = cue.loop,
                                   .hold = cue.hold})) {
            DAI_LOG_WARNING(kModule, "Sequence: '{}' has no clip '{}'", cue.name, cue.path);
        }
        break;
    case Cue::Kind::Walk:
        actor->WalkTo(cue.position, cue.speed);
        break;
    case Cue::Kind::Turn:
        if (const std::optional<Aim> at = aim()) {
            actor->TurnTo(*at);
        }
        break;
    case Cue::Kind::Look:
        actor->LookAt(cue.on ? aim() : std::nullopt);
        break;
    case Cue::Kind::Say: {
        if (skipped) {
            break;
        }
        std::shared_ptr<const animation::LipTrack> lips;
        const std::string file = Beside(cue.path, ".lips.json");
        if (const core::Result<std::string> text = ReadText(m_assetRoot / file)) {
            if (core::Result<animation::LipTrack> read = animation::ParseLips(*text, file)) {
                lips = std::make_shared<const animation::LipTrack>(std::move(*read));
            } else {
                DAI_LOG_WARNING(kModule, "Sequence: {}", core::Format(read.error()));
            }
        }
        actor->Say(std::move(lips), cue.seconds, cue.expression);
        // A line not recorded yet is read all the same.
        const auto member = std::ranges::find(m_cast, cue.name, &CastMember::name);
        if (const core::Result<audio::ClipHandle> clip = m_sounds.Load(cue.path)) {
            m_sounds.Stop(member->voice);
            member->voice = m_sounds.Play(
                *clip, {.position = actor->Head(), .volume = cue.volume, .minDistance = 2.0f, .ducking = cue.ducking});
        } else {
            DAI_LOG_WARNING(kModule, "Sequence: {}", core::Format(clip.error()));
        }
        if (!cue.caption.empty()) {
            ShowCaption({.text = cue.caption, .speaker = cue.target, .seconds = cue.seconds});
        }
        break;
    }
    case Cue::Kind::Wear:
        actor->Wear(cue.expression, cue.strength, cue.seconds);
        break;
    case Cue::Kind::Take:
        if (const ecs::Entity thing = Named(cue.target); !thing.IsNull()) {
            actor->Take(hand, thing, cue.seconds);
        } else {
            DAI_LOG_WARNING(kModule, "Sequence: '{}' finds no '{}' to take", cue.name, cue.target);
        }
        break;
    case Cue::Kind::Put:
        actor->Put(hand, cue.position, cue.seconds);
        break;
    default:
        break;
    }
    if (skipped) {
        actor->Finish(m_world, AroundActors());
    }
}

void Scene::StopCinematic() {
    m_cinematic.reset();
    m_fade = {};
    bool acted = false;
    // A sequence played by a cue of one that ends has its own time: only those there now end.
    std::vector<PlayingSequence> ended;
    for (PlayingSequence& playing : m_sequences) {
        if (playing.acted) {
            ended.push_back(std::exchange(playing, {}));
        }
    }
    std::erase_if(m_sequences, [](const PlayingSequence& playing) { return playing.sequence == nullptr; });
    for (const PlayingSequence& playing : ended) {
        acted = true;
        for (std::size_t next = playing.next; next < playing.sequence->cues.size(); ++next) {
            const Cue& cue = playing.sequence->cues[next];
            if (IsForAnActor(cue.kind)) {
                RunActorCue(cue, true);
            } else if (Lasts(cue.kind)) {
                RunCue(cue);
            }
        }
    }
    if (!acted && m_cast.empty()) {
        return;
    }
    const Around around = AroundActors();
    for (const CastMember& member : m_cast) {
        m_sounds.Stop(member.voice);
        if (Actor* actor = m_world.TryGet<Actor>(member.entity)) {
            actor->Finish(m_world, around);
        }
    }
    for (Moving& moving : m_moving) {
        moving.time = moving.seconds;
    }
    std::erase_if(m_captions, [](const Caption& caption) { return !caption.speaker.empty(); });
    m_cut = true;
}

void Scene::UpdateCast() {
    for (CastMember& member : m_cast) {
        const Actor* actor = m_world.TryGet<Actor>(member.entity);
        const Role* role = member.role.IsNull() ? nullptr : m_world.TryGet<Role>(member.role);
        if (actor == nullptr) {
            member.name.clear(); // Its entity is gone.
            continue;
        }
        if (const auto standIn = m_standIns.find(member.standIn); standIn != m_standIns.end()) {
            standIn->second->unused = 0.0f;
        }
        if (m_sounds.IsPlaying(member.voice)) {
            m_sounds.SetPosition(member.voice, actor->Head());
        }
        const math::Transform feet = actor->Feet();
        if (role != nullptr && role->moved) {
            role->moved(feet);
        }
        // Its scene is over once no cue is left for it, it has done what it was told, and no camera shows it.
        const bool wanted = std::ranges::any_of(m_sequences, [&member](const PlayingSequence& playing) {
            return playing.acted &&
                   std::any_of(playing.sequence->cues.begin() + static_cast<std::ptrdiff_t>(playing.next),
                               playing.sequence->cues.end(),
                               [&member](const Cue& cue) { return IsForAnActor(cue.kind) && cue.name == member.name; });
        });
        // One that the game does not move stays as the scene left it, and acts again in the next.
        if (role == nullptr || wanted || actor->Busy() || m_cinematic.has_value()) {
            continue;
        }
        DAI_LOG_INFO(kModule, "'{}' is the game's again", member.name);
        if (member.standIn.empty()) {
            m_world.Remove<Actor>(member.entity);
        } else {
            m_world.Destroy(member.entity);
        }
        if (role = m_world.TryGet<Role>(member.role); role != nullptr && role->given) {
            role->given(feet);
        }
        member.name.clear();
    }
    std::erase_if(m_cast, [](const CastMember& member) { return member.name.empty(); });

    for (auto standIn = m_standIns.begin(); standIn != m_standIns.end();) {
        standIn->second->unused += m_frameDelta;
        if (!standIn->second->loaded || standIn->second->unused < kLetGoAfter) {
            ++standIn;
            continue;
        }
        // Not one that the level places too.
        bool placed = false;
        m_world.Each<ModelInstance>([&](ecs::Entity, const ModelInstance& instance) {
            placed = placed || (instance.model != nullptr && instance.model->path == standIn->first);
        });
        if (!placed) {
            m_assets->Release(standIn->first);
        }
        standIn = m_standIns.erase(standIn);
    }
}

} // namespace daidalos::scene
