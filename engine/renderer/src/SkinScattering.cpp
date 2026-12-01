// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "SkinScattering.hpp"

#include <daidalos/rhi/Spirv.hpp>

#include <shaders/SkinScattering.cs.spv.h>

#include <utility>

#include "MeshPass.hpp"
#include "RenderGraph.hpp"

namespace daidalos::renderer {

namespace {

// Matches SkinPushConstants in shaders/SkinScattering.slang.
struct SkinPushConstants {
    std::uint32_t frameBuffer;
    std::uint32_t source;
    std::uint32_t depth;
    std::uint32_t layers;
    std::uint32_t output;
    std::uint32_t width;
    std::uint32_t height;
    std::uint32_t vertical;
};

constexpr std::uint32_t kGroupSize = 8;

} // namespace

SkinScattering::SkinScattering(rhi::Device& device) : m_device(&device) {}

SkinScattering::SkinScattering(SkinScattering&& other) noexcept
    : m_device(other.m_device), m_pipeline(std::exchange(other.m_pipeline, {})),
      m_across(std::exchange(other.m_across, {})), m_output(std::exchange(other.m_output, {})),
      m_extent(other.m_extent) {}

SkinScattering::~SkinScattering() {
    m_device->DestroyPipeline(m_pipeline);
    DestroyTextures();
}

void SkinScattering::DestroyTextures() {
    m_device->DestroyTexture(m_across);
    m_device->DestroyTexture(m_output);
    m_across = {};
    m_output = {};
}

core::Result<SkinScattering> SkinScattering::Create(rhi::Device& device) {
    SkinScattering skin(device);
    DAI_TRY_ASSIGN(skin.m_pipeline, device.CreateComputePipeline(
                                        {.shader = rhi::ToSpirv(kSkinScatteringCsSpirv), .name = "Skin scattering"}));
    return skin;
}

core::Result<void> SkinScattering::Resize(rhi::Extent extent) {
    if (m_output && extent == m_extent) {
        return {};
    }
    DestroyTextures();
    m_extent = extent;
    const auto create = [this, extent](const char* name) {
        return m_device->CreateTexture({.extent = extent,
                                        .format = MeshPass::kLightFormat,
                                        .usage = rhi::TextureUsage::Storage | rhi::TextureUsage::Sampled,
                                        .name = name});
    };
    DAI_TRY_ASSIGN(m_across, create("Skin across"));
    DAI_TRY_ASSIGN(m_output, create("Skin"));
    return {};
}

void SkinScattering::AddTo(RenderGraph& graph, const SkinScatteringInputs& inputs) {
    const rhi::Extent extent = inputs.extent.width > 0 ? inputs.extent : m_extent;
    const auto pass = [&](const char* name, rhi::TextureHandle source, rhi::TextureHandle output, bool vertical) {
        const SkinPushConstants push{.frameBuffer = inputs.frameBuffer,
                                     .source = m_device->BindlessIndex(source),
                                     .depth = m_device->BindlessIndex(inputs.depth),
                                     .layers = m_device->BindlessIndex(inputs.layers),
                                     .output = m_device->StorageImageIndex(output),
                                     .width = extent.width,
                                     .height = extent.height,
                                     .vertical = vertical ? 1U : 0U};
        graph.AddPass({.name = name,
                       .group = "Skin",
                       .textures = {{output, rhi::Access::ComputeShaderWrite, true},
                                    {source, rhi::Access::ComputeShaderRead},
                                    {inputs.depth, rhi::Access::ComputeShaderRead},
                                    {inputs.layers, rhi::Access::ComputeShaderRead}}},
                      [this, push](rhi::CommandList& commands) {
                          commands.BindPipeline(m_pipeline);
                          commands.Push(push);
                          commands.Dispatch((push.width + kGroupSize - 1) / kGroupSize,
                                            (push.height + kGroupSize - 1) / kGroupSize);
                      });
    };
    pass("Skin across", inputs.diffuse, m_across, false);
    pass("Skin down", m_across, m_output, true);
}

} // namespace daidalos::renderer
