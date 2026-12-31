// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/math/Transform.hpp>

#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <vector>

// Feet that carry the body (ADR-0214): whatever the game does with a body, each of its feet stays where it stands
// until it is lifted, its stride is as long as its speed asks, and it turns on the spot by stepping.
namespace daidalos::animation {

struct Clip;
struct ClipSet;

/// The nodes of a leg, by name, from the hip to the ball of the foot, which is what stands on the ground.
struct LegNames {
    std::string thigh;
    std::string calf;
    std::string foot;
    std::string ball;
};

/// The ground under a point, in the world.
struct Ground {
    float height = 0.0f;
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
};
/// Finds the ground straight under a point, no further than so many meters; none where there is none, or where it is
/// not the level's: a body on something that moves stands where the game puts it.
using GroundProbe = std::function<std::optional<Ground>(const glm::vec3& from, float down)>;

struct FootworkOptions {
    std::array<LegNames, 2> legs;
    /// The node that carries the hips, lowered where a leg would not reach.
    std::string pelvis;
    /// The clip it walks with, whose root travels. Empty: its feet are only set on the ground (ADR-0215), under where
    /// its clips have them.
    std::string walk;
    /// Another walk, which the game plays for its faster pace (ADR-0228). Empty, or no clip of it: the one walk does
    /// for every pace.
    std::string hurry;
    /// The clips it stands in, on both feet. In any other clip the feet are left to the clip.
    std::vector<std::string> stands;
    /// Radians it leans into a curve at most.
    float lean = 0.1f;
};

/// When a foot is on the ground in a walk's cycle, as shares of it: from down until up, which may be past the cycle's
/// end.
struct Contact {
    float down = 0.0f;
    float up = 0.5f;
    /// Where the ball of the foot is along the way when it carries the body, halfway, in meters from the model's
    /// middle.
    float middle = 0.0f;
    /// And where it is as it comes down.
    float landing = 0.0f;
    [[nodiscard]] bool Holds(float phase) const;
};

/// All the times a foot stands in a walk's cycle, in turn: once in a cycle of one stride, and once for each of the
/// strides of a longer one, no two of which need be alike (ADR-0228).
struct Steps {
    std::vector<Contact> stands;
    [[nodiscard]] bool Holds(float phase) const;
    /// The one it comes down to next, or the one after the one it is in.
    [[nodiscard]] const Contact& Next(float phase) const;
    /// Contact::middle at any time: in the air it goes from the last one's to the next one's.
    [[nodiscard]] float Middle(float phase) const;
};

/// What a walk clip does with its feet, found from its motion.
struct Walk {
    /// Meters a second it covers at its own rate, and the way it goes, in the model's space.
    float speed = 0.0f;
    glm::vec3 forward{0.0f, 0.0f, -1.0f};
    float duration = 0.0f;
    std::array<Steps, 2> feet;
};

/// How a walk is played at a speed: part by a faster or slower clip, part by a longer or shorter stride.
struct Pacing {
    float rate = 1.0f;
    float stride = 1.0f;
};
[[nodiscard]] Pacing PaceAt(float speed, float clipSpeed);

/// The feet of one body. An Animator owns it (Animator::SetFootwork) and calls it.
class Footwork {
public:
    enum class Gait : std::uint8_t { Walking, Standing, Free };

    /// Nothing when a node or the walk is missing, or the walk's root does not travel.
    [[nodiscard]] static std::optional<Footwork> Make(const ClipSet& clips, std::uint32_t root,
                                                      const FootworkOptions& options);

    /// The walk it goes by: the one that plays, or that played last.
    [[nodiscard]] const Walk& TheWalk() const { return m_walks[m_which].motion; }
    /// Which clip plays, before Follow: from one walk into another, the feet go on as they were.
    void Plays(const Clip* clip);
    [[nodiscard]] Gait GaitOf(const Clip* clip) const;
    /// How the body has moved since the last call: where its model is now, and what it plays. Before the clip advances.
    void Follow(const glm::mat4& modelToWorld, float delta, Gait gait);
    /// Metres a second of one of its walks as it was made; 0 for a clip that is not one.
    [[nodiscard]] float SpeedOf(std::string_view clip) const;
    /// Plays the walk so many times faster (ADR-0235), its strides as much shorter: the body goes as fast. Before
    /// Follow.
    void SetUneven(float rate) { m_uneven = rate; }
    /// The rate its walk plays at, at its speed.
    [[nodiscard]] float Rate() const { return m_pacing.rate; }
    /// The share of the walk to start from, once: as it sets off, where the foot that is behind is lifted, of its
    /// strides the one that has the feet most as they stand; from another walk, where the feet are as they are.
    [[nodiscard]] std::optional<float> TakeStart();
    /// Puts the feet of a pose where they stand, marking the nodes it moves. phase is the walk's, from 0 to 1.
    void Place(std::span<math::Transform> pose, std::span<const std::int32_t> parents, float phase,
               std::vector<std::uint8_t>& moved, const GroundProbe& probe = {});
    /// How far floors have carried the body since any one time (ADR-0217): the feet go with it. Before Follow.
    void SetCarried(const glm::vec3& carried);
    /// Whether the feet are set on the ground under them (ADR-0215): not those of a body that falls, leaps or lies.
    void SetGrounded(bool grounded) { m_grounded = grounded; }

    /// Where the balls of the feet were last put, in the world, and whether each is on the ground.
    struct Print {
        glm::vec3 place{0.0f};
        bool down = false;
    };
    [[nodiscard]] const std::array<Print, 2>& Prints() const { return m_prints; }

private:
    struct Leg {
        std::uint32_t thigh = 0;
        std::uint32_t calf = 0;
        std::uint32_t foot = 0;
        std::uint32_t ball = 0;
    };
    struct Foot {
        bool planted = false;
        /// It stands behind, farther than its leg reaches: it is lifted, as a person's would be.
        bool outOfReach = false;
        /// Where it stands, in the world, and the way it points.
        glm::vec3 place{0.0f};
        float yaw = 0.0f;
        /// In the air: how far it was from where the clip has it as it was lifted, which fades as it comes down.
        glm::vec3 offset{0.0f};
        float turn = 0.0f;
        float elapsed = 0.0f;
        float seconds = 0.3f;
        /// The share of that offset and turn which is left.
        float left = 1.0f;
        /// How high it is lifted over the clip's own.
        float lift = 0.0f;
        /// The height of the ground it left and of where it will stand, or stands; and how that ground lies.
        float from = 0.0f;
        float ground = 0.0f;
        glm::vec3 normal{0.0f, 1.0f, 0.0f};
        /// Meters along the way it is moved by, to be on a tread and not on its edge.
        float tread = 0.0f;
        /// Its place there, once it is nearly down.
        std::optional<glm::vec3> goal;
        /// The ground's height it is drawn over: it follows the above, and never jumps.
        float height = 0.0f;
    };
    /// Where a foot that is in the air will come down, and what is there.
    void Aim(Foot& foot, const glm::vec3& landing, const GroundProbe& probe) const;
    [[nodiscard]] std::optional<Ground> Under(const glm::vec3& point, const GroundProbe& probe) const;
    void Stand(const std::array<glm::vec3, 2>& wanted, const std::array<glm::vec3, 2>& landings,
               const GroundProbe& probe);
    void Lift(Foot& foot, const glm::vec3& wanted, float seconds, float height) const;
    void Step(const std::array<glm::vec3, 2>& wanted, float phase);

    struct NamedWalk {
        std::string clip;
        Walk motion;
    };
    /// Nothing when the clip's root does not travel, or its feet do not walk.
    [[nodiscard]] std::optional<Walk> WalkOf(const ClipSet& clips, const Clip& clip) const;

    /// One at least, which is empty for a body with no walk.
    std::vector<NamedWalk> m_walks{NamedWalk{}};
    std::size_t m_which = 0;
    bool m_changed = false;
    std::array<Leg, 2> m_legs;
    std::uint32_t m_root = 0;
    std::uint32_t m_pelvis = 0;
    std::vector<std::string> m_stands;
    float m_mostLean = 0.0f;

    Gait m_gait = Gait::Free;
    Gait m_stepped = Gait::Free;
    glm::mat4 m_place{1.0f};
    bool m_placed = false;
    glm::vec3 m_carried{0.0f};
    float m_delta = 0.0f;
    float m_yaw = 0.0f;
    float m_speed = 0.0f;
    float m_turning = 0.0f;
    float m_lean = 0.0f;
    /// How much of all this shows: none in a clip that has the feet.
    float m_weight = 0.0f;
    float m_standing = 0.0f;
    bool m_grounded = true;
    /// How much of the ground shows, and the height the body is drawn at: between its feet.
    float m_groundWeight = 0.0f;
    float m_base = 0.0f;
    float m_rise = 0.0f;
    float m_climb = 0.0f;
    /// How steep its way is, up or down.
    float m_slope = 0.0f;
    float m_ahead = 0.0f;
    /// How far the hips come down for the legs to reach.
    float m_drop = 0.0f;
    Pacing m_pacing;
    float m_uneven = 1.0f;
    float m_stride = 1.0f; // As the feet were last put.
    bool m_setsOff = false;
    std::array<Foot, 2> m_feet;
    std::array<Print, 2> m_prints;
};

} // namespace daidalos::animation
