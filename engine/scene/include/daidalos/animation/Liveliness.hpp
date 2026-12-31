// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#pragma once

#include <daidalos/math/Transform.hpp>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <vector>

// What no clip has (ADR-0235): a body breathes, twitches, and has a head and arms that weigh. Laid over its clips, by
// chance, and never twice alike.
namespace daidalos::animation {

struct ClipSet;

/// The nodes of an arm, by name.
struct ArmNames {
    std::string clavicle;
    std::string upper;
    std::string lower;
    std::string hand;
};

struct LivelinessOptions {
    /// The nodes of the chest, from the lowest: a breath goes through them.
    std::vector<std::string> chest;
    std::string neck;
    std::string head;
    std::array<ArmNames, 2> arms;
    /// The way the model faces, in its own space.
    glm::vec3 forward{0.0f, 0.0f, -1.0f};
    /// The clips whose pace is uneven: those the game does not time.
    std::vector<std::string> uneven;
    /// Two bodies with the same seed are alike.
    std::uint32_t seed = 1;
};

/// How much of it shows, from 0 to 1.
struct LivelinessWeights {
    /// The breath, the twitches and the head's weight.
    float body = 1.0f;
    /// The arms' weight and their twitches: none for arms that hold something, or that a blow throws.
    float arms = 1.0f;
    /// How hard it breathes: at rest, or after a chase.
    float effort = 0.0f;
};

/// Something that hangs from a body, or stands on it, and lags behind when the body starts, stops or turns: how far it
/// has swung, in the world, as an angle about each axis.
struct Sway {
    glm::vec3 angle{0.0f};
    glm::vec3 rate{0.0f};
    /// Goes on for a time: swings per second, and the share of critical damping.
    void Advance(float delta, float frequency, float damping);
};

/// One body's. An Animator owns it (Animator::SetLiveliness) and calls it.
class Liveliness {
public:
    /// Nothing when a node is missing.
    [[nodiscard]] static std::optional<Liveliness> Make(const ClipSet& clips, const LivelinessOptions& options);

    void SetWeights(const LivelinessWeights& weights) { m_wanted = weights; }
    /// Time goes by, and the body has been moved to a place.
    void Follow(const glm::mat4& modelToWorld, float delta);
    /// The rate a clip plays at just now: about 1, and 1 for one the game times.
    [[nodiscard]] float RateOf(std::string_view clip) const;
    /// Lays it over a pose, marking the nodes it moves.
    void Apply(std::span<math::Transform> pose, std::span<const std::int32_t> parents,
               std::vector<std::uint8_t>& moved) const;

    /// How far its chest has risen, from 0 to 1, and how many times it has twitched.
    [[nodiscard]] float Breath() const { return m_breath; }
    [[nodiscard]] int Twitches() const { return m_twitches; }
    [[nodiscard]] const Sway& Head() const { return m_head; }

private:
    struct Arm {
        std::uint32_t clavicle = 0;
        std::uint32_t upper = 0;
        std::uint32_t lower = 0;
        std::uint32_t hand = 0;
        /// Where its shoulder is as it rests, in the model's space.
        glm::vec3 shoulder{0.0f};
        Sway sway;
        Sway trails;
        Sway twitch;
    };

    [[nodiscard]] float Random(float least, float most);
    void Breathe(float delta);
    void Twitch(float delta);
    void Drift(float delta);
    void Swing(const glm::mat4& modelToWorld, float delta);

    std::vector<std::uint32_t> m_chest;
    std::uint32_t m_neck = 0;
    std::uint32_t m_skull = 0;
    std::array<Arm, 2> m_arms;
    glm::vec3 m_forward{0.0f, 0.0f, -1.0f};
    std::vector<std::string> m_uneven;
    std::minstd_rand m_random; // NOSONAR: when a body twitches, not a secret.

    LivelinessWeights m_wanted;
    LivelinessWeights m_weights;

    float m_breath = 0.0f;
    float m_breathTime = 0.0f;
    float m_breathSeconds = 4.0f;
    float m_breathDepth = 1.0f;

    /// Which it twitches with most, its own from the start: the head, or an arm.
    int m_habit = 0;
    float m_twitchIn = 0.0f;
    int m_again = 0;
    int m_last = 0;
    int m_twitches = 0;
    Sway m_tic;

    /// The head sinks, and is caught up.
    float m_sinkIn = 0.0f;
    float m_sinks = 0.0f;
    Sway m_nod;

    float m_pace = 1.0f;
    float m_paceTo = 1.0f;
    float m_paceIn = 0.0f;

    Sway m_head;
    glm::mat4 m_place{1.0f};
    bool m_placed = false;
    bool m_moving = false;
    std::array<glm::vec3, 3> m_speeds{}; // The head's, and the shoulders', in the world.
    float m_turning = 0.0f;
};

} // namespace daidalos::animation
