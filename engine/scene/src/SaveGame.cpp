// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Level.hpp>
#include <daidalos/scene/SaveGame.hpp>
#include <daidalos/scene/Scene.hpp>
#include <daidalos/scene/Systems.hpp>

#include <charconv>
#include <cmath>
#include <format>
#include <fstream>
#include <sstream>

namespace daidalos::scene {

namespace {

constexpr std::string_view kModule = "scene";
constexpr std::string_view kHeader = "daidalos-save ";

// A loose object that settled as the level began is as the level made it: a centimeter and a degree.
constexpr float kSettledDistance = 0.01f;
constexpr float kSettledDot = 0.99996f; // The cosine of half a degree, the half angle of a quaternion.

// How the level made an entity: what a save keeps is what differs.
struct MadeAs {
    glm::vec3 translation{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    std::optional<bool> light;
    std::optional<bool> seen;
    std::optional<bool> fired;
    std::optional<float> wetness;
};

MadeAs StateOf(ecs::World& world, ecs::Entity entity, const ecs::LocalTransform& transform) {
    MadeAs state{.translation = transform.translation, .rotation = transform.rotation};
    if (const Light* light = world.TryGet<Light>(entity)) {
        state.light = light->enabled;
    }
    if (const RayVisibility* visibility = world.TryGet<RayVisibility>(entity)) {
        state.seen = visibility->camera;
    }
    if (const TriggerState* trigger = world.TryGet<TriggerState>(entity)) {
        state.fired = trigger->fired;
    }
    if (const WetVolume* wet = world.TryGet<WetVolume>(entity)) {
        state.wetness = wet->wetness;
    }
    return state;
}

// Whether an entity is still where the level put it.
bool InPlace(ecs::World& world, ecs::Entity entity, const MadeAs& now, const MadeAs& made) {
    if (world.Has<RigidBody>(entity)) {
        return glm::distance(now.translation, made.translation) < kSettledDistance &&
               std::abs(glm::dot(now.rotation, made.rotation)) > kSettledDot;
    }
    return now.translation == made.translation && now.rotation == made.rotation;
}

std::optional<std::vector<double>> Numbers(std::string_view text) {
    std::vector<double> numbers;
    while (!text.empty()) {
        while (!text.empty() && text.front() == ' ') {
            text.remove_prefix(1);
        }
        if (text.empty()) {
            break;
        }
        double value = 0.0;
        const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
        if (error != std::errc{}) {
            return std::nullopt;
        }
        numbers.push_back(value);
        text.remove_prefix(static_cast<std::size_t>(end - text.data()));
    }
    return numbers;
}

// The key every saved entity goes by: its level id, or its save key.
std::optional<std::string> EntityKey(ecs::World& world, ecs::Entity entity) {
    if (const SaveKey* key = world.TryGet<SaveKey>(entity)) {
        return "keyed." + key->value;
    }
    if (const LevelEntityId* id = world.TryGet<LevelEntityId>(entity)) {
        return std::format("entity.{}", id->value);
    }
    return std::nullopt;
}

} // namespace

void SaveData::Put(std::string_view key, double value) {
    m_values.insert_or_assign(std::string(key), std::format("{}", value));
}

void SaveData::Put(std::string_view key, bool value) {
    m_values.insert_or_assign(std::string(key), value ? "true" : "false");
}

void SaveData::Put(std::string_view key, std::string_view value) {
    // Text is quoted, so that it is never read as a number; a line holds it whole.
    std::string quoted = "\"";
    for (const char c : value) {
        quoted += c == '\n' ? ' ' : c;
    }
    m_values.insert_or_assign(std::string(key), quoted + "\"");
}

void SaveData::Put(std::string_view key, const glm::vec3& value) {
    m_values.insert_or_assign(std::string(key), std::format("{} {} {}", value.x, value.y, value.z));
}

void SaveData::Put(std::string_view key, const glm::quat& value) {
    m_values.insert_or_assign(std::string(key), std::format("{} {} {} {}", value.w, value.x, value.y, value.z));
}

const std::string* SaveData::Find(std::string_view key) const {
    const auto found = m_values.find(key);
    if (found == m_values.end()) {
        return nullptr;
    }
    m_read.insert(found->first);
    return &found->second;
}

std::vector<std::string> SaveData::Unread() const {
    std::vector<std::string> keys;
    for (const auto& [key, value] : m_values) {
        if (!m_read.contains(key)) {
            keys.push_back(key);
        }
    }
    return keys;
}

void SaveData::Rename(const std::function<std::optional<std::string>(std::string_view key)>& name) {
    std::map<std::string, std::string, std::less<>> renamed;
    for (auto& [key, value] : m_values) {
        if (std::optional<std::string> now = name(key)) {
            renamed.insert_or_assign(std::move(*now), std::move(value));
        }
    }
    m_values = std::move(renamed);
    m_read.clear();
}

void SaveData::RenameNew(const std::map<std::string, std::string, std::less<>>& names) {
    std::set<std::string, std::less<>> renamed;
    for (const std::string& name : m_new) {
        const auto found = names.find(name);
        renamed.insert(found != names.end() ? found->second : name);
    }
    m_new = std::move(renamed);
}

std::optional<double> SaveData::Number(std::string_view key) const {
    const std::string* found = Find(key);
    if (found == nullptr) {
        return std::nullopt;
    }
    const std::optional<std::vector<double>> numbers = Numbers(*found);
    return numbers.has_value() && numbers->size() == 1 ? std::optional<double>(numbers->front()) : std::nullopt;
}

std::optional<bool> SaveData::Flag(std::string_view key) const {
    const std::string* found = Find(key);
    if (found == nullptr || (*found != "true" && *found != "false")) {
        return std::nullopt;
    }
    return *found == "true";
}

std::optional<std::string> SaveData::Text(std::string_view key) const {
    const std::string* found = Find(key);
    if (found == nullptr || found->size() < 2 || found->front() != '"' || found->back() != '"') {
        return std::nullopt;
    }
    return found->substr(1, found->size() - 2);
}

std::optional<glm::vec3> SaveData::Vector(std::string_view key) const {
    const std::string* found = Find(key);
    if (found == nullptr) {
        return std::nullopt;
    }
    const std::optional<std::vector<double>> numbers = Numbers(*found);
    if (!numbers.has_value() || numbers->size() != 3) {
        return std::nullopt;
    }
    return glm::vec3((*numbers)[0], (*numbers)[1], (*numbers)[2]);
}

std::optional<glm::quat> SaveData::Rotation(std::string_view key) const {
    const std::string* found = Find(key);
    if (found == nullptr) {
        return std::nullopt;
    }
    const std::optional<std::vector<double>> numbers = Numbers(*found);
    if (!numbers.has_value() || numbers->size() != 4) {
        return std::nullopt;
    }
    return glm::quat(static_cast<float>((*numbers)[0]), static_cast<float>((*numbers)[1]),
                     static_cast<float>((*numbers)[2]), static_cast<float>((*numbers)[3]));
}

bool SaveData::Has(std::string_view key) const {
    return Find(key) != nullptr;
}

std::vector<std::string> SaveData::Keys(std::string_view prefix) const {
    std::vector<std::string> keys;
    for (auto found = m_values.lower_bound(prefix); found != m_values.end() && found->first.starts_with(prefix);
         ++found) {
        keys.push_back(found->first);
    }
    return keys;
}

std::string SaveData::Write() const {
    std::string text = std::format("{}{}\n", kHeader, kSaveFormat);
    for (const auto& [key, value] : m_values) {
        text += std::format("{} = {}\n", key, value);
    }
    return text;
}

core::Result<SaveData> SaveData::Parse(std::string_view text) {
    SaveData data;
    std::size_t lineNumber = 0;
    bool headed = false;
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        if (line.empty()) {
            continue;
        }
        if (!headed) {
            const std::optional<std::vector<double>> format =
                line.starts_with(kHeader) ? Numbers(line.substr(kHeader.size())) : std::nullopt;
            if (!format.has_value() || format->size() != 1 || format->front() < 1.0) {
                return core::MakeError(core::ErrorCode::ParseError, kModule, "Not a saved game");
            }
            if (format->front() > kSaveFormat) {
                return core::MakeError(core::ErrorCode::NotSupported, kModule,
                                       std::format("Saved by a newer build: format {}, and this one reads up to {}",
                                                   format->front(), kSaveFormat));
            }
            data.m_format = static_cast<int>(format->front());
            headed = true;
            continue;
        }
        const std::size_t equals = line.find(" = ");
        if (equals == std::string_view::npos || equals == 0) {
            return core::MakeError(core::ErrorCode::ParseError, kModule,
                                   std::format("Saved game, line {}: not \"key = value\"", lineNumber));
        }
        data.m_values.insert_or_assign(std::string(line.substr(0, equals)), std::string(line.substr(equals + 3)));
    }
    if (!headed) {
        return core::MakeError(core::ErrorCode::ParseError, kModule, "Not a saved game");
    }
    return data;
}

core::Result<void> WriteSave(const std::filesystem::path& file, const SaveData& data) {
    std::error_code error;
    if (file.has_parent_path()) {
        std::filesystem::create_directories(file.parent_path(), error);
    }
    std::filesystem::path temporary = file;
    temporary += ".writing";
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        stream << data.Write();
        if (!stream) {
            return core::MakeError(core::ErrorCode::IoError, kModule,
                                   std::format("Cannot write '{}'", temporary.generic_string()));
        }
    }
    std::filesystem::rename(temporary, file, error);
    if (error) {
        return core::MakeError(core::ErrorCode::IoError, kModule,
                               std::format("Cannot replace '{}': {}", file.generic_string(), error.message()));
    }
    return {};
}

core::Result<SaveData> ReadSave(const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        return core::MakeError(core::ErrorCode::NotFound, kModule,
                               std::format("No saved game at '{}'", file.generic_string()));
    }
    std::stringstream buffer;
    buffer << stream.rdbuf();
    return SaveData::Parse(buffer.str());
}

void RememberAsMade(Scene& scene) {
    ecs::World& world = scene.World();
    std::vector<std::pair<ecs::Entity, MadeAs>> made;
    world.Each<ecs::LocalTransform>([&](ecs::Entity entity, const ecs::LocalTransform& transform) {
        if (EntityKey(world, entity).has_value()) {
            made.emplace_back(entity, StateOf(world, entity, transform));
        }
    });
    for (const auto& [entity, state] : made) {
        if (MadeAs* known = world.TryGet<MadeAs>(entity)) {
            *known = state;
        } else {
            world.Add<MadeAs>(entity, state);
        }
    }
}

void SaveScene(Scene& scene, SaveData& data) {
    ecs::World& world = scene.World();
    world.Each<ecs::LocalTransform>([&](ecs::Entity entity, const ecs::LocalTransform& transform) {
        const std::optional<std::string> key = EntityKey(world, entity);
        if (!key.has_value()) {
            return;
        }
        const MadeAs now = StateOf(world, entity, transform);
        const MadeAs* made = world.TryGet<MadeAs>(entity);
        if (const MoverState* mover = world.TryGet<MoverState>(entity)) {
            // Where it is on its way, and where it was going: it goes on from there (ADR-0218).
            if (mover->along != 0.0f) {
                data.Put(*key + ".along", static_cast<double>(mover->along));
            }
            if (mover->to.has_value()) {
                data.Put(*key + ".to", static_cast<double>(*mover->to));
            }
            if (mover->halted) {
                data.Put(*key + ".halted", true);
            }
        } else if (made == nullptr || !InPlace(world, entity, now, *made)) {
            data.Put(*key + ".position", now.translation);
            data.Put(*key + ".rotation", now.rotation);
        }
        if (now.light.has_value() && (made == nullptr || now.light != made->light)) {
            data.Put(*key + ".light", *now.light);
        }
        if (now.seen.has_value() && (made == nullptr || now.seen != made->seen)) {
            data.Put(*key + ".seen", *now.seen);
        }
        if (now.fired.has_value() && (made == nullptr || now.fired != made->fired)) {
            data.Put(*key + ".fired", *now.fired);
        }
        if (now.wetness.has_value() && (made == nullptr || now.wetness != made->wetness)) {
            data.Put(*key + ".wetness", static_cast<double>(*now.wetness));
        }
        // A held body that was let go (ADR-0127).
        if (const Body* body = world.TryGet<Body>(entity); body != nullptr && body->held) {
            if (const RigidBody* rigid = world.TryGet<RigidBody>(entity);
                rigid != nullptr && !scene.Physics().IsHeld(rigid->body)) {
                data.Put(*key + ".released", true);
            }
        }
        // Joints that broke (ADR-0126), by their place in the entity's list.
        if (const Joints* joints = world.TryGet<Joints>(entity)) {
            for (std::size_t index = 0; index < joints->handles.size(); ++index) {
                if (scene.Physics().IsBroken(joints->handles[index])) {
                    data.Put(std::format("{}.joint{}.broken", *key, index), true);
                }
            }
        }
    });
    for (const auto& [circuit, on] : scene.Power().Switched()) {
        data.Put("power." + circuit, on);
    }
}

void LoadScene(Scene& scene, const SaveData& data) {
    ecs::World& world = scene.World();
    std::vector<ecs::Entity> entities;
    world.Each<ecs::LocalTransform>(
        [&](ecs::Entity entity, const ecs::LocalTransform&) { entities.push_back(entity); });
    for (const ecs::Entity entity : entities) {
        const std::optional<std::string> key = EntityKey(world, entity);
        if (!key.has_value()) {
            continue;
        }
        ecs::LocalTransform& transform = world.Get<ecs::LocalTransform>(entity);
        const std::optional<glm::vec3> position = data.Vector(*key + ".position");
        const std::optional<glm::quat> rotation = data.Rotation(*key + ".rotation");
        if (data.Format() > 1 || world.Has<SaveKey>(entity) || world.Has<RigidBody>(entity)) {
            transform.translation = position.value_or(transform.translation);
            transform.rotation = rotation.value_or(transform.rotation);
        }
        if (world.Has<MoverState>(entity)) {
            PlaceMover(world, entity, static_cast<float>(data.Number(*key + ".along").value_or(0.0)));
            if (const std::optional<double> to = data.Number(*key + ".to"); to.has_value() && *to >= 0.0) {
                SendMover(world, entity, static_cast<std::uint32_t>(*to));
            } else if (data.Flag(*key + ".halted").value_or(false)) {
                HaltMover(world, entity);
            }
        }
        // A loose object's body goes with it (ADR-0073).
        if (const RigidBody* body = world.TryGet<RigidBody>(entity)) {
            if (data.Flag(*key + ".released").value_or(false)) {
                scene.Physics().ReleaseBody(body->body);
            }
            scene.Physics().SetBodyTransform(body->body, transform.translation, transform.rotation);
            scene.Physics().SetBodyVelocity(body->body, glm::vec3(0.0f));
        }
        if (Light* light = world.TryGet<Light>(entity)) {
            light->enabled = data.Flag(*key + ".light").value_or(light->enabled);
        }
        if (const std::optional<bool> seen = data.Flag(*key + ".seen")) {
            RayVisibility& visibility =
                world.Has<RayVisibility>(entity) ? world.Get<RayVisibility>(entity) : world.Add<RayVisibility>(entity);
            visibility = {*seen, *seen, *seen, *seen};
        }
        if (const std::optional<bool> fired = data.Flag(*key + ".fired")) {
            TriggerState& state =
                world.Has<TriggerState>(entity) ? world.Get<TriggerState>(entity) : world.Add<TriggerState>(entity);
            state.fired = *fired;
        }
        if (WetVolume* wet = world.TryGet<WetVolume>(entity)) {
            wet->wetness = static_cast<float>(data.Number(*key + ".wetness").value_or(wet->wetness));
        }
        if (const Joints* joints = world.TryGet<Joints>(entity)) {
            for (std::size_t index = 0; index < joints->handles.size(); ++index) {
                if (data.Flag(std::format("{}.joint{}.broken", *key, index)).value_or(false)) {
                    scene.Physics().BreakJoint(joints->handles[index]);
                }
            }
        }
    }
    for (const std::string& key : data.Keys("power.")) {
        scene.Power().Set(key.substr(6), data.Flag(key).value_or(true), scene.LightClock());
    }
    PlaceKinematicBodies(world, scene.Physics());
    ecs::PropagateTransforms(world);
    scene.CutView();
}

} // namespace daidalos::scene
