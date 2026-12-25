// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/ecs/Transform.hpp>
#include <daidalos/math/Axes.hpp>
#include <daidalos/scene/Components.hpp>
#include <daidalos/scene/Perception.hpp>

#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

namespace daidalos::scene {

namespace {

// How much of its reach a sound keeps goes with the pressure let through, at this power: through a wooden door or a
// plaster wall, a quarter (ADR-0211).
constexpr float kLoudness = 0.5f;
// What a sound meets within this many metres is one wall.
constexpr float kWallThickness = 0.4f;
// A sound's line leaves the floor it is made on, and ends at the ears of who listens; on its way round, it meets the
// doors at their middle.
constexpr float kOffTheFloor = 0.3f;
constexpr float kEar = 1.45f;
constexpr float kDoorHeight = 1.1f;
// A way round has to come this near to the noise: not to the near side of a shut door it is behind.
constexpr float kNearEnough = 0.75f;

} // namespace

float Illuminance(ecs::World& world, const physics::PhysicsWorld* physics, const glm::vec3& point, ecs::Entity skip,
                  physics::BodyId ignore) {
    float lux = 0.0f;
    world.Each<Light, ecs::WorldTransform>(
        [&](ecs::Entity entity, const Light& light, const ecs::WorldTransform& transform) {
            if (!light.enabled || entity == skip) {
                return;
            }
            const LightState* state = world.TryGet<LightState>(entity);
            const float factor = state != nullptr ? state->factor : 1.0f;
            if (factor <= 0.0f) {
                return;
            }
            const glm::vec3 axis = -glm::normalize(glm::vec3(transform.matrix[2]));
            glm::vec3 toLight;
            float distance;
            float arriving;
            if (light.type == renderer::LightType::Directional) {
                toLight = -axis;
                distance = 1000.0f;
                arriving = light.intensity;
            } else {
                const glm::vec3 offset = glm::vec3(transform.matrix[3]) - point;
                distance = glm::length(offset);
                if (distance >= light.range || distance < 1e-3f) {
                    return;
                }
                toLight = offset / distance;
                // Inverse square, faded to nothing at the range, as the renderer's window does (ADR-0043).
                const float ratio = distance / light.range;
                const float window = std::clamp(1.0f - ratio * ratio * ratio * ratio, 0.0f, 1.0f);
                arriving = light.intensity / std::max(distance * distance, 0.01f) * window * window;
                if (light.type == renderer::LightType::Spot) {
                    const float cosine = glm::dot(-toLight, axis);
                    const float outer = std::cos(light.outerAngle);
                    const float inner = std::cos(light.innerAngle);
                    arriving *= std::clamp((cosine - outer) / std::max(inner - outer, 1e-4f), 0.0f, 1.0f);
                }
            }
            if (arriving <= 0.0f) {
                return;
            }
            // One shadow ray, stopping short of the lamp, whose own fixture would block it.
            if (physics != nullptr &&
                physics->CastRay(point, toLight, std::max(distance - 0.3f, 0.0f), ignore).has_value()) {
                return;
            }
            lux += arriving * factor;
        });
    return lux;
}

float Exposure(float lux, float lit) {
    const float share = lit > 0.0f ? std::max(lux, 0.0f) / lit : 1.0f;
    return std::clamp(std::log10((share * 100.0f) + 1.0f) / 2.0f, 0.0f, 1.0f);
}

float LoudnessThrough(const audio::AcousticMaterial& material) {
    const float pressure = *std::ranges::max_element(material.transmission);
    return std::pow(std::clamp(pressure, 0.0f, 1.0f), kLoudness);
}

float LoudnessBetween(const physics::PhysicsWorld& physics, const glm::vec3& from, const glm::vec3& to,
                      const SoundMaterials& materials, bool onlyDoors) {
    float loudness = 1.0f;
    // The wall the line is in or just left: how much it lets through, what it is made of, and where it was last met.
    float wall = 1.0f;
    float lastMet = -kWallThickness;
    std::vector<physics::BodyId> inside;
    for (const physics::Barrier& barrier : physics.Barriers(from, to)) {
        if (onlyDoors && !barrier.moves) {
            continue;
        }
        const auto entered = std::ranges::find(inside, barrier.body);
        const bool known = entered != inside.end();
        if (barrier.leaving && known) {
            inside.erase(entered);
            lastMet = barrier.distance;
            continue;
        }
        if (!barrier.leaving && !known) {
            inside.push_back(barrier.body);
        }
        const float through = LoudnessThrough(materials ? materials(barrier.body) : audio::AcousticMaterial{});
        if (barrier.distance - lastMet >= kWallThickness) {
            loudness *= std::exchange(wall, 1.0f);
        }
        wall = std::min(wall, through);
        lastMet = barrier.distance;
    }
    return loudness * wall;
}

bool Hears(const SoundSpace& space, const glm::vec3& listener, const Noise& noise) {
    const float straight = glm::distance(listener, noise.position);
    if (straight > noise.reach) {
        return false; // No way is shorter.
    }
    if (space.physics == nullptr && space.mesh == nullptr) {
        return true;
    }
    if (space.physics != nullptr) {
        // Not along the floor both stand on.
        const float loudness = LoudnessBetween(*space.physics, noise.position + (math::kUp * kOffTheFloor),
                                               listener + (math::kUp * kEar), space.materials);
        if (straight <= noise.reach * loudness) {
            return true;
        }
    }
    if (space.mesh == nullptr) {
        return false;
    }
    // Round, along the navigation mesh: a way that stops short of the noise does not carry it.
    const auto lengthOf = [&noise](const std::vector<glm::vec3>& way) {
        if (way.empty() || glm::distance(way.back(), noise.position) > kNearEnough) {
            return std::numeric_limits<float>::infinity();
        }
        float length = 0.0f;
        for (std::size_t index = 1; index < way.size(); ++index) {
            length += glm::distance(way[index - 1], way[index]);
        }
        return length;
    };
    if (lengthOf(space.mesh->FindPath(listener, noise.position)) <= noise.reach) {
        return true;
    }
    if (space.physics == nullptr) {
        return false;
    }
    const std::vector<glm::vec3> way = space.mesh->FindPathThroughDoors(listener, noise.position);
    const float length = lengthOf(way);
    if (length > noise.reach) {
        return false;
    }
    float loudness = 1.0f;
    const glm::vec3 up = math::kUp * kDoorHeight;
    for (std::size_t index = 1; index < way.size() && length <= noise.reach * loudness; ++index) {
        loudness *= LoudnessBetween(*space.physics, way[index - 1] + up, way[index] + up, space.materials, true);
    }
    return length <= noise.reach * loudness;
}

std::size_t UtilityChooser::Choose(std::span<const float> scores) {
    std::size_t best = m_current < scores.size() ? m_current : 0;
    float bestScore = scores.empty() ? 0.0f : scores[best] + (best == m_current ? m_momentum : 0.0f);
    for (std::size_t index = 0; index < scores.size(); ++index) {
        if (scores[index] > bestScore) {
            best = index;
            bestScore = scores[index];
        }
    }
    m_current = best;
    return best;
}

} // namespace daidalos::scene
