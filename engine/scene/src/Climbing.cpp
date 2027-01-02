// Daidalos Engine Next
// Copyright (C) 2011-2026 Stéphane Baudoux
// SPDX-License-Identifier: MIT OR Apache-2.0

#include <daidalos/animation/Animation.hpp>
#include <daidalos/animation/Climbing.hpp>
#include <daidalos/animation/Pose.hpp>
#include <daidalos/math/Axes.hpp>

#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace daidalos::animation {

namespace {

constexpr float kEpsilon = 1e-5f;

// The body on the ladder, in meters and shares of its limbs.
constexpr float kHipsOut = 0.36f;     // Of a leg: how far the hips hang from the rungs.
constexpr float kLegStraight = 0.95f; // Of a leg: the lower one's, at rest.
constexpr float kArmStraight = 0.94f; // Of an arm: as far as a hand holds.
constexpr float kRungRadius = 0.018f; // From a rung's middle to what a sole or a palm touches.
constexpr float kFootSide = 0.1f;     // From the middle of a rung to a foot, and to a hand.
constexpr float kHandSide = 0.16f;
constexpr float kRailThick = 0.04f; // The palm is on a rail's outer side.
constexpr float kRailRoom = 0.06f;  // Between a hand or a foot and the rail beside it.
constexpr float kLegAtMost = 0.99f; // Of a leg: past that, the heel comes up,
constexpr int kHeelSteps = 30;      // by up to 60 degrees.
constexpr float kHeelStep = 0.035f;
constexpr float kSway = 0.035f;  // The hips over the foot that stands, halfway through a step,
constexpr float kPulls = 0.025f; // nearer to the ladder,
constexpr float kRolls = 0.06f;  // and tipped and turned, in radians, towards the hand that reaches.
constexpr float kTwists = 0.10f;
constexpr float kSame = 0.005f; // A hand that goes no further than this stays.

// A step: when its foot and its hand leave and arrive, and when the body rises, as shares of it.
constexpr float kFootArrives = 0.6f;
constexpr float kHandLeaves = 0.22f;
constexpr float kHandArrives = 0.94f;
constexpr float kPulse = 0.3f;    // Of a climb's speed: slower as a foot takes the weight, faster as it pushes.
constexpr float kStops = 0.7f;    // Meters a second, each second: how it comes to rest on a rung.
constexpr float kSlowest = 0.35f; // Meters a second, to finish a step.
constexpr float kPickUp = 6.0f;   // Per second: how fast a climb reaches its speed.

constexpr float kGetOnSeconds = 1.1f;
constexpr float kOverSeconds = 1.9f;
constexpr float kTakeSeconds = 0.2f; // For the climb to take the body from what plays, and give it back.
constexpr float kLook = 0.45f;       // Radians up as it climbs, and down as it goes down.
constexpr float kToRails = 0.32f;    // Seconds to take the rails for a slide, and to stand after it.
constexpr float kOffRails = 0.38f;
constexpr float kSlideGains = 7.0f; // Meters a second, each second, and at most.
constexpr float kSlideMost = 3.0f;
constexpr float kHandhold = 0.4f; // Rails this far over a floor are held as one climbs over.

std::size_t Index(Limb limb) {
    return static_cast<std::size_t>(limb);
}
/// -1 for the left, 1 for the right.
float SideOf(Limb limb) {
    return limb == Limb::LeftHand || limb == Limb::LeftFoot ? -1.0f : 1.0f;
}
bool IsHand(Limb limb) {
    return limb == Limb::LeftHand || limb == Limb::RightHand;
}

/// The rotation whose -Z is ahead and whose +Y is as near up as it can be.
glm::quat Facing(const glm::vec3& ahead, const glm::vec3& up) {
    const glm::vec3 back = -glm::normalize(ahead);
    const glm::vec3 right = glm::normalize(glm::cross(up, back));
    return glm::normalize(glm::quat_cast(glm::mat3(right, glm::cross(back, right), back)));
}

glm::vec3 Level(const glm::vec3& direction) {
    const glm::vec3 level(direction.x, 0.0f, direction.z);
    return glm::length(level) < kEpsilon ? math::kForward : glm::normalize(level);
}

glm::quat RotationOf(const glm::mat4& matrix) {
    return glm::normalize(
        glm::quat_cast(glm::mat3(glm::normalize(glm::vec3(matrix[0])), glm::normalize(glm::vec3(matrix[1])),
                                 glm::normalize(glm::vec3(matrix[2])))));
}

float Smooth(float t) {
    t = glm::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - (2.0f * t));
}

/// As Smooth, without a jolt at either end: a limb that swings.
float Swing(float t) {
    t = glm::clamp(t, 0.0f, 1.0f);
    return t * t * t * ((t * ((6.0f * t) - 15.0f)) + 10.0f);
}

/// Sets a node's rotation in the model's space.
void Turn(std::span<math::Transform> pose, std::span<const glm::mat4> model, std::span<const std::int32_t> parents,
          std::uint32_t node, const glm::quat& rotation) {
    const std::int32_t parent = parents[node];
    const glm::quat above =
        parent == kNoParent ? glm::quat(1.0f, 0.0f, 0.0f, 0.0f) : RotationOf(model[static_cast<std::size_t>(parent)]);
    pose[node].rotation = glm::normalize(glm::inverse(above) * rotation);
}

} // namespace

float LadderLine::FloorAlong() const {
    return floor.has_value() && along.y > kEpsilon ? (*floor - foot.y) / along.y : rails;
}

// The body.

std::optional<ClimberRig> ClimberRig::Make(const ClipSet& clips, const ClimberNames& names, float scale) {
    bool whole = clips.parents.size() == clips.restPose.size() && !clips.restPose.empty();
    const auto node = [&clips, &whole](const std::string& name) {
        const auto found = std::ranges::find(clips.names, name);
        whole = whole && found != clips.names.end();
        return found == clips.names.end() ? 0U : static_cast<std::uint32_t>(found - clips.names.begin());
    };
    ClimberRig rig;
    rig.m_pelvis = node(names.pelvis);
    for (const std::string& joint : names.spine) {
        rig.m_spine.push_back(node(joint));
    }
    rig.m_neck = node(names.neck);
    rig.m_head = node(names.head);
    struct Ends {
        std::uint32_t index;
        std::uint32_t middle;
        std::uint32_t pinky;
    };
    std::array<Ends, 2> hands{};
    std::array<std::uint32_t, 2> balls{};
    for (std::size_t side = 0; side < 2; ++side) {
        const ClimberNames::Arm& arm = names.arms[side];
        const ClimberNames::Leg& leg = names.legs[side];
        rig.m_chains[side] = {.root = node(arm.upper), .middle = node(arm.lower), .end = node(arm.hand)};
        rig.m_chains[side + 2] = {.root = node(leg.thigh), .middle = node(leg.calf), .end = node(leg.foot)};
        hands[side] = {node(arm.index), node(arm.middle), node(arm.pinky)};
        balls[side] = node(leg.ball);
    }
    if (!whole) {
        return std::nullopt;
    }

    std::vector<glm::mat4> model(clips.restPose.size());
    ModelSpace(clips.restPose, clips.parents, model);
    const auto at = [&model](std::uint32_t index) { return glm::vec3(model[index][3]); };
    const glm::vec3 ahead = Level((at(balls[0]) - at(rig.m_chains[2].end)) + (at(balls[1]) - at(rig.m_chains[3].end)));
    const glm::quat body = Facing(ahead, math::kUp);
    rig.m_fromBody = glm::inverse(body) * RotationOf(model[rig.m_pelvis]);

    for (std::size_t side = 0; side < 2; ++side) {
        Chain& arm = rig.m_chains[side];
        const glm::mat4 own = glm::inverse(model[arm.end]);
        const glm::vec3 along = glm::normalize(at(hands[side].middle) - at(arm.end));
        glm::vec3 across = at(hands[side].index) - at(hands[side].pinky);
        across = glm::normalize(across - (along * glm::dot(across, along)));
        // The back of the hand: of the right one, the way its fingers point, across to its thumb.
        const glm::vec3 back = side == 1 ? glm::cross(along, across) : glm::cross(across, along);
        arm.fromGrip = glm::inverse(Facing(along, back)) * RotationOf(model[arm.end]);
        const float palm = glm::distance(at(hands[side].middle), at(arm.end));
        arm.contact = glm::vec3(own * glm::vec4(at(arm.end) + (along * palm * 0.9f) - (back * palm * 0.25f), 1.0f));
        // The fingers close towards the palm: every joint under the hand but the thumb's.
        for (std::uint32_t joint = arm.end + 1; joint < clips.parents.size(); ++joint) {
            const std::string& name = clips.names[joint];
            std::int32_t above = clips.parents[joint];
            while (above > static_cast<std::int32_t>(arm.end)) {
                above = clips.parents[static_cast<std::size_t>(above)];
            }
            if (above != static_cast<std::int32_t>(arm.end) || name.find("thumb") != std::string::npos) {
                continue;
            }
            const bool first = clips.parents[joint] == static_cast<std::int32_t>(arm.end);
            const glm::vec3 closes = glm::cross(along, -back);
            arm.fingers.push_back({.node = joint,
                                   .rest = clips.restPose[joint].rotation,
                                   .axis = glm::normalize(glm::inverse(RotationOf(model[joint])) * closes),
                                   .most = first ? 0.9f : 1.15f});
        }

        Chain& leg = rig.m_chains[side + 2];
        const glm::vec3 toes = Level(at(balls[side]) - at(leg.end));
        leg.fromGrip = glm::inverse(Facing(toes, math::kUp)) * RotationOf(model[leg.end]);
        // The sole under the ball of the foot, which is at the model's floor.
        const glm::vec3 sole(at(balls[side]).x, 0.0f, at(balls[side]).z);
        leg.contact = glm::vec3(glm::inverse(model[leg.end]) * glm::vec4(sole, 1.0f));
    }

    const auto between = [&at](std::uint32_t a, std::uint32_t b) { return glm::distance(at(a), at(b)); };
    const Chain& arm = rig.m_chains[1];
    const Chain& leg = rig.m_chains[3];
    const glm::vec3 across = glm::cross(ahead, math::kUp);
    rig.m_lengths = {
        .hips = at(rig.m_pelvis).y * scale,
        .shoulders = (at(arm.root).y - at(rig.m_pelvis).y) * scale,
        .leg = (between(leg.root, leg.middle) + between(leg.middle, leg.end)) * scale,
        .ankleUp = at(leg.end).y * scale,
        .ankleBack = glm::dot(at(balls[1]) - at(leg.end), ahead) * scale,
        .arm = (between(arm.root, arm.middle) + between(arm.middle, arm.end)) * scale,
        .halfHips = std::abs(glm::dot(at(leg.root) - at(rig.m_pelvis), across)) * scale,
        .halfShoulders = std::abs(glm::dot(at(arm.root) - at(rig.m_pelvis), across)) * scale,
    };
    return rig;
}

glm::vec3 ClimberRig::Contact(std::span<const glm::mat4> model, Limb limb) const {
    const Chain& chain = m_chains[Index(limb)];
    return glm::vec3(model[chain.end] * glm::vec4(chain.contact, 1.0f));
}

void ClimberRig::Apply(std::span<math::Transform> pose, std::span<const std::int32_t> parents, const ClimbPose& climb,
                       const glm::mat4& worldToModel, std::vector<std::uint8_t>& moved) const {
    if (climb.weight <= 0.0f) {
        return;
    }
    const std::vector<math::Transform> before(pose.begin(), pose.end());
    const glm::quat toModel = RotationOf(worldToModel);
    const auto place = [&worldToModel](const glm::vec3& point) {
        return glm::vec3(worldToModel * glm::vec4(point, 1.0f));
    };
    std::vector<glm::mat4> model(pose.size());
    ModelSpace(pose, parents, model);

    // The hips, then the back and the head.
    const glm::quat body = toModel * climb.turn;
    const std::int32_t under = parents[m_pelvis];
    const glm::mat4 above = under == kNoParent ? glm::mat4(1.0f) : model[static_cast<std::size_t>(under)];
    pose[m_pelvis].translation = glm::vec3(glm::inverse(above) * glm::vec4(place(climb.pelvis), 1.0f));
    Turn(pose, model, parents, m_pelvis, body * m_fromBody);
    const glm::vec3 right = body * math::kRight;
    const auto bend = [&](std::uint32_t node, float angle) {
        ModelSpace(pose, parents, model);
        Turn(pose, model, parents, node, glm::angleAxis(angle, right) * RotationOf(model[node]));
    };
    for (const std::uint32_t joint : m_spine) {
        bend(joint, -climb.lean / static_cast<float>(m_spine.size()));
    }
    // The head stays up as the back bends.
    bend(m_neck, 0.4f * (climb.look + (0.7f * climb.lean)));
    bend(m_head, 0.6f * (climb.look + (0.7f * climb.lean)));

    const glm::vec3 up = body * math::kUp;
    const glm::vec3 ahead = body * math::kForward;
    for (std::size_t index = 0; index < kLimbs; ++index) {
        const Grip& grip = climb.limbs[index];
        if (grip.weight <= 0.0f) {
            continue;
        }
        const auto limb = static_cast<Limb>(index);
        const Chain& chain = m_chains[index];
        const glm::vec3 side = right * SideOf(limb);
        ModelSpace(pose, parents, model);
        const glm::vec3 root(model[chain.root][3]);
        const float size = glm::length(glm::vec3(model[chain.end][0]));
        glm::quat hold = toModel * grip.turn;
        const auto endOf = [&](const glm::quat& turn) {
            return place(grip.at) - (turn * chain.fromGrip * (chain.contact * size));
        };
        if (!IsHand(limb)) {
            // A leg that is too short for a flat foot stands on its toes.
            const float reach =
                kLegAtMost * (glm::distance(glm::vec3(model[chain.middle][3]), root) +
                              glm::distance(glm::vec3(model[chain.end][3]), glm::vec3(model[chain.middle][3])));
            const glm::quat flat = hold;
            for (int lifted = 1; lifted <= kHeelSteps && glm::distance(endOf(hold), root) > reach; ++lifted) {
                hold = flat * glm::angleAxis(-kHeelStep * static_cast<float>(lifted), math::kRight);
            }
        }
        const glm::quat endTurn = hold * chain.fromGrip;
        const glm::vec3 end = endOf(hold);
        // Elbows hang down and out; knees go out to the sides of the ladder, not through it.
        const glm::vec3 pole = IsHand(limb) ? root - (up * 0.8f) + (side * 0.5f) - (ahead * 0.3f)
                                            : root + (ahead * 0.7f) + (side * 0.6f) + (up * 0.1f);
        std::array<math::Transform, 3> own{pose[chain.root], pose[chain.middle], pose[chain.end]};
        SolveTwoBone(pose, parents, chain.root, chain.middle, chain.end, end, pole, 1.0f);
        ModelSpace(pose, parents, model);
        Turn(pose, model, parents, chain.end, endTurn);
        const std::array<std::uint32_t, 3> nodes{chain.root, chain.middle, chain.end};
        for (std::size_t joint = 0; joint < nodes.size(); ++joint) {
            if (grip.weight < 1.0f) {
                pose[nodes[joint]] = Blend(own[joint], pose[nodes[joint]], grip.weight);
            }
            moved[nodes[joint]] = 1;
        }
        for (const Finger& finger : chain.fingers) {
            math::Transform closed = pose[finger.node];
            closed.rotation = finger.rest * glm::angleAxis(finger.most * grip.closed, finger.axis);
            pose[finger.node] = Blend(pose[finger.node], closed, grip.weight);
            moved[finger.node] = 1;
        }
    }

    moved[m_pelvis] = 1;
    moved[m_neck] = 1;
    moved[m_head] = 1;
    for (const std::uint32_t joint : m_spine) {
        moved[joint] = 1;
    }
    if (climb.weight < 1.0f) {
        for (std::size_t node = 0; node < pose.size(); ++node) {
            pose[node] = Blend(before[node], pose[node], climb.weight);
        }
    }
}

// The climb.

Climb::Climb(const LadderLine& ladder, const ClimberRig::Lengths& body, End from, const Standing& standing)
    : m_ladder(ladder), m_body(body) {
    m_ladder.rungs = std::max(m_ladder.rungs, 2U);
    m_ladder.spacing = std::max(m_ladder.spacing, 0.05f);
    m_ahead = Level(-m_ladder.toward);
    m_onLadder = Facing(-m_ladder.toward, m_ladder.along);

    // At rest the lower leg is nearly straight, with its ankle behind the rung and the hips further out.
    m_out = kHipsOut * m_body.leg;
    const float across = m_out - m_body.ankleBack;
    const float leg = kLegStraight * m_body.leg;
    m_over = kRungRadius + m_body.ankleUp + std::sqrt(std::max((leg * leg) - (across * across), 0.01f));
    // The hands hold around the shoulders' height, a rung apart.
    const float shoulders = m_over + m_body.shoulders;
    m_reach = static_cast<std::uint32_t>(
        std::max(std::round((shoulders - 0.05f - (0.5f * m_ladder.spacing)) / m_ladder.spacing), 1.0f));

    // It goes up while its feet have rungs and its hands something to hold.
    const float arm = kArmStraight * m_body.arm;
    const float down = std::sqrt(std::max((arm * arm) - (m_out * m_out), 0.0f));
    const float top = m_ladder.floor.has_value() ? std::max(m_ladder.FloorAlong(), m_ladder.rails) : m_ladder.rails;
    m_highest = m_ladder.rungs - 2;
    while (m_highest > 0) {
        const float lower = m_ladder.first + (m_ladder.spacing * static_cast<float>(m_highest));
        if (lower + shoulders - top <= down &&
            (!m_ladder.floor.has_value() || lower + m_ladder.spacing <= m_ladder.FloorAlong() + 0.05f)) {
            break;
        }
        --m_highest;
    }

    const Standing stands{standing.feet, Level(standing.facing)};
    const Standing before = StandingAt(from);
    m_next.emplace_back(Walk(stands, before), false);
    if (from == End::Bottom || !m_ladder.floor.has_value()) {
        m_next.emplace_back(FromFloor(), false);
        m_rung = 0;
    } else {
        // Down from the top is up over it, the other way.
        m_next.emplace_back(OverTop(), true);
        m_rung = m_highest;
    }
    Start(std::move(m_next.front().first), m_next.front().second);
    m_next.erase(m_next.begin());
    m_pose = Stand(stands);
    m_pose.weight = 0.0f;
}

Standing Climb::StandingAt(End end) const {
    if (end == End::Top && m_ladder.floor.has_value()) {
        const glm::vec3 edge = m_ladder.foot + (m_ladder.along * m_ladder.FloorAlong());
        return {edge + (m_ahead * m_ladder.landing), m_ahead};
    }
    return {m_ladder.foot - (m_ahead * (m_out + 0.12f)), m_ahead};
}

Standing Climb::Place() const {
    // Under the hips as far as they are over the feet of one who stands, along the body's own up.
    return {m_pose.pelvis - (m_pose.turn * math::kUp * m_body.hips), Level(m_pose.turn * math::kForward)};
}

std::vector<ClimbContact> Climb::TakeContacts() {
    return std::exchange(m_contacts, {});
}

Grip Climb::OnRung(Limb limb, std::uint32_t rung) const {
    const glm::vec3 right = m_onLadder * math::kRight;
    const float side = SideOf(limb);
    const float half = 0.5f * m_ladder.width;
    if (!IsHand(limb)) {
        const float across = std::min(kFootSide, std::max(half - kRailRoom, 0.03f));
        return {.at =
                    m_ladder.Rung(static_cast<float>(rung)) + (m_ladder.along * kRungRadius) + (right * side * across),
                .turn = Facing(m_ahead, math::kUp),
                .hold = Hold::Rung,
                .rung = rung,
                .weight = 1.0f};
    }
    if (rung < m_ladder.rungs && !m_ladder.treads) {
        // Over the rung, the fingers up and behind it, and a little inwards: a hand lies across a bar aslant.
        const float across = std::min(kHandSide, std::max(half - kRailRoom, 0.04f));
        return {.at =
                    m_ladder.Rung(static_cast<float>(rung)) + (m_ladder.toward * kRungRadius) + (right * side * across),
                .turn = Facing((m_ladder.along * 0.59f) - (m_ladder.toward * 0.59f) - (right * side * 0.55f),
                               (m_ladder.toward * 0.7f) + (m_ladder.along * 0.7f)),
                .hold = Hold::Rung,
                .rung = rung,
                .weight = 1.0f,
                .closed = 1.0f};
    }
    // Over the last rung, the rails, or the floor's edge where they end under it.
    const float wanted = m_ladder.first + (m_ladder.spacing * static_cast<float>(rung));
    const float end = m_ladder.rails - 0.05f;
    if (m_ladder.floor.has_value() && end < m_ladder.FloorAlong()) {
        return {.at = m_ladder.foot + (m_ladder.along * m_ladder.FloorAlong()) + (m_ahead * 0.06f) +
                      (right * side * std::max(half, m_body.halfShoulders)),
                .turn = Facing(m_ahead, math::kUp),
                .hold = Hold::Floor,
                .weight = 1.0f,
                .closed = 0.15f};
    }
    Grip rail = OnRail(limb, std::min(wanted, end));
    rail.rung = rung;
    return rail;
}

glm::quat Climb::OverRail(float side) const {
    // Aslant across it and round its outer corner: the palm on its side, the base of the thumb on its front.
    const glm::vec3 out = m_onLadder * math::kRight * side;
    return Facing((m_ladder.along * 0.8f) - (m_ladder.toward * 0.491f) + (out * 0.344f),
                  (out * 0.819f) + (m_ladder.toward * 0.574f));
}

Grip Climb::OnRail(Limb limb, float along) const {
    const glm::vec3 right = m_onLadder * math::kRight;
    const float side = SideOf(limb);
    const float half = 0.5f * m_ladder.width;
    if (!IsHand(limb)) {
        return {.at = m_ladder.foot + (m_ladder.along * along) + (right * side * (half + 0.05f)) +
                      (m_ladder.toward * 0.03f),
                .turn = Facing(m_ahead - (right * side * 0.25f), math::kUp),
                .hold = Hold::Rail,
                .weight = 1.0f};
    }
    return {.at = m_ladder.foot + (m_ladder.along * along) + (right * side * (half + kRailThick)) +
                  (m_ladder.toward * 0.015f),
            .turn = OverRail(side),
            .hold = Hold::Rail,
            .weight = 1.0f,
            .closed = 1.0f};
}

ClimbPose Climb::RestAt(std::uint32_t rung) const {
    ClimbPose pose;
    pose.pelvis = m_ladder.Rung(static_cast<float>(rung)) + (m_ladder.along * m_over) + (m_ladder.toward * m_out);
    pose.turn = m_onLadder;
    pose.weight = 1.0f;
    // Each side has every other rung: on whichever it gets on, the same foot has the same rung.
    const bool left = rung % 2 == 0;
    pose.limbs[Index(Limb::LeftFoot)] = OnRung(Limb::LeftFoot, left ? rung : rung + 1);
    pose.limbs[Index(Limb::RightFoot)] = OnRung(Limb::RightFoot, left ? rung + 1 : rung);
    pose.limbs[Index(Limb::RightHand)] = OnRung(Limb::RightHand, rung + m_reach + (left ? 0U : 1U));
    pose.limbs[Index(Limb::LeftHand)] = OnRung(Limb::LeftHand, rung + m_reach + (left ? 1U : 0U));
    return pose;
}

ClimbPose Climb::Stand(const Standing& standing) const {
    ClimbPose pose;
    pose.pelvis = standing.feet + (math::kUp * m_body.hips);
    pose.turn = Facing(standing.facing, math::kUp);
    pose.weight = 1.0f;
    const glm::vec3 right = pose.turn * math::kRight;
    for (const Limb limb : {Limb::LeftFoot, Limb::RightFoot}) {
        pose.limbs[Index(limb)] = {.at = standing.feet + (right * SideOf(limb) * m_body.halfHips) +
                                         (standing.facing * m_body.ankleBack),
                                   .turn = pose.turn,
                                   .hold = Hold::Floor,
                                   .weight = 1.0f};
    }
    for (const Limb limb : {Limb::LeftHand, Limb::RightHand}) {
        // At its sides, where whatever plays has them: a place to go from and to.
        pose.limbs[Index(limb)] = {.at = pose.pelvis + (right * SideOf(limb) * (m_body.halfShoulders + 0.08f)) +
                                         (standing.facing * 0.1f),
                                   .turn = Facing(standing.facing - (math::kUp * 0.6f), right * SideOf(limb))};
    }
    return pose;
}

Climb::Passage Climb::StepFrom(std::uint32_t rung) const {
    const ClimbPose from = RestAt(rung);
    const ClimbPose to = RestAt(rung + 1);
    Passage step{.seconds = 1.0f, .from = from.limbs, .step = true};
    step.keys = {{0.0f, from.pelvis, from.turn, 0.0f}, {1.0f, to.pelvis, to.turn, 0.0f}};
    const bool left = rung % 2 == 0;
    const Limb foot = left ? Limb::LeftFoot : Limb::RightFoot;
    const Limb hand = left ? Limb::RightHand : Limb::LeftHand;
    // A hand that goes up a rail leaves it to its own side too: its fingers are round it.
    const glm::vec3 aside = m_onLadder * math::kRight * (SideOf(hand) * (m_ladder.treads ? 0.07f : 0.0f));
    step.moves = {{.limb = foot, .arrives = kFootArrives, .to = to.limbs[Index(foot)], .arc = m_ladder.toward * 0.12f},
                  {.limb = hand,
                   .leaves = kHandLeaves,
                   .arrives = kHandArrives,
                   .to = to.limbs[Index(hand)],
                   .arc = (m_ladder.toward * 0.1f) + aside}};
    return step;
}

Climb::Passage Climb::Walk(const Standing& from, const Standing& to) const {
    const ClimbPose start = Stand(from);
    const ClimbPose end = Stand(to);
    const float turned = std::acos(glm::clamp(glm::dot(from.facing, to.facing), -1.0f, 1.0f));
    Passage walk{.seconds = 0.2f + (0.8f * glm::distance(from.feet, to.feet)) + (0.3f * turned), .from = start.limbs};
    walk.keys = {{0.0f, start.pelvis, start.turn, 0.0f}};
    if (turned > 0.01f) {
        // Round by a quarter first, so that a half turn has a side to go to.
        const float side = glm::dot(glm::cross(from.facing, to.facing), math::kUp) < 0.0f ? -1.0f : 1.0f;
        walk.keys.push_back({0.5f, glm::mix(start.pelvis, end.pelvis, 0.5f),
                             glm::angleAxis(0.5f * turned * side, math::kUp) * start.turn, 0.0f});
    }
    walk.keys.push_back({1.0f, end.pelvis, end.turn, 0.0f});
    const glm::vec3 lift = math::kUp * 0.06f;
    // The foot on the side it goes to first.
    const bool right = glm::dot(to.feet - from.feet, start.turn * math::kRight) > 0.0f;
    const Limb first = right ? Limb::RightFoot : Limb::LeftFoot;
    const Limb second = right ? Limb::LeftFoot : Limb::RightFoot;
    walk.moves = {{.limb = first, .leaves = 0.05f, .arrives = 0.5f, .to = end.limbs[Index(first)], .arc = lift},
                  {.limb = second, .leaves = 0.5f, .arrives = 0.95f, .to = end.limbs[Index(second)], .arc = lift},
                  {.limb = Limb::LeftHand, .to = end.limbs[Index(Limb::LeftHand)]},
                  {.limb = Limb::RightHand, .to = end.limbs[Index(Limb::RightHand)]}};
    return walk;
}

Climb::Passage Climb::FromFloor() const {
    const ClimbPose stand = Stand(StandingAt(End::Bottom));
    const ClimbPose rest = RestAt(0);
    Passage on{.seconds = kGetOnSeconds, .from = stand.limbs};
    // Close to the ladder with a foot up, then up on it.
    const glm::vec3 near(rest.pelvis.x, stand.pelvis.y + 0.03f, rest.pelvis.z);
    on.keys = {{0.0f, stand.pelvis, stand.turn, 0.0f},
               {0.55f, glm::mix(stand.pelvis, near, 0.9f), glm::slerp(stand.turn, rest.turn, 0.5f), 0.08f},
               {1.0f, rest.pelvis, rest.turn, 0.0f}};
    const auto move = [&on, &rest](Limb limb, float leaves, float arrives, const glm::vec3& arc) {
        on.moves.push_back(
            {.limb = limb, .leaves = leaves, .arrives = arrives, .to = rest.limbs[Index(limb)], .arc = arc});
    };
    const glm::vec3 out = m_ladder.toward * 0.1f;
    // Of the first two rungs the left foot has the lower: the hands go first, the higher before the other.
    move(Limb::LeftHand, 0.04f, 0.42f, out);
    move(Limb::RightHand, 0.17f, 0.54f, out);
    move(Limb::RightFoot, 0.22f, 0.52f, out);
    move(Limb::LeftFoot, 0.56f, 0.92f, out);
    return on;
}

Climb::Passage Climb::OverTop() const {
    const ClimbPose rest = RestAt(m_highest);
    const ClimbPose stand = Stand(StandingAt(End::Top));
    const float floor = m_ladder.floor.value_or(0.0f);
    const float edgeAlong = m_ladder.FloorAlong();
    const glm::vec3 edge = m_ladder.foot + (m_ladder.along * edgeAlong);
    const glm::vec3 right = m_onLadder * math::kRight;
    const bool rails = m_ladder.rails - edgeAlong >= kHandhold;

    Passage over{.seconds = kOverSeconds, .from = rest.limbs};
    // Up until the hips are over the floor, bent over it; a foot onto it; then the other, and straight.
    const auto at = [&edge, floor, this](float up, float ahead) {
        glm::vec3 place = edge + (m_ahead * ahead);
        place.y = floor + up;
        return place;
    };
    const float bent = rails ? 0.35f : 0.95f;
    over.keys = {{0.0f, rest.pelvis, rest.turn, 0.0f},
                 {0.45f, at(0.27f * m_body.leg, -0.2f * m_body.leg), Facing(m_ahead, math::kUp), bent},
                 {0.75f, at(0.72f * m_body.leg, 0.2f * m_ladder.landing), Facing(m_ahead, math::kUp), 0.6f * bent},
                 {1.0f, stand.pelvis, stand.turn, 0.0f}};

    const bool left = m_highest % 2 == 0;
    const Limb lower = left ? Limb::LeftFoot : Limb::RightFoot;
    const Limb upper = left ? Limb::RightFoot : Limb::LeftFoot;
    // The hands: onto the floor's edge, or the rails over it.
    const std::array<std::pair<Limb, float>, 2> hands{
        {{left ? Limb::RightHand : Limb::LeftHand, 0.0f}, {left ? Limb::LeftHand : Limb::RightHand, 0.08f}}};
    for (const auto& [limb, leaves] : hands) {
        const float side = SideOf(limb);
        Grip to;
        if (rails) {
            const float height = std::min(m_ladder.rails - 0.05f, edgeAlong + 0.55f);
            to = {.at = m_ladder.foot + (m_ladder.along * height) + (right * side * ((0.5f * m_ladder.width) + 0.02f)),
                  .turn = OverRail(side),
                  .hold = Hold::Rail,
                  .weight = 1.0f,
                  .closed = 1.0f};
        } else {
            to = {.at =
                      edge + (m_ahead * 0.06f) + (right * side * std::max(0.5f * m_ladder.width, m_body.halfShoulders)),
                  .turn = Facing(m_ahead, math::kUp),
                  .hold = Hold::Floor,
                  .weight = 1.0f,
                  .closed = 0.15f};
        }
        over.moves.push_back(
            {.limb = limb, .leaves = leaves, .arrives = leaves + 0.18f, .to = to, .arc = m_ladder.toward * 0.08f});
        over.moves.push_back(
            {.limb = limb, .leaves = 0.53f + leaves, .arrives = 0.8f + leaves, .to = stand.limbs[Index(limb)]});
    }
    // The feet: the lower one up as far as leaves the hips room, the other onto the floor, and the first after it.
    const float highest = std::floor((edgeAlong - (0.5f * m_body.leg) - m_ladder.first) / m_ladder.spacing);
    const auto step = static_cast<std::uint32_t>(
        std::clamp(highest, static_cast<float>(m_highest), static_cast<float>(m_ladder.rungs - 1)));
    if (step > m_highest) {
        over.moves.push_back({.limb = lower,
                              .leaves = 0.1f,
                              .arrives = 0.34f,
                              .to = OnRung(lower, step),
                              .arc = m_ladder.toward * 0.12f});
    }
    Grip landed = stand.limbs[Index(upper)];
    landed.at -= m_ahead * (0.35f * m_ladder.landing);
    const glm::vec3 lift = (math::kUp * 0.16f) + (m_ladder.toward * 0.12f);
    over.moves.push_back({.limb = upper, .leaves = 0.38f, .arrives = 0.66f, .to = landed, .arc = lift});
    over.moves.push_back(
        {.limb = lower, .leaves = 0.66f, .arrives = 0.88f, .to = stand.limbs[Index(lower)], .arc = lift});
    over.moves.push_back(
        {.limb = upper, .leaves = 0.88f, .arrives = 1.0f, .to = stand.limbs[Index(upper)], .arc = math::kUp * 0.04f});
    return over;
}

ClimbPose Climb::Evaluate(const Passage& passage, float time) const {
    ClimbPose pose;
    pose.weight = 1.0f;
    pose.limbs = passage.from;
    for (const Move& move : passage.moves) {
        Grip& grip = pose.limbs[Index(move.limb)];
        if (time >= move.arrives) {
            grip = move.to;
        } else if (time > move.leaves) {
            const float share = (time - move.leaves) / (move.arrives - move.leaves);
            const float along = Swing(share);
            const bool moves = glm::distance(grip.at, move.to.at) > kSame;
            const float off = moves ? std::sin(glm::pi<float>() * share) : 0.0f;
            const Grip from = grip;
            grip = {.at = glm::mix(from.at, move.to.at, along) + (move.arc * off * off),
                    .turn = glm::slerp(from.turn, move.to.turn, along),
                    .hold = moves ? Hold::None : from.hold,
                    .rung = from.rung,
                    .weight = glm::mix(from.weight, move.to.weight, along),
                    // Open on its way.
                    .closed = glm::mix(from.closed, move.to.closed, along) * (1.0f - (0.8f * off))};
        }
    }

    const std::vector<Key>& keys = passage.keys;
    std::size_t next = 1;
    while (next + 1 < keys.size() && time > keys[next].at) {
        ++next;
    }
    const Key& a = keys[next - 1];
    const Key& b = keys[next];
    const float span = b.at - a.at;
    const float t = glm::clamp((time - a.at) / span, 0.0f, 1.0f);
    pose.turn = glm::slerp(a.turn, b.turn, Smooth(t));
    pose.lean = glm::mix(a.lean, b.lean, Smooth(t));
    if (passage.step) {
        pose.pelvis =
            glm::mix(a.pelvis, b.pelvis, t - (kPulse * std::sin(glm::two_pi<float>() * t) / glm::two_pi<float>()));
        // Over the foot that stands, and a little nearer: the arms pull. From one step to the next it goes on from side
        // to side, and never stops between two.
        const float over = std::sin(glm::pi<float>() * t);
        const float pull = over * over;
        const bool leftGoes = passage.moves.front().limb == Limb::LeftFoot;
        const float side = leftGoes ? 1.0f : -1.0f;
        pose.pelvis += (m_onLadder * math::kRight * side * kSway * over) - (m_ladder.toward * kPulls * pull);
        pose.turn = pose.turn * glm::angleAxis(-kRolls * side * over, math::kForward) *
                    glm::angleAxis(-kTwists * side * over, math::kUp);
        pose.lean += 0.06f * pull;
        return pose;
    }
    // A smooth way through the keys, still at both ends.
    const auto slope = [&keys](std::size_t key) {
        return key == 0 || key + 1 == keys.size()
                   ? glm::vec3(0.0f)
                   : (keys[key + 1].pelvis - keys[key - 1].pelvis) / (keys[key + 1].at - keys[key - 1].at);
    };
    const float t2 = t * t;
    const float t3 = t2 * t;
    pose.pelvis = (((2.0f * t3) - (3.0f * t2) + 1.0f) * a.pelvis) + ((t3 - (2.0f * t2) + t) * span * slope(next - 1)) +
                  (((-2.0f * t3) + (3.0f * t2)) * b.pelvis) + ((t3 - t2) * span * slope(next));
    return pose;
}

void Climb::Touch(const Passage& passage, float from, float to) {
    std::array<Grip, kLimbs> held = passage.from;
    for (const Move& move : passage.moves) {
        const Grip& before = held[Index(move.limb)];
        if (glm::distance(before.at, move.to.at) > kSame) {
            // Going back, a hand meets again what it left.
            if (to > from && from < move.arrives && to >= move.arrives && move.to.hold != Hold::None) {
                m_contacts.push_back({move.limb, move.to.hold, move.to.rung, move.to.at});
            } else if (to < from && from > move.leaves && to <= move.leaves && before.hold != Hold::None) {
                m_contacts.push_back({move.limb, before.hold, before.rung, before.at});
            }
        }
        held[Index(move.limb)] = move.to;
    }
}

float Climb::Through(const Passage& passage, float delta, float way) {
    const float before = m_time;
    const float wanted = before + (way * delta / passage.seconds);
    m_time = glm::clamp(wanted, 0.0f, 1.0f);
    Touch(passage, before, m_time);
    return std::abs(wanted - m_time) * passage.seconds;
}

void Climb::Start(Passage passage, bool backwards) {
    m_step = std::move(passage);
    m_way = backwards ? -1.0f : 1.0f;
    m_time = backwards ? 1.0f : 0.0f;
}

Limb Climb::StandingFoot() const {
    if (m_step.has_value() && m_step->step) {
        return m_step->moves.front().limb == Limb::LeftFoot ? Limb::RightFoot : Limb::LeftFoot;
    }
    const Grip& left = m_pose.limbs[Index(Limb::LeftFoot)];
    const Grip& right = m_pose.limbs[Index(Limb::RightFoot)];
    return glm::dot(left.at - right.at, m_ladder.along) < 0.0f ? Limb::LeftFoot : Limb::RightFoot;
}

bool Climb::Slide() {
    if (!MaySlide()) {
        return false;
    }
    // From wherever a step has it: the feet against the rails' sides, the hands round them, and a little further out.
    m_onRails = m_pose;
    m_onRails.lean = 0.0f;
    m_onRails.turn = m_onLadder;
    const float lower = m_ladder.first + (m_ladder.spacing * static_cast<float>(m_rung));
    m_onRails.pelvis =
        m_ladder.foot + (m_ladder.along * (lower + m_over - 0.04f)) + (m_ladder.toward * (m_out + 0.04f));
    for (std::size_t index = 0; index < kLimbs; ++index) {
        const auto limb = static_cast<Limb>(index);
        const float hands = std::min(lower + m_over + m_body.shoulders - 0.02f, m_ladder.rails - 0.05f);
        m_onRails.limbs[index] = OnRail(limb, IsHand(limb) ? hands : lower + 0.03f);
    }
    Passage onto{.seconds = kToRails, .from = m_pose.limbs};
    onto.keys = {{0.0f, m_pose.pelvis, m_pose.turn, m_pose.lean}, {1.0f, m_onRails.pelvis, m_onRails.turn, 0.0f}};
    for (std::size_t index = 0; index < kLimbs; ++index) {
        const auto limb = static_cast<Limb>(index);
        onto.moves.push_back({.limb = limb,
                              .leaves = IsHand(limb) ? 0.0f : 0.25f,
                              .arrives = IsHand(limb) ? 0.6f : 1.0f,
                              .to = m_onRails.limbs[index],
                              .arc = m_ladder.toward * 0.05f});
    }
    Start(std::move(onto), false);
    // Until the feet are just over the floor.
    m_slideWay = std::max(lower - 0.02f, 0.0f);
    m_slid = 0.0f;
    m_slideSpeed = 0.0f;
    m_speed = 0.0f;
    m_phase = Phase::Sliding;
    return true;
}

void Climb::SlideOn(float delta) {
    const bool landing = m_slideWay > 0.0f && m_slid >= m_slideWay;
    if (m_step.has_value()) {
        const float left = Through(*m_step, delta, 1.0f);
        m_pose = Evaluate(*m_step, m_time);
        if (m_time < 1.0f) {
            return;
        }
        m_step.reset();
        if (landing) {
            m_phase = Phase::Done;
            m_at = End::Bottom;
            return;
        }
        delta = left;
    }
    m_slideSpeed = std::min(m_slideSpeed + (kSlideGains * delta), kSlideMost);
    m_slid = std::min(m_slid + (m_slideSpeed * delta), m_slideWay);
    const glm::vec3 down = m_ladder.along * -m_slid;
    m_pose = m_onRails;
    m_pose.pelvis += down;
    for (Grip& grip : m_pose.limbs) {
        grip.at += down;
    }
    if (m_slid < m_slideWay) {
        return;
    }
    // The feet are down: the knees take it, and it stands.
    m_slideSpeed = 0.0f;
    const ClimbPose stand = Stand(StandingAt(End::Bottom));
    Passage off{.seconds = kOffRails, .from = m_pose.limbs};
    off.keys = {{0.0f, m_pose.pelvis, m_pose.turn, 0.0f},
                {0.4f, glm::mix(m_pose.pelvis, stand.pelvis, 0.5f) - (math::kUp * 0.1f), stand.turn, 0.15f},
                {1.0f, stand.pelvis, stand.turn, 0.0f}};
    for (std::size_t index = 0; index < kLimbs; ++index) {
        const auto limb = static_cast<Limb>(index);
        const bool hand = IsHand(limb);
        off.moves.push_back(
            {.limb = limb, .leaves = hand ? 0.35f : 0.0f, .arrives = hand ? 1.0f : 0.3f, .to = stand.limbs[index]});
    }
    Start(std::move(off), false);
}

void Climb::Advance(float delta, float wanted, bool blocked) {
    if (m_phase == Phase::Done || delta <= 0.0f) {
        return;
    }
    if (m_phase == Phase::Sliding) {
        SlideOn(delta);
        const bool landing = m_step.has_value() && m_slid >= m_slideWay;
        const float weight = landing ? std::min((1.0f - m_time) * kOffRails / kTakeSeconds, 1.0f) : 1.0f;
        if (m_phase == Phase::Done) {
            m_pose = Stand(StandingAt(End::Bottom));
        }
        m_look += (0.0f - m_look) * std::min(delta * 3.0f, 1.0f);
        m_pose.look = m_look;
        m_pose.weight = m_phase == Phase::Done ? 0.0f : weight;
        return;
    }
    float weight = std::min(m_pose.weight + (delta / kTakeSeconds), 1.0f);
    if (blocked) {
        wanted = std::min(wanted, 0.0f);
    }
    float left = delta;
    while (left > 0.0f && m_phase != Phase::Done) {
        if (m_phase == Phase::GettingOn) {
            left = Through(*m_step, left, m_way);
            if (left <= 0.0f && m_time > 0.0f && m_time < 1.0f) {
                break;
            }
            if (m_next.empty()) {
                m_step.reset();
                m_phase = Phase::Climbing;
                m_speed = 0.0f;
            } else {
                Start(std::move(m_next.front().first), m_next.front().second);
                m_next.erase(m_next.begin());
            }
            continue;
        }
        if (m_phase == Phase::GettingOff) {
            // Something shut over it as it went over the top: back down onto the ladder.
            if (m_at == End::Top && blocked && m_time < 0.5f) {
                m_way = -1.0f;
            }
            left = Through(*m_step, left, m_way);
            const bool off = m_at == End::Top ? m_time >= 1.0f : m_time <= 0.0f;
            const bool back = m_at == End::Top ? m_time <= 0.0f && m_way < 0.0f : false;
            if (off) {
                m_phase = Phase::Done;
            } else if (back) {
                m_step.reset();
                m_phase = Phase::Climbing;
                m_speed = 0.0f;
            } else if (left <= 0.0f) {
                break;
            }
            continue;
        }
        // On the ladder.
        if (!m_step.has_value()) {
            if (wanted == 0.0f) {
                break;
            }
            if (wanted > 0.0f && m_rung >= m_highest) {
                if (!m_ladder.floor.has_value()) {
                    break;
                }
                Start(OverTop(), false);
                m_phase = Phase::GettingOff;
                m_at = End::Top;
                continue;
            }
            if (wanted < 0.0f && m_rung == 0) {
                Start(FromFloor(), true);
                m_phase = Phase::GettingOff;
                m_at = End::Bottom;
                continue;
            }
            const bool down = wanted < 0.0f;
            m_rung -= down ? 1U : 0U;
            Start(StepFrom(m_rung), down);
        }
        if (wanted != 0.0f) {
            m_way = wanted > 0.0f ? 1.0f : -1.0f;
        } else if (blocked && m_way > 0.0f) {
            m_way = -1.0f;
        }
        const float speed = std::max(std::abs(wanted), kSlowest);
        m_speed += (speed - m_speed) * std::min(left * kPickUp, 1.0f);
        if (wanted == 0.0f) {
            // To rest: slower the nearer it is.
            const float rest = m_ladder.spacing * (m_way > 0.0f ? 1.0f - m_time : m_time);
            m_speed = std::min(m_speed, std::sqrt(2.0f * kStops * rest));
        }
        m_speed = std::max(m_speed, kSlowest * (wanted == 0.0f ? 0.25f : 0.5f));
        m_step->seconds = m_ladder.spacing / m_speed;
        left = Through(*m_step, left, m_way);
        if (m_way > 0.0f && m_time >= 1.0f) {
            ++m_rung;
            m_step.reset();
        } else if (m_way < 0.0f && m_time <= 0.0f) {
            m_step.reset();
        } else {
            break;
        }
        if (wanted == 0.0f) {
            m_speed = 0.0f;
        }
    }

    const float look = m_phase != Phase::Climbing || wanted == 0.0f ? 0.0f : (wanted > 0.0f ? kLook : -kLook);
    m_look += (look - m_look) * std::min(delta * 3.0f, 1.0f);
    if (m_step.has_value()) {
        m_pose = Evaluate(*m_step, m_time);
        if (m_phase == Phase::GettingOff) {
            const float share = m_at == End::Top ? 1.0f - m_time : m_time;
            weight = std::min(weight, share * m_step->seconds / kTakeSeconds);
        }
    } else {
        m_pose = RestAt(m_rung);
    }
    if (m_phase == Phase::Done) {
        m_pose = Stand(StandingAt(m_at));
        weight = 0.0f;
    }
    m_pose.look = m_look;
    m_pose.weight = weight;
}

} // namespace daidalos::animation
