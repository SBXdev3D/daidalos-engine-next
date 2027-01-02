// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/Profile.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/logging/Log.hpp>
#include <daidalos/renderer/LightUnits.hpp>
#include <daidalos/resources/AssetPath.hpp>
#include <daidalos/resources/LightProfile.hpp>
#include <daidalos/scene/AssetLibrary.hpp>
#include <daidalos/scene/Hair.hpp>
#include <daidalos/scene/ImportSettings.hpp>

#include <glm/gtc/packing.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <system_error>
#include <tuple>
#include <utility>

namespace daidalos::scene {

namespace {

constexpr std::string_view kModule = "scene";

std::string_view ToString(resources::TextureUse use) {
    switch (use) {
    case resources::TextureUse::Color:
        return "color";
    case resources::TextureUse::Data:
        return "data";
    case resources::TextureUse::Normal:
        return "normal";
    }
    return "";
}

/// The values of a material for the renderer, without its textures.
void ApplyValues(renderer::MaterialDesc& desc, const resources::MaterialData& material) {
    desc.baseColorFactor = material.baseColorFactor;
    desc.emissiveFactor = material.emissiveFactor;
    desc.emissiveLight = material.emissiveLight;
    desc.metallicFactor = material.metallicFactor;
    desc.roughnessFactor = material.roughnessFactor;
    desc.normalScale = material.normalScale;
    desc.occlusionStrength = material.occlusionStrength;
    desc.alphaCutoff = material.alphaCutoff;
    desc.blend = material.blend;
    desc.doubleSided = material.doubleSided;
    desc.transmission = material.transmission;
    desc.ior = material.ior;
    desc.rain = material.rain;
    desc.age = material.age;
    desc.thin = material.thickness <= 0.0f;
    desc.attenuationColor = material.attenuationColor;
    desc.attenuationDistance = material.attenuationDistance;
    desc.clearcoat = material.clearcoat;
    desc.clearcoatRoughness = material.clearcoatRoughness;
    desc.sheenColor = material.sheenColor;
    desc.sheenRoughness = material.sheenRoughness;
    desc.porosity = material.porosity;
    desc.heightScale = material.heightScale;
    desc.shading = renderer::ShadingNamed(material.shading);
    desc.scatterDistance = material.scatterDistance;
    desc.irises = material.irises;
    desc.irisRadius = material.irisRadius;
    desc.irisDepth = material.irisDepth;
}

} // namespace

AssetLibrary::AssetLibrary(renderer::Renderer& renderer, std::filesystem::path root)
    : m_renderer(&renderer), m_root(std::move(root)) {}

AssetLibrary::~AssetLibrary() {
    for (const PendingLoad& load : m_pending) {
        load.workers->Cancel(load.job);
    }
    // Effects and materials first: they refer to the textures.
    for (const renderer::ParticleEffectHandle effect : m_particleEffects) {
        m_renderer->DestroyParticleEffect(effect);
    }
    for (const renderer::MaterialHandle material : m_materials) {
        m_renderer->DestroyMaterial(material);
    }
    for (const renderer::MeshHandle mesh : m_meshes) {
        m_renderer->DestroyMesh(mesh);
    }
    m_textures.ForEach([this](rhi::TextureHandle texture) { m_renderer->Device().DestroyTexture(texture); });
    m_fonts.ForEach([this](const ui::Font& font) { m_renderer->Device().DestroyTexture(font.atlas); });
}

core::Result<AssetLibrary::DecodedModel> AssetLibrary::Decode(const std::filesystem::path& root,
                                                              const std::string& key) {
    DAI_PROFILE_SCOPE("scene::DecodeModel");
    DAI_TRY_ASSIGN(std::filesystem::path file, resources::ResolveAssetPath(root, key));
    DAI_TRY_ASSIGN(resources::ModelData data, resources::LoadModelFile(file));
    // Its import settings, beside it (ADR-0117).
    const ModelImportSettings settings = ReadImportSettings(file);
    ApplyImportSettings(data, settings);

    DecodedModel decoded{std::move(data), {}, settings.levelCollision};
    // Off the main thread: the texture cache is not looked at here.
    DAI_TRY(DecodeImages(decoded, root, key, [](const std::string&) { return false; }));
    return decoded;
}

core::Result<void> AssetLibrary::DecodeImages(DecodedModel& decoded, const std::filesystem::path& root,
                                              const std::string& key,
                                              const std::function<bool(const std::string&)>& cached) {
    decoded.images.reserve(decoded.data.images.size());
    for (std::uint32_t index = 0; index < decoded.data.images.size(); ++index) {
        const resources::ImageSource& source = decoded.data.images[index];
        if (source.file.empty()) {
            std::string identity = std::format("{}#{}", key, index);
            std::string textureKey = std::format("{}|{}", identity, ToString(source.use));
            core::Result<resources::ImageData> image = resources::DecodeImage(source.embedded, source.use, identity);
            decoded.images.push_back({std::move(identity), std::move(textureKey), std::move(image)});
            continue;
        }
        // The identity of a file comes from the root, whichever model refers to it.
        DAI_TRY_ASSIGN(std::string normalized,
                       resources::NormalizeAssetPath(resources::ToUtf8(source.file.lexically_relative(root))));
        // A file used in two ways is two textures: the use decides how it is decoded.
        std::string textureKey = std::format("{}|{}", normalized, ToString(source.use));
        if (cached(textureKey)) {
            decoded.images.push_back({std::move(normalized), std::move(textureKey), resources::ImageData{}});
            continue;
        }
        DAI_TRY_ASSIGN(std::filesystem::path resolved, resources::ResolveAssetPath(root, normalized));
        decoded.images.push_back(
            {std::move(normalized), std::move(textureKey), resources::LoadImageFile(resolved, source.use)});
    }
    return {};
}

core::Result<rhi::TextureHandle> AssetLibrary::FindOrCreateTexture(DecodedImage& image) {
    if (const rhi::TextureHandle* found = m_textures.Find(image.key)) {
        return *found;
    }
    if (!image.image) {
        return tl::unexpected(std::move(image.image.error()));
    }
    core::Result<rhi::TextureHandle> texture =
        renderer::CreateTexture(m_renderer->Device(), *image.image, image.identity);
    if (!texture) {
        return texture;
    }
    m_textures.Insert(image.key, *texture);
    return texture;
}

core::Result<Model> AssetLibrary::BuildModel(DecodedModel& decoded, const std::string& key) {
    DAI_PROFILE_SCOPE("scene::BuildModel");
    const resources::ModelData& data = decoded.data;
    std::vector<rhi::TextureHandle> textures;
    textures.reserve(decoded.images.size());
    for (DecodedImage& image : decoded.images) {
        DAI_TRY_ASSIGN(rhi::TextureHandle texture, FindOrCreateTexture(image));
        textures.push_back(texture);
    }
    const auto textureOf = [&textures](const std::optional<std::uint32_t>& image) {
        return image.has_value() ? textures[*image] : rhi::TextureHandle{};
    };

    // What is created on the way stays in the library, also if a later step fails.
    Model model;
    model.path = key;
    model.levelCollision = decoded.levelCollision;
    std::vector<renderer::MaterialHandle> materials;
    materials.reserve(data.materials.size());
    for (const resources::MaterialData& material : data.materials) {
        renderer::MaterialDesc desc;
        ApplyValues(desc, material);
        desc.baseColorTexture = textureOf(material.baseColorImage);
        desc.metallicRoughnessTexture = textureOf(material.metallicRoughnessImage);
        desc.normalTexture = textureOf(material.normalImage);
        desc.occlusionTexture = textureOf(material.occlusionImage);
        desc.emissiveTexture = textureOf(material.emissiveImage);
        DAI_TRY_ASSIGN(renderer::MaterialHandle created, m_renderer->CreateMaterial(desc));
        m_materials.push_back(created);
        materials.push_back(created);
        model.materials.push_back({.handle = created, .values = material, .desc = desc});
    }

    std::vector<Model::Part>& parts = model.parts;
    parts.reserve(data.primitives.size());
    for (std::size_t index = 0; index < data.primitives.size(); ++index) {
        const resources::ModelPrimitive& primitive = data.primitives[index];
        DAI_TRY_ASSIGN(renderer::MeshHandle mesh,
                       m_renderer->CreateMesh(primitive.mesh, std::format("{} #{}", key, index)));
        m_meshes.push_back(mesh);
        Model::Part& part = parts.emplace_back();
        part.mesh = mesh;
        part.material = primitive.material.has_value() ? materials[*primitive.material] : renderer::MaterialHandle{};
        if (primitive.material.has_value()) {
            part.materialIndex = static_cast<std::uint32_t>(*primitive.material);
            part.surface = data.materials[*primitive.material].surface;
        }
        part.positions.reserve(primitive.mesh.vertices.size());
        for (const resources::Vertex& vertex : primitive.mesh.vertices) {
            part.positions.push_back(vertex.position);
        }
        part.indices = primitive.mesh.indices;
        if (!primitive.mesh.morphs.names.empty()) {
            std::vector<std::uint32_t> morphs;
            morphs.reserve(primitive.mesh.morphs.names.size());
            for (const std::string& name : primitive.mesh.morphs.names) {
                const auto found = std::ranges::find(model.morphNames, name);
                morphs.push_back(static_cast<std::uint32_t>(found - model.morphNames.begin()));
                if (found == model.morphNames.end()) {
                    model.morphNames.push_back(name);
                }
            }
            part.morphs = std::make_shared<const std::vector<std::uint32_t>>(std::move(morphs));
        }
    }

    model.nodes.reserve(data.nodes.size());
    std::vector<math::Transform> restPose;
    restPose.reserve(data.nodes.size());
    // The hierarchy, for masks and IK (ADR-0142): parents come before their children.
    std::vector<std::int32_t> parents;
    std::vector<std::string> names;
    for (const resources::ModelNode& node : data.nodes) {
        Model::Node& added = model.nodes.emplace_back();
        added.name = node.name;
        added.parent = node.parent;
        added.local = node.local;
        added.skin = node.skin;
        added.parts = node.primitives;
        added.castsShadows = node.castsShadows;
        added.shadowOnly = node.shadowOnly;
        if (node.light.has_value() && *node.light < data.lights.size()) {
            const resources::LightSource& source = data.lights[*node.light];
            const bool directional = source.kind == resources::LightKind::Directional;
            added.light = Light{.type = directional                                 ? renderer::LightType::Directional
                                        : source.kind == resources::LightKind::Spot ? renderer::LightType::Spot
                                                                                    : renderer::LightType::Point,
                                .color = source.color,
                                .intensity = source.intensity,
                                .range = source.range.value_or(renderer::LightRange(source.intensity)),
                                .innerAngle = source.innerConeAngle,
                                .outerAngle = source.outerConeAngle};
        }
        restPose.push_back(node.local);
        parents.push_back(node.parent.has_value() ? static_cast<std::int32_t>(*node.parent) : animation::kNoParent);
        names.push_back(node.name);
    }
    model.skins.reserve(data.skins.size());
    for (const resources::SkinData& skin : data.skins) {
        model.skins.push_back({skin.joints, std::make_shared<const std::vector<glm::mat4>>(skin.inverseBindMatrices)});
    }
    if (!data.animations.empty()) {
        model.clips = std::make_shared<const animation::ClipSet>(
            animation::MakeClipSet(data.animations, std::move(restPose), std::move(parents), std::move(names)));
    }
    return model;
}

core::Result<const Model*> AssetLibrary::AddModel(std::string key, resources::ModelData data) {
    if (const Model* found = m_models.Find(key)) {
        return found;
    }
    DecodedModel decoded{std::move(data), {}};
    // Files under the root (ADR-0159), as a file model's images are: many blocks share one set of textures, read
    // once.
    DAI_TRY(DecodeImages(decoded, m_root, key,
                         [this](const std::string& textureKey) { return m_textures.Find(textureKey) != nullptr; }));
    return Build(std::move(key), std::move(decoded));
}

core::Result<const Model*> AssetLibrary::Build(std::string key, core::Result<DecodedModel> decoded) {
    if (const Model* found = m_models.Find(key)) {
        return found; // Loaded in the meantime by another request.
    }
    if (!decoded) {
        return tl::unexpected(std::move(decoded.error()));
    }
    const auto start = std::chrono::steady_clock::now();
    DAI_TRY_ASSIGN(Model model, BuildModel(*decoded, key));
    // The time spent on the main thread, creating GPU objects: what a load costs the frame loop.
    const std::chrono::duration<double, std::milli> built = std::chrono::steady_clock::now() - start;
    DAI_LOG_INFO(kModule,
                 "Loaded model '{}': {} meshes, {} materials, {} images, {} skins, {} animations, built in {:.1f} ms",
                 key, decoded->data.primitives.size(), decoded->data.materials.size(), decoded->data.images.size(),
                 decoded->data.skins.size(), decoded->data.animations.size(), built.count());
    return &m_models.Insert(std::move(key), std::move(model));
}

core::Result<renderer::ParticleEffectHandle>
AssetLibrary::CreateParticleEffect(const renderer::ParticleEffectDesc& desc) {
    DAI_TRY_ASSIGN(renderer::ParticleEffectHandle effect, m_renderer->CreateParticleEffect(desc));
    m_particleEffects.push_back(effect);
    return effect;
}

core::Result<ParticleEffectFile> AssetLibrary::ReadParticleEffect(const std::string& identity,
                                                                  const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        return core::MakeError(core::ErrorCode::IoError, kModule, std::format("Cannot read '{}'", identity));
    }
    const std::string json{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    core::Result<ParticleEffectFile> parsed = ParseParticleEffect(json);
    if (!parsed) {
        return core::MakeError(parsed.error().code, kModule, std::format("'{}': {}", identity, parsed.error().message));
    }
    // The texture and the mesh are found from the file's directory.
    const std::size_t slash = identity.rfind('/');
    const std::string directory = slash == std::string::npos ? std::string{} : identity.substr(0, slash + 1);
    if (!parsed->texture.empty()) {
        core::Result<rhi::TextureHandle> texture = LoadTexture(directory + parsed->texture);
        if (!texture) {
            return core::MakeError(texture.error().code, kModule,
                                   std::format("'{}': its texture: {}", identity, texture.error().message));
        }
        parsed->desc.texture = *texture;
    }
    if (!parsed->mesh.empty()) {
        // A mesh effect draws the first part of its model, with its material.
        core::Result<const Model*> model = LoadModel(directory + parsed->mesh);
        if (!model) {
            return core::MakeError(model.error().code, kModule,
                                   std::format("'{}': its mesh: {}", identity, model.error().message));
        }
        if ((*model)->parts.empty()) {
            return core::MakeError(core::ErrorCode::InvalidArgument, kModule,
                                   std::format("'{}': its mesh '{}' has no mesh", identity, parsed->mesh));
        }
        parsed->desc.mesh = (*model)->parts.front().mesh;
        parsed->desc.material = (*model)->parts.front().material;
    }
    if (!parsed->lightPositive.empty()) {
        // Light maps are amounts of light, not colors: read as they are.
        for (auto [path, handle] : {std::pair{&parsed->lightPositive, &parsed->desc.lightPositive},
                                    std::pair{&parsed->lightNegative, &parsed->desc.lightNegative}}) {
            core::Result<rhi::TextureHandle> map = LoadTexture(directory + *path, resources::TextureUse::Data);
            if (!map) {
                return core::MakeError(map.error().code, kModule,
                                       std::format("'{}': its light map: {}", identity, map.error().message));
            }
            *handle = *map;
        }
    }
    if (parsed->hitDecal.has_value()) {
        core::Result<rhi::TextureHandle> image = LoadTexture(directory + parsed->hitDecal->texture);
        if (!image) {
            return core::MakeError(image.error().code, kModule,
                                   std::format("'{}': its hit decal: {}", identity, image.error().message));
        }
        parsed->hitDecal->image = *image;
    }
    // The effects it spawns, loaded first; an effect that leads back to itself would never end.
    m_effectsReading.push_back(identity);
    struct Done {
        std::vector<std::string>& reading;
        ~Done() { reading.pop_back(); }
    } done{m_effectsReading};
    for (auto [path, emitter, name] : {std::tuple{&parsed->deathEffect, &parsed->desc.onDeath, "onDeath"},
                                       std::tuple{&parsed->hitEffect, &parsed->desc.onHit, "onHit"}}) {
        if (path->empty()) {
            continue;
        }
        DAI_TRY_ASSIGN(std::string target, resources::NormalizeAssetPath(directory + *path));
        if (std::find(m_effectsReading.begin(), m_effectsReading.end(), target) != m_effectsReading.end()) {
            return core::MakeError(core::ErrorCode::InvalidArgument, kModule,
                                   std::format("'{}': its {} effect '{}' leads back to it", identity, name, target));
        }
        core::Result<ParticleEffectAsset> spawned = LoadParticleEffect(target);
        if (!spawned) {
            return core::MakeError(spawned.error().code, kModule,
                                   std::format("'{}': its {} effect: {}", identity, name, spawned.error().message));
        }
        emitter->effect = spawned->effect;
    }
    return parsed;
}

core::Result<ParticleEffectAsset> AssetLibrary::LoadParticleEffect(std::string_view path) {
    DAI_TRY_ASSIGN(std::string identity, resources::NormalizeAssetPath(path));
    if (const auto found = m_effectFiles.find(identity); found != m_effectFiles.end()) {
        return found->second.asset;
    }
    DAI_TRY_ASSIGN(std::filesystem::path file, resources::ResolveAssetPath(m_root, identity));
    std::error_code error;
    const std::filesystem::file_time_type written = std::filesystem::last_write_time(file, error);
    DAI_TRY_ASSIGN(ParticleEffectFile read, ReadParticleEffect(identity, file));
    DAI_TRY_ASSIGN(renderer::ParticleEffectHandle effect, CreateParticleEffect(read.desc));
    if (read.hitDecal.has_value()) {
        m_hitDecals[effect] = std::move(*read.hitDecal);
    }
    const ParticleEffectAsset asset{effect, std::move(read.emission)};
    m_effectFiles.emplace(std::move(identity), EffectFile{asset, std::move(file), written});
    return asset;
}

const ParticleHitDecal* AssetLibrary::HitDecalOf(renderer::ParticleEffectHandle effect) const {
    const auto found = m_hitDecals.find(effect);
    return found != m_hitDecals.end() ? &found->second : nullptr;
}

bool AssetLibrary::UpdateMaterial(const Model& model, std::uint32_t index, const resources::MaterialData& values) {
    if (index >= model.materials.size()) {
        return false;
    }
    Model::Material& material = model.materials[index];
    material.values = values;
    ApplyValues(material.desc, values);
    return m_renderer->UpdateMaterial(material.handle, material.desc);
}

core::Result<std::shared_ptr<const Level>> AssetLibrary::LoadPrefab(std::string_view path) {
    DAI_TRY_ASSIGN(std::string identity, resources::NormalizeAssetPath(path));
    DAI_TRY_ASSIGN(std::filesystem::path file, resources::ResolveAssetPath(m_root, identity));
    std::error_code error;
    const std::filesystem::file_time_type written = std::filesystem::last_write_time(file, error);
    if (const auto found = m_prefabFiles.find(identity);
        found != m_prefabFiles.end() && !error && found->second.written == written) {
        return found->second.level;
    }
    core::Result<Level> level = LoadLevelFile(file);
    if (!level) {
        return core::MakeError(level.error().code, kModule,
                               std::format("The prefab '{}': {}", identity, level.error().message));
    }
    auto shared = std::make_shared<const Level>(std::move(*level));
    m_prefabFiles[identity] = PrefabFile{shared, written};
    return shared;
}

core::Result<RibbonEffect> AssetLibrary::ReadRibbonEffect(const std::string& identity,
                                                          const std::filesystem::path& file) {
    std::ifstream stream(file, std::ios::binary);
    if (!stream) {
        return core::MakeError(core::ErrorCode::IoError, kModule, std::format("Cannot read '{}'", identity));
    }
    const std::string json{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    core::Result<RibbonEffectFile> parsed = ParseRibbonEffect(json);
    if (!parsed) {
        return core::MakeError(parsed.error().code, kModule, std::format("'{}': {}", identity, parsed.error().message));
    }
    if (!parsed->texture.empty()) {
        const std::size_t slash = identity.rfind('/');
        const std::string directory = slash == std::string::npos ? std::string{} : identity.substr(0, slash + 1);
        core::Result<rhi::TextureHandle> texture = LoadTexture(directory + parsed->texture);
        if (!texture) {
            return core::MakeError(texture.error().code, kModule,
                                   std::format("'{}': its texture: {}", identity, texture.error().message));
        }
        parsed->effect.texture = *texture;
    }
    return std::move(parsed->effect);
}

core::Result<std::shared_ptr<const RibbonEffect>> AssetLibrary::LoadRibbonEffect(std::string_view path) {
    DAI_TRY_ASSIGN(std::string identity, resources::NormalizeAssetPath(path));
    if (const auto found = m_ribbonFiles.find(identity); found != m_ribbonFiles.end()) {
        return std::shared_ptr<const RibbonEffect>(found->second.effect);
    }
    DAI_TRY_ASSIGN(std::filesystem::path file, resources::ResolveAssetPath(m_root, identity));
    std::error_code error;
    const std::filesystem::file_time_type written = std::filesystem::last_write_time(file, error);
    DAI_TRY_ASSIGN(RibbonEffect read, ReadRibbonEffect(identity, file));
    auto effect = std::make_shared<RibbonEffect>(std::move(read));
    m_ribbonFiles.emplace(std::move(identity), RibbonFile{effect, std::move(file), written});
    return std::shared_ptr<const RibbonEffect>(std::move(effect));
}

std::vector<ParticleEffectAsset> AssetLibrary::ReloadChangedParticleEffects() {
    // Ribbons change in place, for every emitter that shares them.
    for (auto& [identity, loaded] : m_ribbonFiles) {
        std::error_code error;
        const std::filesystem::file_time_type written = std::filesystem::last_write_time(loaded.file, error);
        if (error || written == loaded.written) {
            continue;
        }
        loaded.written = written;
        core::Result<RibbonEffect> read = ReadRibbonEffect(identity, loaded.file);
        if (!read) {
            DAI_LOG_WARNING(kModule, "Ribbon not reloaded: {}", core::Format(read.error()));
            continue;
        }
        *loaded.effect = std::move(*read);
        DAI_LOG_INFO(kModule, "Reloaded ribbon '{}'", identity);
    }
    std::vector<ParticleEffectAsset> reloaded;
    for (auto& [identity, loaded] : m_effectFiles) {
        std::error_code error;
        const std::filesystem::file_time_type written = std::filesystem::last_write_time(loaded.file, error);
        if (error || written == loaded.written) {
            continue;
        }
        loaded.written = written;
        core::Result<ParticleEffectFile> read = ReadParticleEffect(identity, loaded.file);
        if (!read) {
            DAI_LOG_WARNING(kModule, "Particle effect not reloaded: {}", core::Format(read.error()));
            continue;
        }
        m_renderer->UpdateParticleEffect(loaded.asset.effect, read->desc);
        if (read->hitDecal.has_value()) {
            m_hitDecals[loaded.asset.effect] = std::move(*read->hitDecal);
        } else {
            m_hitDecals.erase(loaded.asset.effect);
        }
        loaded.asset.emission = std::move(read->emission);
        reloaded.push_back(loaded.asset);
        DAI_LOG_INFO(kModule, "Reloaded particle effect '{}'", identity);
    }
    return reloaded;
}

core::Result<rhi::TextureHandle> AssetLibrary::LoadTexture(std::string_view path, resources::TextureUse use) {
    DAI_TRY_ASSIGN(std::string identity, resources::NormalizeAssetPath(path));
    DAI_TRY_ASSIGN(std::filesystem::path file, resources::ResolveAssetPath(m_root, identity));
    std::string key = std::format("{}|{}", identity, ToString(use));
    m_keptTextures.insert(key);
    DecodedImage image{identity, std::move(key), resources::LoadImageFile(file, use)};
    return FindOrCreateTexture(image);
}

core::Result<rhi::TextureHandle> AssetLibrary::LoadCubeTexture(std::span<const std::string, 6> faces) {
    std::array<std::string, 6> identities;
    std::string key = "cube";
    for (std::size_t face = 0; face < faces.size(); ++face) {
        DAI_TRY_ASSIGN(identities[face], resources::NormalizeAssetPath(faces[face]));
        key += "|" + identities[face];
    }
    if (const rhi::TextureHandle* found = m_textures.Find(key)) {
        return *found;
    }
    std::array<resources::ImageData, 6> images;
    for (std::size_t face = 0; face < faces.size(); ++face) {
        DAI_TRY_ASSIGN(std::filesystem::path file, resources::ResolveAssetPath(m_root, identities[face]));
        DAI_TRY_ASSIGN(images[face], resources::LoadImageFile(file, resources::TextureUse::Color));
    }
    DAI_TRY_ASSIGN(rhi::TextureHandle texture,
                   renderer::CreateCubeTexture(m_renderer->Device(), images, identities.front()));
    m_textures.Insert(key, texture);
    return texture;
}

core::Result<rhi::TextureHandle> AssetLibrary::LoadLightProfile(std::string_view path) {
    DAI_TRY_ASSIGN(std::string identity, resources::NormalizeAssetPath(path));
    const std::string key = "profile|" + identity;
    if (const rhi::TextureHandle* found = m_textures.Find(key)) {
        return *found;
    }
    DAI_TRY_ASSIGN(std::filesystem::path file, resources::ResolveAssetPath(m_root, identity));
    DAI_TRY_ASSIGN(const resources::LightProfile profile, resources::LoadIesFile(file));
    // Half floats, which every GPU filters: a row of the intensity by angle from the axis (ADR-0057).
    std::vector<std::uint16_t> texels;
    texels.reserve(profile.samples.size());
    for (const float sample : profile.samples) {
        texels.push_back(glm::packHalf1x16(sample));
    }
    rhi::Device& device = m_renderer->Device();
    DAI_TRY_ASSIGN(rhi::TextureHandle texture,
                   device.CreateTexture({.extent = {static_cast<std::uint32_t>(texels.size()), 1},
                                         .format = rhi::Format::R16Float,
                                         .usage = rhi::TextureUsage::Sampled | rhi::TextureUsage::TransferDst,
                                         .name = identity}));
    if (core::Result<void> uploaded = device.UploadTexture(texture, std::as_bytes(std::span(texels))); !uploaded) {
        device.DestroyTexture(texture);
        return tl::unexpected(uploaded.error());
    }
    m_textures.Insert(key, texture);
    DAI_LOG_INFO(kModule, "Loaded light profile '{}', {:.0f} cd at its brightest", identity, profile.peakCandela);
    return texture;
}

std::vector<AssetLibrary::AssetInfo> AssetLibrary::Describe() const {
    std::vector<AssetInfo> assets;
    m_models.ForEachEntry(
        [&assets](const std::string& key, const Model& /*model*/) { assets.push_back({AssetInfo::Kind::Model, key}); });
    m_textures.ForEachEntry([&assets](const std::string& key, const rhi::TextureHandle& /*texture*/) {
        assets.push_back({AssetInfo::Kind::Texture, key});
    });
    m_fonts.ForEachEntry([&assets](const std::string& key, const ui::Font& /*font*/) {
        assets.push_back({AssetInfo::Kind::Font, key});
    });
    return assets;
}

core::Result<const ui::Font*> AssetLibrary::LoadFont(std::string_view path) {
    DAI_PROFILE_SCOPE("scene::LoadFont");
    DAI_TRY_ASSIGN(std::string key, resources::NormalizeAssetPath(path));
    if (const ui::Font* found = m_fonts.Find(key)) {
        return found;
    }
    DAI_TRY_ASSIGN(std::filesystem::path file, resources::ResolveAssetPath(m_root, key));
    const auto start = std::chrono::steady_clock::now();
    DAI_TRY_ASSIGN(resources::FontData data, resources::LoadFontFile(file));
    DAI_TRY_ASSIGN(rhi::TextureHandle atlas, ui::CreateFontAtlas(m_renderer->Device(), data, key));
    DAI_LOG_INFO(
        kModule, "Font '{}' baked in {} ms: {} glyphs, {}x{} atlas", key,
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count(),
        data.glyphs.size(), data.atlasWidth, data.atlasHeight);
    return &m_fonts.Insert(std::move(key), ui::Font{std::move(data), atlas});
}

core::Result<const Model*> AssetLibrary::LoadModel(std::string_view path) {
    DAI_PROFILE_SCOPE("scene::LoadModel");
    DAI_TRY_ASSIGN(std::string key, resources::NormalizeAssetPath(path));
    if (const Model* found = m_models.Find(key)) {
        return found;
    }
    core::Result<DecodedModel> decoded = Decode(m_root, key);
    return Build(std::move(key), std::move(decoded));
}

bool AssetLibrary::Release(std::string_view path) {
    const core::Result<std::string> key = resources::NormalizeAssetPath(path);
    const std::unique_ptr<Model> model = key ? m_models.Remove(*key) : nullptr;
    if (model == nullptr) {
        return false;
    }
    const auto texturesOf = [](const renderer::MaterialDesc& desc) {
        return std::array{desc.baseColorTexture, desc.metallicRoughnessTexture, desc.normalTexture,
                          desc.occlusionTexture, desc.emissiveTexture};
    };
    std::vector<rhi::TextureHandle> unused;
    for (const Model::Material& material : model->materials) {
        for (const rhi::TextureHandle texture : texturesOf(material.desc)) {
            if (!texture.IsNull() && std::ranges::find(unused, texture) == unused.end()) {
                unused.push_back(texture);
            }
        }
    }
    m_models.ForEach([&](const Model& other) {
        for (const Model::Material& material : other.materials) {
            for (const rhi::TextureHandle texture : texturesOf(material.desc)) {
                std::erase(unused, texture);
            }
        }
    });
    std::vector<std::string> keys;
    m_textures.ForEachEntry([&](const std::string& name, const rhi::TextureHandle& texture) {
        if (std::ranges::find(unused, texture) == unused.end()) {
            return;
        }
        if (m_keptTextures.contains(name)) {
            std::erase(unused, texture);
        } else {
            keys.push_back(name);
        }
    });
    // The materials before the textures they refer to. The device keeps all of it until no frame uses it.
    for (const Model::Material& material : model->materials) {
        m_renderer->DestroyMaterial(material.handle);
        std::erase(m_materials, material.handle);
    }
    for (const Model::Part& part : model->parts) {
        m_renderer->DestroyMesh(part.mesh);
        std::erase(m_meshes, part.mesh);
    }
    for (const std::string& name : keys) {
        m_renderer->Device().DestroyTexture(*m_textures.Find(name));
        m_textures.Remove(name);
    }
    DAI_LOG_INFO(kModule, "Released model '{}' and {} textures", *key, keys.size());
    return true;
}

void AssetLibrary::LoadModelAsync(std::string_view path, core::WorkerPool& workers,
                                  std::function<void(core::Result<const Model*>)> done) {
    core::Result<std::string> key = resources::NormalizeAssetPath(path);
    if (!key) {
        done(tl::unexpected(std::move(key.error())));
        return;
    }
    if (const Model* found = m_models.Find(*key)) {
        done(found);
        return;
    }

    // The id is known once Submit returns. The job may finish before that, but its result waits for
    // Deliver, which runs on this thread.
    auto job = std::make_shared<core::JobId>(0);
    *job = workers.Submit([root = m_root, key = *key] { return Decode(root, key); },
                          [this, key = *key, job, done = std::move(done)](core::Result<DecodedModel> decoded) {
                              std::erase_if(m_pending, [&job](const PendingLoad& load) { return load.job == *job; });
                              done(Build(key, std::move(decoded)));
                          });
    m_pending.push_back({&workers, *job});
}

core::Result<ecs::Entity> Instantiate(ecs::World& world, const Model& model) {
    const ecs::Entity root = world.Create();
    world.Add<ecs::LocalTransform>(root);

    std::vector<ecs::Entity> entities;
    entities.reserve(model.nodes.size());
    // Joints may come after the meshes that follow them, so those are given their joints at the end.
    std::vector<std::pair<ecs::Entity, std::uint32_t>> skinned;
    for (const Model::Node& node : model.nodes) {
        const ecs::Entity entity = world.Create();
        ecs::LocalTransform transform;
        static_cast<math::Transform&>(transform) = node.local;
        world.Add<ecs::LocalTransform>(entity, transform);
        const ecs::Entity parent = node.parent.has_value() ? entities[*node.parent] : root;
        DAI_TRY(world.SetParent(entity, parent));
        entities.push_back(entity);
        if (!node.name.empty()) {
            world.Add<NodeName>(entity, node.name);
            world.Add<Tags>(entity, ParseTags(node.name));
        }
        if (node.light.has_value()) {
            world.Add<Light>(entity, *node.light);
        }

        for (std::size_t index = 0; index < node.parts.size(); ++index) {
            const Model::Part& part = model.parts[node.parts[index]];
            ecs::Entity holder = entity;
            if (index > 0) {
                holder = world.Create();
                world.Add<ecs::LocalTransform>(holder);
                DAI_TRY(world.SetParent(holder, entity));
            }
            if (node.skin.has_value() && *node.skin < model.skins.size()) {
                world.Add<SkinnedMeshRenderer>(holder, part.mesh, part.material, std::vector<ecs::Entity>{},
                                               model.skins[*node.skin].inverseBindMatrices, node.castsShadows,
                                               node.shadowOnly, root, part.morphs);
                skinned.emplace_back(holder, *node.skin);
            } else {
                world.Add<MeshRenderer>(holder, part.mesh, part.material, node.castsShadows, node.shadowOnly);
            }
        }
    }

    for (const auto& [entity, skin] : skinned) {
        std::vector<ecs::Entity>& joints = world.Get<SkinnedMeshRenderer>(entity).joints;
        for (const std::uint32_t joint : model.skins[skin].joints) {
            joints.push_back(entities[joint]);
        }
    }
    if (!model.morphNames.empty()) {
        world.Add<MorphWeights>(root, model.morphNames, std::vector<float>(model.morphNames.size()));
    }
    if (model.clips != nullptr) {
        world.Add<animation::Animator>(root, model.clips, entities);
    }
    AddHair(world, root, entities);
    return root;
}

} // namespace daidalos::scene
