// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/animation/Footwork.hpp>
#include <daidalos/animation/Pose.hpp>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

namespace daidalos::animation {

namespace {

constexpr glm::vec3 kUp{0.0f, 1.0f, 0.0f};
// How finely a walk is looked at, and what a foot that stands does at most: a share of the walk's speed over the
// ground, and meters over its lowest. The dead drag their feet a little even as they stand on them.
constexpr int kLooks = 96;
constexpr float kDrag = 0.4f;
constexpr float kOffGround = 0.035f;
// A clip is played this much slower or faster at most; the stride does the rest.
constexpr float kSlowest = 0.6f;
constexpr float kFastest = 1.35f;
constexpr float kLongest = 1.4f;
// Seconds the speed, the turning and the lean are evened out over: a body moves by fixed steps, and is drawn between.
constexpr float kEven = 0.08f;
constexpr float kLeanEven = 0.25f;
// Seconds the feet take to pass from what they do to a clip that has them, or back.
constexpr float kHandOver = 0.15f;
// More than this in one frame, in meters, is not walked: the body was put elsewhere.
constexpr float kLeap = 1.0f;
// A standing foot is this far from where it should be, in meters and radians, before it steps: at once, or once the
// body has settled for a while.
constexpr float kStepAway = 0.14f;
constexpr float kStepTurn = 0.45f;
constexpr float kSettleAway = 0.05f;
constexpr float kSettleTurn = 0.15f;
constexpr float kSettleSeconds = 0.35f;
constexpr float kStepSeconds = 0.34f;
constexpr float kStepHeight = 0.05f;
constexpr float kShortestStep = 0.25f;
// A foot that stands is left behind, or twisted, by this much at most, whatever the walk says.
constexpr float kMostBehind = 0.55f;
constexpr float kMostTwist = 0.9f;
constexpr float kCatchUp = 0.22f;
// Meters the hips come down at most for a leg to reach.
constexpr float kMostDrop = 0.12f;
// Radians a heel rises for a leg to reach the ball of its foot: before the hips come down, and after.
constexpr float kHeelFirst = 0.6f;
constexpr float kHeelLast = 1.0f;
constexpr float kGravity = 9.81f;
constexpr float kLeanShare = 0.5f;

glm::vec3 PositionOf(const glm::mat4& matrix) {
    return glm::vec3(matrix[3]);
}

glm::quat RotationOf(const glm::mat4& matrix) {
    return glm::normalize(
        glm::quat_cast(glm::mat3(glm::normalize(glm::vec3(matrix[0])), glm::normalize(glm::vec3(matrix[1])),
                                 glm::normalize(glm::vec3(matrix[2])))));
}

glm::quat ParentRotation(std::span<const glm::mat4> model, std::span<const std::int32_t> parents, std::uint32_t node) {
    return parents[node] == kNoParent ? glm::quat(1.0f, 0.0f, 0.0f, 0.0f)
                                      : RotationOf(model[static_cast<std::size_t>(parents[node])]);
}

float Turned(float angle) {
    return std::remainder(angle, glm::two_pi<float>());
}

float Smooth(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - (2.0f * t));
}

float Toward(float from, float to, float seconds, float delta) {
    return glm::mix(from, to, 1.0f - std::exp(-delta / seconds));
}

glm::vec3 Flat(const glm::vec3& v) {
    return {v.x, 0.0f, v.z};
}

/// The turn about the ball of a foot that brings its ankle within a leg's reach of the hip, if it is not.
glm::quat HeelLift(const glm::vec3& hip, const glm::vec3& ball, const glm::vec3& ankle, float reach, float most) {
    const glm::quat none(1.0f, 0.0f, 0.0f, 0.0f);
    const glm::vec3 foot = ankle - ball;
    const glm::vec3 leg = hip - ball;
    const float footLength = glm::length(foot);
    const float legLength = glm::length(leg);
    const glm::vec3 axis = glm::cross(foot, leg);
    if (glm::distance(hip, ankle) <= reach || footLength < 1e-4f || glm::length(axis) < 1e-6f) {
        return none;
    }
    const auto angle = [](float cosine) { return std::acos(std::clamp(cosine, -1.0f, 1.0f)); };
    const float now = angle(glm::dot(foot, leg) / (footLength * legLength));
    const float within = angle(((legLength * legLength) + (footLength * footLength) - (reach * reach)) /
                               (2.0f * legLength * footLength));
    return glm::angleAxis(std::clamp(now - within, 0.0f, most), glm::normalize(axis));
}

std::optional<std::uint32_t> Named(const ClipSet& clips, const std::string& name) {
    const auto found = std::ranges::find(clips.names, name);
    if (name.empty() || found == clips.names.end()) {
        return std::nullopt;
    }
    return static_cast<std::uint32_t>(found - clips.names.begin());
}

/// A foot's place at each look of a walk that plays where it stands: along its way, and over the ground.
struct Track {
    std::array<float, kLooks> along{};
    std::array<float, kLooks> height{};
};

/// The longest stretch of the cycle in which the foot stands.
Contact ContactOf(const Track& track, float speed, float duration) {
    const float lowest = *std::ranges::min_element(track.height);
    const float seconds = duration / static_cast<float>(kLooks);
    std::array<bool, kLooks> down{};
    for (std::size_t look = 0; look < kLooks; ++look) {
        const std::size_t before = (look + kLooks - 1) % kLooks;
        const std::size_t after = (look + 1) % kLooks;
        // Standing, it goes back under the body as fast as the body goes on.
        const float over = ((track.along[after] - track.along[before]) / (2.0f * seconds)) + speed;
        down[look] = std::abs(over) < speed * kDrag && track.height[look] < lowest + kOffGround;
    }
    std::size_t best = 0;
    std::size_t length = 0;
    for (std::size_t from = 0; from < kLooks; ++from) {
        std::size_t run = 0;
        while (run < kLooks && down[(from + run) % kLooks]) {
            ++run;
        }
        if (run > length) {
            best = from;
            length = run;
        }
    }
    Contact contact;
    contact.down = static_cast<float>(best) / static_cast<float>(kLooks);
    contact.up = static_cast<float>(best + length) / static_cast<float>(kLooks);
    contact.middle = track.along[(best + (length / 2)) % kLooks];
    return contact;
}

} // namespace

bool Contact::Holds(float phase) const {
    const float since = phase - down;
    return since - std::floor(since) < up - down;
}

Pacing PaceAt(float speed, float clipSpeed) {
    if (clipSpeed <= 0.0f) {
        return {};
    }
    const float asked = std::max(speed, 0.0f) / clipSpeed;
    Pacing pacing;
    pacing.rate = std::clamp(std::sqrt(asked), kSlowest, kFastest);
    pacing.stride = asked / pacing.rate;
    if (pacing.stride > kLongest) {
        // No leg goes further: faster steps, however fast.
        pacing.stride = kLongest;
        pacing.rate = asked / kLongest;
    }
    return pacing;
}

std::optional<Footwork> Footwork::Make(const ClipSet& clips, std::uint32_t root, const FootworkOptions& options) {
    const std::optional<std::size_t> walk = clips.Find(options.walk);
    const std::optional<std::uint32_t> pelvis = Named(clips, options.pelvis);
    if (!walk || !pelvis || root >= clips.restPose.size()) {
        return std::nullopt;
    }
    Footwork work;
    work.m_root = root;
    work.m_pelvis = *pelvis;
    work.m_walkClip = options.walk;
    work.m_stands = options.stands;
    work.m_mostLean = options.lean;
    for (std::size_t side = 0; side < 2; ++side) {
        const std::optional<std::uint32_t> thigh = Named(clips, options.legs[side].thigh);
        const std::optional<std::uint32_t> calf = Named(clips, options.legs[side].calf);
        const std::optional<std::uint32_t> foot = Named(clips, options.legs[side].foot);
        const std::optional<std::uint32_t> ball = Named(clips, options.legs[side].ball);
        if (!thigh || !calf || !foot || !ball) {
            return std::nullopt;
        }
        work.m_legs[side] = {*thigh, *calf, *foot, *ball};
    }

    const Clip& clip = clips.clips[*walk];
    std::vector<math::Transform> pose(clips.restPose);
    std::vector<glm::mat4> model(pose.size());
    const auto poseAt = [&](float time) {
        std::ranges::copy(clips.restPose, pose.begin());
        SamplePose(clip, time, pose);
        ModelSpace(pose, clips.parents, model);
    };
    poseAt(0.0f);
    const glm::vec3 from = PositionOf(model[root]);
    poseAt(clip.duration);
    const glm::vec3 travel = Flat(PositionOf(model[root]) - from);
    if (clip.duration <= 0.0f || glm::length(travel) < 0.01f) {
        return std::nullopt;
    }
    work.m_walk.duration = clip.duration;
    work.m_walk.speed = glm::length(travel) / clip.duration;
    work.m_walk.forward = glm::normalize(travel);

    std::array<Track, 2> tracks;
    for (std::size_t look = 0; look < kLooks; ++look) {
        poseAt(clip.duration * static_cast<float>(look) / static_cast<float>(kLooks));
        for (std::size_t side = 0; side < 2; ++side) {
            const glm::vec3 ball = PositionOf(model[work.m_legs[side].ball]);
            tracks[side].along[look] = glm::dot(ball - PositionOf(model[root]), work.m_walk.forward);
            tracks[side].height[look] = ball.y;
        }
    }
    for (std::size_t side = 0; side < 2; ++side) {
        work.m_walk.feet[side] = ContactOf(tracks[side], work.m_walk.speed, clip.duration);
        const Contact& contact = work.m_walk.feet[side];
        // A foot that never stands, or always, is no walk's.
        if (contact.up - contact.down < 0.1f || contact.up - contact.down > 0.95f) {
            return std::nullopt;
        }
    }
    // Walking, a foot is not lifted before the other is down, however much it drags by then.
    for (std::size_t side = 0; side < 2; ++side) {
        Contact& contact = work.m_walk.feet[side];
        const Contact& other = work.m_walk.feet[1 - side];
        if (!other.Holds(contact.up)) {
            const float gap = other.down - contact.up;
            contact.up += gap - std::floor(gap);
        }
    }
    return work;
}

Footwork::Ground Footwork::GroundOf(const Clip* clip) const {
    if (clip == nullptr) {
        return Ground::Free;
    }
    if (clip->name == m_walkClip) {
        return Ground::Walking;
    }
    return std::ranges::find(m_stands, clip->name) != m_stands.end() ? Ground::Standing : Ground::Free;
}

void Footwork::Follow(const glm::mat4& modelToWorld, float delta, Ground ground) {
    const glm::vec3 way = glm::vec3(modelToWorld * glm::vec4(m_walk.forward, 0.0f));
    const float yaw = std::atan2(-way.x, -way.z);
    const glm::vec3 moved = Flat(PositionOf(modelToWorld) - PositionOf(m_place));
    const bool elsewhere = !m_placed || glm::length(moved) > kLeap;
    m_delta = delta;
    if (elsewhere) {
        m_speed = 0.0f;
        m_turning = 0.0f;
        m_lean = 0.0f;
        m_weight = 0.0f; // The feet are put down anew.
    } else if (delta > 0.0f) {
        m_speed = Toward(m_speed, glm::length(moved) / delta, kEven, delta);
        m_turning = Toward(m_turning, Turned(yaw - m_yaw) / delta, kEven, delta);
    }
    m_place = modelToWorld;
    m_placed = true;
    m_yaw = yaw;
    const float lean = ground == Ground::Walking ? std::atan(m_speed * m_turning / kGravity) * kLeanShare : 0.0f;
    m_lean = Toward(m_lean, std::clamp(lean, -m_mostLean, m_mostLean), kLeanEven, delta);
    if (ground == Ground::Walking && m_ground != Ground::Walking) {
        m_setsOff = true;
    }
    m_standing = ground == Ground::Standing && m_ground == Ground::Standing ? m_standing + delta : 0.0f;
    m_ground = ground;
    m_pacing = PaceAt(m_speed, m_walk.speed);
}

std::optional<float> Footwork::TakeStart() {
    if (!std::exchange(m_setsOff, false) || m_weight <= 0.0f || !m_feet[0].planted || !m_feet[1].planted) {
        return std::nullopt;
    }
    const glm::vec3 way(-std::sin(m_yaw), 0.0f, -std::cos(m_yaw));
    const std::size_t behind = glm::dot(m_feet[0].place - m_feet[1].place, way) < 0.0f ? 0 : 1;
    const float up = m_walk.feet[behind].up;
    return up - std::floor(up);
}

void Footwork::Lift(Foot& foot, const glm::vec3& wanted, float seconds, float height) const {
    foot.planted = false;
    foot.offset = Flat(foot.place - wanted);
    foot.turn = Turned(foot.yaw - m_yaw);
    foot.elapsed = 0.0f;
    foot.seconds = std::max(seconds, 0.05f);
    foot.lift = height;
}

void Footwork::Step(const std::array<glm::vec3, 2>& wanted, float phase) {
    const bool changed = std::exchange(m_stepped, m_ground) != m_ground;
    const auto away = [&](std::size_t side) { return glm::length(Flat(m_feet[side].place - wanted[side])); };
    const auto twist = [&](std::size_t side) { return std::abs(Turned(m_feet[side].yaw - m_yaw)); };
    for (std::size_t side = 0; side < 2; ++side) {
        Foot& foot = m_feet[side];
        if (changed && !foot.planted) {
            // Another clip wants it elsewhere: from where it is in the air, it goes there.
            Lift(foot, wanted[side], std::max(foot.seconds - foot.elapsed, kShortestStep), 0.0f);
        }
        if (!foot.planted) {
            foot.elapsed += m_delta;
            const float left = 1.0f - Smooth(foot.elapsed / foot.seconds);
            foot.place = wanted[side] + (foot.offset * left);
            foot.yaw = m_yaw + (foot.turn * left);
            foot.planted = foot.elapsed >= foot.seconds;
            continue;
        }
        if (m_ground != Ground::Walking) {
            continue;
        }
        const Contact& contact = m_walk.feet[side];
        if (!contact.Holds(phase)) {
            // Until it is down again, at the rate the walk plays.
            const float next = contact.down - phase;
            const float share = next - std::floor(next);
            const float seconds = share * m_walk.duration / std::max(m_pacing.rate, 0.1f);
            Lift(foot, wanted[side], std::max(seconds, kShortestStep), 0.0f);
        } else if (away(side) > kMostBehind || twist(side) > kMostTwist) {
            Lift(foot, wanted[side], kCatchUp, kStepHeight);
        }
    }
    if (m_ground != Ground::Standing || !m_feet[0].planted || !m_feet[1].planted) {
        return;
    }
    // Standing, one foot at a time, the one that is worse placed.
    const auto wrong = [&](std::size_t side) { return (away(side) / kStepAway) + (twist(side) / kStepTurn); };
    const std::size_t worse = wrong(0) >= wrong(1) ? 0 : 1;
    const bool settled = m_standing > kSettleSeconds;
    if (away(worse) > (settled ? kSettleAway : kStepAway) || twist(worse) > (settled ? kSettleTurn : kStepTurn)) {
        Lift(m_feet[worse], wanted[worse], kStepSeconds, kStepHeight);
    }
}

void Footwork::Place(std::span<math::Transform> pose, std::span<const std::int32_t> parents, float phase,
                     std::vector<std::uint8_t>& moved) {
    const bool anew = m_weight <= 0.0f;
    m_weight = m_ground == Ground::Free ? std::max(m_weight - (m_delta / kHandOver), 0.0f)
                                        : std::min(m_weight + (m_delta / kHandOver), 1.0f);
    if (m_weight <= 0.0f) {
        m_prints = {};
        return;
    }
    std::vector<glm::mat4> model(pose.size());
    ModelSpace(pose, parents, model);

    // Where the clip has the feet, its stride made as long as the speed asks, in the model's space and in the world.
    std::array<glm::vec3, 2> balls{};
    std::array<glm::vec3, 2> ankles{};
    std::array<glm::quat, 2> turns{};
    std::array<glm::vec3, 2> wanted{};
    const glm::vec3 middle = PositionOf(model[m_root]);
    const float stride = m_ground == Ground::Walking ? m_pacing.stride : 1.0f;
    for (std::size_t side = 0; side < 2; ++side) {
        const Leg& leg = m_legs[side];
        balls[side] = PositionOf(model[leg.ball]);
        ankles[side] = PositionOf(model[leg.foot]);
        turns[side] = RotationOf(model[leg.foot]);
        const float along = glm::dot(balls[side] - middle, m_walk.forward) - m_walk.feet[side].middle;
        const glm::vec3 there = balls[side] + (m_walk.forward * along * (stride - 1.0f));
        wanted[side] = glm::vec3(m_place * glm::vec4(there, 1.0f));
    }
    if (anew) {
        for (std::size_t side = 0; side < 2; ++side) {
            m_feet[side] = {.planted = true, .place = wanted[side], .yaw = m_yaw};
        }
    }
    Step(wanted, phase);

    // Where they go, in the model's space: over the ground as the clip has them, and pointing where they stand.
    const glm::mat4 toModel = glm::inverse(m_place);
    std::array<glm::vec3, 2> targets{};
    std::array<glm::vec3, 2> grounds{};
    for (std::size_t side = 0; side < 2; ++side) {
        const Foot& foot = m_feet[side];
        const float through = foot.planted ? 0.0f : std::clamp(foot.elapsed / foot.seconds, 0.0f, 1.0f);
        const float lift = foot.lift * std::sin(through * glm::pi<float>());
        const glm::vec3 world(foot.place.x, wanted[side].y + lift, foot.place.z);
        m_prints[side] = {world, foot.planted && m_weight >= 1.0f};
        const glm::vec3 ball = glm::mix(balls[side], glm::vec3(toModel * glm::vec4(world, 1.0f)), m_weight);
        const glm::quat turn = glm::angleAxis(Turned(foot.yaw - m_yaw) * m_weight, kUp);
        grounds[side] = ball;
        targets[side] = ball + (turn * (ankles[side] - balls[side]));
        turns[side] = turn * turns[side];
    }

    // The body leans into its curve about its middle on the ground, and its hips come down until both legs reach.
    const auto turnInModel = [&](std::uint32_t node, const glm::quat& delta) {
        const glm::quat parent = ParentRotation(model, parents, node);
        pose[node].rotation = glm::normalize(glm::inverse(parent) * delta * parent * pose[node].rotation);
        moved[node] = 1;
    };
    if (std::abs(m_lean) > 1e-4f) {
        turnInModel(m_root, glm::angleAxis(-m_lean * m_weight, m_walk.forward));
        ModelSpace(pose, parents, model);
    }
    std::array<float, 2> reaches{};
    std::array<glm::vec3, 2> hips{};
    for (std::size_t side = 0; side < 2; ++side) {
        const Leg& leg = m_legs[side];
        hips[side] = PositionOf(model[leg.thigh]);
        const glm::vec3 knee = PositionOf(model[leg.calf]);
        reaches[side] = (glm::distance(hips[side], knee) + glm::distance(knee, PositionOf(model[leg.foot]))) * 0.998f;
    }
    const auto roll = [&](std::size_t side, float most) {
        const glm::quat turn = HeelLift(hips[side], grounds[side], targets[side], reaches[side], most);
        targets[side] = grounds[side] + (turn * (targets[side] - grounds[side]));
        turns[side] = turn * turns[side];
    };
    // The heel of a foot behind rises first, as it does before a step.
    for (std::size_t side = 0; side < 2; ++side) {
        if (glm::dot(grounds[side] - hips[side], m_walk.forward) < 0.0f) {
            roll(side, kHeelFirst);
        }
    }
    float drop = 0.0f;
    for (std::size_t side = 0; side < 2; ++side) {
        const float across = glm::length(Flat(targets[side] - hips[side]));
        const float down = std::sqrt(std::max((reaches[side] * reaches[side]) - (across * across), 0.0f));
        drop = std::max(drop, hips[side].y - targets[side].y - down);
    }
    drop = std::min(drop, kMostDrop);
    if (drop > 0.0f) {
        const std::int32_t parent = parents[m_pelvis];
        const glm::mat4 toParent =
            parent == kNoParent ? glm::mat4(1.0f) : glm::inverse(model[static_cast<std::size_t>(parent)]);
        pose[m_pelvis].translation += glm::vec3(toParent * glm::vec4(-kUp * drop, 0.0f));
        moved[m_pelvis] = 1;
        ModelSpace(pose, parents, model);
    }
    for (std::size_t side = 0; side < 2; ++side) {
        hips[side] = PositionOf(model[m_legs[side].thigh]);
        roll(side, kHeelLast);
    }
    for (std::size_t side = 0; side < 2; ++side) {
        const Leg& leg = m_legs[side];
        const glm::vec3 pole = PositionOf(model[leg.calf]) + (m_walk.forward * 0.5f);
        SolveTwoBone(pose, parents, leg.thigh, leg.calf, leg.foot, targets[side], pole, 1.0f);
        moved[leg.thigh] = 1;
        moved[leg.calf] = 1;
        moved[leg.foot] = 1;
    }
    ModelSpace(pose, parents, model);
    for (std::size_t side = 0; side < 2; ++side) {
        const std::uint32_t foot = m_legs[side].foot;
        pose[foot].rotation = glm::normalize(glm::inverse(ParentRotation(model, parents, foot)) * turns[side]);
    }
}

} // namespace daidalos::animation
