// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/core/Profile.hpp>
#include <daidalos/ecs/Transform.hpp>
#include <daidalos/scene/Cloths.hpp>
#include <daidalos/scene/Components.hpp>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>
#include <glm/matrix.hpp>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <span>
#include <utility>

namespace daidalos::scene {

namespace {

// Points across for each fold, and meters between two points down: a fold needs some points to be round, and a
// cloth that hangs is nearly straight down.
constexpr std::uint32_t kPointsAFold = 6;
constexpr float kAcross = 0.09f;
constexpr float kDown = 0.16f;
constexpr std::uint32_t kMostColumns = 40;
constexpr std::uint32_t kMostRows = 28;

// Meters from the eye within which cloths move, in front of it and behind it, and how many points of them at
// most in a frame, the nearest first: some three curtains (halved after the owner's second play, ADR-0187). Those
// left out the longest come first in the next, and are moved by the time they waited, two frames' at most, so
// that all of them move, less often, and at their pace.
constexpr float kReach = 18.0f;
constexpr float kReachBehind = 5.0f;
constexpr std::size_t kMostPoints = 1600;
constexpr float kMostOwed = 1.0f / 30.0f;
// Meters a second under which a cloth hangs still, and the seconds of that after which it is left to.
constexpr float kStill = 0.02f;
constexpr float kStillFor = 1.0f;
// Seconds a cloth is left to settle when it is made.
constexpr float kSettle = 1.5f;
// Meters behind and in front of a cloth a wall is looked for, and under its hem a floor.
constexpr float kWallWithin = 0.6f;
constexpr float kFloorWithin = 0.6f;
// A hit nearer than this is what the cloth hangs from, not a wall.
constexpr float kTooNear = 0.04f;

constexpr float kTwoPi = 6.2831853f;

// The entity's matrix without its scale: a cloth is as large as its size says.
glm::mat4 RailOf(const glm::mat4& world) {
    glm::mat4 rail = world;
    for (glm::length_t axis = 0; axis < 3; ++axis) {
        const float length = glm::length(glm::vec3(world[axis]));
        rail[axis] = length > 1e-6f ? world[axis] / length : glm::mat4(1.0f)[axis];
    }
    return rail;
}

// How strong a wind is now, around 1: ParticleSimulate.slang's Gust.
float Gust(const glm::vec3& position, const glm::vec3& velocity, float gust, float frequency, float time) {
    if (gust <= 0.0f) {
        return 1.0f;
    }
    const float phase = (kTwoPi * frequency * time) - (glm::dot(position, velocity) * 0.05f);
    return std::max(1.0f + (gust * ((0.6f * std::sin(phase)) + (0.4f * std::sin((phase * 2.37f) + 1.3f)))), 0.0f);
}

// The walls and the floor around a cloth, as planes it stays on its side of: looked for with rays from where it
// hangs, against the level alone.
std::vector<physics::ClothPlane> PlanesAround(const physics::PhysicsWorld& physics, const physics::ClothDesc& desc,
                                              const glm::mat4& rail) {
    std::vector<physics::ClothPlane> planes;
    const glm::vec3 out = glm::vec3(rail[2]);
    const float hung = desc.width * desc.gather;
    // Behind it, then in front: the nearest of what nine rays meet.
    for (const float side : {-1.0f, 1.0f}) {
        std::optional<float> nearest;
        for (const float across : {0.15f, 0.5f, 0.85f}) {
            for (const float down : {0.25f, 0.6f, 0.9f}) {
                const glm::vec3 from =
                    glm::vec3(rail * glm::vec4((across - 0.5f) * hung, -down * desc.height, 0.0f, 1.0f));
                const std::optional<physics::RayHit> hit = physics.CastRayAtLevel(from, out * side, kWallWithin);
                if (hit && hit->distance > kTooNear && (!nearest || hit->distance < *nearest)) {
                    nearest = hit->distance;
                }
            }
        }
        if (nearest) {
            const glm::vec3 normal = out * -side;
            planes.push_back(
                {.normal = normal, .distance = glm::dot(normal, glm::vec3(rail[3]) + (out * side * *nearest))});
        }
    }
    // Under it: the lowest of what three rays meet, so a chair under one end does not hold the whole of it up.
    const glm::vec3 up = glm::vec3(0.0f, 1.0f, 0.0f);
    std::optional<float> floor;
    for (const float across : {0.1f, 0.5f, 0.9f}) {
        const glm::vec3 from = glm::vec3(rail * glm::vec4((across - 0.5f) * hung, -0.05f, 0.0f, 1.0f));
        const std::optional<physics::RayHit> hit = physics.CastRayAtLevel(from, -up, desc.height + kFloorWithin);
        if (hit && hit->normal.y > 0.7f && (!floor || hit->position.y < *floor)) {
            floor = hit->position.y;
        }
    }
    if (floor) {
        planes.push_back({.normal = up, .distance = *floor});
    }
    return planes;
}

// The joints of a cloth, one for each point: what takes the vertex laid flat to where the point is, turned as the
// cloth is there.
void WriteJoints(const physics::Cloth& cloth, std::vector<glm::mat4>& joints) {
    const physics::ClothDesc& desc = cloth.Desc();
    const std::span<const glm::vec3> points = cloth.Points();
    joints.resize(points.size());
    for (std::uint32_t row = 0; row < desc.rows; ++row) {
        for (std::uint32_t column = 0; column < desc.columns; ++column) {
            const std::size_t index = cloth.Index(column, row);
            const glm::mat3 frame = cloth.Frame(column, row);
            const glm::vec3 flat = physics::ClothFlat(desc, column, row);
            joints[index] = glm::mat4(glm::vec4(frame[0], 0.0f), glm::vec4(frame[1], 0.0f), glm::vec4(frame[2], 0.0f),
                                      glm::vec4(points[index] - (frame * flat), 1.0f));
        }
    }
}

// How far a point is from a box, 0 inside it.
float DistanceToBox(const glm::vec3& point, const glm::vec3& lowest, const glm::vec3& highest) {
    return glm::length(glm::max(glm::max(lowest - point, point - highest), glm::vec3(0.0f)));
}

} // namespace

physics::ClothDesc ClothDescOf(const LevelCloth& cloth) {
    physics::ClothDesc desc;
    desc.width = std::max(cloth.size.x, 0.05f);
    desc.height = std::max(cloth.size.y, 0.05f);
    desc.gather = std::clamp(cloth.gather, 0.3f, 1.0f);
    desc.folds = desc.gather < 0.99f ? std::clamp(cloth.folds, 1U, (kMostColumns - 1) / kPointsAFold) : 0U;
    desc.weight = cloth.weight;
    desc.limp = cloth.limp;
    const auto across = static_cast<std::uint32_t>(std::lround(desc.width / kAcross));
    desc.columns = std::clamp(std::max(desc.folds * kPointsAFold, across) + 1, 3U, kMostColumns);
    desc.rows = std::clamp(static_cast<std::uint32_t>(std::lround(desc.height / kDown)) + 1, 4U, kMostRows);
    return desc;
}

resources::ModelData MakeClothModel(const LevelCloth& cloth, const std::filesystem::path& materials) {
    const physics::ClothDesc desc = ClothDescOf(cloth);
    const float tile = cloth.tile > 0.0f ? cloth.tile : 1.0f;
    resources::MeshData mesh;
    mesh.vertices.reserve(static_cast<std::size_t>(desc.columns) * desc.rows);
    mesh.skin.reserve(mesh.vertices.capacity());
    for (std::uint32_t row = 0; row < desc.rows; ++row) {
        for (std::uint32_t column = 0; column < desc.columns; ++column) {
            const glm::vec3 flat = physics::ClothFlat(desc, column, row);
            // Laid in meters from its lower left corner, as a block's faces are.
            mesh.vertices.push_back({.position = flat,
                                     .normal = glm::vec3(0.0f, 0.0f, 1.0f),
                                     .tangent = glm::vec4(1.0f, 0.0f, 0.0f, 1.0f),
                                     .uv = glm::vec2(flat.x + (desc.width * 0.5f), flat.y + desc.height) / tile});
            // Each vertex follows its own point, and no other.
            mesh.skin.push_back({.joints = {static_cast<std::uint16_t>((row * desc.columns) + column), 0, 0, 0},
                                 .weights = glm::vec4(1.0f, 0.0f, 0.0f, 0.0f)});
        }
    }
    for (std::uint32_t row = 0; row + 1 < desc.rows; ++row) {
        for (std::uint32_t column = 0; column + 1 < desc.columns; ++column) {
            const std::uint32_t here = (row * desc.columns) + column;
            const std::uint32_t below = here + desc.columns;
            // Counter-clockwise seen from its face, +Z. The squares are cut one way then the other, so no fold
            // runs along the cuts of a whole cloth.
            if ((row + column) % 2 == 0) {
                mesh.indices.insert(mesh.indices.end(), {here, below, below + 1, here, below + 1, here + 1});
            } else {
                mesh.indices.insert(mesh.indices.end(), {here, below, here + 1, here + 1, below, below + 1});
            }
        }
    }

    resources::ModelData model;
    resources::MaterialData material;
    material.name = "Cloth";
    const glm::vec3 color = glm::clamp(cloth.color, glm::vec3(0.0f), glm::vec3(1.0f));
    material.baseColorFactor = glm::vec4(color, 1.0f);
    material.metallicFactor = 0.0f;
    material.roughnessFactor = 0.9f;
    material.doubleSided = true;
    material.surface = "cloth";
    // The soft rim of light a pile has (KHR_materials_sheen), of the cloth's own color, lighter.
    const float sheen = std::clamp(cloth.sheen, 0.0f, 1.0f);
    material.sheenColor = glm::mix(color, glm::vec3(1.0f), 0.35f) * sheen;
    material.sheenRoughness = 0.45f;
    if (!cloth.material.empty()) {
        // A set of textures (ADR-0159), as a block's.
        const std::filesystem::path base = materials / cloth.material;
        const auto image = [&](const char* ending, resources::TextureUse use) {
            model.images.push_back({.file = base.string() + ending, .use = use});
            return static_cast<std::uint32_t>(model.images.size() - 1);
        };
        material.baseColorImage = image("_d.ktx2", resources::TextureUse::Color);
        material.normalImage = image("_n.ktx2", resources::TextureUse::Normal);
        material.metallicRoughnessImage = image("_mr.ktx2", resources::TextureUse::Data);
        material.metallicFactor = 1.0f;
        material.roughnessFactor = 1.0f;
    }
    model.primitives.push_back({.mesh = std::move(mesh), .material = 0});
    model.materials.push_back(material);
    // A skin without joints of its own: what moves the cloth gives them (JointMatrices).
    model.skins.push_back({.name = "cloth", .joints = {}, .inverseBindMatrices = {}});
    model.nodes.push_back({.name = "cloth", .primitives = {0}, .skin = 0});
    return model;
}

std::string ClothKey(const LevelCloth& cloth) {
    const physics::ClothDesc desc = ClothDescOf(cloth);
    return std::format("cloth:{}x{}:{}x{}:{},{},{}:{}:{}:{}", desc.width, desc.height, desc.columns, desc.rows,
                       cloth.color.r, cloth.color.g, cloth.color.b, cloth.sheen, cloth.material, cloth.tile);
}

AirField AirOf(ecs::World& world, const renderer::Atmosphere& atmosphere) {
    AirField air{.wind = atmosphere.wind,
                 .gust = atmosphere.windGust,
                 .gustFrequency = atmosphere.windGustFrequency,
                 .boxes = {}};
    world.Each<ecs::WorldTransform, WindVolume>([&](ecs::Entity /*entity*/, const ecs::WorldTransform& transform,
                                                    const WindVolume& wind) {
        if (!wind.enabled || std::abs(glm::determinant(transform.matrix)) < 1e-12f) {
            return;
        }
        // The velocity turns with the entity, but its scale, the box's size, does not stretch it.
        const glm::mat3 axes(glm::normalize(glm::vec3(transform.matrix[0])),
                             glm::normalize(glm::vec3(transform.matrix[1])),
                             glm::normalize(glm::vec3(transform.matrix[2])));
        const glm::vec3 half = (glm::abs(glm::vec3(transform.matrix[0])) + glm::abs(glm::vec3(transform.matrix[1])) +
                                glm::abs(glm::vec3(transform.matrix[2]))) *
                               0.5f;
        air.boxes.push_back({.toBox = glm::inverse(transform.matrix),
                             .velocity = axes * wind.velocity,
                             .gust = wind.gust,
                             .gustFrequency = wind.gustFrequency,
                             .edge = wind.edge,
                             .center = glm::vec3(transform.matrix[3]),
                             .radius = glm::length(half)});
    });
    return air;
}

glm::vec3 AirVelocity(const AirField& air, const glm::vec3& position, float time) {
    glm::vec3 velocity = air.wind * Gust(position, air.wind, air.gust, air.gustFrequency, time);
    for (const AirBox& box : air.boxes) {
        const glm::vec3 local = glm::vec3(box.toBox * glm::vec4(position, 1.0f));
        // 1 at the heart of the box, 0 at its faces; it fades over the edge's fraction of that.
        const glm::vec3 inside = 1.0f - (glm::abs(local) * 2.0f);
        const float depth = std::min({inside.x, inside.y, inside.z});
        if (depth <= 0.0f) {
            continue;
        }
        const float weight = box.edge > 0.0f ? std::clamp(depth / box.edge, 0.0f, 1.0f) : 1.0f;
        velocity += box.velocity * (weight * Gust(position, box.velocity, box.gust, box.gustFrequency, time));
    }
    return velocity;
}

glm::vec3 WithEddies(const glm::vec3& air, const glm::vec3& position, float time) {
    const float speed = glm::length(air);
    if (speed < 1e-3f) {
        return air;
    }
    // Three sizes of eddy, each turning over as fast as the wind crosses it.
    constexpr std::array<glm::vec3, 3> kWaves{glm::vec3(4.1f, 2.3f, 1.7f), glm::vec3(-2.9f, 5.3f, 3.1f),
                                              glm::vec3(8.3f, -4.1f, 6.7f)};
    std::array<float, 3> eddies{};
    for (std::size_t wave = 0; wave < kWaves.size(); ++wave) {
        const float turning = speed * glm::length(kWaves[wave]) * 0.5f;
        eddies[wave] =
            std::sin(glm::dot(kWaves[wave], position) - (turning * time) + (static_cast<float>(wave) * 1.9f));
    }
    const float stronger = (0.5f * eddies[0]) + (0.3f * eddies[1]) + (0.2f * eddies[2]);
    return (air * (1.0f + (0.5f * stronger))) + (glm::vec3(eddies[1], eddies[2] * 0.5f, eddies[0]) * (speed * 0.2f));
}

ClothStats StepCloths(ecs::World& world, const physics::PhysicsWorld& physics, const renderer::Atmosphere& atmosphere,
                      const ClothEye& eye, float seconds, float time) {
    ClothStats stats;
    stats.cloths = world.Count<HungCloth>();
    if (stats.cloths == 0) {
        return stats;
    }
    DAI_PROFILE_SCOPE("scene::StepCloths");
    struct Near {
        int waited;
        float distance;
        ecs::Entity entity;
        glm::mat4 rail;
    };
    std::vector<Near> near;
    world.Each<ecs::WorldTransform, HungCloth>(
        [&](ecs::Entity entity, const ecs::WorldTransform& transform, HungCloth& hung) {
            const glm::mat4 rail = RailOf(transform.matrix);
            JointMatrices* joints = world.TryGet<JointMatrices>(entity);
            if (!hung.cloth) {
                // Hung, and left to settle: a cloth is made hung straight down, which is not how it hangs.
                hung.cloth.emplace(hung.desc, rail);
                hung.cloth->Settle({.world = rail}, kSettle);
                hung.rail = rail;
                hung.placed = false;
                hung.still = 0.0f;
                if (joints != nullptr) {
                    WriteJoints(*hung.cloth, joints->now);
                }
            }
            // Until it is stepped, it hangs as it was: it did not move since the last view.
            if (joints != nullptr) {
                joints->before.clear();
            }
            const glm::vec3 lowest = hung.cloth->Lowest();
            const glm::vec3 highest = hung.cloth->Highest();
            const float distance = DistanceToBox(eye.position, lowest, highest);
            // Behind the eye, only those close enough to be heard of: in a shadow, in a mirror, at a turn of the head.
            const bool behind = glm::dot(((lowest + highest) * 0.5f) - eye.position, eye.forward) < -1.0f;
            if (distance < (behind ? kReachBehind : kReach)) {
                near.push_back({hung.waited, distance, entity, rail});
            } else {
                hung.owed = 0.0f;
                hung.waited = 0;
            }
        });
    if (seconds <= 0.0f) {
        return stats;
    }
    // Those frames left out the longest first, whatever their distance, so that all of them take turns; then the
    // nearest.
    std::ranges::sort(near, [](const Near& a, const Near& b) {
        return a.waited != b.waited ? a.waited > b.waited : a.distance < b.distance;
    });

    const AirField air = AirOf(world, atmosphere);
    const bool windy = glm::dot(air.wind, air.wind) > 1e-6f;
    const std::vector<physics::CharacterShape> characters = physics.Characters();
    std::vector<glm::vec3> winds;
    std::vector<physics::ClothCapsule> capsules;
    AirField around{.wind = air.wind, .gust = air.gust, .gustFrequency = air.gustFrequency, .boxes = {}};
    for (const Near& one : near) {
        HungCloth& hung = world.Get<HungCloth>(one.entity);
        physics::Cloth& cloth = *hung.cloth;
        // As many are stepped, in that order, as the frame's points allow, and one at least.
        if (stats.stepped > 0 && stats.points + cloth.Points().size() > kMostPoints) {
            hung.owed = std::min(hung.owed + seconds, kMostOwed);
            ++hung.waited;
            continue;
        }
        hung.waited = 0;
        // The boxes of wind that reach it, and the characters that may.
        const glm::vec3 middle = (cloth.Lowest() + cloth.Highest()) * 0.5f;
        const float radius = glm::distance(cloth.Lowest(), cloth.Highest()) * 0.5f;
        around.boxes.clear();
        for (const AirBox& box : air.boxes) {
            if (glm::distance(box.center, middle) < box.radius + radius) {
                around.boxes.push_back(box);
            }
        }
        capsules.clear();
        for (const physics::CharacterShape& character : characters) {
            const float reach = std::max(character.height - (2.0f * character.radius), 0.0f);
            const glm::vec3 low = character.feet + glm::vec3(0.0f, character.radius, 0.0f);
            if (DistanceToBox(low + glm::vec3(0.0f, reach * 0.5f, 0.0f), cloth.Lowest(), cloth.Highest()) <
                (reach * 0.5f) + character.radius + 0.3f) {
                capsules.push_back({.from = low, .to = low + glm::vec3(0.0f, reach, 0.0f), .radius = character.radius});
            }
        }
        // In still air, with nobody near and its rail where it was, a cloth that hangs still is left to: most of a
        // house's curtains, most of the time.
        const bool calm = !windy && around.boxes.empty() && capsules.empty() && one.rail == hung.rail;
        hung.still = calm && cloth.Speed() < kStill ? hung.still + seconds : 0.0f;
        hung.rail = one.rail;
        if (hung.still > kStillFor) {
            hung.owed = 0.0f;
            ++stats.asleep;
            continue;
        }
        if (!hung.placed) {
            hung.planes = PlanesAround(physics, hung.desc, one.rail);
            hung.placed = true;
        }
        const std::span<const glm::vec3> points = cloth.Points();
        winds.resize(points.size());
        if (windy || !around.boxes.empty()) {
            for (std::size_t point = 0; point < points.size(); ++point) {
                winds[point] = WithEddies(AirVelocity(around, points[point], time), points[point], time);
            }
        }
        cloth.Step(
            {.seconds = seconds + std::exchange(hung.owed, 0.0f),
             .world = one.rail,
             .air = windy || !around.boxes.empty() ? std::span<const glm::vec3>(winds) : std::span<const glm::vec3>(),
             .capsules = capsules,
             .planes = hung.planes});
        ++stats.stepped;
        stats.points += points.size();
        if (JointMatrices* joints = world.TryGet<JointMatrices>(one.entity)) {
            // Where it was is where the last view drew it.
            std::swap(joints->before, joints->now);
            WriteJoints(cloth, joints->now);
        }
    }
    return stats;
}

} // namespace daidalos::scene
