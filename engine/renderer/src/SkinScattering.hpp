// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/rhi/Device.hpp>

#include <cstdint>

namespace daidalos::renderer {

class RenderGraph;

/// What the skin's scattering reads each frame.
struct SkinScatteringInputs {
    /// The pixels the frame draws, in the top-left corner of the targets (ADR-0049); Resize's size when zero.
    rhi::Extent extent;
    /// Storage index of the frame's FrameData.
    std::uint32_t frameBuffer = 0;
    /// The diffuse light per unit of diffuse color, the denoiser's, with its variance in alpha.
    rhi::TextureHandle diffuse;
    /// The G-buffer's depth and layers, whose fourth word holds each pixel's shading (ADR-0155).
    rhi::TextureHandle depth;
    rhi::TextureHandle layers;
};

/// Light that scatters under skin (ADR-0155): the diffuse light of skin pixels blurred by a skin's profile,
/// across then down, in meters measured on the surface; other pixels are copied. The Device must outlive it.
class SkinScattering {
public:
    static core::Result<SkinScattering> Create(rhi::Device& device);

    SkinScattering(SkinScattering&& other) noexcept;
    SkinScattering& operator=(SkinScattering&& other) = delete;
    SkinScattering(const SkinScattering&) = delete;
    SkinScattering& operator=(const SkinScattering&) = delete;
    ~SkinScattering();

    /// Follows the size of the frame.
    [[nodiscard]] core::Result<void> Resize(rhi::Extent extent);
    /// Adds the two passes, as "Skin". Valid after Resize.
    void AddTo(RenderGraph& graph, const SkinScatteringInputs& inputs);

    /// The diffuse light with skin's scattering, in the format of its input.
    [[nodiscard]] rhi::TextureHandle Output() const { return m_output; }

private:
    explicit SkinScattering(rhi::Device& device);
    void DestroyTextures();

    rhi::Device* m_device;
    rhi::PipelineHandle m_pipeline;
    /// Blurred across, then down into the output.
    rhi::TextureHandle m_across;
    rhi::TextureHandle m_output;
    rhi::Extent m_extent;
};

} // namespace daidalos::renderer
