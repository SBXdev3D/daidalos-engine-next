// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/renderer/SceneView.hpp>
#include <daidalos/resources/ImageData.hpp>
#include <daidalos/rhi/Device.hpp>

#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <cstdint>
#include <limits>
#include <span>
#include <string>
#include <string_view>

namespace daidalos::renderer {

/// A metallic-roughness material on the GPU. Textures are optional and must outlive the material.
/// How light behaves under a surface (ADR-0155).
enum class Shading : std::uint8_t {
    Standard,
    /// Light scatters under it: the diffuse light blurs by a skin's profile, red farthest.
    Skin,
    /// Strands along the texture's v: highlights stretch across them, a white one and a tinted one.
    Hair,
    /// A wet cornea over an iris that sits deeper: the iris shifts with the view.
    Eye,
};

/// The shading named in a material's extras ("skin", "hair", "eye"), Standard for anything else.
[[nodiscard]] Shading ShadingNamed(std::string_view name);

struct MaterialDesc {
    glm::vec4 baseColorFactor{1.0f};
    glm::vec3 emissiveFactor{0.0f};
    /// The emission is a light (ADR-0044): its triangles light the scene, as lamps do. Otherwise it is only
    /// seen, by the camera and by reflections.
    bool emissiveLight = true;
    float metallicFactor = 1.0f;
    float roughnessFactor = 1.0f;
    float normalScale = 1.0f;
    float occlusionStrength = 1.0f;
    /// Pixels with a lower alpha are discarded. 0 keeps every pixel.
    float alphaCutoff = 0.0f;
    /// Blended over the frame by its alpha (glTF's alphaMode BLEND, ADR-0157): drawn after glass, farthest
    /// first, lit as a thin sheet; it casts no shadow and rays don't see it.
    bool blend = false;
    /// Draws both sides of the triangles.
    bool doubleSided = false;
    /// Glass (ADR-0042): the fraction of the light that goes through, tinted by the base color. Above zero,
    /// the material is drawn by the glass pass, after everything opaque, and casts no shadow.
    float transmission = 0.0f;
    /// The index of refraction: how much light bends, and how much the glass reflects.
    float ior = 1.5f;
    /// Glass: how much rain runs down it, from 0 to 1 (ADR-0158): drops that come and go, and drops that run
    /// down leaving a trail, which bend its reflection and what is seen through it.
    float rain = 0.0f;
    /// How much years without care show on it, from 0 to 1 (ADR-0172): stains that darken and dull it, runs
    /// down its upright faces, dust on those that look up. The pattern is fixed to each object.
    float age = 0.0f;
    /// Thin glass, such as a window, bends nothing. Thick glass is a closed mesh: light bends where it enters
    /// and where it leaves, and is absorbed on the way.
    bool thin = true;
    /// Thick glass: the color white light takes after attenuationDistance meters inside it.
    glm::vec3 attenuationColor{1.0f};
    float attenuationDistance = std::numeric_limits<float>::infinity();
    /// A clear varnish over the material (KHR_materials_clearcoat): how much of it, from 0 to 1, and its own
    /// roughness. Its reflection sits over the base, which it dims by what it reflects (ADR-0056).
    float clearcoat = 0.0f;
    float clearcoatRoughness = 0.0f;
    /// The soft rim of light of cloth, felt and dust (KHR_materials_sheen): its color, black for none, and its
    /// roughness.
    glm::vec3 sheenColor{0.0f};
    float sheenRoughness = 0.0f;
    /// How much water the surface soaks up (ADR-0061): wet, a porous surface (concrete, cloth, wood) darkens
    /// much, a sealed one (metal, glazed tile) little. From the material's glTF extras {"porosity": 0.7}.
    float porosity = 0.5f;
    /// Relief from a height map (ADR-0064): meters from the lowest to the highest point of the height in the
    /// metallic-roughness texture's alpha, which texture-tool relief packs there. The relief shadows the
    /// light that grazes the surface. 0 for none. From the material's glTF extras {"height": 0.012}.
    float heightScale = 0.0f;
    /// How light behaves under the surface (ADR-0155).
    Shading shading = Shading::Standard;
    /// Skin: meters light travels under it before it leaves, the width of the blur.
    float scatterDistance = 0.004f;
    /// Eyes: the centers of the two irises in the base color texture (u, v, u, v), their radius and their
    /// depth under the cornea, in texture coordinates. A radius of 0 refracts nothing.
    glm::vec4 irises{0.0f};
    float irisRadius = 0.0f;
    float irisDepth = 0.0f;
    rhi::TextureHandle baseColorTexture;
    rhi::TextureHandle metallicRoughnessTexture;
    rhi::TextureHandle normalTexture;
    rhi::TextureHandle occlusionTexture;
    rhi::TextureHandle emissiveTexture;
};

/// Creates a sampled texture from an image and uploads it. Not allowed between
/// rhi::Device::BeginFrame and EndFrame.
[[nodiscard]] core::Result<rhi::TextureHandle> CreateTexture(rhi::Device& device, const resources::ImageData& image,
                                                             const std::string& name);

/// Creates a sampled cube texture from six square images of the same size and format, in the order +X, -X,
/// +Y, -Y, +Z, -Z (rhi::TextureDesc::cube), and uploads it. Fails with InvalidArgument if they differ.
[[nodiscard]] core::Result<rhi::TextureHandle>
CreateCubeTexture(rhi::Device& device, std::span<const resources::ImageData, 6> faces, const std::string& name);

} // namespace daidalos::renderer
