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
// How finely a walk is looked at, by the second and at the least, and what a foot that stands does at most: a share of
// the walk's speed over the ground, and meters over its lowest. The dead drag their feet a little even as they stand on
// them.
constexpr float kLooksPerSecond = 70.0f;
constexpr std::size_t kLeastLooks = 96;
// A foot that slips for less than this many seconds still stands, and one that stands for less than this share of its
// longest time does not.
constexpr float kSlip = 0.1f;
constexpr float kShortStand = 0.25f;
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
// Meters its leg is too short by when it is lifted, wherever the walk has it.
constexpr float kStretch = 0.002f;
constexpr float kReachAgain = 0.3f;
// Meters the hips come down at most for a leg to reach.
constexpr float kMostDrop = 0.2f;
constexpr float kMostDropOnSteps = 0.3f;
// The ground is looked for from this far over the body's feet to this far under them, and is a step no higher.
constexpr float kProbeFrom = 0.6f;
constexpr float kProbeUnder = 0.6f;
constexpr float kHighestStep = 0.45f;
constexpr float kLeastUpright = 0.7f; // A normal's height, for ground that is stood on.
// From the ball of the foot, the toes and what of the sole must be on the same tread, and how even that is.
constexpr float kToes = 0.1f;
constexpr float kSole = 0.07f;
constexpr float kEvenTread = 0.03f;
constexpr float kTreadLook = 0.04f;
constexpr int kTreadLooks = 5;
constexpr float kTreadRate = 3.0f;
constexpr float kLate = 0.12f;
constexpr float kAimFrom = 0.12f; // Seconds before it is down that a foot settles on its tread.
// Meters a second the ground under a foot rises or falls at most, as it is drawn.
constexpr float kFootRise = 4.0f;
constexpr float kBodyEven = 0.1f;
// The share of its stride a body keeps on stairs, the slopes between which it comes to that, and the seconds it takes.
constexpr float kStairsStride = 0.7f;
constexpr float kFlat = 0.15f;
constexpr float kSteep = 0.35f;
constexpr float kSlopeEven = 0.2f;
constexpr float kStairsAhead = 0.6f; // Meters before a body that it sees them.
constexpr float kWalks = 0.2f;       // Meters a second.
constexpr float kSeesAhead = 0.05f;  // Seconds before the toes are over a step that a clip's foot rises for it.
constexpr float kOverLower = 0.3f;   // The body is drawn over its lower foot by this share of the step between them.
constexpr float kDownBy = 0.6f;      // Of a step down, when the body is over where it ends.
constexpr float kDropEven = 0.03f;
constexpr float kDropRate = 2.4f;
// Radians the body leans forward up a slope of one, and back down it; the steepest it leans for.
constexpr float kLeanUp = 0.22f;
constexpr float kLeanDown = 0.1f;
constexpr float kSteepest = 0.7f;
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

float Approach(float from, float to, float most) {
    return from + std::clamp(to - from, -most, most);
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
    std::vector<float> along;
    std::vector<float> height;
};

float Wrapped(float phase) {
    return phase - std::floor(phase);
}

/// The stretches of the cycle in which the foot stands.
Steps StepsOf(const Track& track, float speed, float duration) {
    const std::size_t looks = track.along.size();
    const float lowest = *std::ranges::min_element(track.height);
    const float seconds = duration / static_cast<float>(looks);
    std::vector<bool> down(looks);
    for (std::size_t look = 0; look < looks; ++look) {
        const std::size_t before = (look + looks - 1) % looks;
        const std::size_t after = (look + 1) % looks;
        // Standing, it goes back under the body as fast as the body goes on.
        const float over = ((track.along[after] - track.along[before]) / (2.0f * seconds)) + speed;
        down[look] = std::abs(over) < speed * kDrag && track.height[look] < lowest + kOffGround;
    }
    struct Run {
        std::size_t from = 0;
        std::size_t length = 0;
    };
    std::vector<Run> runs;
    const std::size_t slip = static_cast<std::size_t>(kSlip / seconds);
    // From a time in the air, so that none is cut in two by the cycle's end.
    std::size_t first = 0;
    std::size_t up = 0;
    for (std::size_t look = 0; look < 2 * looks && up <= slip; ++look) {
        up = down[look % looks] ? 0 : up + 1;
        first = look % looks;
    }
    for (std::size_t step = 0; step < looks; ++step) {
        const std::size_t look = first + step;
        if (!down[look % looks]) {
            continue;
        }
        if (!runs.empty() && look - (runs.back().from + runs.back().length) <= slip) {
            runs.back().length = look + 1 - runs.back().from;
        } else {
            runs.push_back({.from = look, .length = 1});
        }
    }
    std::size_t longest = 0;
    for (const Run& run : runs) {
        longest = std::max(longest, run.length);
    }
    Steps steps;
    for (const Run& run : runs) {
        if (static_cast<float>(run.length) < static_cast<float>(longest) * kShortStand) {
            continue;
        }
        const float from = static_cast<float>(run.from % looks) / static_cast<float>(looks);
        steps.stands.push_back({.down = from,
                                .up = from + (static_cast<float>(run.length) / static_cast<float>(looks)),
                                .middle = track.along[(run.from + (run.length / 2)) % looks],
                                .landing = track.along[run.from % looks]});
    }
    std::ranges::sort(steps.stands, {}, &Contact::down);
    return steps;
}

} // namespace

bool Contact::Holds(float phase) const {
    return Wrapped(phase - down) < up - down;
}

bool Steps::Holds(float phase) const {
    return std::ranges::any_of(stands, [&](const Contact& contact) { return contact.Holds(phase); });
}

const Contact& Steps::Next(float phase) const {
    return *std::ranges::min_element(stands, {}, [&](const Contact& contact) {
        const float ahead = Wrapped(contact.down - phase);
        return ahead > 0.0f ? ahead : 1.0f;
    });
}

float Steps::Middle(float phase) const {
    const Contact& last =
        *std::ranges::min_element(stands, {}, [&](const Contact& contact) { return Wrapped(phase - contact.down); });
    if (last.Holds(phase)) {
        return last.middle;
    }
    const Contact& next = Next(phase);
    const float left = Wrapped(phase - last.up);
    const float ahead = Wrapped(next.down - phase);
    return glm::mix(last.middle, next.middle, Smooth(left / std::max(left + ahead, 1e-4f)));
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
    if ((!walk && !options.walk.empty()) || !pelvis || root >= clips.restPose.size()) {
        return std::nullopt;
    }
    Footwork work;
    work.m_root = root;
    work.m_pelvis = *pelvis;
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

    if (!walk) {
        return work;
    }
    const std::optional<Walk> motion = work.WalkOf(clips, clips.clips[*walk]);
    if (!motion) {
        return std::nullopt;
    }
    work.m_walks = {{.clip = options.walk, .motion = *motion}};
    if (const std::optional<std::size_t> hurry = options.hurry.empty() ? std::nullopt : clips.Find(options.hurry)) {
        if (std::optional<Walk> faster = work.WalkOf(clips, clips.clips[*hurry])) {
            work.m_walks.push_back({.clip = options.hurry, .motion = std::move(*faster)});
        }
    }
    return work;
}

float Footwork::SpeedOf(std::string_view clip) const {
    const auto found = std::ranges::find(m_walks, clip, &NamedWalk::clip);
    return found != m_walks.end() ? found->motion.speed : 0.0f;
}

std::optional<Walk> Footwork::WalkOf(const ClipSet& clips, const Clip& clip) const {
    std::vector<math::Transform> pose(clips.restPose);
    std::vector<glm::mat4> model(pose.size());
    const auto poseAt = [&](float time) {
        std::ranges::copy(clips.restPose, pose.begin());
        SamplePose(clip, time, pose);
        ModelSpace(pose, clips.parents, model);
    };
    poseAt(0.0f);
    const glm::vec3 from = PositionOf(model[m_root]);
    poseAt(clip.duration);
    const glm::vec3 travel = Flat(PositionOf(model[m_root]) - from);
    if (clip.duration <= 0.0f || glm::length(travel) < 0.01f) {
        return std::nullopt;
    }
    Walk walk;
    walk.duration = clip.duration;
    walk.speed = glm::length(travel) / clip.duration;
    walk.forward = glm::normalize(travel);

    const std::size_t looks =
        std::max(kLeastLooks, static_cast<std::size_t>(std::lround(clip.duration * kLooksPerSecond)));
    std::array<Track, 2> tracks;
    for (std::size_t look = 0; look < looks; ++look) {
        poseAt(clip.duration * static_cast<float>(look) / static_cast<float>(looks));
        for (std::size_t side = 0; side < 2; ++side) {
            const glm::vec3 ball = PositionOf(model[m_legs[side].ball]);
            tracks[side].along.push_back(glm::dot(ball - PositionOf(model[m_root]), walk.forward));
            tracks[side].height.push_back(ball.y);
        }
    }
    for (std::size_t side = 0; side < 2; ++side) {
        walk.feet[side] = StepsOf(tracks[side], walk.speed, clip.duration);
        float stands = 0.0f;
        for (const Contact& contact : walk.feet[side].stands) {
            stands += contact.up - contact.down;
        }
        // A foot that never stands, or always, is no walk's.
        if (stands < 0.1f || stands > 0.95f) {
            return std::nullopt;
        }
    }
    // Walking, a foot is not lifted before the other is down, however much it drags by then.
    for (std::size_t side = 0; side < 2; ++side) {
        const Steps& other = walk.feet[1 - side];
        for (Contact& contact : walk.feet[side].stands) {
            if (!other.Holds(contact.up)) {
                contact.up += Wrapped(other.Next(contact.up).down - contact.up);
            }
        }
    }
    return walk;
}

Footwork::Gait Footwork::GaitOf(const Clip* clip) const {
    if (clip == nullptr || TheWalk().speed <= 0.0f) {
        return Gait::Free;
    }
    if (std::ranges::find(m_walks, clip->name, &NamedWalk::clip) != m_walks.end()) {
        return Gait::Walking;
    }
    return std::ranges::find(m_stands, clip->name) != m_stands.end() ? Gait::Standing : Gait::Free;
}

void Footwork::Plays(const Clip* clip) {
    const auto found = clip != nullptr ? std::ranges::find(m_walks, clip->name, &NamedWalk::clip) : m_walks.end();
    if (found == m_walks.end()) {
        return;
    }
    const auto which = static_cast<std::size_t>(found - m_walks.begin());
    if (std::exchange(m_which, which) != which && m_gait == Gait::Walking) {
        m_changed = true;
        m_setsOff = true;
    }
}

void Footwork::SetCarried(const glm::vec3& carried) {
    const glm::vec3 by = carried - std::exchange(m_carried, carried);
    if (by == glm::vec3(0.0f)) {
        return;
    }
    // All that is remembered of the world goes with the floor.
    m_place[3] += glm::vec4(by, 0.0f);
    m_base += by.y;
    m_rise += by.y;
    for (Foot& foot : m_feet) {
        foot.place += by;
        foot.from += by.y;
        foot.ground += by.y;
        foot.height += by.y;
        if (foot.goal.has_value()) {
            *foot.goal += by;
        }
    }
}

void Footwork::Follow(const glm::mat4& modelToWorld, float delta, Gait gait) {
    const glm::vec3 way = glm::vec3(modelToWorld * glm::vec4(TheWalk().forward, 0.0f));
    const float yaw = std::atan2(-way.x, -way.z);
    const glm::vec3 moved = Flat(PositionOf(modelToWorld) - PositionOf(m_place));
    const bool elsewhere = !m_placed || glm::length(moved) > kLeap;
    m_delta = delta;
    const float across = glm::length(moved);
    const float up = std::abs(modelToWorld[3].y - m_place[3].y);
    // A body with no ground of the level under it goes up and down with what it stands on.
    m_rise = m_place[3].y;
    if (elsewhere) {
        m_climb = 0.0f;
        m_slope = 0.0f;
        m_ahead = 0.0f;
        m_groundWeight = 0.0f;
        m_speed = 0.0f;
        m_turning = 0.0f;
        m_lean = 0.0f;
        m_weight = 0.0f; // The feet are put down anew.
    } else if (delta > 0.0f) {
        if (across > kWalks * delta) {
            m_slope = Toward(m_slope, std::min(std::max(up / across, m_ahead), 2.0f), kSlopeEven, delta);
        }
        m_speed = Toward(m_speed, glm::length(moved) / delta, kEven, delta);
        m_turning = Toward(m_turning, Turned(yaw - m_yaw) / delta, kEven, delta);
    }
    m_place = modelToWorld;
    m_placed = true;
    m_yaw = yaw;
    const float lean = gait == Gait::Walking ? std::atan(m_speed * m_turning / kGravity) * kLeanShare : 0.0f;
    m_lean = Toward(m_lean, std::clamp(lean, -m_mostLean, m_mostLean), kLeanEven, delta);
    if (gait == Gait::Walking && m_gait != Gait::Walking) {
        m_setsOff = true;
    }
    m_standing = gait == Gait::Standing && m_gait == Gait::Standing ? m_standing + delta : 0.0f;
    m_gait = gait;
    m_pacing = PaceAt(m_speed, TheWalk().speed);
    // On stairs, shorter steps and more of them.
    const float shorter = glm::mix(1.0f, kStairsStride, glm::smoothstep(kFlat, kSteep, m_slope));
    m_pacing.stride *= shorter;
    m_pacing.rate /= shorter;
    m_pacing.rate *= m_uneven;
    m_pacing.stride /= m_uneven;
}

std::optional<float> Footwork::TakeStart() {
    if (!std::exchange(m_setsOff, false) || m_weight <= 0.0f) {
        return std::nullopt;
    }
    std::size_t lifts = 2;
    for (std::size_t side = 0; side < 2 && lifts == 2; ++side) {
        lifts = m_feet[side].planted ? lifts : side;
    }
    const bool lifted = lifts < 2;
    if (lifted && !m_changed) {
        return std::nullopt;
    }
    const Walk& walk = TheWalk();
    const glm::vec3 way(-std::sin(m_yaw), 0.0f, -std::cos(m_yaw));
    const auto along = [&](std::size_t side) { return glm::dot(m_feet[side].place - PositionOf(m_place), way); };
    // Where the walk has a foot that stands, that much of the cycle after it came down.
    const auto has = [&](const Contact& contact, float after) {
        return contact.landing - (after * walk.duration * walk.speed);
    };
    // The one in the air goes on, as far through its step as it is; or the one behind is lifted.
    const Foot& foot = m_feet[lifted ? lifts : 0];
    const float through = lifted ? std::clamp(foot.elapsed / foot.seconds, 0.0f, 0.95f) : 0.0f;
    const std::size_t goes = lifted ? lifts : (along(0) < along(1) ? 0 : 1);
    std::optional<float> best;
    float least = 0.0f;
    for (const Contact& left : walk.feet[goes].stands) {
        const float up = Wrapped(left.up);
        const float phase = Wrapped(up + (Wrapped(walk.feet[goes].Next(up).down - up) * through));
        float wrong = lifted ? 0.0f : std::abs(has(left, left.up - left.down) - along(goes));
        for (const Contact& other : walk.feet[1 - goes].stands) {
            if (other.Holds(phase)) {
                wrong += std::abs(has(other, Wrapped(phase - other.down)) - along(1 - goes));
            }
        }
        if (!best.has_value() || wrong < least) {
            best = phase;
            least = wrong;
        }
    }
    return best;
}

void Footwork::Lift(Foot& foot, const glm::vec3& wanted, float seconds, float height) const {
    foot.planted = false;
    foot.outOfReach = false;
    foot.offset = Flat(foot.place - wanted);
    foot.turn = Turned(foot.yaw - m_yaw);
    foot.elapsed = 0.0f;
    foot.seconds = std::max(seconds, 0.05f);
    foot.left = 1.0f;
    foot.lift = height;
    foot.from = foot.height;
    foot.tread = 0.0f;
    foot.goal.reset();
}

void Footwork::Step(const std::array<glm::vec3, 2>& wanted, float phase) {
    const bool walks = std::exchange(m_changed, false);
    const bool changed = std::exchange(m_stepped, m_gait) != m_gait || walks;
    const auto away = [&](std::size_t side) { return glm::length(Flat(m_feet[side].place - wanted[side])); };
    const auto twist = [&](std::size_t side) { return std::abs(Turned(m_feet[side].yaw - m_yaw)); };
    // Seconds until the walk has a foot down again, at the rate it plays.
    const auto untilDown = [&](std::size_t side) {
        return Wrapped(TheWalk().feet[side].Next(phase).down - phase) * TheWalk().duration /
               std::max(m_pacing.rate, 0.1f);
    };
    for (std::size_t side = 0; side < 2; ++side) {
        Foot& foot = m_feet[side];
        if (changed && !foot.planted) {
            // Another clip wants it elsewhere: from where it is in the air, it goes there.
            Lift(foot, wanted[side], std::max(foot.seconds - foot.elapsed, kShortestStep), 0.0f);
        }
        if (!foot.planted) {
            foot.elapsed += m_delta;
            if (m_gait == Gait::Walking && !TheWalk().feet[side].Holds(phase)) {
                // The rate has changed since it was lifted, as at the end of a flight of stairs.
                foot.seconds = std::max(foot.elapsed + untilDown(side), kShortestStep);
            }
            const glm::vec3 before = foot.place;
            // What it was off by goes, and never comes back, however much longer the step gets.
            foot.left = std::min(foot.left, 1.0f - Smooth(foot.elapsed / foot.seconds));
            const float left = foot.left;
            foot.place = wanted[side] + (foot.offset * left);
            foot.yaw = m_yaw + (foot.turn * left);
            const glm::vec3 way(-std::sin(m_yaw), 0.0f, -std::cos(m_yaw));
            foot.place += way * (foot.tread * (1.0f - left));
            if (foot.goal.has_value()) {
                // Straight to its tread, in what is left of the step.
                const float rest = foot.seconds - foot.elapsed;
                foot.place = glm::mix(before, *foot.goal, m_delta / std::max(rest + m_delta, m_delta));
            }
            // A moment more in the air, for one that is not down on its tread yet.
            const bool down = m_groundWeight <= 0.0f || std::abs(foot.height - foot.ground) < 0.005f;
            foot.planted = foot.elapsed >= foot.seconds + (down ? 0.0f : kLate);
            continue;
        }
        if (m_gait != Gait::Walking) {
            continue;
        }
        if (!TheWalk().feet[side].Holds(phase)) {
            Lift(foot, wanted[side], std::max(untilDown(side), kShortestStep), 0.0f);
        } else if (away(side) > kMostBehind || twist(side) > kMostTwist || foot.outOfReach) {
            Lift(foot, wanted[side], foot.outOfReach ? kReachAgain : kCatchUp, kStepHeight);
        }
    }
    if (m_gait != Gait::Standing || !m_feet[0].planted || !m_feet[1].planted) {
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

std::optional<Ground> Footwork::Under(const glm::vec3& point, const GroundProbe& probe) const {
    if (!probe || !m_grounded) {
        return std::nullopt;
    }
    const float feet = m_place[3].y;
    const std::optional<Ground> ground = probe({point.x, feet + kProbeFrom, point.z}, kProbeFrom + kProbeUnder);
    if (!ground || std::abs(ground->height - feet) > kHighestStep || ground->normal.y < kLeastUpright) {
        return std::nullopt;
    }
    return ground;
}

void Footwork::Aim(Foot& foot, const glm::vec3& landing, const GroundProbe& probe) const {
    const glm::vec3 way(-std::sin(m_yaw), 0.0f, -std::cos(m_yaw));
    // Whether the whole foot is on one tread, or one slope, there.
    const auto even = [&](const Ground& ground, const glm::vec3& at, float along) {
        const std::optional<Ground> there = Under(at + (way * along), probe);
        const float slope = -glm::dot(glm::vec3(ground.normal.x, 0.0f, ground.normal.z), way) / ground.normal.y;
        return there && std::abs(there->height - ground.height - (slope * along)) < kEvenTread;
    };
    std::optional<Ground> found;
    float tread = 0.0f;
    for (int look = 0; look <= 2 * kTreadLooks; ++look) {
        // Where it would be, then a little before, a little after, and so on.
        const float shift = kTreadLook * static_cast<float>((look + 1) / 2) * (look % 2 == 0 ? 1.0f : -1.0f);
        const glm::vec3 at = landing + (way * shift);
        const std::optional<Ground> ground = Under(at, probe);
        if (look == 0) {
            found = ground;
        }
        if (ground && even(*ground, at, kToes) && even(*ground, at, -kSole)) {
            found = ground;
            tread = shift;
            break;
        }
    }
    foot.tread = Approach(foot.tread, tread, kTreadRate * m_delta);
    if (foot.seconds - foot.elapsed < kAimFrom) {
        foot.goal = landing + (way * tread);
    }
    foot.ground = found ? found->height : m_place[3].y;
    foot.normal = found ? found->normal : kUp;
}

void Footwork::Stand(const std::array<glm::vec3, 2>& wanted, const std::array<glm::vec3, 2>& landings,
                     const GroundProbe& probe) {
    const float feet = m_place[3].y;
    const bool anew = m_groundWeight <= 0.0f;
    const glm::vec3 way(-std::sin(m_yaw), 0.0f, -std::cos(m_yaw));
    bool found = false;
    std::array<float, 2> over{};
    for (std::size_t side = 0; side < 2; ++side) {
        Foot& foot = m_feet[side];
        float to = feet;
        if (m_weight > 0.0f && !foot.planted) {
            if (!foot.goal.has_value()) {
                Aim(foot, landings[side], probe);
            }
            found = true;
            // Up before it is over the next step, and down once it is past the last.
            const float through = std::clamp(foot.elapsed / foot.seconds, 0.0f, 1.0f);
            const float share = foot.ground > foot.from ? through * 2.0f : (through * 2.0f) - 1.0f;
            to = glm::mix(foot.from, foot.ground, Smooth(share));
            // And over the edges between.
            for (const float along : {kToes, 0.0f}) {
                if (const std::optional<Ground> under = Under(foot.place + (way * along), probe)) {
                    to = std::max(to, std::min(under->height, std::max(foot.from, foot.ground)));
                }
            }
        } else {
            const std::optional<Ground> ground = Under(m_weight > 0.0f ? foot.place : wanted[side], probe);
            found = found || ground.has_value();
            foot.ground = ground ? ground->height : feet;
            foot.normal = ground ? ground->normal : kUp;
            to = foot.ground;
            // The clip's own feet rise before a step that they come to, their toes first.
            if (m_weight <= 0.0f && m_speed > kWalks) {
                for (const float along : {kToes, kToes + (m_speed * kSeesAhead)}) {
                    if (const std::optional<Ground> next = Under(wanted[side] + (way * along), probe)) {
                        to = std::max(to, next->height);
                    }
                }
            }
        }
        foot.height = anew ? to : Approach(foot.height, to, kFootRise * m_delta);
        over[side] = foot.height;
        if (m_weight > 0.0f && !foot.planted && foot.ground < foot.from) {
            // The body goes down with the foot that reaches for a lower step, from the start.
            over[side] = glm::mix(foot.from, foot.ground, Smooth(foot.elapsed / (kDownBy * foot.seconds)));
        }
    }
    const float between = std::clamp(glm::mix(std::min(over[0], over[1]), std::max(over[0], over[1]), kOverLower),
                                     feet - kHighestStep, feet + kHighestStep);
    const float before = m_base;
    if (anew || !found) {
        m_base = anew ? between : m_base + (feet - m_rise);
    }
    m_base = Toward(m_base, between, kBodyEven, m_delta);
    m_rise = feet;
    const std::optional<Ground> next = Under(PositionOf(m_place) + (way * kStairsAhead), probe);
    m_ahead = next ? std::abs(next->height - feet) / kStairsAhead : 0.0f;
    // It leans up a flight of stairs, and back a little down it.
    const bool walks = !anew && m_gait == Gait::Walking && m_speed > kWalks && m_delta > 0.0f;
    const float slope = walks ? std::clamp((m_base - before) / (m_delta * m_speed), -kSteepest, kSteepest) : 0.0f;
    m_climb = Toward(m_climb, slope * (slope > 0.0f ? kLeanUp : kLeanDown), kLeanEven, m_delta);
}

void Footwork::Place(std::span<math::Transform> pose, std::span<const std::int32_t> parents, float phase,
                     std::vector<std::uint8_t>& moved, const GroundProbe& probe) {
    const bool anew = m_weight <= 0.0f;
    const auto shown = [&](float weight, bool shows) {
        return std::clamp(weight + ((shows ? m_delta : -m_delta) / kHandOver), 0.0f, 1.0f);
    };
    m_weight = shown(m_weight, m_gait != Gait::Free);
    const bool onGround = probe && m_grounded;
    if (m_weight <= 0.0f && m_groundWeight <= 0.0f && !onGround) {
        m_prints = {};
        return;
    }
    std::vector<glm::mat4> model(pose.size());
    ModelSpace(pose, parents, model);

    // Where the clip has the feet, its stride made as long as the speed asks, in the model's space and in the world;
    // and where those in the air come down.
    std::array<glm::vec3, 2> balls{};
    std::array<glm::vec3, 2> ankles{};
    std::array<glm::quat, 2> turns{};
    std::array<glm::vec3, 2> wanted{};
    std::array<glm::vec3, 2> landings{};
    const glm::vec3 middle = PositionOf(model[m_root]);
    const glm::vec3 way(-std::sin(m_yaw), 0.0f, -std::cos(m_yaw));
    const float stride = m_gait == Gait::Walking ? m_pacing.stride : 1.0f;
    const auto middleOf = [&](std::size_t side) {
        return TheWalk().feet[side].stands.empty() ? 0.0f : TheWalk().feet[side].Middle(phase);
    };
    for (std::size_t side = 0; side < 2; ++side) {
        const Leg& leg = m_legs[side];
        balls[side] = PositionOf(model[leg.ball]);
        ankles[side] = PositionOf(model[leg.foot]);
        turns[side] = RotationOf(model[leg.foot]);
        const float along = glm::dot(balls[side] - middle, TheWalk().forward);
        const float middleAlong = along - middleOf(side);
        const glm::vec3 there = balls[side] + (TheWalk().forward * middleAlong * (stride - 1.0f));
        wanted[side] = glm::vec3(m_place * glm::vec4(there, 1.0f));
        // A stride that grows as the body sets off does not drag a foot that is in the air along with it.
        m_feet[side].offset -= way * (middleAlong * (stride - m_stride));
        landings[side] = wanted[side];
        if (m_gait == Gait::Walking) {
            const float left = std::max(m_feet[side].seconds - m_feet[side].elapsed, 0.0f);
            const float ahead =
                (TheWalk().feet[side].Next(phase).landing - along) * stride * std::min(left / kAimFrom, 1.0f);
            landings[side] += way * (ahead + (m_speed * left));
        }
    }
    m_stride = stride;
    if (anew && m_weight > 0.0f) {
        for (std::size_t side = 0; side < 2; ++side) {
            const float height = m_groundWeight > 0.0f ? m_feet[side].height : m_place[3].y;
            m_feet[side] = {.planted = true,
                            .place = wanted[side],
                            .yaw = m_yaw,
                            .from = height,
                            .ground = height,
                            .height = height};
        }
    }
    if (m_weight > 0.0f) {
        Step(wanted, phase);
    }
    if (onGround) {
        Stand(wanted, landings, probe);
    }
    m_groundWeight = shown(m_groundWeight, onGround);
    m_climb = onGround ? m_climb : 0.0f;

    // Where they go, in the model's space: over the ground as the clip has them, and pointing where they stand.
    const glm::mat4 toModel = glm::inverse(m_place);
    const glm::quat worldTurn = RotationOf(m_place);
    std::array<glm::vec3, 2> targets{};
    std::array<glm::vec3, 2> grounds{};
    for (std::size_t side = 0; side < 2; ++side) {
        const Foot& foot = m_feet[side];
        const float through = foot.planted ? 0.0f : std::clamp(foot.elapsed / foot.seconds, 0.0f, 1.0f);
        const float lift = foot.lift * std::sin(through * glm::pi<float>()) * m_weight;
        const glm::vec3 clip = glm::vec3(m_place * glm::vec4(balls[side], 1.0f));
        glm::vec3 world = m_weight > 0.0f ? glm::mix(clip, foot.place, m_weight) : clip;
        world.y = clip.y + lift + ((foot.height - m_place[3].y) * m_groundWeight);
        m_prints[side] = {world, foot.planted && m_weight >= 1.0f};
        const glm::vec3 ball = glm::vec3(toModel * glm::vec4(world, 1.0f));
        // The sole lies as the ground does, once it is down.
        const float flat = m_groundWeight * (m_weight > 0.0f && !foot.planted ? Smooth(through) : 1.0f);
        const glm::vec3 normal = glm::inverse(worldTurn) * glm::normalize(glm::mix(kUp, foot.normal, flat));
        const glm::vec3 axis = glm::cross(kUp, normal);
        const glm::quat tilt = glm::length(axis) < 1e-4f
                                   ? glm::quat(1.0f, 0.0f, 0.0f, 0.0f)
                                   : glm::angleAxis(std::asin(std::min(glm::length(axis), 1.0f)), glm::normalize(axis));
        const glm::quat turn = tilt * glm::angleAxis(Turned(foot.yaw - m_yaw) * m_weight, kUp);
        grounds[side] = ball;
        targets[side] = ball + (turn * (ankles[side] - balls[side]));
        turns[side] = turn * turns[side];
    }

    // The body is drawn between its feet. It leans into its curve, and up a slope, about its middle on the ground, and
    // its hips come down until both legs reach.
    const auto turnInModel = [&](std::uint32_t node, const glm::quat& delta) {
        const glm::quat parent = ParentRotation(model, parents, node);
        pose[node].rotation = glm::normalize(glm::inverse(parent) * delta * parent * pose[node].rotation);
        moved[node] = 1;
    };
    const auto raise = [&](std::uint32_t node, float by) {
        const std::int32_t parent = parents[node];
        const glm::mat4 toParent =
            parent == kNoParent ? glm::mat4(1.0f) : glm::inverse(model[static_cast<std::size_t>(parent)]);
        pose[node].translation += glm::vec3(toParent * glm::vec4(kUp * by, 0.0f));
        moved[node] = 1;
    };
    if (m_groundWeight > 0.0f) {
        raise(m_root, (m_base - m_place[3].y) * m_groundWeight / glm::length(glm::vec3(m_place[1])));
    }
    if (std::abs(m_lean) > 1e-4f || std::abs(m_climb) > 1e-4f) {
        turnInModel(m_root, glm::angleAxis(-m_lean * m_weight, TheWalk().forward) *
                                glm::angleAxis(m_climb * m_weight, glm::cross(kUp, TheWalk().forward)));
    }
    ModelSpace(pose, parents, model);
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
        if (glm::dot(grounds[side] - hips[side], TheWalk().forward) < 0.0f) {
            roll(side, kHeelFirst);
        }
    }
    float drop = 0.0f;
    for (std::size_t side = 0; side < 2; ++side) {
        const float across = glm::length(Flat(targets[side] - hips[side]));
        const float down = std::sqrt(std::max((reaches[side] * reaches[side]) - (across * across), 0.0f));
        drop = std::max(drop, hips[side].y - targets[side].y - down);
    }
    const bool steps = m_groundWeight > 0.0f && std::abs(m_feet[0].height - m_feet[1].height) > kEvenTread;
    drop = std::min(drop, steps ? kMostDropOnSteps : kMostDrop);
    // On steps the hips come down for the lower foot by degrees.
    const float eased = Approach(m_drop, Toward(m_drop, drop, kDropEven, m_delta), kDropRate * m_delta);
    m_drop = steps ? eased : std::max(drop, eased);
    if (m_drop > 1e-4f) {
        raise(m_pelvis, -m_drop);
        ModelSpace(pose, parents, model);
    }
    for (std::size_t side = 0; side < 2; ++side) {
        hips[side] = PositionOf(model[m_legs[side].thigh]);
        roll(side, kHeelLast);
        const glm::vec3 leg = targets[side] - hips[side];
        m_feet[side].outOfReach = m_feet[side].planted && glm::dot(leg, TheWalk().forward) < 0.0f &&
                                  glm::length(leg) > reaches[side] + kStretch;
    }
    for (std::size_t side = 0; side < 2; ++side) {
        const Leg& leg = m_legs[side];
        const glm::vec3 pole = PositionOf(model[leg.calf]) + (TheWalk().forward * 0.5f);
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
