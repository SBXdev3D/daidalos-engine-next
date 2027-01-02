// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/animation/Animation.hpp>
#include <daidalos/core/Result.hpp>
#include <daidalos/core/WorkerPool.hpp>
#include <daidalos/ecs/World.hpp>
#include <daidalos/math/Transform.hpp>
#include <daidalos/renderer/Renderer.hpp>
#include <daidalos/resources/Cache.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Level.hpp>
#include <daidalos/scene/ParticleEffectFile.hpp>
#include <daidalos/ui/Font.hpp>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace daidalos::scene {

/// A model on the GPU, owned by an AssetLibrary.
struct Model {
    /// A material of the glTF file, as read, and as the editor's material panel changes it (ADR-0079).
    struct Material {
        renderer::MaterialHandle handle;
        /// Its values, as glTF and its extras give them.
        resources::MaterialData values;
        /// What the renderer was given: the values and the textures.
        renderer::MaterialDesc desc;
    };
    struct Part {
        renderer::MeshHandle mesh;
        renderer::MaterialHandle material;
        /// Index into materials, or none for the default material.
        std::optional<std::uint32_t> materialIndex;
        /// What its material is made of (resources::MaterialData::surface), or empty.
        std::string surface;
        /// The triangles, also kept on the CPU for collisions and queries. Skinned ones are in their
        /// bind pose.
        std::vector<glm::vec3> positions;
        std::vector<std::uint32_t> indices;
        /// For each morph target of the mesh (ADR-0245), its index in morphNames. Null without any.
        std::shared_ptr<const std::vector<std::uint32_t>> morphs;
    };
    struct Skin {
        /// Indices into nodes.
        std::vector<std::uint32_t> joints;
        std::shared_ptr<const std::vector<glm::mat4>> inverseBindMatrices;
    };
    struct Node {
        std::string name;
        std::optional<std::uint32_t> parent;
        math::Transform local;
        /// Indices into parts. Several nodes can draw the same part.
        std::vector<std::uint32_t> parts;
        /// Index into skins, if the parts follow joints.
        std::optional<std::uint32_t> skin;
        /// From KHR_lights_punctual (ADR-0043): Instantiate gives it to the node's entity.
        std::optional<Light> light;
        /// What casts the shadow of its parts (ADR-0244), as resources::ModelNode says.
        bool castsShadows = true;
        bool shadowOnly = false;
    };
    /// Its file under the asset root, as the library knows it (NormalizeAssetPath).
    std::string path;
    /// One per glTF primitive, each stored once.
    std::vector<Part> parts;
    /// The morph targets of its parts, each name once (ADR-0245): MorphWeights holds a weight for each.
    std::vector<std::string> morphNames;
    /// One per glTF material, in the file's order. Mutable: AssetLibrary::UpdateMaterial changes them in place,
    /// for every entity placing the model.
    mutable std::vector<Material> materials;
    /// Parents come before their children.
    std::vector<Node> nodes;
    std::vector<Skin> skins;
    /// Null for a model without animations.
    std::shared_ptr<const animation::ClipSet> clips;
    /// Its import settings say the game makes all of it walls and floors (ADR-0117).
    bool levelCollision = false;
};

/// A particle effect loaded from its file (ADR-0053), and how its emitters emit unless they say otherwise.
struct ParticleEffectAsset {
    renderer::ParticleEffectHandle effect;
    ParticleEmission emission;
};

/// Loads assets to the GPU, once each, and owns what it loaded (ADR-0016). Everything is released
/// together when the library is destroyed: nothing is counted and nothing is evicted but what Release
/// names, so a scene keeps a library for as long as it needs its assets. Entities drawing destroyed assets are
/// harmless: their draws are skipped, or use the default material.
///
/// Models and textures are found under the root, by the identity of NormalizeAssetPath. A texture
/// shared by several models is loaded once. The renderer must outlive the library, and so must the
/// worker pools it was given.
class AssetLibrary {
public:
    AssetLibrary(renderer::Renderer& renderer, std::filesystem::path root);
    AssetLibrary(const AssetLibrary&) = delete;
    AssetLibrary& operator=(const AssetLibrary&) = delete;
    ~AssetLibrary();

    /// Returns the model, loading it the first time. The pointer lives as long as the library.
    /// A missing or invalid model or texture is an error that names the file, and the next request
    /// tries again.
    [[nodiscard]] core::Result<const Model*> LoadModel(std::string_view path);
    /// Lets a model go that nothing draws any more, with its meshes, its materials and the textures that no other model
    /// has (ADR-0246): the one thing a library lets go before its end. The next request loads it again. False when it
    /// has no such model.
    bool Release(std::string_view path);
    /// A model made in code, such as a block (ADR-0115), kept by key as files are: the second call with a key gives
    /// back the first one's. Its images are embedded, or files under Root() (ADR-0159), read now unless another
    /// model made a texture of them already.
    [[nodiscard]] core::Result<const Model*> AddModel(std::string key, resources::ModelData data);
    /// The directory asset paths are relative to.
    [[nodiscard]] const std::filesystem::path& Root() const { return m_root; }

    /// Creates a particle effect that the library owns and releases with its other assets.
    [[nodiscard]] core::Result<renderer::ParticleEffectHandle>
    CreateParticleEffect(const renderer::ParticleEffectDesc& desc);

    /// Returns a particle effect from its file (ParseParticleEffect), loading it and its texture the first
    /// time. A missing or invalid file is an error that names it, and the next request tries again.
    [[nodiscard]] core::Result<ParticleEffectAsset> LoadParticleEffect(std::string_view path);

    /// Returns a ribbon from its file (ParseRibbonEffect), loading it and its texture the first time. Every
    /// emitter that loads it shares it. A missing or invalid file is an error that names it.
    [[nodiscard]] core::Result<std::shared_ptr<const RibbonEffect>> LoadRibbonEffect(std::string_view path);

    /// Reads again the effect and ribbon files that changed on disk since they were read, and updates their
    /// effects in place: particles alive and ribbons take the change. Returns the particle effects it
    /// updated. A file that no longer reads keeps its effect as it was, with a warning. For hot reload in
    /// development builds.
    std::vector<ParticleEffectAsset> ReloadChangedParticleEffects();
    /// The mark an effect's particles leave where they land (ADR-0185), or null: most leave none.
    [[nodiscard]] const ParticleHitDecal* HitDecalOf(renderer::ParticleEffectHandle effect) const;

    /// Returns a texture, loading it the first time, such as the image of particles. The handle lives as
    /// long as the library.
    [[nodiscard]] core::Result<rhi::TextureHandle>
    LoadTexture(std::string_view path, resources::TextureUse use = resources::TextureUse::Color);

    /// Returns a cube texture, such as a sky, made of six color images in the order +X, -X, +Y, -Y, +Z, -Z
    /// (renderer::CreateCubeTexture), loading it the first time. The handle lives as long as the library.
    [[nodiscard]] core::Result<rhi::TextureHandle> LoadCubeTexture(std::span<const std::string, 6> faces);

    /// Returns a light's profile (an IES file, ADR-0057) as a texture of its intensity by angle from the axis,
    /// loading it the first time. The handle lives as long as the library.
    [[nodiscard]] core::Result<rhi::TextureHandle> LoadLightProfile(std::string_view path);

    /// Same as LoadModel, but files are read and decoded on a worker, so that the main thread keeps
    /// running. The function is called on the main thread, from WorkerPool::Deliver, or at once if the
    /// model is already there or the path is invalid. It is not called once the library is destroyed.
    /// Creating the GPU objects still happens on the main thread, in that Deliver.
    void LoadModelAsync(std::string_view path, core::WorkerPool& workers,
                        std::function<void(core::Result<const Model*>)> done);

    /// Gives a material of a model new values (ADR-0079), keeping its textures: every entity placing the model
    /// shows them from the next frame. False if there is no such material.
    bool UpdateMaterial(const Model& model, std::uint32_t index, const resources::MaterialData& values);

    /// Returns a prefab's level (ADR-0078), read again when its file changed since it was read, so that a prefab
    /// saved by the editor shows where it is placed. A missing or invalid file is an error that names it.
    [[nodiscard]] core::Result<std::shared_ptr<const Level>> LoadPrefab(std::string_view path);

    /// Returns a font baked into a distance field atlas (ADR-0027), loading it the first time. The
    /// pointer lives as long as the library.
    [[nodiscard]] core::Result<const ui::Font*> LoadFont(std::string_view path);

    [[nodiscard]] std::size_t ModelCount() const { return m_models.Size(); }
    [[nodiscard]] std::size_t TextureCount() const { return m_textures.Size(); }
    [[nodiscard]] std::size_t FontCount() const { return m_fonts.Size(); }

    /// One asset the library holds, for diagnostics.
    struct AssetInfo {
        enum class Kind : std::uint8_t { Model, Texture, Font };
        Kind kind = Kind::Model;
        /// The key it was loaded by: a path under the root, or a model's path and an image's index.
        std::string path;
    };
    /// Models, then textures, then fonts, each by path.
    [[nodiscard]] std::vector<AssetInfo> Describe() const;
    /// Loads started with LoadModelAsync that have not been delivered yet.
    [[nodiscard]] std::size_t PendingLoadCount() const { return m_pending.size(); }

private:
    struct DecodedImage {
        /// The identity of the file, and the key of the texture in the cache.
        std::string identity;
        std::string key;
        core::Result<resources::ImageData> image;
    };
    /// A model read from disk, with nothing on the GPU yet.
    struct DecodedModel {
        resources::ModelData data;
        std::vector<DecodedImage> images;
        bool levelCollision = false;
    };
    struct PendingLoad {
        core::WorkerPool* workers = nullptr;
        core::JobId job = 0;
    };

    /// Touches nothing of the library, because it runs on workers.
    [[nodiscard]] static core::Result<DecodedModel> Decode(const std::filesystem::path& root, const std::string& key);
    /// Decodes a model's images, embedded or files under root, keyed as the texture cache keys them. Images whose
    /// key cached says is cached already are left empty: their texture is found, not made again.
    [[nodiscard]] static core::Result<void> DecodeImages(DecodedModel& decoded, const std::filesystem::path& root,
                                                         const std::string& key,
                                                         const std::function<bool(const std::string&)>& cached);
    [[nodiscard]] core::Result<const Model*> Build(std::string key, core::Result<DecodedModel> decoded);
    [[nodiscard]] core::Result<rhi::TextureHandle> FindOrCreateTexture(DecodedImage& image);
    [[nodiscard]] core::Result<Model> BuildModel(DecodedModel& decoded, const std::string& key);
    /// An effect file's effect, with its texture loaded, and its emission.
    [[nodiscard]] core::Result<ParticleEffectFile> ReadParticleEffect(const std::string& identity,
                                                                      const std::filesystem::path& file);

    struct EffectFile {
        ParticleEffectAsset asset;
        std::filesystem::path file;
        std::filesystem::file_time_type written;
    };
    struct PrefabFile {
        std::shared_ptr<const Level> level;
        std::filesystem::file_time_type written;
    };
    struct RibbonFile {
        std::shared_ptr<RibbonEffect> effect;
        std::filesystem::path file;
        std::filesystem::file_time_type written;
    };
    /// A ribbon file's effect, with its texture loaded.
    [[nodiscard]] core::Result<RibbonEffect> ReadRibbonEffect(const std::string& identity,
                                                              const std::filesystem::path& file);

    renderer::Renderer* m_renderer;
    std::filesystem::path m_root;
    resources::Cache<Model> m_models;
    resources::Cache<rhi::TextureHandle> m_textures;
    /// Textures asked for by themselves, and not as a model's: they stay.
    std::set<std::string> m_keptTextures;
    resources::Cache<ui::Font> m_fonts;
    std::vector<renderer::MeshHandle> m_meshes;
    std::vector<renderer::MaterialHandle> m_materials;
    std::vector<renderer::ParticleEffectHandle> m_particleEffects;
    /// Effects loaded from files, by identity.
    std::unordered_map<std::string, EffectFile> m_effectFiles;
    /// The marks of the effects that leave one, by effect.
    std::unordered_map<renderer::ParticleEffectHandle, ParticleHitDecal> m_hitDecals;
    std::unordered_map<std::string, PrefabFile> m_prefabFiles;
    /// Ribbons loaded from files, by identity.
    std::unordered_map<std::string, RibbonFile> m_ribbonFiles;
    /// The effect files being read, each reading the next for its sub-emitters.
    std::vector<std::string> m_effectsReading;
    std::vector<PendingLoad> m_pending;
};

/// Creates an entity for each node of a model, under one new root entity at the origin, and returns
/// the root. A node with one part draws it, and further parts go to child entities. Skinned parts get
/// a SkinnedMeshRenderer that follows the entities of their joints, and the root of an animated model
/// gets an animation::Animator for its nodes.
[[nodiscard]] core::Result<ecs::Entity> Instantiate(ecs::World& world, const Model& model);

} // namespace daidalos::scene
