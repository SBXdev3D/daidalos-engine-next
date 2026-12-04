// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/ecs/World.hpp>
#include <daidalos/renderer/Renderer.hpp>
#include <daidalos/scene/AssetLibrary.hpp>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <unordered_map>
#include <vector>

namespace daidalos::scene {

/// A box in some space, empty while min > max.
struct Bounds {
    glm::vec3 min{1e30f};
    glm::vec3 max{-1e30f};

    [[nodiscard]] bool Empty() const { return min.x > max.x; }
    void Add(const glm::vec3& point) {
        min = glm::min(min, point);
        max = glm::max(max, point);
    }
    void Add(const Bounds& other) {
        if (!other.Empty()) {
            Add(other.min);
            Add(other.max);
        }
    }
    /// The box around this one once transformed.
    [[nodiscard]] Bounds Transformed(const glm::mat4& matrix) const;
};

struct PickHit {
    ecs::Entity entity;
    float distance = 0.0f;
    glm::vec3 position{0.0f};
    /// The triangle's normal in the world, turned toward the ray's origin.
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    /// The triangle's corners in the world, which vertex snapping goes to (ADR-0108).
    std::array<glm::vec3, 3> corners{};
};

/// Finds what a ray hits of what is drawn, on the CPU (ADR-0055): the triangles that models keep for physics,
/// tested in each drawn entity's own space, behind a box per mesh. A level of the factory's size answers in well
/// under a millisecond, which a click in the editor can afford, without reading anything back from the GPU; and
/// a game lays its things on what is drawn under them with it (ADR-0181).
class MeshPicker {
public:
    /// Learns the triangles of every model the world places (scene::ModelInstance), by mesh.
    void Rebuild(ecs::World& world);
    /// The nearest drawn entity the ray hits, if any. direction need not be normalized. Entities skip says yes to
    /// are passed through, such as locked ones (ADR-0107).
    [[nodiscard]] std::optional<PickHit> Cast(ecs::World& world, const glm::vec3& origin, const glm::vec3& direction,
                                              const std::function<bool(ecs::Entity)>& skip = {}) const;
    /// The box around an entity's own mesh, in world space, or empty.
    [[nodiscard]] Bounds WorldBounds(ecs::World& world, ecs::Entity entity) const;
    /// How far down an entity must go for its lowest point to lie on what is drawn under the middle of it, or
    /// nothing if there is none within most meters. Asked from `from` meters over its lowest point, so that a thing
    /// sunk by less than that into a table comes back up: the answer is then negative. The entity's own meshes
    /// are passed through, and what skip says yes to.
    [[nodiscard]] std::optional<float> DropOnto(ecs::World& world, ecs::Entity entity, float from, float most,
                                                const std::function<bool(ecs::Entity)>& skip = {}) const;

private:
    struct Mesh {
        const Model::Part* part = nullptr;
        Bounds bounds;
    };
    [[nodiscard]] const Mesh* Find(renderer::MeshHandle mesh) const;
    /// The entity and what hangs from it that is not another level entity: those of them that draw a mesh.
    [[nodiscard]] static std::vector<ecs::Entity> Drawn(ecs::World& world, ecs::Entity entity);

    std::unordered_map<renderer::MeshHandle, Mesh> m_meshes;
};

} // namespace daidalos::scene
