// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/audio/Audio.hpp>
#include <daidalos/core/Result.hpp>
#include <daidalos/ecs/Entity.hpp>
#include <daidalos/math/Transform.hpp>
#include <daidalos/scene/Components.hpp>

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

// Level files (ADR-0054): what a level places, as data that the game loads and the editor edits.
namespace daidalos::ecs {
class World;
}

namespace daidalos::scene {

class Scene;
struct Model;

/// ECS component: the level entity an entity was made from (LevelEntity::id).
struct LevelEntityId {
    std::uint64_t value = 0;
};

/// ECS component: the model an entity places, and the root entity its nodes hang from (a child of the entity).
struct ModelInstance {
    const Model* model = nullptr;
    ecs::Entity root;
};

/// The entity of a model's node of this name, under the model's root (ModelInstance::root), or null.
[[nodiscard]] ecs::Entity FindNodeEntity(const ecs::World& world, ecs::Entity root, std::string_view name);

/// A part of a model that a level entity places: the entity and the name of the node.
struct LevelNodeRef {
    std::uint64_t entity = 0;
    std::string node;
    [[nodiscard]] bool operator==(const LevelNodeRef&) const = default;
};

/// A particle emitter of a level (ADR-0053): its effect file, emitting as the file says unless a burst
/// replaces it, at the entity or on a model node's triangles.
struct LevelParticles {
    std::string effect;
    /// Emits only this burst, again and again, instead of the file's emission: impacts shown on their own.
    std::optional<ParticleBurst> burst;
    std::optional<LevelNodeRef> surface;
    bool enabled = true;
    [[nodiscard]] bool operator==(const LevelParticles&) const;
};

struct LevelAttractor {
    /// The only effect it moves, or empty for every effect.
    std::string effect;
    float strength = 1.0f;
    float vortex = 0.0f;
    float radius = 0.0f;
    bool enabled = true;
    [[nodiscard]] bool operator==(const LevelAttractor&) const = default;
};

struct LevelWeather {
    std::string effect;
    float rate = 50.0f;
    float reach = 15.0f;
    bool enabled = true;
    [[nodiscard]] bool operator==(const LevelWeather&) const = default;
};

struct LevelRibbon {
    std::string effect;
    /// The entity where a line or bolt ends, or 0.
    std::uint64_t target = 0;
    bool enabled = true;
    [[nodiscard]] bool operator==(const LevelRibbon&) const = default;
};

struct LevelLightning {
    /// The ribbon file of its bolts.
    std::string bolt;
    /// The entity whose light flashes, or 0.
    std::uint64_t light = 0;
    float flash = 30.0f;
    glm::vec2 interval{6.0f, 15.0f};
    float duration = 0.5f;
    bool enabled = true;
    [[nodiscard]] bool operator==(const LevelLightning&) const = default;
};

/// A joint that holds a loose object to another entity's body, or to the world (ADR-0126). It is on the entity
/// whose body it holds, which must be a loose object; points and axes are in that entity's frame, as its scale
/// makes it.
struct LevelJoint {
    physics::JointKind kind = physics::JointKind::Point;
    /// The level id of the entity it holds to: a loose object, or a static box. 0, or an entity without a body:
    /// the world. An entity that is not there: no joint.
    std::uint64_t to = 0;
    glm::vec3 anchor{0.0f};
    /// A distance joint's other end, in the frame of the entity it holds to, or the world's.
    glm::vec3 toAnchor{0.0f};
    glm::vec3 axis{0.0f, 1.0f, 0.0f};
    /// Limits (physics::JointDesc): radians for a hinge (degrees in the file), meters otherwise.
    bool limited = false;
    float lowest = 0.0f;
    float highest = 0.0f;
    float friction = 0.0f;
    /// A hinge's target is in radians, or radians per second (degrees in the file).
    physics::JointMotor motor;
    /// Newtons; 0 never breaks.
    float breakForce = 0.0f;
    [[nodiscard]] bool operator==(const LevelJoint&) const = default;
};

/// The name of a joint kind as level files write it: point, hinge, distance, fixed or slider.
[[nodiscard]] std::string_view JointKindName(physics::JointKind kind);
[[nodiscard]] std::optional<physics::JointKind> JointKindOf(std::string_view name);

/// What only the editor reads of an entity (ADR-0107): the folder the hierarchy shows it in, and whether it is
/// hidden from the editor's view or locked against clicks there. The game ignores it.
struct LevelEditing {
    /// Folders separated by '/', such as "Lights/Hall"; empty at the top.
    std::string folder;
    bool hidden = false;
    bool locked = false;
    [[nodiscard]] bool operator==(const LevelEditing&) const = default;
};

/// The shapes of a block (ADR-0115).
enum class BlockShape : std::uint8_t { Box, Stairs, Ramp, Cylinder };

/// A block of plain geometry to try a room before modelling it (ADR-0115): a box, stairs, a ramp or a cylinder,
/// size meters across, high and deep, standing on the entity's origin. The game walks on it and shoots at it as
/// it does the level's own geometry.
struct LevelBlock {
    BlockShape shape = BlockShape::Box;
    glm::vec3 size{2.0f, 2.0f, 2.0f};
    /// Stairs' steps, and a cylinder's sides.
    std::uint32_t steps = 8;
    std::uint32_t sides = 16;
    glm::vec3 color{0.55f, 0.55f, 0.58f};
    /// What it is made of (ADR-0153): its sound, as walls and floors muffle and ring (audio::AcousticMaterialOf),
    /// and what shots throw up.
    std::string surface = "concrete";
    /// A set of textures it is covered with (ADR-0159), from the level's directory, without its ending:
    /// "Kit/Materials/wood_floor" reads wood_floor_d.ktx2 (color), _n.ktx2 (normals) and _mr.ktx2 (metalness and
    /// roughness, and a height in alpha when relief is above 0). Its color then tints the textures. Empty: the
    /// color alone.
    std::string material;
    /// Meters the textures span before they repeat.
    float tile = 1.0f;
    /// Meters from the lowest to the highest point of the set's height (ADR-0064); 0 for none.
    float relief = 0.0f;
    /// Not drawn in a game (ADR-0170): it still stops what walks and what is thrown, and sound, under a model
    /// that is drawn in its place. The editor draws it.
    bool hidden = false;
    [[nodiscard]] bool operator==(const LevelBlock&) const = default;
};

/// A cloth of a level (ADR-0186): a curtain, a banner, a sheet on a line, which hangs by its top edge, moves in the
/// wind and gives way to who walks into it. Its top edge lies along the entity's X with its middle at the entity, it
/// hangs down the entity's -Y, and its face looks along the entity's +Z. The entity's scale does not size it.
struct LevelCloth {
    /// Meters of cloth across and down, laid flat.
    glm::vec2 size{1.6f, 2.4f};
    /// The share of its width its top edge is hung over, from 0.3 to 1. Under 1 it is gathered and hangs in folds,
    /// as many as `folds`.
    float gather = 0.7f;
    std::uint32_t folds = 4;
    /// Kilograms a square meter: velvet is 0.4, a net curtain 0.08. The lighter, the more the air moves it.
    float weight = 0.3f;
    /// From 0, stiff as card, to 1, limp as silk.
    float limp = 0.6f;
    glm::vec3 color{0.42f, 0.07f, 0.07f};
    /// A set of textures it is made of, as a block's (ADR-0159), which its color tints; empty for the color alone.
    std::string material;
    /// Meters the textures span before they repeat.
    float tile = 1.0f;
    /// The soft rim of light of a cloth with a pile, from 0 for none to 1 for velvet.
    float sheen = 0.5f;
    [[nodiscard]] bool operator==(const LevelCloth&) const = default;
};

/// An ambient sound of a level (ADR-0116): a clip that loops where the entity is, from the level's directory, heard
/// up to its distance; a hum that follows its light fades with it. One with an area fills those boxes, around the
/// entity and along the world's axes, instead of coming from a point (ADR-0234): rain, wind, water.
struct LevelSound {
    std::string clip;
    float volume = 1.0f;
    float minDistance = 1.5f;
    float maxDistance = 20.0f;
    bool followsLight = false;
    std::vector<audio::SoundBox> area;
    [[nodiscard]] bool operator==(const LevelSound&) const = default;
};

/// A change one placed copy of a prefab makes to a part of the prefab (ADR-0113): the part, by its id in the
/// prefab's file, moved, lit otherwise, given another model, or left out with what hangs from it. What it does not
/// say comes from the prefab, so a change to the prefab's file still shows in every copy.
struct PrefabOverride {
    std::uint64_t part = 0;
    bool removed = false;
    std::optional<math::Transform> transform;
    std::optional<Light> light;
    std::optional<std::string> model;
    [[nodiscard]] bool operator==(const PrefabOverride&) const = default;
};

/// One entity of a level file.
struct LevelEntity {
    /// Stable, positive, unique in the level.
    std::uint64_t id = 0;
    std::string name;
    /// The parent's id, or 0 at the root.
    std::uint64_t parent = 0;
    math::Transform transform;
    /// A glTF file, relative to the level's directory, or empty.
    std::string model;
    /// A prefab (ADR-0078): a level file, relative to the level's directory, whose entities are made under this
    /// one, as a model's nodes are; or empty. They are not entities of this level and have no ids in it.
    std::string prefab;
    /// What this copy of the prefab changes in it (ADR-0113).
    std::vector<PrefabOverride> overrides;
    /// Geometry of its own, for blocking out (ADR-0115).
    std::optional<LevelBlock> block;
    /// A cloth that hangs there (ADR-0186).
    std::optional<LevelCloth> cloth;
    /// A sound that loops there (ADR-0116).
    std::optional<LevelSound> sound;
    std::optional<Light> light;
    std::optional<FogVolume> fog;
    /// A colour grade in its box, or everywhere (ADR-0197).
    std::optional<ColorGradeVolume> grade;
    std::optional<WindVolume> wind;
    std::optional<LevelParticles> particles;
    std::optional<LevelAttractor> attractor;
    std::optional<LevelWeather> weather;
    std::optional<LevelRibbon> ribbon;
    std::optional<LevelLightning> lightning;
    /// Which rays see its meshes and those under it (ADR-0059).
    std::optional<RayVisibility> visibility;
    /// A decal its box projects (ADR-0060).
    std::optional<Decal> decal;
    /// Wet air in its box (ADR-0061).
    std::optional<WetVolume> wet;
    /// A room or a doorway for portal visibility, its box (ADR-0089).
    std::optional<VisibilityCell> cell;
    /// A box that plays a sequence when the player enters (ADR-0071); its file is relative to the level.
    std::optional<Trigger> trigger;
    /// A loose object (ADR-0073): physics moves it.
    std::optional<Body> body;
    /// It goes between places and carries what is on it (ADR-0218).
    std::optional<Mover> mover;
    /// One can climb it (ADR-0220).
    std::optional<Ladder> ladder;
    std::optional<Link> link;
    /// What holds its body to others or to the world (ADR-0126).
    std::vector<LevelJoint> joints;
    std::optional<Tags> game;
    LevelEditing editing;
    [[nodiscard]] bool operator==(const LevelEntity&) const;
};

/// The sky, fog, wind and exposure of a level.
struct LevelEnvironment {
    /// The six faces of the sky, as a path without its suffix: "Sky/sky1" reads Sky/sky1_right.png, _left, _up,
    /// _down, _front and _back. Empty for none.
    std::string skyFaces;
    float skyIntensity = 1.0f;
    /// Degrees around the vertical axis.
    float skyYaw = 0.0f;
    float fogDensity = 0.0f;
    glm::vec3 fogAlbedo{0.9f};
    float fogAnisotropy = 0.3f;
    float ev100 = 0.0f;
    bool autoExposure = false;
    /// Stops below and above ev100 that the eye adapts to (ADR-0048).
    float exposureMin = 0.0f;
    float exposureMax = 0.0f;
    glm::vec3 wind{0.0f};
    float windGust = 0.0f;
    float windGustFrequency = 0.2f;
    [[nodiscard]] bool operator==(const LevelEnvironment&) const = default;
};

struct Level {
    LevelEnvironment environment;
    /// Parents may come after their children: LevelInstance orders them.
    std::vector<LevelEntity> entities;

    [[nodiscard]] const LevelEntity* Find(std::uint64_t id) const;
    [[nodiscard]] LevelEntity* Find(std::uint64_t id);
    /// One more than the highest id.
    [[nodiscard]] std::uint64_t NextId() const;
    [[nodiscard]] bool operator==(const Level&) const = default;
};

inline constexpr std::uint32_t kLevelVersion = 1;

/// Reads a level file. Unknown keys, wrong types, ids that are not unique or not positive, and parents that
/// are missing or loop are errors that say where.
[[nodiscard]] core::Result<Level> ParseLevel(std::string_view json);
/// Writes a level file: keys sorted, two-space indents, the shortest numbers that read back the same, and
/// defaults left out.
[[nodiscard]] std::string WriteLevel(const Level& level);

/// Reads and parses a level file.
[[nodiscard]] core::Result<Level> LoadLevelFile(const std::filesystem::path& file);
/// The first entity whose transform holds a value that is not a number or is infinite, which JSON cannot hold
/// and which would leave the file unreadable, or none.
[[nodiscard]] const LevelEntity* FindBrokenTransform(const Level& level);
/// Writes it, through a temporary file that replaces the old one, so a failed save loses nothing. A level with
/// a broken transform (FindBrokenTransform) is not written: the file keeps what it had.
[[nodiscard]] core::Result<void> SaveLevelFile(const std::filesystem::path& file, const Level& level);

/// A level of one entity that places a glTF model: how a bare glTF file loads.
[[nodiscard]] Level LevelOfModel(std::string_view modelPath);

/// The models a level places, relative to the asset root, each once: what a loading screen loads first.
/// levelPath is the level file's path under the asset root.
[[nodiscard]] std::vector<std::string> LevelModels(const Level& level, std::string_view levelPath);

/// Rewrites the paths a level holds (models, effects, the sky) so that they name the same files once the level
/// is saved under toLevelPath instead of fromLevelPath, both under the asset root.
void Relocate(Level& level, std::string_view fromLevelPath, std::string_view toLevelPath);

/// Whether a file is a prefab, by its name: "<name>.prefab.json", a level file whose entities other levels place.
[[nodiscard]] bool IsPrefabPath(std::string_view path);

/// The deepest that prefabs place prefabs, so that one placing itself, directly or not, ends.
inline constexpr std::size_t kMaxPrefabDepth = 8;

/// A prefab's entities as one copy places them (ADR-0113): its overrides applied, removed parts and what hangs from
/// them left out. Overrides of parts the prefab no longer has are ignored.
[[nodiscard]] Level ApplyOverrides(const Level& prefab, const std::vector<PrefabOverride>& overrides);

/// The override that makes a prefab's part into edited, or nothing when they are the same in what overrides keep.
[[nodiscard]] std::optional<PrefabOverride> OverrideOf(const LevelEntity& part, const LevelEntity& edited);

/// What LevelInstance::Sync did.
struct LevelSync {
    /// Entities made, new or again, and destroyed.
    std::size_t created = 0;
    std::size_t destroyed = 0;
    /// Entities whose transform alone changed, moved in place.
    std::size_t moved = 0;
    /// Whether any entity made or destroyed places a model or a prefab: what an editor's picking must learn again.
    bool models = false;
};

/// The entities of a level in a scene. Models and effects come from the scene's assets, by paths relative to
/// the level's directory; a model loaded already (LevelModels) is not read again. What fails to load is
/// logged and left out, so that one missing effect does not lose the level.
class LevelInstance {
public:
    /// levelPath is the level file's path under the asset root.
    LevelInstance(Scene& scene, std::string_view levelPath);

    /// Sets the environment and creates every entity, parents first.
    void Build(const Level& level);
    /// Creates one entity, or replaces the one of the same id; its children stay, under the new one. Its
    /// parent must exist first.
    void Create(const Level& level, const LevelEntity& entity);
    /// Destroys an entity and its descendants, and the emitters they placed on other entities' surfaces.
    void Destroy(std::uint64_t id);
    /// Brings the scene from one state of the level to the next: destroys the entities that went, moves those
    /// whose transform alone changed, makes again those that changed otherwise (and the emitters on their
    /// surfaces), creates the new ones, and applies the environment if it changed. Undo, redo and every edit of
    /// the level editor go through it.
    LevelSync Sync(const Level& from, const Level& to);
    /// Applies the environment to the scene: sky, fog, wind and exposure.
    void ApplyEnvironment(const LevelEnvironment& environment);
    /// Makes again the entities that place prefabs, which then read their files again: after a prefab is saved.
    /// Returns how many.
    std::size_t RemakePrefabs(const Level& level);

    [[nodiscard]] ecs::Entity Find(std::uint64_t id) const;
    /// The level id of an entity or of the nearest ancestor made from one, or 0: what was clicked.
    [[nodiscard]] std::uint64_t IdOf(ecs::Entity entity) const;
    /// The part of the prefab an entity places that a drawn entity belongs to: the part's id in the prefab's file,
    /// the nearest part above it, or 0 (ADR-0113).
    [[nodiscard]] std::uint64_t PartOf(std::uint64_t placer, ecs::Entity drawn) const;
    [[nodiscard]] const std::string& Directory() const { return m_directory; }
    /// A path relative to the level's directory, as a path under the asset root.
    [[nodiscard]] std::string Resolve(std::string_view relative) const;

private:
    /// The entities of a prefab, placed under an entity of the level that places it: they get no LevelEntityId,
    /// so that what is clicked in them is the entity placing them. chain holds the prefabs placing this one.
    LevelInstance(Scene& scene, std::string_view prefabPath, std::vector<std::string> chain);
    /// Makes the prefab an entity places, under it.
    void Place(const LevelEntity& entity, ecs::Entity holder);

    /// Creates or replaces one entity, without linking the ribbons and lightning to their targets.
    void Make(const LevelEntity& entity);
    void Link(const Level& level);
    /// Makes the level's joints again, between the bodies as they are (ADR-0126).
    void MakeJoints(const Level& level);
    /// The entities of a level in an order that creates parents, and the models emitters sit on, first.
    [[nodiscard]] static std::vector<const LevelEntity*> CreationOrder(const Level& level);

    Scene* m_scene;
    std::string m_directory;
    std::unordered_map<std::uint64_t, ecs::Entity> m_entities;
    /// The entity an emitter on another model's surface was put on, by the id of the level entity it belongs to.
    std::unordered_map<std::uint64_t, ecs::Entity> m_surfaceEmitters;
    /// The prefabs placed, by the id of the entity placing each.
    std::unordered_map<std::uint64_t, std::unique_ptr<LevelInstance>> m_prefabs;
    /// Set in a prefab's instance: its entities are parts of the entity that places it.
    bool m_part = false;
    /// The entity a prefab's parts hang from.
    ecs::Entity m_holder;
    /// The prefab files placing this instance, outermost first, itself last.
    std::vector<std::string> m_chain;
};

} // namespace daidalos::scene
