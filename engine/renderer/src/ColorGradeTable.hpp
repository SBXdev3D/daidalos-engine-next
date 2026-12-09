// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/renderer/ColorGrade.hpp>
#include <daidalos/rhi/Device.hpp>

#include <array>
#include <cstdint>
#include <optional>

namespace daidalos::renderer {

class RenderGraph;

/// The colour grade's table (ADR-0197): a grade, and the house's or any other grade over it, baked on the GPU into
/// a 3D table of 32 entries a side, which the output pass looks the tone-mapped colour up in. It bakes again
/// only when a grade changes. The Device must outlive it.
class ColorGradeTable {
public:
    static constexpr std::uint32_t kSize = 32;

    static core::Result<ColorGradeTable> Create(rhi::Device& device);

    ColorGradeTable(ColorGradeTable&& other) noexcept;
    ColorGradeTable& operator=(ColorGradeTable&& other) = delete;
    ColorGradeTable(const ColorGradeTable&) = delete;
    ColorGradeTable& operator=(const ColorGradeTable&) = delete;
    ~ColorGradeTable();

    /// Adds the passes that bake the grade, then the overlay over it, when either changed since the last bake,
    /// as "Color grade". Returns the table to look up, which the output pass must read.
    [[nodiscard]] rhi::TextureHandle AddTo(RenderGraph& graph, const ColorGrade& grade, const ColorGrade& overlay);

private:
    explicit ColorGradeTable(rhi::Device& device);

    rhi::Device* m_device;
    rhi::PipelineHandle m_pipeline;
    /// The grade alone, and the grade with the overlay.
    std::array<rhi::TextureHandle, 2> m_tables{};
    std::optional<ColorGrade> m_grade;
    std::optional<ColorGrade> m_overlay;
};

} // namespace daidalos::renderer
