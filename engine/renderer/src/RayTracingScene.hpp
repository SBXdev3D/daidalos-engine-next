// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/core/Result.hpp>
#include <daidalos/rhi/Device.hpp>

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "MeshPass.hpp"

namespace daidalos::renderer {

class RenderGraph;

/// Instance masks: which rays see a draw (ADR-0059). Each kind of ray queries with its own bit. Match the masks
/// in shaders/RayQueries.slangh.
inline constexpr std::uint8_t kMaskShadow = 0x01;
inline constexpr std::uint8_t kMaskCamera = 0x02;
inline constexpr std::uint8_t kMaskReflection = 0x04;
inline constexpr std::uint8_t kMaskIndirect = 0x08;
/// Glass (ADR-0042): only the glass pass and the path tracer see it.
inline constexpr std::uint8_t kMaskGlass = 0x10;
/// What particles collide with: what casts shadows, the level's solid geometry, not the player's weapons.
inline constexpr std::uint8_t kMaskCollision = 0x20;
/// Particles' shadows (ADR-0062): every shadow ray but those of the particles' own lighting sees them.
inline constexpr std::uint8_t kMaskParticleShadow = 0x40;
/// The shadows of who wears a light (ADR-0243): every shadow ray sees them, but for those of the lights worn.
inline constexpr std::uint8_t kMaskWearer = 0x80;
/// The custom index of the particles' instance, by which rays know they met a particle.
inline constexpr std::uint32_t kParticleInstance = 0xFFFFFF;

/// The particles' structure the frame's holds (ADR-0062): a box per slot of the pool, rebuilt each frame
/// from the boxes the last simulation wrote.
struct TracedParticles {
    rhi::AccelerationStructureHandle structure;
    rhi::BufferHandle boxes;
    /// The boxes built: the slots of the pool up to the highest a particle may be in.
    std::uint32_t count = 0;
};

/// The frame's draws as rays see them (ADR-0033): a top-level acceleration structure built each frame
/// over the meshes' bottom-level structures, and a bottom-level structure per skinned draw, refitted each
/// frame to its skinned vertices. Also draws the debug view that traces it from the camera. The Device must
/// outlive it.
class RayTracingScene {
public:
    static core::Result<RayTracingScene> Create(rhi::Device& device, rhi::Format colorFormat);

    RayTracingScene(RayTracingScene&& other) noexcept;
    RayTracingScene& operator=(RayTracingScene&& other) = delete;
    RayTracingScene(const RayTracingScene&) = delete;
    RayTracingScene& operator=(const RayTracingScene&) = delete;
    ~RayTracingScene();

    /// Makes room for this many draws, and the particles, in the structure of a frame slot, and returns the
    /// index shaders trace it by, for FrameData. Call before MeshPass::Prepare.
    [[nodiscard]] core::Result<std::uint32_t> Reserve(std::uint32_t slot, std::size_t draws);
    /// Writes the instances of the frame and makes the skinned draws' structures. Call after
    /// MeshPass::Prepare, with its traced draws, and the particles, if any.
    [[nodiscard]] core::Result<void> Prepare(std::span<const TracedDraw> draws, const TracedParticles& particles = {});
    /// Adds the passes that refit the skinned draws' structures and build the frame's top-level structure, in the
    /// group "Acceleration structures". They must come after MeshPass::AddSkinning and before any pass that
    /// traces rays.
    void AddBuild(RenderGraph& graph);
    /// Adds the debug view over target, as "Ray debug". frameBuffer and instanceBuffer are the storage
    /// indices of the frame's FrameData and instances.
    void AddDebugView(RenderGraph& graph, rhi::TextureHandle target, std::uint32_t frameBuffer,
                      std::uint32_t instanceBuffer);

    /// The structure built for the prepared frame, which passes that trace rays declare.
    [[nodiscard]] rhi::AccelerationStructureHandle Structure() const { return m_slots[m_slot].structure; }

    struct Stats {
        std::uint32_t instances = 0;
        std::uint32_t skinnedStructures = 0;
    };
    [[nodiscard]] const Stats& LastStats() const { return m_stats; }

private:
    struct Slot {
        rhi::AccelerationStructureHandle structure;
        rhi::BufferHandle instances;
        std::uint32_t capacity = 0;
    };
    /// A skinned draw's structure, refitted while the skinned draw in its position keeps the same geometry.
    struct SkinnedStructure {
        rhi::TriangleGeometry geometry;
        rhi::AccelerationStructureHandle structure;
        /// Refitted this frame (TracedDraw::refit), or new.
        bool refit = true;
    };

    explicit RayTracingScene(rhi::Device& device);

    rhi::Device* m_device;
    rhi::PipelineHandle m_debugPipeline;
    std::array<Slot, rhi::kFramesInFlight> m_slots;
    std::uint32_t m_slot = 0;
    std::vector<SkinnedStructure> m_skinned;
    /// What the build passes use, for the prepared frame.
    std::uint32_t m_instanceCount = 0;
    std::uint32_t m_skinnedCount = 0;
    TracedParticles m_particles;
    std::vector<rhi::AccelerationStructureUse> m_bottomLevel;
    std::vector<rhi::AccelerationStructureHandle> m_skinnedHandles;
    std::vector<rhi::AccelerationStructureInstance> m_instances;
    Stats m_stats;
};

} // namespace daidalos::renderer
