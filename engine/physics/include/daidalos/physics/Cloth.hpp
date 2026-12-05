// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace daidalos::physics {

/// A sheet of cloth hung by its top edge (ADR-0186): a curtain, a banner, a sheet on a line. In its own frame its
/// top edge lies along X with its middle at the origin, it hangs down -Y, and its face looks along +Z.
struct ClothDesc {
    /// Meters of cloth across and down, laid flat.
    float width = 1.6f;
    float height = 2.4f;
    /// Points across and down, 2 to 64 each: what bends is what lies between two of them.
    std::uint32_t columns = 15;
    std::uint32_t rows = 21;
    /// The share of its width its top edge is hung over, from 0.3 to 1. Under 1 it is gathered, and hangs in folds.
    float gather = 0.7f;
    /// How many folds a gathered cloth hangs in.
    std::uint32_t folds = 4;
    /// Kilograms a square meter: velvet is 0.4, a net curtain 0.08. The lighter, the more the air moves it.
    float weight = 0.3f;
    /// From 0, stiff as card, to 1, limp as silk: how easily it bends.
    float limp = 0.6f;
};

/// A capsule the cloth does not enter, in the world: a body that walks through a curtain.
struct ClothCapsule {
    glm::vec3 from{0.0f};
    glm::vec3 to{0.0f};
    float radius = 0.3f;
};

/// A plane the cloth stays on the side of that its normal points to, in the world: the wall behind a curtain.
struct ClothPlane {
    glm::vec3 normal{0.0f, 0.0f, 1.0f};
    /// Along the normal, from the world's origin.
    float distance = 0.0f;
};

/// What moves a cloth over a step.
struct ClothStep {
    float seconds = 0.0f;
    /// Where its frame is in the world: the rail it hangs from moves the cloth with it.
    glm::mat4 world{1.0f};
    glm::vec3 gravity{0.0f, -9.81f, 0.0f};
    /// The air's velocity, in meters a second: one for each point as Points() gives them, or one for all, or none
    /// for still air.
    std::span<const glm::vec3> air;
    std::span<const ClothCapsule> capsules;
    std::span<const ClothPlane> planes;
    /// The share of its speed it loses each second besides what the air takes from it; 0 for none.
    float damping = 0.0f;
};

/// Where a point of the cloth is when it is laid flat, in its frame: column 0 is at -X, row 0 the top edge.
[[nodiscard]] glm::vec3 ClothFlat(const ClothDesc& desc, std::uint32_t column, std::uint32_t row);

/// Steps within a step: a cloth of stiff links is solved a little at a time, in four at least, and in more for a
/// longer step, so that none is longer than this (ADR-0187).
inline constexpr int kClothSubsteps = 4;
inline constexpr float kClothLongestSubstep = 1.0f / 120.0f;
/// The steps within a step a cloth takes to move over so many seconds: what a step costs, four for a frame at 60 a
/// second, six for its longest step.
[[nodiscard]] int ClothSubsteps(float seconds);

/// The simulation of a cloth (ADR-0186): points held apart by what the cloth is, pulled by their weight, pushed by
/// the air on their faces, and kept out of capsules and planes. Position-based, in small steps, so it does not blow
/// up whatever it is given. It knows no renderer and no world of bodies.
class Cloth {
public:
    Cloth(const ClothDesc& desc, const glm::mat4& world);

    void Step(const ClothStep& step);
    /// Lets it hang for so many seconds, at once, in what the step gives but in still air: a cloth is made hung
    /// straight down, which is not quite how it hangs.
    void Settle(ClothStep step, float seconds);

    [[nodiscard]] const ClothDesc& Desc() const { return m_desc; }
    [[nodiscard]] std::size_t Index(std::uint32_t column, std::uint32_t row) const {
        return (static_cast<std::size_t>(row) * m_desc.columns) + column;
    }
    /// The points in the world, row by row from the top, each from -X to +X.
    [[nodiscard]] std::span<const glm::vec3> Points() const { return m_points; }
    /// The cloth's own axes at a point, in the world, each of length 1: across it, up it, and out of its face.
    /// Laid flat they are the frame's X, Y and Z.
    [[nodiscard]] glm::mat3 Frame(std::uint32_t column, std::uint32_t row) const;
    /// The box around its points, in the world.
    [[nodiscard]] glm::vec3 Lowest() const { return m_lowest; }
    [[nodiscard]] glm::vec3 Highest() const { return m_highest; }
    /// Meters a second of its fastest point after the last step: near 0, it hangs still.
    [[nodiscard]] float Speed() const { return m_speed; }

private:
    struct Link {
        std::uint32_t first = 0;
        std::uint32_t second = 0;
        float length = 0.0f;
        /// How much it gives: 0 holds its length whatever pulls.
        float compliance = 0.0f;
    };

    /// Where a point of the top edge hangs, in the frame: gathered, in folds.
    [[nodiscard]] glm::vec3 Hung(std::uint32_t column) const;
    void Link2(std::uint32_t first, std::uint32_t second, float compliance);
    void Measure();

    ClothDesc m_desc;
    std::vector<glm::vec3> m_points;
    std::vector<glm::vec3> m_previous;
    std::vector<glm::vec3> m_velocities;
    std::vector<glm::vec3> m_normals;
    /// Those that bend, then the pairs across the squares from m_firstShear, then those that hold from
    /// m_firstHeld: across, and down.
    std::vector<Link> m_links;
    std::size_t m_firstShear = 0;
    std::size_t m_firstHeld = 0;
    /// How deep the folds are at the top edge, for the cloth's width to fit over what it hangs from, and where
    /// each point of that edge hangs, in the frame.
    float m_foldDepth = 0.0f;
    std::vector<glm::vec3> m_rail;
    /// A step's own: where the rail is in the world, and what touched something.
    std::vector<glm::vec3> m_held;
    std::vector<std::uint8_t> m_touched;
    glm::vec3 m_lowest{0.0f};
    glm::vec3 m_highest{0.0f};
    float m_speed = 0.0f;
};

} // namespace daidalos::physics
