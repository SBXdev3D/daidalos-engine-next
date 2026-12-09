// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include "ColorGradeTable.hpp"

#include <daidalos/rhi/Spirv.hpp>

#include <glm/vec4.hpp>
#include <shaders/ColorGrade.cs.spv.h>

#include <utility>
#include <vector>

#include "RenderGraph.hpp"

namespace daidalos::renderer {

namespace {

// Matches ColorGradePushConstants in shaders/ColorGrade.slang.
struct ColorGradePushConstants {
    glm::vec4 lift;
    glm::vec4 gamma;
    glm::vec4 gain;
    glm::vec4 shadows;
    glm::vec4 highlights;
    float black;
    std::uint32_t input;
    std::uint32_t output;
    std::uint32_t size;
};

constexpr std::uint32_t kNone = 0xFFFFFFFF;
constexpr std::uint32_t kGroupSize = 4;

ColorGradePushConstants PushOf(const ColorGrade& grade) {
    return {.lift = glm::vec4(grade.lift, grade.temperature),
            .gamma = glm::vec4(grade.gamma, grade.tint),
            .gain = glm::vec4(grade.gain, grade.contrast),
            .shadows = glm::vec4(grade.shadows, grade.saturation),
            .highlights = glm::vec4(grade.highlights, grade.keepWarm),
            .black = grade.black,
            .input = kNone,
            .output = kNone,
            .size = ColorGradeTable::kSize};
}

} // namespace

ColorGradeTable::ColorGradeTable(rhi::Device& device) : m_device(&device) {}

ColorGradeTable::ColorGradeTable(ColorGradeTable&& other) noexcept
    : m_device(other.m_device), m_pipeline(std::exchange(other.m_pipeline, {})),
      m_tables(std::exchange(other.m_tables, {})), m_grade(other.m_grade), m_overlay(other.m_overlay) {}

ColorGradeTable::~ColorGradeTable() {
    m_device->DestroyPipeline(m_pipeline);
    for (rhi::TextureHandle& table : m_tables) {
        m_device->DestroyTexture(table);
    }
}

core::Result<ColorGradeTable> ColorGradeTable::Create(rhi::Device& device) {
    ColorGradeTable table(device);
    DAI_TRY_ASSIGN(table.m_pipeline,
                   device.CreateComputePipeline({.shader = rhi::ToSpirv(kColorGradeCsSpirv), .name = "Color grade"}));
    for (std::size_t index = 0; index < table.m_tables.size(); ++index) {
        DAI_TRY_ASSIGN(table.m_tables[index],
                       device.CreateTexture({.extent = {kSize, kSize},
                                             .format = rhi::Format::Rgba16Float,
                                             .usage = rhi::TextureUsage::Storage | rhi::TextureUsage::Sampled,
                                             .depth = kSize,
                                             .name = index == 0 ? "Color grade" : "Color grade with overlay"}));
    }
    return table;
}

rhi::TextureHandle ColorGradeTable::AddTo(RenderGraph& graph, const ColorGrade& grade, const ColorGrade& overlay) {
    const bool overlaid = ChangesColor(overlay);
    const rhi::TextureHandle result = overlaid ? m_tables[1] : m_tables[0];
    const bool gradeChanged = m_grade != grade;
    if (!gradeChanged && (!overlaid || m_overlay == overlay)) {
        return result;
    }
    const rhi::PipelineHandle pipeline = m_pipeline;
    const auto bake = [&graph, pipeline](const char* name, ColorGradePushConstants push,
                                         std::vector<rhi::TextureUse> textures) {
        graph.AddPass({.name = name, .group = "Color grade", .textures = std::move(textures)},
                      [pipeline, push](rhi::CommandList& commands) {
                          constexpr std::uint32_t kGroups = (kSize + kGroupSize - 1) / kGroupSize;
                          commands.BindPipeline(pipeline);
                          commands.Push(push);
                          commands.Dispatch(kGroups, kGroups, kGroups);
                      });
    };
    if (gradeChanged) {
        ColorGradePushConstants push = PushOf(grade);
        push.output = m_device->StorageImageIndex(m_tables[0]);
        bake("Color grade", push, {{m_tables[0], rhi::Access::ComputeShaderWrite, true}});
        m_grade = grade;
    }
    if (overlaid) {
        ColorGradePushConstants push = PushOf(overlay);
        push.input = m_device->BindlessIndex(m_tables[0]);
        push.output = m_device->StorageImageIndex(m_tables[1]);
        bake("Color grade overlay", push,
             {{m_tables[1], rhi::Access::ComputeShaderWrite, true}, {m_tables[0], rhi::Access::ComputeShaderRead}});
        m_overlay = overlay;
    } else {
        m_overlay.reset();
    }
    return result;
}

} // namespace daidalos::renderer
