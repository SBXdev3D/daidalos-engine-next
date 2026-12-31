// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/animation/Liveliness.hpp>
#include <daidalos/animation/Pose.hpp>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <string_view>

namespace daidalos::animation {

namespace {

const glm::vec3 kUp(0.0f, 1.0f, 0.0f);

// Seconds what the game asks for takes to show.
constexpr float kEven = 0.2f;

// A breath: seconds from one to the next, at rest and out of breath, the share of it that goes in, and how far it turns
// the chest and lifts the shoulders, in radians.
constexpr float kBreathLeast = 3.2f;
constexpr float kBreathMost = 5.5f;
constexpr float kBreathHard = 0.45f;
constexpr float kBreathIn = 0.38f;
constexpr float kBreathStill = 0.85f;
constexpr float kChestTurn = 0.16f;
constexpr float kShoulderLift = 0.2f;

// A twitch: seconds between two, how hard it is thrown, in radians a second, and how it springs back.
constexpr float kTwitchLeast = 2.0f;
constexpr float kTwitchMost = 8.0f;
constexpr float kTwitchHead = 16.0f;
constexpr float kTwitchArm = 15.0f;
constexpr float kTwitchFrequency = 3.5f;
constexpr float kTwitchDamping = 0.45f;
constexpr float kAgainIn = 0.16f;

// The head sinks this far, in radians, over a while, and is caught up at once.
constexpr float kSinkLeast = 6.0f;
constexpr float kSinkMost = 18.0f;
constexpr float kSinkSeconds = 2.4f;
constexpr float kSinkTurn = 0.4f;
constexpr float kNodFrequency = 1.1f;
constexpr float kNodDamping = 0.5f;

// How uneven its pace is, and how often it changes.
constexpr float kUneven = 0.1f;
constexpr float kPaceLeast = 0.6f;
constexpr float kPaceMost = 2.5f;
constexpr float kPaceEven = 0.5f;

// What weighs: swings a second, damping, the length it swings on, in metres, and how far at most, in radians.
constexpr float kHeadFrequency = 1.5f;
constexpr float kHeadDamping = 0.45f;
constexpr float kHeadLength = 0.45f;
constexpr float kHeadMost = 0.3f;
constexpr float kHeadTurn = 0.6f;
constexpr float kArmFrequency = 0.95f;
constexpr float kArmDamping = 0.28f;
constexpr float kArmLength = 0.75f;
constexpr float kArmMost = 0.4f;
constexpr float kForearmFrequency = 1.3f;
constexpr float kForearmDamping = 0.35f;
constexpr float kForearmShare = 0.6f;
constexpr float kHandShare = 0.4f;
// Where the head is over the feet, in metres.
constexpr float kHeadHeight = 1.6f;

// A body faster than this has been put elsewhere, in metres a second.
constexpr float kLeap = 12.0f;
constexpr float kLongestStep = 1.0f / 90.0f;

float Toward(float value, float target, float seconds, float delta) {
    return glm::mix(value, target, 1.0f - std::exp(-delta / seconds));
}

/// No further than an angle, which it nears without a stop.
glm::vec3 Within(const glm::vec3& angle, float most) {
    const float turn = glm::length(angle);
    return turn > 1e-6f ? angle * (most * std::tanh(turn / most) / turn) : angle;
}

glm::quat Turn(const glm::vec3& angle) {
    const float turn = glm::length(angle);
    return turn > 1e-6f ? glm::angleAxis(turn, angle / turn) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
}

/// Turns a node about axes of the model's space, on top of its own turn.
void TurnNode(std::span<math::Transform> pose, std::span<const std::int32_t> parents, std::uint32_t node,
              const glm::vec3& angle, std::vector<std::uint8_t>& moved) {
    glm::quat above(1.0f, 0.0f, 0.0f, 0.0f);
    for (std::int32_t at = parents[node]; at != kNoParent; at = parents[static_cast<std::size_t>(at)]) {
        above = pose[static_cast<std::size_t>(at)].rotation * above;
    }
    pose[node].rotation = glm::normalize(glm::inverse(above) * Turn(angle) * above * pose[node].rotation);
    moved[node] = 1;
}

} // namespace

void Sway::Advance(float delta, float frequency, float damping) {
    const float pulse = glm::two_pi<float>() * frequency;
    // In steps short enough for the spring to be the same at any frame rate.
    const int steps = std::max(1, static_cast<int>(std::ceil(delta / kLongestStep)));
    const float step = delta / static_cast<float>(steps);
    for (int n = 0; n < steps; ++n) {
        rate += ((-pulse * pulse * angle) - (2.0f * damping * pulse * rate)) * step;
        angle += rate * step;
    }
}

std::optional<Liveliness> Liveliness::Make(const ClipSet& clips, const LivelinessOptions& options) {
    bool whole = true;
    const auto find = [&clips, &whole](std::string_view name) {
        const auto found = std::ranges::find(clips.names, name);
        whole = whole && found != clips.names.end();
        return static_cast<std::uint32_t>(found - clips.names.begin());
    };
    Liveliness made;
    for (const std::string& name : options.chest) {
        made.m_chest.push_back(find(name));
    }
    made.m_neck = find(options.neck);
    made.m_skull = find(options.head);
    for (std::size_t side = 0; side < 2; ++side) {
        made.m_arms[side].clavicle = find(options.arms[side].clavicle);
        made.m_arms[side].upper = find(options.arms[side].upper);
        made.m_arms[side].lower = find(options.arms[side].lower);
        made.m_arms[side].hand = find(options.arms[side].hand);
    }
    if (!whole || clips.parents.size() != clips.restPose.size()) {
        return std::nullopt;
    }
    std::vector<glm::mat4> rest(clips.restPose.size());
    ModelSpace(clips.restPose, clips.parents, rest);
    for (Arm& arm : made.m_arms) {
        arm.shoulder = glm::vec3(rest[arm.upper][3]);
    }
    made.m_forward = options.forward;
    made.m_uneven = options.uneven;
    made.m_random.seed(options.seed);
    made.m_random.discard(3); // The first numbers of neighbouring seeds are near each other.
    made.m_habit = static_cast<int>(made.Random(0.0f, 2.999f));
    made.m_breathSeconds = made.Random(kBreathLeast, kBreathMost);
    made.m_breathTime = made.Random(0.0f, 1.0f);
    made.m_twitchIn = made.Random(0.0f, kTwitchMost);
    made.m_sinkIn = made.Random(kSinkLeast, kSinkMost);
    return made;
}

float Liveliness::Random(float least, float most) {
    return std::uniform_real_distribution<float>(least, most)(m_random);
}

void Liveliness::Follow(const glm::mat4& modelToWorld, float delta) {
    if (delta <= 0.0f) {
        return;
    }
    m_weights.body = Toward(m_weights.body, m_wanted.body, kEven, delta);
    m_weights.arms = Toward(m_weights.arms, m_wanted.arms, kEven, delta);
    // Its breath comes back slowly.
    m_weights.effort =
        Toward(m_weights.effort, m_wanted.effort, m_wanted.effort > m_weights.effort ? 1.5f : 6.0f, delta);
    Breathe(delta);
    Twitch(delta);
    Drift(delta);
    Swing(modelToWorld, delta);
}

void Liveliness::Breathe(float delta) {
    m_breathTime += delta / (m_breathSeconds * glm::mix(1.0f, kBreathHard, m_weights.effort));
    if (m_breathTime >= 1.0f) {
        m_breathTime = std::fmod(m_breathTime, 1.0f);
        m_breathSeconds = Random(kBreathLeast, kBreathMost);
        m_breathDepth = Random(0.55f, 1.0f);
    }
    // In, out for longer, and still before the next.
    const float in = glm::smoothstep(0.0f, kBreathIn, m_breathTime);
    const float out = glm::smoothstep(kBreathIn, kBreathStill, m_breathTime);
    m_breath = (in - out) * m_breathDepth * glm::mix(0.8f, 1.0f, m_weights.effort);
}

void Liveliness::Twitch(float delta) {
    m_tic.Advance(delta, kTwitchFrequency, kTwitchDamping);
    for (Arm& arm : m_arms) {
        arm.twitch.Advance(delta, kTwitchFrequency, kTwitchDamping);
    }
    m_twitchIn -= delta;
    if (m_twitchIn > 0.0f) {
        return;
    }
    if (m_again > 0) {
        --m_again; // The same once more.
    } else {
        m_last = Random(0.0f, 1.0f) < 0.6f ? m_habit : static_cast<int>(Random(0.0f, 2.999f));
        m_again = Random(0.0f, 1.0f) < 0.3f ? static_cast<int>(Random(1.0f, 2.999f)) : 0;
    }
    m_twitchIn = m_again > 0 ? Random(0.8f, 1.4f) * kAgainIn : Random(kTwitchLeast, kTwitchMost);
    ++m_twitches;
    const float hard = Random(0.4f, 1.0f);
    const float side = Random(-1.0f, 1.0f);
    // About the model's own axes: across it, up, and along the way it faces.
    if (m_last == 0) {
        m_tic.rate += kTwitchHead * hard * glm::vec3(0.4f * side, side, Random(-1.0f, 1.0f));
    } else {
        m_arms[static_cast<std::size_t>(m_last - 1)].twitch.rate +=
            kTwitchArm * hard * glm::vec3(1.0f, 0.5f * side, 0.6f * Random(-1.0f, 1.0f));
    }
}

void Liveliness::Drift(float delta) {
    m_paceIn -= delta;
    if (m_paceIn <= 0.0f) {
        m_paceIn = Random(kPaceLeast, kPaceMost);
        m_paceTo = Random(1.0f - kUneven, 1.0f + kUneven);
    }
    m_pace = Toward(m_pace, m_paceTo, kPaceEven, delta);

    m_sinkIn -= delta;
    if (m_sinks > 0.0f) {
        // It sinks faster and faster, until it is caught.
        const float share = 1.0f - (m_sinks / kSinkSeconds);
        m_nod.angle.x = kSinkTurn * share * share;
        m_sinks -= delta;
        if (m_sinks <= 0.0f || m_moving) {
            m_sinks = 0.0f;
            m_nod.rate.x = 0.0f;
        }
        return;
    }
    m_nod.Advance(delta, kNodFrequency, kNodDamping);
    if (m_sinkIn <= 0.0f) {
        m_sinkIn = Random(kSinkLeast, kSinkMost);
        if (!m_moving) {
            m_sinks = kSinkSeconds;
        }
    }
}

void Liveliness::Swing(const glm::mat4& modelToWorld, float delta) {
    const auto at = [](const glm::mat4& place, const glm::vec3& point) {
        return glm::vec3(place * glm::vec4(point, 1.0f));
    };
    const std::array<glm::vec3, 3> points{kUp * kHeadHeight, m_arms[0].shoulder, m_arms[1].shoulder};
    const glm::vec3 facing = glm::mat3(modelToWorld) * m_forward;
    const glm::vec3 faced = glm::mat3(m_place) * m_forward;
    const bool elsewhere =
        !m_placed || glm::distance(glm::vec3(modelToWorld[3]), glm::vec3(m_place[3])) > kLeap * delta;
    if (elsewhere) {
        m_head = {};
        m_turning = 0.0f;
        m_speeds = {};
        for (Arm& arm : m_arms) {
            arm.sway = {};
            arm.trails = {};
        }
    } else {
        const float turning =
            std::remainder(std::atan2(facing.x, facing.z) - std::atan2(faced.x, faced.z), glm::two_pi<float>()) / delta;
        std::array<glm::vec3, 3> gained;
        for (std::size_t point = 0; point < points.size(); ++point) {
            glm::vec3 speed = (at(modelToWorld, points[point]) - at(m_place, points[point])) / delta;
            speed.y = 0.0f;
            gained[point] = speed - m_speeds[point];
            m_speeds[point] = speed;
        }
        // What is over its joint falls back as the body starts; what hangs under it trails behind.
        m_head.rate += glm::cross(gained[0], kUp) / kHeadLength * kHeadTurn;
        m_head.rate.y -= (turning - m_turning) * kHeadTurn;
        for (std::size_t side = 0; side < 2; ++side) {
            m_arms[side].sway.rate += glm::cross(kUp, gained[side + 1]) / kArmLength;
            m_arms[side].trails.rate += glm::cross(kUp, gained[side + 1]) / kArmLength;
        }
        m_turning = turning;
        m_moving = glm::length(m_speeds[0]) > 0.2f || std::abs(turning) > 0.3f;
    }
    m_place = modelToWorld;
    m_placed = true;
    m_head.Advance(delta, kHeadFrequency, kHeadDamping);
    for (Arm& arm : m_arms) {
        arm.sway.Advance(delta, kArmFrequency, kArmDamping);
        arm.trails.Advance(delta, kForearmFrequency, kForearmDamping);
    }
}

float Liveliness::RateOf(std::string_view clip) const {
    return std::ranges::find(m_uneven, clip) == m_uneven.end() ? 1.0f : glm::mix(1.0f, m_pace, m_weights.body);
}

void Liveliness::Apply(std::span<math::Transform> pose, std::span<const std::int32_t> parents,
                       std::vector<std::uint8_t>& moved) const {
    constexpr float kNothing = 1e-3f;
    const glm::vec3 across = glm::normalize(glm::cross(kUp, m_forward));
    const auto inModel = [this, &across](const glm::vec3& angle) {
        return (across * angle.x) + (kUp * angle.y) + (m_forward * angle.z);
    };
    const glm::mat3 toModel = glm::transpose(glm::mat3(m_place));
    if (m_weights.body > kNothing) {
        // The chest leans back as it fills, and the head stays where it looks.
        const float breath = m_breath * m_weights.body * kChestTurn;
        for (const std::uint32_t node : m_chest) {
            TurnNode(pose, parents, node, -across * (breath / static_cast<float>(m_chest.size())), moved);
        }
        const glm::vec3 hangs = Within(toModel * m_head.angle, kHeadMost) + inModel(m_tic.angle + m_nod.angle);
        TurnNode(pose, parents, m_neck, (across * breath) + (0.4f * m_weights.body * hangs), moved);
        TurnNode(pose, parents, m_skull, 0.6f * m_weights.body * hangs, moved);
        for (std::size_t side = 0; side < 2; ++side) {
            // Up is about the way it faces: one way on a side, and the other way on the other.
            const float lifts = glm::dot(glm::cross(m_forward, m_arms[side].shoulder), kUp) > 0.0f ? 1.0f : -1.0f;
            TurnNode(pose, parents, m_arms[side].clavicle,
                     m_forward * (lifts * m_breath * m_weights.body * kShoulderLift), moved);
        }
    }
    const float arms = std::min(m_weights.arms, m_weights.body);
    if (arms > kNothing) {
        for (const Arm& arm : m_arms) {
            const glm::vec3 twitch = inModel(arm.twitch.angle);
            const glm::vec3 sway = Within(toModel * arm.sway.angle, kArmMost);
            const glm::vec3 trails = Within(toModel * arm.trails.angle, kArmMost) - (0.5f * sway);
            TurnNode(pose, parents, arm.upper, arms * (sway + (0.35f * twitch)), moved);
            TurnNode(pose, parents, arm.lower, arms * ((kForearmShare * trails) + (0.5f * twitch)), moved);
            TurnNode(pose, parents, arm.hand, arms * ((kHandShare * trails) + twitch), moved);
        }
    }
}

} // namespace daidalos::animation
